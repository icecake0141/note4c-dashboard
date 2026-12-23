# Rasterize each label separately so chart lines and background patterns stay intact.
Add-Type -AssemblyName System.Drawing
if (-not ('Note4c.InkText' -as [type])) {
    $refs=@([Drawing.Bitmap].Assembly.Location,[Drawing.Color].Assembly.Location)
    if ($PSVersionTable.PSEdition -eq 'Core') {
        $refs+='System.Drawing.dll','System.Private.Windows.Core.dll','System.Private.Windows.GdiPlus.dll'
    }
    Add-Type -ReferencedAssemblies ($refs | Select-Object -Unique) -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Text;
namespace Note4c {
    public static class InkText {
        public static void Paint(Graphics dest, string text, Font font, Brush ink,
                                 float x, float y, StringFormat format) {
            const int scale = 4;
            using (Font large = new Font(font.FontFamily, scale*font.Size, font.Style, GraphicsUnit.Pixel)) {
                SizeF size = dest.MeasureString(text,large,4096,format);
                int width = (int)Math.Ceiling(size.Width/scale)+4;
                int height = (int)Math.Ceiling(size.Height/scale)+2;
                using (Bitmap mask = new Bitmap(width*scale,height*scale)) {
                    using (Graphics g = Graphics.FromImage(mask)) {
                        g.Clear(Color.Black);
                        g.TextRenderingHint = TextRenderingHint.AntiAlias;
                        g.DrawString(text,large,Brushes.White,8,0,format);
                    }
                    int left=(int)Math.Round(x)-2, top=(int)Math.Round(y);
                    for (int j=0;j<height;j++) {
                        int start=-1;
                        for (int i=0;i<=width;i++) {
                            int sum=0;
                            if (i<width)
                                for (int v=0;v<scale;v++)
                                    for (int u=0;u<scale;u++)
                                        sum+=mask.GetPixel(i*scale+u,j*scale+v).R;
                            if (sum>=1900) {
                                if (start<0) start=i;
                            } else if (start>=0) {
                                dest.FillRectangle(ink,left+start,top+j,i-start,1);
                                start=-1;
                            }
                        }
                    }
                }
            }
        }
    }
}
'@
}
