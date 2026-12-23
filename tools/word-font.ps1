param([Parameter(Mandatory)][string]$Output,[string]$Source="$PSScriptRoot\..\words.txt")
$ErrorActionPreference='Stop'
. "$PSScriptRoot\ink-text.ps1"
$unique=[Collections.Generic.SortedSet[char]]::new()
foreach($ch in ('英単語帳▲前▼次●戻る0123456789 /'+(Get-Content $Source -Encoding utf8 -Raw)).ToCharArray()){
    if([int]$ch -ge 32){[void]$unique.Add($ch)}
}
$bmp=[Drawing.Bitmap]::new(32,32)
$g=[Drawing.Graphics]::FromImage($bmp)
$g.TextRenderingHint='SingleBitPerPixelGridFit'
$font=[Drawing.Font]::new('Meiryo',16,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
$fmt=[Drawing.StringFormat]::GenericTypographic
$fmt.FormatFlags=$fmt.FormatFlags -bor [Drawing.StringFormatFlags]::MeasureTrailingSpaces
$ipaFont=[Drawing.Font]::new("Segoe UI",16,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
$out=[Collections.Generic.List[string]]::new()
foreach($ch in $unique) {
    $active=if([int]$ch -ge 256 -and [int]$ch -lt 1024){$ipaFont}else{$font}
    $g.Clear([Drawing.Color]::Black)
    [Note4c.InkText]::Paint($g,[string]$ch,$active,[Drawing.Brushes]::White,2,0,$fmt)
    $width=[int][Math]::Round($g.MeasureString([string]$ch,$active,100,$fmt).Width)
    $rows=foreach($y in 0..23){
        $mask=0
        foreach($x in 0..23){if($bmp.GetPixel($x,$y).R){$mask=$mask -bor (1 -shl $x)}}
        $mask
    }
    if($ch -ne ' ' -and ($rows|Measure-Object -Sum).Sum -eq 0){throw "Empty glyph $ch"}
    $out.Add("$([int]$ch) $width "+($rows -join ' '))
}
$g.Dispose();$bmp.Dispose();$font.Dispose();$ipaFont.Dispose()
# Sample the outlines at 4x and threshold area coverage. Each final pixel
# stays one solid ink. The baseline is shared across a complete type size.
$rows=Get-Content $Source -Encoding utf8 | ForEach-Object { ,$_.Split('|') }
$bmp=[Drawing.Bitmap]::new(176,176)
$g=[Drawing.Graphics]::FromImage($bmp)
$g.TextRenderingHint='AntiAlias'
foreach($size in 30,24,19) {
    $field=if($size -eq 19){6}else{0}
    $chars=[Collections.Generic.SortedSet[char]]::new()
    foreach($row in $rows){foreach($ch in $row[$field].ToCharArray()){[void]$chars.Add($ch)}}
    $font=[Drawing.Font]::new('Segoe UI',($size*4),[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
    foreach($ch in $chars) {
        $g.Clear([Drawing.Color]::Black)
        $g.DrawString([string]$ch,$font,[Drawing.Brushes]::White,[Drawing.PointF]::new(12,0),$fmt)
        $width=[int][Math]::Round($g.MeasureString([string]$ch,$font,250,$fmt).Width/4)
        $bits=foreach($y in 0..39) {
            [long]$mask=0
            for($x=0;$x -lt [Math]::Min(40,$width+6);$x++) {
                $sum=0
                for($v=0;$v -lt 4;$v++){
                    for($u=0;$u -lt 4;$u++){$sum+=$bmp.GetPixel((4*$x+$u),(4*$y+$v)).R}
                }
                if($sum -ge 1900){$mask=$mask -bor ([long]1 -shl $x)}
            }
            $mask
        }
        if($ch -ne ' ' -and ($bits|Measure-Object -Sum).Sum -eq 0){throw "Empty outline $ch"}
        $out.Add("$size $([int]$ch) $width "+($bits -join ' '))
    }
    $font.Dispose()
}
[IO.File]::WriteAllLines($Output,$out)
$g.Dispose();$bmp.Dispose();$fmt.Dispose()
