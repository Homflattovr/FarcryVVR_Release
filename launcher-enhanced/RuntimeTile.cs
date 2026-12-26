using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

internal sealed class RuntimeTile : Control {
    [DllImport("user32.dll", CharSet=CharSet.Unicode, ExactSpelling=true)]
    static extern uint PrivateExtractIconsW(string file, int index, int width, int height,
        out IntPtr icon, out uint id, uint count, uint flags);
    [DllImport("user32.dll")] static extern bool DestroyIcon(IntPtr icon);

    readonly bool steam;
    bool hover, chosen;
    Bitmap image;
    internal bool Chosen {
        get { return chosen; }
        set { chosen=value; Invalidate(); }
    }
    internal RuntimeTile(bool isSteam) {
        steam=isSteam;
        AccessibleName=steam ? "SteamVR" : "Virtual Desktop";
        AccessibleRole=AccessibleRole.RadioButton;
        BackColor=Color.FromArgb(9,11,16);
        Cursor=Cursors.Hand;
        Size=new Size(210,210);
        Anchor=AnchorStyles.None;
        TabStop=true;
        DoubleBuffered=true;
        SetStyle(ControlStyles.StandardClick | ControlStyles.StandardDoubleClick | ControlStyles.Selectable,true);
    }
    protected override void OnMouseEnter(EventArgs e) { base.OnMouseEnter(e); hover=true; Invalidate(); }
    protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); hover=false; Invalidate(); }
    protected override void OnGotFocus(EventArgs e) { base.OnGotFocus(e); Invalidate(); }
    protected override void OnLostFocus(EventArgs e) { base.OnLostFocus(e); Invalidate(); }
    protected override void OnKeyDown(KeyEventArgs e) {
        if(e.KeyCode==Keys.Space) { OnClick(EventArgs.Empty); e.Handled=true; }
        base.OnKeyDown(e);
    }
    protected override void Dispose(bool disposing) {
        if(disposing && image!=null) image.Dispose();
        base.Dispose(disposing);
    }
    static Bitmap Extract(string file) {
        if(!File.Exists(file)) return null;
        foreach(int size in new int[]{256,128}) {
            IntPtr h=IntPtr.Zero;
            try {
                uint id;
                if(PrivateExtractIconsW(file,0,size,size,out h,out id,1,0)==1 && h!=IntPtr.Zero)
                    using(var icon=Icon.FromHandle(h)) return icon.ToBitmap();
            } catch(ExternalException) {} catch(ArgumentException) {} catch(EntryPointNotFoundException) {}
            finally { if(h!=IntPtr.Zero) DestroyIcon(h); }
        }
        try {
            using(var icon=Icon.ExtractAssociatedIcon(file)) return icon==null ? null : icon.ToBitmap();
        } catch(ExternalException) {} catch(ArgumentException) {} catch(IOException) {}
        return null;
    }
    internal static Bitmap LoadIcon(bool steam,string directory) {
        if(String.IsNullOrEmpty(directory)) return null;
        if(steam) {
            var png=Path.Combine(directory,@"content\vrmonitor\icons\app_icon.png");
            if(File.Exists(png)) {
                try { using(var icon=Image.FromFile(png)) return new Bitmap(icon); }
                catch(ArgumentException) {} catch(OutOfMemoryException) {} catch(IOException) {}
            }
            return Extract(Path.Combine(directory,@"bin\win64\vrmonitor.exe"));
        }
        for(int i=0;i<3 && !String.IsNullOrEmpty(directory);i++) {
            var result=Extract(Path.Combine(directory,"VirtualDesktop.Streamer.exe"));
            if(result!=null) return result;
            directory=Path.GetDirectoryName(directory);
        }
        return null;
    }
    internal void Resolve(string manifest) {
        if(image!=null) return;
        if(!String.IsNullOrEmpty(manifest)) image=LoadIcon(steam,Path.GetDirectoryName(manifest));
        if(image==null) image=LoadIcon(steam,steam ?
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),@"Steam\steamapps\common\SteamVR") :
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),"Virtual Desktop Streamer"));
        Invalidate();
    }
    static GraphicsPath Round(float x,float y,float w,float h,float r) {
        var path=new GraphicsPath();
        float d=r*2;
        path.AddArc(x,y,d,d,180,90);
        path.AddArc(x+w-d,y,d,d,270,90);
        path.AddArc(x+w-d,y+h-d,d,d,0,90);
        path.AddArc(x,y+h-d,d,d,90,90);
        path.CloseFigure();
        return path;
    }
    protected override void OnPaint(PaintEventArgs e) {
        var g=e.Graphics;
        g.SmoothingMode=SmoothingMode.AntiAlias;
        g.InterpolationMode=InterpolationMode.HighQualityBicubic;
        g.ScaleTransform(Width/210f,Height/210f);
        var accent=Color.FromArgb(0,240,255);
        using(var path=Round(6,6,198,198,28))
        using(var surface=new SolidBrush(Color.FromArgb(18,22,34)))
        using(var glow=new Pen(Color.FromArgb(34,accent),10))
        using(var tint=new SolidBrush(Color.FromArgb(chosen ? 20 : hover ? 12 : 0,accent)))
        using(var edge=new Pen(chosen ? accent : hover || Focused ? Color.LightSteelBlue : Color.FromArgb(47,57,79),chosen ? 3 : 1)) {
            if(chosen) g.DrawPath(glow,path);
            g.FillPath(surface,path);
            g.FillPath(tint,path);
            g.DrawPath(edge,path);
        }
        if(chosen) using(var dot=new SolidBrush(Color.FromArgb(16,185,129))) g.FillEllipse(dot,174,24,12,12);
        if(image!=null) {
            float scale=132f/Math.Max(image.Width,image.Height), w=scale*image.Width,h=scale*image.Height;
            g.DrawImage(image,105-w/2,105-h/2,w,h);
        } else {
            using(var pen=new Pen(steam ? Color.WhiteSmoke : accent,7)) {
                pen.StartCap=pen.EndCap=LineCap.Round;
                if(steam) {
                    using(var visor=Round(44,68,122,74,25)) g.DrawPath(pen,visor);
                    g.DrawEllipse(pen,65,93,24,24);
                    g.DrawEllipse(pen,121,93,24,24);
                } else {
                    using(var screen=Round(46,57,118,80,10)) g.DrawPath(pen,screen);
                    g.DrawLine(pen,105,138,105,155);
                    g.DrawLine(pen,81,156,129,156);
                }
            }
        }
    }
}
