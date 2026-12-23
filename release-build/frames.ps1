param([Parameter(Mandatory)][string]$Dir)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
if (-not ('DemoPixels' -as [type])) {
    Add-Type -ReferencedAssemblies @([Drawing.Bitmap].Assembly.Location,[Drawing.Color].Assembly.Location,'System.Drawing.dll','System.Private.Windows.Core.dll','System.Private.Windows.GdiPlus.dll') -TypeDefinition @'
using System.Drawing;
public static class DemoPixels {
    public static byte[] Pack(Bitmap image) {
        byte[] data = new byte[image.Height * 100];
        for(int y=0;y<image.Height;y++) for(int x=0;x<400;x++) {
            int rgb = image.GetPixel(x,y).ToArgb();
            int ink = rgb == -16777216 ? 0 : rgb == -1 ? 1 : rgb == -256 ? 2 : rgb == -65536 ? 3 : -1;
            if(ink < 0) throw new System.Exception("Unexpected palette");
            data[100*y+x/4] |= (byte)(ink << (6-2*(x%4)));
        }
        return data;
    }
}
'@
}
$black=[Drawing.Brushes]::Black
$yellow=[Drawing.Brushes]::Yellow
$red=[Drawing.Brushes]::Red
$white=[Drawing.Brushes]::White
$center=[Drawing.StringFormat]::new()
$center.Alignment='Center'
$center.LineAlignment='Center'
function Write-DemoLabel($text,$x,$y,$px,$brush) {
    $font=[Drawing.Font]::new('Meiryo',$px,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
    try {
        $g.DrawString($text,$font,$brush,[Drawing.PointF]::new($x,$y),$center)
    } finally { $font.Dispose() }
}
$pages=@('funds','weather','equity','gold','fx','calendar')
foreach($scale in 'month','half','day'){
    foreach($market in 'equity','gold','fx'){ $pages+="$market-$scale" }
}
$labels=@{equity='株式';gold='金';fx='為替';weather='天気';calendar='月間';funds='ホーム'}
$periods=@{week='1週間';month='1か月';half='半年';day='1日'}
$bmp=[Drawing.Bitmap]::new(400,300)
$g=[Drawing.Graphics]::FromImage($bmp)
$g.TextRenderingHint='SingleBitPerPixelGridFit'
$g.SmoothingMode='None'
foreach($page in $pages) {
    $kind,$span=$page.Split('-')
    if(!$span){$span='week'}
    foreach($suffix in '','-dark'){
        $ink=if($suffix){$white}else{$black}
        $g.Clear($(if($suffix){[Drawing.Color]::Black}else{[Drawing.Color]::White}))
        # Reserve black background for the firmware's yellow sleep icon.
        $g.FillRectangle($black,0,0,400,40)
        Write-DemoLabel 'NOTE4C    /    DEMO' 111 19 18 $yellow
        Write-DemoLabel $labels[$kind] 361 19 18 $white
        if($kind -in 'funds','weather'){
            $g.FillEllipse($yellow,32,65,88,88)
            $g.FillEllipse($red,45,78,62,62)
            Write-DemoLabel '晴れ' 250 87 38 $ink
            Write-DemoLabel '26° / 17°    降水 10%' 250 141 20 $ink
            if($kind -eq 'funds'){
                $g.FillRectangle($yellow,0,180,400,120)
                Write-DemoLabel '株式  1,240       金  980' 200 215 26 $black
                Write-DemoLabel '▲ 月間     ● 時計     ▼ メニュー' 200 269 18 $black
            }else{
                Write-DemoLabel '朝           昼           夜' 200 200 22 $ink
                Write-DemoLabel '17°        26°        20°' 200 241 26 $ink
                Write-DemoLabel '10%          0%          10%' 200 277 17 $ink
            }
        }elseif($kind -eq 'calendar'){
            Write-DemoLabel '月間カレンダー' 200 128 30 $ink
            Write-DemoLabel '時刻設定後に表示' 200 193 20 $ink
        }else{
            $k=[array]::IndexOf($pages,$page)+1
            Write-DemoLabel "$($labels[$kind])    /    $($periods[$span])" 200 78 25 $ink
            $g.FillRectangle($ink,25,234,350,2)
            $prev=182
            foreach($i in 1..25) {
                $v=[int](189-2*$i+24*[math]::Sin($i*(0.32+$k/18))+$i*$k%13)
                $g.DrawLine([Drawing.Pens]::Red,($i*14+11),$prev,($i*14+25),$v)
                $g.FillEllipse($red,($i*14+22),($v-3),6,6)
                $prev=$v
            }
            Write-DemoLabel '架空データ     ● 長押しで期間変更' 200 268 17 $ink
        }
        [IO.File]::WriteAllBytes("$Dir/$page$suffix.2bpp",[DemoPixels]::Pack($bmp))
    }
}
$g.Dispose();$bmp.Dispose()
$bmp=[Drawing.Bitmap]::new(400,120)
$g=[Drawing.Graphics]::FromImage($bmp)
$g.TextRenderingHint='SingleBitPerPixelGridFit'
$items='天気','株式','金','為替','英単語','月間'
$stream=[IO.File]::Create("$Dir/menu.bin")
try {
    foreach($sel in 0..5){
        $g.Clear([Drawing.Color]::Yellow)
        foreach($i in 0..5){
            $x=67+133*($i%3)
            $y=30+60*[math]::Floor($i/3)
            $fg=$black
            if($sel -eq $i){$g.FillRectangle($black,($x-61),($y-26),122,52);$fg=$yellow}
            Write-DemoLabel $items[$i] $x $y 23 $fg
        }
        $stream.Write([DemoPixels]::Pack($bmp),0,12000)
    }
} finally { $stream.Dispose();$g.Dispose();$bmp.Dispose();$center.Dispose() }
