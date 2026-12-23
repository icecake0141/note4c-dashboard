# 4色版 NOTE4C の導入手順

[English](SETUP.en.md) · [機能と対応機種](README.md)

**PCで検証中の開発版です。** 実機での起動・復帰・電池持ち・書き戻しは未確認です。操作を試すには [デモ](demo/index.html) を使えます。

```mermaid
flowchart LR
 A[4色版を目視確認] --> B[USBで2回読み取り]
 B --> C{内容と構成を確認}
 C -->|不一致| D[中止]
 C -->|一致| E[空き領域に書き込み]
 E --> F{読み戻し一致}
 F -->|はい| G[起動先を切り替え]
 F -->|いいえ| D
 G --> H[Wi-Fiと地域を設定]
```

## 1. アプリを用意する

[ビルド手順](release-build/README.md) に沿ってWindowsで作成します。通信を使う場合は `./release-build/build.ps1 -Weather` を実行します。`-FastMenu` と `-Sound` は任意です。高速更新は対応する黒・黄の画面切替に限ります。残像が気になる場合は通常更新を使ってください。音は短い合成音です。

## 2. 元のアプリを保全する

以下は実機試験用です。充電した4色版1台だけをデータ対応ケーブルで接続します。USB情報だけで機種を断定できません。PowerShellで各行を順に実行し、一覧を確認してから `$port` に対象ポート名、保全後に `$folder` に表示された保存先を設定します。確認時は画面の指定文を入力します。

```powershell
python -m pip install esptool==5.7.0 pyserial
python -B release-build/device_setup.py list
python -B release-build/device_setup.py backup --port $port
python -B release-build/device_setup.py check --folder $folder
```

16 MBの読み取り結果が2回一致すると、Windowsの[DPAPI](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata)で暗号化した flash.dpapi と端末識別子を含む verified.json をユーザーのローカルアプリデータ内に保存します。両方を非公開で保持し、同じPC・アカウントで検査します。構成が非対応でも保全ファイルは残ります。

## 3. 試験用アプリの導入と復帰

[指定構成](firmware/note4c.csv)で元のアプリが先頭のOTA領域にあり、第2領域が空の場合のみ対象です。セキュアブートやフラッシュ暗号化を使う端末は対象外です。検査が止まったら強制的に続けないでください。

`$app` はアプリ単体のbinファイル、`$hash` は信頼できるビルド時に控えたSHA-256です。ハッシュだけでは配布者の身元は確認できません。書き込み中は電源・USBを維持してください。

```powershell
python -B release-build/device_setup.py install --port $port --folder $folder --app $app --sha256 $hash
```

完了後に再接続し、[Wi-Fiと天気の初期設定](release-build/WEATHER.md)へ進みます。元のアプリに戻す際は同じファイルと保全記録を使います。

```powershell
python -B release-build/device_setup.py restore --port $port --folder $folder --app $app --sha256 $hash
```

復帰処理は元の起動先を選び直し、照合できた試験アプリを消去します。共有の設定領域などは巻き戻しません。中断で部分的に書かれた状態では自動復帰できない場合があります。
