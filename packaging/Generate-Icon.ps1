param([Parameter(Mandatory=$true)][string]$Path)
$ErrorActionPreference='Stop'
if(-not ('VrTile' -as [type])){
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.IO;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;

public static class VrTile {
    static Color ColorOf(string hex) { return ColorTranslator.FromHtml(hex); }
    static byte[] Frame(int size) {
        using (var bitmap = new Bitmap(size,size,PixelFormat.Format32bppArgb))
        using (var g = Graphics.FromImage(bitmap))
        using (var tile = new GraphicsPath())
        using (var visor = new GraphicsPath())
        using (var gradient = new LinearGradientBrush(new Rectangle(0,0,256,256),ColorOf("#0C1018"),ColorOf("#131A26"),90f))
        using (var border = new Pen(ColorOf("#34465E"),4))
        using (var rim = new Pen(ColorOf("#F1F5F9"),size <= 32 ? 16 : 11))
        using (var cyan = new Pen(ColorOf("#38BDF8"),12))
        using (var ridge = new SolidBrush(ColorOf("#CBD5E1")))
        using (var png = new MemoryStream()) {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.ScaleTransform(size/256f,size/256f);
            tile.AddArc(4,4,96,96,180,90);
            tile.AddArc(156,4,96,96,270,90);
            tile.AddArc(156,156,96,96,0,90);
            tile.AddArc(4,156,96,96,90,90);
            tile.CloseFigure();
            g.FillPath(gradient,tile);
            g.DrawPath(border,tile);
            visor.AddBezier(34,113,36,86,40,82,66,79);
            visor.AddBezier(66,79,106,75,150,75,190,79);
            visor.AddBezier(190,79,216,82,220,86,222,113);
            visor.AddLine(222,113,226,152);
            visor.AddBezier(226,152,229,183,213,190,182,190);
            visor.AddBezier(182,190,150,190,152,160,128,160);
            visor.AddBezier(128,160,104,160,106,190,74,190);
            visor.AddBezier(74,190,43,190,27,183,30,152);
            visor.CloseFigure();
            cyan.StartCap = cyan.EndCap = LineCap.Round;
            g.DrawLine(cyan,98,51,158,51);
            g.DrawPath(rim,visor);
            g.FillPolygon(ridge,new Point[] {
                new Point(50,157),new Point(103,97),new Point(134,127),
                new Point(164,103),new Point(205,155),new Point(163,129),
                new Point(133,145),new Point(103,124)
            });
            bitmap.Save(png,ImageFormat.Png);
            return png.ToArray();
        }
    }
    public static void Write(string path) {
        int[] sizes = {16,24,32,48,64,128,256};
        byte[][] frames = Array.ConvertAll(sizes,Frame);
        using (var w = new BinaryWriter(File.Create(path))) {
            w.Write((ushort)0);
            w.Write((ushort)1);
            w.Write((ushort)sizes.Length);
            int offset = 6 + 16 * sizes.Length;
            for (int i=0;i<sizes.Length;i++) {
                byte side = (byte)(sizes[i] % 256);
                w.Write(side); w.Write(side);
                w.Write((byte)0); w.Write((byte)0);
                w.Write((ushort)1); w.Write((ushort)32);
                w.Write(frames[i].Length); w.Write(offset);
                offset += frames[i].Length;
            }
            foreach (byte[] png in frames) w.Write(png);
            if (w.BaseStream.Position != offset) throw new InvalidDataException("Invalid ICO size.");
        }
    }
}
'@
}
[VrTile]::Write($Path)
