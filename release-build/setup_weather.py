"""Interactive NOTE4C weather setup. No password arguments, config files or serial logs."""
import json
import math
import re
import struct
import time
import zlib
from decimal import Decimal, ROUND_HALF_UP
from pathlib import Path
from urllib.parse import urlencode
from urllib.request import urlopen


class SetupError(Exception):
    pass


def coordinate(text, bound):
    text = text.strip()
    if not re.fullmatch(r"[+-]?[0-9]{1,3}(?:\.[0-9]{1,8})?", text):
        raise SetupError("緯度・経度を半角の数値で入力してください。")
    value = Decimal(text)
    if abs(value) > bound:
        raise SetupError("緯度は ±90、経度は ±180 の範囲です。")
    return int((value*100).to_integral_value(rounding=ROUND_HALF_UP))


def packet(ssid, password, latitude, longitude, *, clear=False, markets=0):
    if clear:
        data = bytes(108)
    else:
        s, p = ssid.encode(), password.encode()
        if not 1 <= len(s) <= 32 or not 8 <= len(p) <= 63 or any(c in s+p for c in (0,10,13)):
            raise SetupError("SSIDは1～32バイト、パスワードは8～63バイトで入力してください。")
        if markets & ~14:
            raise SetupError("取得項目を確認してください。")
        data = struct.pack("<32s64siiI", s, p, coordinate(latitude,90), coordinate(longitude,180),markets)
    return b"V" + (data + struct.pack("<I",zlib.crc32(data))).hex().encode("ascii") + b"\n"


def search(name, request=urlopen):
    name = name.strip()
    if not 2 <= len(name) <= 100:
        raise SetupError("地名を2～100文字で入力してください。")
    query = urlencode(dict(name=name, language="ja", countryCode="JP", count=10))
    with request("https://geocoding-api.open-meteo.com/v1/search?"+query, timeout=8) as response:
        results = json.loads(response.read(65536)).get("results", [])
    choices = []
    for r in results:
        if r.get("country_code") != "JP":
            continue
        lat, lon = float(r["latitude"]), float(r["longitude"])
        if not (math.isfinite(lat) and math.isfinite(lon) and abs(lat)<=90 and abs(lon)<=180):
            continue
        label = " ".join(dict.fromkeys(r[k] for k in ("admin1","admin2","name") if r.get(k)))
        choices.append((f"{label}  ({lat:.2f}, {lon:.2f})",f"{lat:.2f}",f"{lon:.2f}"))
    if not choices:
        raise SetupError("国内の候補がありません。別の地名か緯度・経度をお試しください。")
    return choices


def identity(record):
    try:
        data = json.loads(Path(record).read_text(encoding="utf-8-sig"))
        if isinstance(data,dict) and data.get("model")=="NOTE4C":
            expected = str(data.get("mac","")).replace(":","").lower()
            if re.fullmatch("[0-9a-f]{12}",expected):
                return expected
    except (ValueError,OSError):
        pass
    raise SetupError("対象のNOTE4Cの保全記録 verified.json を選んでください。")


def matching_port(expected, ports):
    matches = [p.device for p in ports() if
               (p.serial_number or "").replace(":","").lower()==expected]
    if len(matches)!=1:
        raise SetupError("対象を1台に特定できません。USB接続と保全記録を確認してください。")
    return matches[0]


def transfer(expected, payload, emit, serial_factory, ports, clear=False):
    name = matching_port(expected, ports)
    port = serial_factory(port=None, baudrate=115200, timeout=.2, write_timeout=2)
    port.dtr = port.rts = False
    port.port = name
    port.open()
    with port:
        def wait(options, seconds):
            deadline = time.monotonic()+seconds
            while time.monotonic()<deadline:
                line=port.readline()
                for marker in options:
                    if b"N4Csetup: "+marker in line:
                        return marker
            return None

        emit("本体を確認中です。休止中なら下ボタンを押してください。")
        port.reset_input_buffer()
        for _ in range(12):
            port.write(b"?")
            if wait([b"NOTE4C weather v3"],.7):
                break
        else:
            raise SetupError("対応する天気版を確認できません。設定は送信していません。")
        if matching_port(expected,ports)!=name:
            raise SetupError("USB接続が変わりました。設定は送信していません。")
        emit("設定を消去中…" if clear else "設定を送信中…")
        for offset in range(0,len(payload),24):
            chunk=payload[offset:offset+24]
            if port.write(chunk)!=len(chunk):
                raise SetupError("送信が中断されました。再度実行してください。")
            time.sleep(.04)
        ack=wait([b"saved", b"cleared", b"rejected"],8)
        if ack != (b"cleared" if clear else b"saved"):
            raise SetupError("本体の応答を確認できません。起動状態を確認し、再度実行してください。")
        if clear:
            return "この天気版のWi-Fi・地域設定を消去しました。"
        emit("保存済み。Wi-Fi接続と天気の取得を確認中です。")
        result=wait([b"connected",b"wifi failed",b"unconfigured"],55)
        if result!=b"connected":
            raise SetupError("保存済み。接続を確認できません。2.4 GHzのSSIDとパスワードを確認してください。")
        emit("Wi-Fi接続済み。天気を取得中です。")
        result=wait([b"weather ok",b"time failed",b"weather failed"],60)
        if result==b"time failed":
            raise SetupError("Wi-Fi接続済み。時刻の同期に失敗しました。")
        if result!=b"weather ok":
            raise SetupError("Wi-Fi接続済み。天気の取得を確認できませんでした。")
        mask=int(payload[209:211],16)
        if mask:
            emit("天気取得済み。市況を取得中です。")
            reports=[]
            for k,title in enumerate(("全世界株式","金","米ドル／円"),1):
                if mask & (1<<k):
                    tag=f"market {k} ".encode()
                    result=wait([tag+b"ok",tag+b"failed",b"finished"],90)
                    reports.append(title+(" 成功" if result==tag+b"ok" else " 失敗" if result==tag+b"failed" else " 未確認"))
                    if result in (None,b"finished"):
                        break
            return "Wi-Fi・天気取得済み。" + "、".join(reports)
        return "設定完了。Wi-Fi接続と天気の取得を確認しました。"


def send(record, payload, emit, clear):
    try:
        import serial
        from serial.tools import list_ports
    except ImportError:
        raise SetupError("pyserial が必要です。手順書を確認してください。") from None
    return transfer(identity(record),payload,emit,serial.Serial,list_ports.comports,clear)


def main():
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox
    from queue import Queue, Empty
    from threading import Thread

    root=tk.Tk()
    root.title("NOTE4C  |  Wi-Fi と天気の設定")
    body=ttk.Frame(root,padding=22)
    body.grid(sticky="nsew")
    root.columnconfigure(0,weight=1)
    root.rowconfigure(0,weight=1)
    body.columnconfigure(1,weight=1)
    entries={}
    controls=[]
    def label(row,text):
        ttk.Label(body,text=text).grid(row=row,column=0,sticky="w",pady=5,padx=(0,12))
    def note(row,text,**kwargs):
        ttk.Label(body,text=text,wraplength=540,**kwargs).grid(row=row,column=0,columnspan=3,sticky="w",pady=5)
    def field(row,key,title,**kwargs):
        label(row,title)
        e=ttk.Entry(body,width=40,**kwargs)
        e.grid(row=row,column=1,sticky="ew",pady=4)
        entries[key]=e
        controls.append(e)
    def button(row,text,fn):
        b=ttk.Button(body,text=text,command=fn)
        b.grid(row=row,column=2,sticky="ew",padx=(10,0),pady=4)
        controls.append(b)
    def set_value(key,value):
        entries[key].delete(0,"end")
        entries[key].insert(0,value)
    def choose():
        path=filedialog.askopenfilename(title="NOTE4C の保全記録",filetypes=[("保全記録","verified.json")])
        if path:
            set_value("record",path)

    note(0,"01    本体をUSBで接続",font=("",12,"bold"))
    field(1,"record","保全記録")
    button(1,"選択…",choose)
    note(2,"02    2.4 GHz の Wi-Fi",font=("",12,"bold"))
    field(3,"ssid","SSID")
    field(4,"pass","パスワード",show="●")
    note(5,"03    天気の地域（日本時間）",font=("",12,"bold"))
    note(6,"検索すると地名をOpen-Meteoに送ります。緯度・経度を直接入力しても設定できます。")
    field(7,"query","地名")
    label(8,"検索結果")
    results=ttk.Combobox(body,state="readonly")
    results.grid(row=8,column=1,columnspan=2,sticky="ew",pady=4)
    field(9,"lat","緯度")
    field(10,"lon","経度")
    label(11,"市況（任意）")
    group=ttk.Frame(body)
    group.grid(row=11,column=1,columnspan=2,sticky="w")
    options={}
    for bit,title in [(2,"全世界株式"),(4,"金（ヘッジあり）"),(8,"米ドル／円")]:
        options[bit]=tk.BooleanVar(value=False)
        box=ttk.Checkbutton(group,text=title,variable=options[bit])
        box.pack(side="left")
        controls.append(box)
    note(14,"設定は本体の一時メモリに保持し、電源断後は再設定が必要です。取得時は座標をOpen-Meteoへ送ります。信頼できるPCとUSB接続で操作してください。")
    status=tk.StringVar(value="設定を送る前に、本体を起こしてください。")
    note(13,"",textvariable=status,foreground="#135f63")
    choices=[]
    def select(event):
        idx=results.current()
        if 0<=idx<len(choices):
            set_value("lat",choices[idx][1])
            set_value("lon",choices[idx][2])
    results.bind("<<ComboboxSelected>>",select)
    events=Queue()
    busy=False
    def start(job,searching=False):
        nonlocal busy
        busy=True
        for w in controls+[results]: w.configure(state="disabled")
        def worker():
            try:
                value=job()
                events.put(("choices" if searching else "done",value))
            except SetupError as err:
                events.put(("done",str(err)))
            except Exception:
                events.put(("done","地名検索に失敗しました。" if searching else "通信に失敗しました。USBと本体の状態を確認してください。"))
        Thread(target=worker,daemon=True).start()
    def update():
        nonlocal busy
        while True:
            try: kind,value=events.get_nowait()
            except Empty: break
            if kind!="status":
                busy=False
                for w in controls: w.configure(state="normal")
                results.configure(state="readonly")
            if kind=="choices":
                choices[:]=value
                results["values"]=[item[0] for item in choices]
                status.set("候補を選択し、緯度・経度を確認してください。")
            else: status.set(value)
        root.after(100,update)
    def lookup():
        name=entries["query"].get()
        results.set("")
        results["values"]=[]
        choices.clear()
        set_value("lat","")
        set_value("lon","")
        status.set("地名を検索中…")
        start(lambda:search(name),True)
    def save(clear=False):
        record=entries["record"].get()
        try:
            identity(record)
            payload=packet(*(entries[k].get() for k in ("ssid","pass","lat","lon")),clear=clear,markets=sum(k for k,v in options.items() if v.get()))
        except SetupError as err:
            status.set(str(err))
            return
        if clear and not messagebox.askyesno("設定の消去","天気版に保存されたWi-Fi情報と座標を消去しますか？"):
            return
        if not clear:
            lat=coordinate(entries["lat"].get(),90)
            lon=coordinate(entries["lon"].get(),180)
            if not messagebox.askokcancel("送信先と地域の確認",
                    f"選択した保全記録と一致する本体に設定を保存します。\n"
                    f"緯度 {lat/100:.2f}　経度 {lon/100:.2f}（日本時間）\n"
                    "既存の天気版の設定は接続確認前に上書きされます。"):
                return
        set_value("pass","")
        start(lambda:send(record,payload,lambda s:events.put(("status",s)),clear))
    button(7,"国内を検索",lookup)
    button(12,"本体に保存",save)
    erase=ttk.Button(body,text="設定を消去",command=lambda:save(True))
    erase.grid(row=12,column=0,sticky="w",pady=8)
    controls.append(erase)
    root.protocol("WM_DELETE_WINDOW",lambda:None if busy else root.destroy())
    update()
    root.mainloop()


if __name__=="__main__":
    main()
