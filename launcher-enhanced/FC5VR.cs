using System;
using System.IO;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Threading.Tasks;
using System.Windows.Forms;

internal sealed class FC5VR : AppUI {
    static readonly string Root = Application.StartupPath;
    sealed class StatusBadge : Label {
        public StatusBadge() {
            UseMnemonic = false;
            Text = "CHECKING";
            ForeColor = Blue;
            BackColor = Well;
            Padding = new Padding(12,5,12,5);
            AutoSize = true;
            Font = new Font("Segoe UI",9,FontStyle.Bold);
        }
        protected override void OnSizeChanged(EventArgs e) {
            base.OnSizeChanged(e);
            if (Height<2 || Width<Height) return;
            using (var path = new GraphicsPath()) {
                path.AddArc(0,0,Height,Height,90,180);
                path.AddArc(Width-Height,0,Height,Height,270,180);
                path.CloseFigure();
                Region = new Region(path);
            }
        }
    }
    readonly RuntimeTile vd = new RuntimeTile(false), steam = new RuntimeTile(true);
    readonly Label badge = new StatusBadge();
    readonly Label hardware = Caption("Checking OpenXR and installed files...",Body);
    readonly Label layout = Caption("Controller layout",Body);
    readonly Button frame = ActionButton("Frame Gen (OFXR)");
    readonly Button overlay = ActionButton("Performance Overlay");
    readonly Button fix = ActionButton("Fix to Default (0)");
    readonly Button play = ActionButton("PLAY IN VR",true);
    readonly LinkLabel refresh = Link("Check again");
    public class Preferences {
        public string preferredRuntime { get; set; }
        public bool frameGen { get; set; }
        public bool overlay { get; set; }
    }
    public class Status {
        public string runtime { get; set; }
        public string vdPath { get; set; }
        public string steamPath { get; set; }
        public string runtimePath { get; set; }
        public string missing { get; set; }
        public string layout { get; set; }
        public Preferences prefs { get; set; }
    }
    public class Installation { public string gameRoot { get; set; } }
    Preferences prefs;
    string selected;
    int revision;
    bool launching, explicitRuntime;
    readonly Func<string,bool> probeHeadset;
    internal readonly Timer recheck = new Timer { Interval=3000 };
    Status waiting;
    Task<bool> activeProbe = Task.FromResult(false);
    Task saving = Task.FromResult(0);
    static string RuntimeName(string value) {
        if(String.Equals(value,"SteamVR",StringComparison.OrdinalIgnoreCase)) return "SteamVR";
        if(String.Equals(value,"VDXR",StringComparison.OrdinalIgnoreCase)) return "VDXR";
        throw new ArgumentException("Expected VDXR or SteamVR.");
    }
    static string Preferred() {
        string file=Path.Combine(Root,@"internal\state\user-prefs.json");
        if(File.Exists(file)) {
            var saved=Json<Preferences>(File.ReadAllText(file));
            if(saved!=null && String.Equals(saved.preferredRuntime,"SteamVR",StringComparison.OrdinalIgnoreCase)) return "SteamVR";
        }
        return "VDXR";
    }
    static string Manage(string action) { return Script(Root,"Manage","-Action "+action); }
    static void Official() {
        Manage("Verify");
        var state = Json<Installation>(File.ReadAllText(Path.Combine(Root,@"internal\installation.json")));
        string bin = Path.Combine(state.gameRoot,"bin");
        Process.Start(new ProcessStartInfo(Path.Combine(bin,"FC5VR_Launcher.exe")) { WorkingDirectory = bin });
    }
    static bool Uninstall() {
        using (var dialog = new AppUI("Far Cry 5 VR",415)) {
            dialog.Header("UNINSTALL","Remove Far Cry 5 VR?");
            var remove = ActionButton("Uninstall");
            remove.ForeColor = Red;
            var cancel = ActionButton("Cancel");
            cancel.DialogResult = DialogResult.Cancel;
            remove.DialogResult = DialogResult.OK;
            dialog.CancelButton = cancel;
            dialog.Stack.Controls.AddRange(new Control[]{
                Caption("Removes unchanged mod files, owned shortcuts and the Installed Apps entry.",Body),
                Caption("Restores the original game profile if only the launcher changed the controller layout.",Body),
                Caption("Keeps saves, modified files, logs, backups and the tool folder. Close the game and OFXR first.",Amber),
                cancel,remove
            });
            if (dialog.ShowDialog()!=DialogResult.OK) return false;
        }
        MessageBox.Show(Manage("Uninstall"),"Far Cry 5 VR");
        return true;
    }
    internal static ProcessStartInfo Probe(string runtimePath) {
        var info = new ProcessStartInfo(Path.Combine(Root,@"internal\helpers\wait_headset.exe"),"1") {
            UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = Path.Combine(Root,@"internal\helpers")
        };
        info.EnvironmentVariables["XR_RUNTIME_JSON"]=runtimePath;
        return info;
    }
    static bool HeadsetReady(string runtimePath) {
        using (var p = Process.Start(Probe(runtimePath))) {
            if (p.WaitForExit(6000)) return p.ExitCode==0;
            if (!p.HasExited) {
                try { p.Kill(); } catch(InvalidOperationException) { if(!p.HasExited) throw; }
                p.WaitForExit();
            }
            return false;
        }
    }
    internal FC5VR(string runtime, bool pinned=false, Func<string,bool> probe=null) : base("Far Cry 5 VR  /  Launcher",802) {
        selected=runtime;
        explicitRuntime=pinned;
        probeHeadset=probe ?? HeadsetReady;
        recheck.Tick += RecheckHeadset;
        vd.Chosen=selected=="VDXR";
        steam.Chosen=!vd.Chosen;
        var tiles=Table(Bg,0,2);
        tiles.Padding=new Padding(56,0,56,0);
        tiles.Controls.AddRange(new Control[]{vd,steam});
        vd.Click += delegate { Choose("VDXR"); };
        steam.Click += delegate { Choose("SteamVR"); };
        vd.DoubleClick += delegate { Launch(false); };
        steam.DoubleClick += delegate { Launch(false); };
        AcceptButton=play;
        Header("LAUNCHER","Far Cry 5 VR");
        var device = Table(Card,10);
        var row = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true };
        row.Controls.AddRange(new Control[]{badge,refresh});
        device.Controls.AddRange(new Control[]{row,hardware});
        var settings = Table(Card,8,2);
        settings.Controls.AddRange(new Control[]{frame,overlay,layout,fix});
        var tools = Table(Bg,0,2);
        var guide = ActionButton("Setup Guide");
        var official = ActionButton("Official VVR Launcher");
        var diagnostics = ActionButton("Prerequisites / Diagnostics");
        var uninstall = ActionButton("Uninstall");
        uninstall.ForeColor = Red;
        tools.Controls.AddRange(new Control[]{guide,official,diagnostics,uninstall});
        Stack.Controls.AddRange(new Control[]{tiles,device,play,settings,tools,
            Caption("Play waits for your headset. The overlay needs OFXR.",Muted,9)});
        Shown += delegate { vd.Resolve(null); steam.Resolve(null); Check(null); };
        refresh.Click += delegate { Check(null); };
        fix.Click += delegate { Check("FixControllerLayout"); };
        frame.Click += delegate { Check(prefs.frameGen ? "FrameOff" : "FrameOn"); };
        overlay.Click += delegate { Check(prefs.overlay ? "HideOverlay" : "ShowOverlay"); };
        play.Click += delegate { Launch(false); };
        guide.Click += delegate { StartMode("--setup"); };
        official.Click += delegate { StartMode("--official-launcher"); };
        diagnostics.Click += delegate { Diagnostics(); };
        uninstall.Click += delegate {
            try { if (Uninstall()) Close(); } catch (Exception ex) { Error(ex); }
        };
    }
    protected override void Dispose(bool disposing) {
        if(disposing) {
            ++revision;
            recheck.Dispose();
        }
        base.Dispose(disposing);
    }
    void SetLaunching(bool value) {
        launching=value;
        UpdatePolling();
    }
    protected override async void OnFormClosing(FormClosingEventArgs e) {
        base.OnFormClosing(e);
        if(e.Cancel || e.CloseReason!=CloseReason.UserClosing || saving.IsCompleted) return;
        e.Cancel=true;
        SetLaunching(true);
        try { await saving; }
        catch(Exception ex) { SetLaunching(false); Error(ex); return; }
        if(!IsDisposed) BeginInvoke((Action)Close);
    }
    void StartMode(string mode) {
        try { OpenApp(Root,mode); }
        catch (Exception ex) { Error(ex); }
    }
    void Choose(string target) {
        if(launching || Busy) return;
        selected=target;
        explicitRuntime=true;
        vd.Chosen=target=="VDXR";
        steam.Chosen=!vd.Chosen;
        // Order rapid clicks, but never wait for an old headset probe to save.
        saving=saving.ContinueWith(previous => Manage("SelectRuntime -Runtime "+target),TaskScheduler.Default);
        Check(null);
    }
    internal string PlayArguments(bool debug) {
        return "--play"+(explicitRuntime ? " -Runtime "+selected : "")+(debug ? " -DebugOnce" : "");
    }
    async void Launch(bool debug) {
        if(launching || Busy) return;
        SetLaunching(true);
        try {
            await saving;
            // Let the one-second status check release OpenXR before Play probes it.
            if(!activeProbe.IsCompleted) await Task.WhenAny(activeProbe);
            if(IsDisposed) return;
            OpenApp(Root,PlayArguments(debug));
            Close();
        } catch(Exception ex) { SetLaunching(false); Error(ex); }
    }
    protected override bool ProcessCmdKey(ref Message msg, Keys keyData) {
        if(keyData==Keys.Enter) { Launch(false); return true; }
        return base.ProcessCmdKey(ref msg,keyData);
    }
    void UpdatePolling() {
        if(!IsDisposed && !Disposing)
            recheck.Enabled=waiting!=null && !Busy && !launching && activeProbe.IsCompleted;
    }
    internal void ShowHeadsetStatus(Status status, bool connected) {
        bool missing=!String.IsNullOrEmpty(status.missing);
        bool layoutOk=status.layout==null || status.layout=="0";
        hardware.Text=connected ? "Headset connected" : "Headset not detected";
        if(missing) hardware.Text+="   /   Missing "+status.missing;
        bool ready=connected && layoutOk && !missing;
        badge.Text=ready ? "READY" : "CHECK SETUP";
        badge.ForeColor=ready ? Green : Amber;
        waiting=connected || String.IsNullOrEmpty(status.runtimePath) ? null : status;
        UpdatePolling();
    }
    async void RecheckHeadset(object sender, EventArgs e) {
        recheck.Stop();
        if(Busy || launching || waiting==null || !activeProbe.IsCompleted || IsDisposed) return;
        int current=revision;
        Status status=waiting;
        try {
            activeProbe=Task.Run(() => probeHeadset(status.runtimePath));
            if(await activeProbe && current==revision && !IsDisposed && !Busy && !launching)
                ShowHeadsetStatus(status,true);
        } catch(Exception) {
            // Keep the last status on a transient probe failure. Check again reports errors.
        } finally {
            if(current==revision) UpdatePolling();
        }
    }
    async void Check(string action) {
        if(Busy || launching) return;
        recheck.Stop();
        waiting=null;
        int current=++revision;
        string target=selected;
        Busy=action!=null;
        if(Busy) Stack.Enabled=false;
        badge.Text="CHECKING";
        badge.ForeColor=Blue;
        hardware.Text="Checking headset connection...";
        frame.Enabled=overlay.Enabled=fix.Visible=false;
        try {
            await saving;
            if(current!=revision || IsDisposed) return;
            if(action!=null) await Task.Run(() => Manage(action+" -Runtime "+target));
            Status status=await Task.Run(() => Json<Status>(Manage("Status -Runtime "+target)));
            if(current!=revision || IsDisposed || launching) return;
            vd.Resolve(status.vdPath);
            steam.Resolve(status.steamPath);
            prefs = status.prefs;
            frame.Text = "Frame Gen (OFXR)    "+(prefs.frameGen ? "ON" : "OFF");
            overlay.Text = "Performance Overlay    "+(prefs.overlay ? "Shown" : "Hidden");
            frame.ForeColor = prefs.frameGen ? Blue : Body;
            overlay.ForeColor = prefs.overlay ? Blue : Body;
            layout.Text = "Controller layout    "+(status.layout==null ? "Unavailable" :
                status.layout=="0" ? "Default (0)" : status.layout);
            fix.Visible = status.layout!=null && status.layout!="0";
            layout.ForeColor = fix.Visible ? Amber : Body;
            // A runtime change or manual refresh can supersede an in-flight check.
            if(!activeProbe.IsCompleted) await Task.WhenAny(activeProbe);
            if(current!=revision || IsDisposed || launching) return;
            bool connected=false;
            if(status.runtime!="Missing") {
                activeProbe=Task.Run(() => probeHeadset(status.runtimePath));
                connected=await activeProbe;
            }
            if(current!=revision || IsDisposed || launching) return;
            ShowHeadsetStatus(status,connected);
            frame.Enabled=overlay.Enabled=true;
        } catch(Exception ex) {
            if(current!=revision || IsDisposed) return;
            badge.Text="CHECK FAILED";
            badge.ForeColor=Red;
            hardware.Text=ex.Message;
        } finally {
            if(current==revision && !IsDisposed) { Busy=false; Stack.Enabled=true; UpdatePolling(); }
        }
    }
    void Diagnostics() {
        try {
            using (var d = new AppUI("Far Cry 5 VR",460)) {
                d.Header("TOOLS","Prerequisites & diagnostics");
                var folder = ActionButton("Open prerequisite installers");
                var verify = ActionButton("Verify installation");
                var debug = ActionButton("Play with logging once");
                folder.Click += delegate {
                    try { Process.Start(Path.Combine(Root,@"internal\prerequisites")); }
                    catch (Exception ex) { Error(ex); }
                };
                verify.Click += delegate { StartMode("--verify"); };
                debug.Click += delegate {
                    d.Close(); Launch(true);
                };
                d.Stack.Controls.AddRange(new Control[]{Caption(Manage("Prerequisites"),Body),folder,verify,debug});
                d.ShowDialog(this);
            }
        } catch (Exception ex) { Error(ex); }
    }
    [STAThread] static int Main(string[] args) {
        string mode = args.Length==0 ? "--launcher" : args[0].ToLowerInvariant();
        try {
            Init();
            string initial=null;
            if(mode=="-runtime" || (mode=="--launcher" && args.Length>1)) {
                int index=mode=="-runtime" ? 0 : 1;
                if(args.Length!=index+2 || args[index].ToLowerInvariant()!="-runtime")
                    throw new ArgumentException("Expected -Runtime VDXR or SteamVR.");
                initial=RuntimeName(args[index+1]);
                mode="--launcher";
            }
            if (args.Length>1 && mode!="--play" && mode!="--launcher") throw new ArgumentException("Unexpected arguments.");
            switch (mode) {
                case "--launcher": Application.Run(new FC5VR(initial ?? Preferred(),initial!=null)); break;
                case "--setup": Script(Root,"Setup-Reminder","-Force"); break;
                case "--verify": MessageBox.Show(Manage("Verify"),"Far Cry 5 VR"); break;
                case "--uninstall": Uninstall(); break;
                case "--official-launcher": Official(); break;
                case "--play":
                    string flags = "";
                    for (int i=1;i<args.Length;i++) {
                        switch (args[i].ToLowerInvariant()) {
                            case "-runtime":
                                if(++i>=args.Length) throw new ArgumentException("Missing runtime.");
                                flags+=" -Runtime "+RuntimeName(args[i]);
                                break;
                            case "-noofxr": case "-showsetup": case "-debugonce": flags+=" "+args[i]; break;
                            default: throw new ArgumentException("Unknown play option.");
                        }
                    }
                    Script(Root,"Play",flags);
                    break;
                default: throw new ArgumentException("Unknown launcher mode.");
            }
            return 0;
        } catch (Exception ex) {
            if (mode!="--play" || !ex.Message.Contains("FC5VR_ERROR_SHOWN")) Error(ex);
            return 1;
        }
    }
}
