param([Parameter(Mandatory)][string]$Output,[string]$Characters='0123456789日月火水木金土年曜時刻未設定')
$ErrorActionPreference='Stop'
. "$PSScriptRoot\ink-text.ps1"
$bitmap=[Drawing.Bitmap]::new(32,32)
$draw=[Drawing.Graphics]::FromImage($bitmap)
$draw.TextRenderingHint='SingleBitPerPixelGridFit'
$font=[Drawing.Font]::new('Meiryo',22,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
$lines=foreach ($ch in $Characters.ToCharArray()){
    $draw.Clear([Drawing.Color]::Black)
    $width=$draw.MeasureString([string]$ch,$font).Width
    [Note4c.InkText]::Paint($draw,[string]$ch,$font,[Drawing.Brushes]::White,(16-$width/2),0,$null)
    $rows=foreach($y in 0..31){
        $row=0
        foreach($x in 0..31){
            if ($bitmap.GetPixel($x,$y).R){$row=$row -bor (1 -shl $x)}
        }
        '0x{0:x8}u' -f $row
    }
    '{'+($rows -join ',')+'},'
}
$font.Dispose()
$draw.Dispose()
$bitmap.Dispose()
@('static const uint32_t glyphs[][32]={')+$lines+@('};') | Set-Content $Output -Encoding ascii
