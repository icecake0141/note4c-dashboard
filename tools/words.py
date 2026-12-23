"""Compile the eight text fields to shared glyph IDs. No image per card."""
from pathlib import Path
import json, sys
root=Path(__file__).resolve().parents[1]
source,font,target=map(Path,sys.argv[1:4])
words=[row.split('|') for row in source.read_text(encoding='utf-8-sig').splitlines()]
if not 1<=len(words)<=3000: raise ValueError('Expected 1..3000 cards')
seen=set()
ids={}
masks=[]
widths={}
faces={30:{},24:{},19:{}}
large=bytearray()
preview_faces={size:{} for size in faces}
preview_faces[16]={}
for line in font.read_text().splitlines():
    code,w,*bits=map(int,line.split())
    if len(bits)==41:
        advance,*pixels=bits
        preview_faces[code][chr(w)]=[advance,*pixels]
        faces[code][chr(w)]=(len(large)//201, advance)
        large.append(advance)
        for value in pixels: large.extend(value.to_bytes(5,'little'))
        continue
    char=chr(code)
    preview_faces[16][char]=[w,*bits]
    ids[char]=len(ids)+1
    widths[char]=w
    masks.append(bytes([w])+b''.join(v.to_bytes(3,'little') for v in bits))

def width(s):
    return sum(widths[c] for c in s)

def wrap(s,english):
    if width(s)<=372: return s,''
    cuts=[i for i in range(1,len(s)) if (s[i]==' ' if english else s[i] not in '。、！？）」')]
    cuts=[i for i in cuts if width(s[:i])<=372 and width(s[i:].lstrip())<=372]
    if not cuts: raise ValueError(s)
    cut=min(cuts,key=lambda i:abs(width(s[:i])-width(s[i:].lstrip())))
    return s[:cut],s[cut:].lstrip()

buf=bytearray()
def encode(s):
    for ch in s:
        n=ids[ch]
        if n>=32768: raise ValueError('Too many glyphs')
        if n>=128: buf.append(128+(n>>8))
        buf.append(n&255)
    buf.append(0)

offsets=[]
wrapped=[0,0]
layouts=[]
breaks=[]
for row in words:
    word,meaning,en,ja,pos,usage,ipa,form=row
    if not all(s.strip()==s and s for s in row) or word.casefold() in seen: raise ValueError(row)
    seen.add(word.casefold())
    if width(word)+width(pos)>360 or max(map(width,[meaning,ipa,usage,form]))>372: raise ValueError(row)
    a,b=wrap(en,True)
    c,d=wrap(ja,False)
    breaks.append([len(a),len(c)])
    sizes=[size for size in (30,24) if sum(faces[size][ch][1] for ch in word)+width(pos)<=360]
    if not sizes or sum(faces[19][ch][1] for ch in ipa)>372:
        raise ValueError('Large type overflow: '+word)
    layouts.append(sizes[0])
    wrapped[0]+=bool(b)
    wrapped[1]+=bool(d)
    offsets.append(len(buf))
    for s in (word,pos,ipa,meaning,usage,form,a,b,c,d): encode(s)
title=len(buf)
encode('英単語帳')
guide=len(buf)
encode('▲ 前    ▼ 次    ● 戻る')
def array(name,data,kind='uint8_t'):
    chunks=[','.join(map(str,data[i:i+48])) for i in range(0,len(data),48)]
    return f'static const {kind} {name}[]={{\n'+',\n'.join(chunks)+'\n};\n'
header=array('font_bits',b''.join(masks))+array('strings',buf)+array('offsets',offsets,'uint32_t')
header+=array('outline_bits',large)+array('heading_size',layouts)
for size,face in faces.items():
    lookup=[0]*(1+max(ids[ch] for ch in face))
    for ch,(idx,_) in face.items(): lookup[ids[ch]]=idx
    header+=array('face_'+str(size),lookup,'uint16_t')
print('Native type sizes:',{k:layouts.count(k) for k in set(layouts)},'font bytes:',len(large))
header+=f'enum {{ TITLE={title}, GUIDE={guide}, DIGIT={ids["0"]}, SLASH={ids["/"]} }};\n'
target.write_text(header,encoding='ascii')
print(f'{len(words)} cards, {len(masks)} glyphs, {len(buf)+4*len(words)} B strings/index, {len(masks)*73} B font, wrapped EN/JA {wrapped}')
if len(sys.argv)>4:
    assets={'wordDeck':words,'wordFaces':preview_faces,'wordSizes':layouts,'wordBreaks':breaks}
    Path(sys.argv[4]).write_text(''.join(
        'globalThis.'+name+'='+json.dumps(data,ensure_ascii=False,separators=(',',':'))+';\n'
        for name,data in assets.items()),encoding='utf8')
