using System;
using System.IO;
using System.Text;
using System.Diagnostics;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Windows.Forms;
using System.Web.Script.Serialization;

internal class AppUI : Form {
    [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
    [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr h, int attr, ref int val, int size);

    protected static readonly Color Bg = Hex("#090B10"), Card = Hex("#121622"), Well = Hex("#0B0F17"),
        Ink = Hex("#F1F5F9"), Body = Hex("#CBD5E1"), Muted = Hex("#8E9AB0"), Blue = Hex("#00F0FF"),
        Green = Hex("#10B981"), Amber = Hex("#F59E0B"), Red = Hex("#EF4444");
    internal readonly TableLayoutPanel Stack;
    protected bool Busy;

    static Color Hex(string code) { return ColorTranslator.FromHtml(code); }
    protected static void Init() {
        SetProcessDPIAware();
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
    }
    internal AppUI(string title, int height) {
        Text = title;
        StartPosition = FormStartPosition.CenterScreen;
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        Font = new Font("Segoe UI", 10);
        BackColor = Bg;
        ForeColor = Ink;
        AutoScroll = true;
        AutoScaleDimensions = new SizeF(96,96);
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(610,height);
        Padding = new Padding(22,16,22,16);
        Stack = Table(Bg,0);
        Stack.Dock = DockStyle.Top;
        Controls.Add(Stack);
        HandleCreated += delegate {
            try { int dark = 1; DwmSetWindowAttribute(Handle,20,ref dark,4); } catch { }
        };
        Shown += delegate {
            var area = Screen.FromControl(this).WorkingArea;
            Size = new Size(Math.Min(Width,area.Width-16),Math.Min(Height,area.Height-16));
            CenterToScreen();
            BeginInvoke((Action)delegate {
                if (IsDisposed || Disposing || !IsHandleCreated) return;
                ShowWindow(Handle,5);
                try {
                    TopMost = true;
                    BringToFront();
                    Activate();
                } finally {
                    if (!IsDisposed) TopMost = false;
                }
            });
        };
        FormClosing += delegate(object sender, FormClosingEventArgs e) {
            if (Busy && e.CloseReason == CloseReason.UserClosing) e.Cancel = true;
        };
    }
    protected static TableLayoutPanel Table(Color color, int padding, int columns = 1) {
        var t = new TableLayoutPanel { ColumnCount = columns, AutoSize = true, Dock = DockStyle.Fill,
            BackColor = color, Padding = new Padding(padding), Margin = new Padding(0,5,0,5) };
        for (int i=0; i<columns; i++) t.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100f/columns));
        return t;
    }
    protected static Label Caption(string text, Color color, float size = 10, bool bold = false) {
        return new Label { Text = text, AutoSize = true, UseMnemonic = false, Dock = DockStyle.Fill,
            ForeColor = color, Font = new Font("Segoe UI",size,bold ? FontStyle.Bold : FontStyle.Regular),
            Margin = new Padding(5,4,5,4), TextAlign = ContentAlignment.MiddleLeft };
    }
    protected static LinkLabel Link(string text) {
        return new LinkLabel { Text = text, UseMnemonic = false, AutoSize = true,
            LinkColor = Blue, ActiveLinkColor = Ink, VisitedLinkColor = Blue, Margin = new Padding(5,4,5,4),
            LinkBehavior = LinkBehavior.HoverUnderline };
    }
    protected static Button ActionButton(string text, bool hero = false) {
        var b = new Button { Text = text, UseMnemonic = false, AutoSize = true, Dock = DockStyle.Fill,
            Font = new Font("Segoe UI",hero ? 12 : 9.5f,FontStyle.Bold), FlatStyle = FlatStyle.Flat,
            BackColor = hero ? Blue : Well, ForeColor = hero ? Bg : Ink, Cursor = Cursors.Hand,
            Margin = new Padding(3,5,3,5), Padding = new Padding(7,hero ? 10 : 6,7,hero ? 10 : 6) };
        b.FlatAppearance.BorderSize = hero ? 0 : 1;
        b.FlatAppearance.BorderColor = Hex("#29384C");
        b.FlatAppearance.MouseOverBackColor = hero ? Hex("#7DD3FC") : Hex("#213047");
        return b;
    }
    internal void Header(string section, string title) {
        Stack.Controls.Add(Caption("FAR CRY 5 VR     /     VVR 1.1.4-nightly     /     "+section,Blue,9,true));
        Stack.Controls.Add(Caption(title,Ink,21,true));
    }
    protected static string Quote(string value) {
        if (value.IndexOfAny(new char[]{'"','\r','\n'}) >= 0) throw new ArgumentException("Invalid path.");
        return "\"" + value.TrimEnd('\\') + "\"";
    }
    protected static string Script(string root, string script, string args) {
        var file = Path.Combine(root,@"internal\scripts",script+".ps1");
        var info = new ProcessStartInfo(Path.Combine(Environment.SystemDirectory,@"WindowsPowerShell\v1.0\powershell.exe"),
            "-NoProfile -STA -ExecutionPolicy Bypass -File "+Quote(file)+" "+args) {
            WorkingDirectory = root, UseShellExecute = false, CreateNoWindow = true,
            RedirectStandardOutput = true, RedirectStandardError = true,
            StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8
        };
        using (var p = Process.Start(info)) {
            var stdout = p.StandardOutput.ReadToEndAsync();
            var stderr = p.StandardError.ReadToEndAsync();
            p.WaitForExit();
            if (p.ExitCode != 0) throw new Exception((stdout.Result+"\r\n"+stderr.Result).Trim());
            return stdout.Result.Trim();
        }
    }
    protected static T Json<T>(string text) { return new JavaScriptSerializer().Deserialize<T>(text); }
    protected static void OpenApp(string root, string mode) {
        Process.Start(new ProcessStartInfo(Path.Combine(root,"FC5VR.exe"),mode) { WorkingDirectory = root });
    }
    protected static void Error(Exception ex) {
        MessageBox.Show(ex.Message, "Far Cry 5 VR", MessageBoxButtons.OK, MessageBoxIcon.Error);
    }
}
