using System;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Windows.Forms;
using System.Threading.Tasks;

internal sealed class Installer : AppUI {
#if !PORTABLE
    static string payload;
    static readonly object payloadLock = new object();
#endif
    const string Product = "Far Cry 5 VR (VVR v1.1.4-nightly)";
    const string Edition = "VDXR   /   STEAMVR   /   EASY INSTALL";
    readonly Label status = Caption("Scanning...",Blue,10,true);
    readonly Label detail = Caption("",Body);
    readonly Label saves = Caption("Your existing saves stay in place.",Body);
    readonly LinkLabel browse = Link("Change folder..."), rescan = Link("Scan again");
    readonly Button install = ActionButton("Install Far Cry 5 VR",true);
    readonly CheckBox backup = new CheckBox { Text = "Back up local saves before installing", Checked = true,
        AutoSize = true, UseMnemonic = false, Margin = new Padding(5,6,5,6) };
    readonly TableLayoutPanel panel = Table(Card,12);
    string game;
    string destination = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "FCVVR-EasyInstall","v1.1.4-nightly");
    string[] detected = new string[0];

    static string Payload() {
#if PORTABLE
        string root = AppDomain.CurrentDomain.BaseDirectory;
        if (!File.Exists(Path.Combine(root, @"internal\payload-manifest.json")))
            throw new Exception("Extract the entire EasyInstall ZIP before running Setup.exe.");
        return root;
#else
        lock (payloadLock) {
            if (payload == null) {
                string temp = Path.Combine(Path.GetTempPath(), "FCVVR-setup-" + Guid.NewGuid().ToString("N"));
                try { Extract(temp); }
                catch { CleanUp(temp); throw; }
                payload = temp;
            }
            return payload;
        }
#endif
    }

#if !PORTABLE
    static void CleanUp(string root) {
        if (root == null || !Directory.Exists(root)) return;
        try { Directory.Delete(root,true); } catch (IOException) { } catch (UnauthorizedAccessException) { }
    }

    static void Extract(string root) {
        root = Path.GetFullPath(root);
        if (Directory.Exists(root) && Directory.GetFileSystemEntries(root).Length != 0) throw new Exception("Extraction directory must be empty.");
        Directory.CreateDirectory(root);
        using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("payload.zip"))
        using (var zip = new ZipArchive(stream, ZipArchiveMode.Read)) {
            foreach (var e in zip.Entries) {
                var path = Path.GetFullPath(Path.Combine(root, e.FullName.Replace('/', Path.DirectorySeparatorChar)));
                if (!path.StartsWith(root.TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase)) throw new Exception("Unsafe archive path.");
                if (e.FullName.EndsWith("/") || e.FullName.EndsWith("\\")) {
                    Directory.CreateDirectory(path);
                    continue;
                }
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                using (var output = new FileStream(path, FileMode.CreateNew))
                using (var input = e.Open()) input.CopyTo(output);
            }
        }
    }

#endif
    static bool IsValidGameFolder(string path) {
        if (string.IsNullOrWhiteSpace(path)) return false;
        try {
            return File.Exists(Path.Combine(path, @"bin\FarCry5.exe"))
                && File.Exists(Path.Combine(path, @"bin\FC_m64.dll"))
                && Directory.Exists(Path.Combine(path, "data_final"));
        } catch { return false; }
    }

    public class Scan {
        public bool blocked { get; set; }
        public string[] conflicts { get; set; }
        public string error { get; set; }
    }
    static string CheckConflicts(string folder) {
        return Script(Payload(),"Manage","-Action CheckConflicts -GameRoot "+Quote(folder));
    }
    static string Install(string folder, string dest, string profile, bool backupSaves,
                          string desktop, string startMenu, bool skip) {
        string args = "-Action Install -GameRoot "+Quote(folder)+" -InstallRoot "+Quote(dest);
        if (profile != null) args += " -ProfilePath "+Quote(profile);
        if (backupSaves) args += " -BackupSaves";
        if (desktop != null) args += " -DesktopDirectory "+Quote(desktop);
        if (startMenu != null) args += " -StartMenuDirectory "+Quote(startMenu);
        if (skip) args += " -SkipSystemRegistration";
        return Script(Payload(),"Manage",args);
    }

    Installer() : base(Product + "  /  EasyInstall",625) {
        Header(Edition,"Install Far Cry 5 VR");
        panel.Padding = new Padding(18,10,12,10);
        panel.Paint += delegate(object sender, PaintEventArgs e) {
            using (var brush = new System.Drawing.SolidBrush(status.ForeColor))
                e.Graphics.FillRectangle(brush,0,0,5,panel.Height);
        };
        var links = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true };
        var dot = Caption("\u00B7",Muted);
        dot.Dock = DockStyle.None;
        links.Controls.AddRange(new Control[]{browse,dot,rescan});
        panel.Controls.AddRange(new Control[]{status,detail,links});
        install.Enabled = false;
        var options = Table(Card,12);
        var guide = Link("Open optional setup guide");
        options.Controls.AddRange(new Control[]{Caption("SAVES & OPTIONS",Blue,9,true),saves,backup,
            Caption("VVR sets graphics options at startup. We keep a copy of your game profile.",Muted,9),guide});
        var advanced = Link("Advanced  \u203A  Tool folder");
        var folder = Table(Card,10);
        var path = Caption(destination,Body);
        var change = Link("Choose an empty tool folder...");
        folder.Controls.AddRange(new Control[]{path,change});
        folder.Visible = false;
        Stack.Controls.AddRange(new Control[]{panel,install,options,advanced,folder});
        advanced.Click += delegate { folder.Visible = !folder.Visible; if (folder.Visible) ScrollControlIntoView(folder); };
        change.Click += delegate {
            using (var d = new FolderBrowserDialog { Description = "Select an empty folder outside the game." })
                if (d.ShowDialog(this)==DialogResult.OK) path.Text = destination = d.SelectedPath;
        };
        Shown += delegate { ScanGame(true); };
        rescan.Click += delegate { ScanGame(true); };
        browse.Click += delegate {
            if (detected.Length < 2) { Browse(); return; }
            var menu = new ContextMenuStrip { ShowImageMargin = false };
            foreach (string found in detected) {
                var choice = new ToolStripMenuItem(found.Replace("&","&&"));
                choice.Click += delegate { game = found; ScanGame(false); };
                menu.Items.Add(choice);
            }
            menu.Items.Add("Browse...",null,delegate { Browse(); });
            menu.Closed += delegate { BeginInvoke((Action)menu.Dispose); };
            menu.Show(browse,0,browse.Height);
        };
        guide.Click += async delegate {
            Busy = true;
            Stack.Enabled = false;
            try { await Task.Run(() => Script(Payload(),"Setup-Reminder","-Force")); }
            catch (Exception ex) { Error(ex); }
            finally { Busy = false; Stack.Enabled = true; }
        };
        install.Click += async delegate {
            Busy = true;
            Stack.Enabled = false;
            install.Text = "Installing...";
            bool copy = backup.Checked;
            try {
                string result = await Task.Run(() => Install(game,destination,null,copy,null,null,false));
                Complete(result);
            } catch (Exception ex) { Error(ex); }
            finally { Busy = false; Stack.Enabled = true; install.Text = "Install Far Cry 5 VR"; }
        };
    }
    void Browse() {
        using (var d = new FolderBrowserDialog { Description = "Select the Far Cry 5 folder containing bin and data_final." }) {
            if (d.ShowDialog(this)==DialogResult.OK) { game = d.SelectedPath; ScanGame(false); }
        }
    }
    async void ScanGame(bool auto) {
        Busy = true;
        Stack.Enabled = install.Enabled = false;
        status.ForeColor = Blue;
        status.Text = "CHECKING GAME FOLDER";
        detail.Text = auto ? "Looking for Far Cry 5..." : game;
        saves.Text = "Your existing saves stay in place.";
        panel.Invalidate();
        try {
            if (auto) {
                string roots = await Task.Run(() => Script(Payload(),"Discover",""));
                detected = roots.Split(new[]{'\r','\n'},StringSplitOptions.RemoveEmptyEntries);
                game = detected.Length > 0 ? detected[0] : null;
            }
            if (!IsValidGameFolder(game)) {
                status.ForeColor = Amber;
                status.Text = "CHOOSE A GAME FOLDER";
                detail.Text = "Select the folder containing bin and data_final.";
                return;
            }
            var scan = await Task.Run(() => Json<Scan>(CheckConflicts(game)));
            if (!String.IsNullOrEmpty(scan.error)) {
                status.ForeColor = Amber;
                status.Text = "CANNOT CHECK GAME FOLDER";
                detail.Text = scan.error;
                return;
            }
            if (Directory.Exists(Path.Combine(game,@"bin\SAVES"))) saves.Text = "Local saves found. Your progress stays in place.";
            status.ForeColor = scan.blocked ? Amber : Green;
            status.Text = scan.blocked ? "EXISTING FILES IN BIN" : "GAME FOUND   /   READY TO INSTALL";
            detail.Text = game + (scan.blocked ? "\r\nRemove or disable these files first: "+String.Join(", ",scan.conflicts) : "");
            install.Enabled = !scan.blocked;
        } catch (Exception ex) {
            status.ForeColor = Red;
            status.Text = "CHECK FAILED";
            detail.Text = ex.Message;
        } finally { panel.Invalidate(); Stack.Enabled = true; Busy = false; }
    }
    void Complete(string result) {
        Stack.Controls.Clear();
        Header(Edition,"Far Cry 5 VR is installed");
        var play = ActionButton("Play in VR",true);
        var hub = ActionButton("Open Launcher");
        var guide = Link("Setup Guide");
        Stack.Controls.AddRange(new Control[]{Caption(result,Body),play,hub,guide});
        play.Click += delegate { StartInstalled("--play"); };
        hub.Click += delegate { StartInstalled("--launcher"); };
        guide.Click += delegate { StartInstalled("--setup"); };
    }
    void StartInstalled(string mode) {
        try { OpenApp(destination,mode); if (mode!="--setup") Close(); }
        catch (Exception ex) { Error(ex); }
    }

    [STAThread] static int Main(string[] args) {
        try {
#if !PORTABLE
            if (args.Length==2 && args[0]=="--extract") { Extract(args[1]); return 0; }
#endif
            if (args.Length==2 && args[0]=="--check-conflicts") {
                Console.WriteLine(CheckConflicts(args[1])); return 0;
            }
            if (args.Length>=3 && args[0]=="--install") {
                string profile=null, desktop=null, menu=null;
                bool copy=false, skip=false;
                for (int i=3;i<args.Length;i++) {
                    if (args[i]=="--backup-saves") copy=true;
                    else if (args[i]=="--skip-system-reg") skip=true;
                    else if (args[i]=="--desktop" && i+1<args.Length) desktop=args[++i];
                    else if (args[i]=="--start-menu" && i+1<args.Length) menu=args[++i];
                    else if (!args[i].StartsWith("--") && profile==null) profile=args[i];
                    else throw new ArgumentException("Unknown or incomplete installation argument.");
                }
                Console.WriteLine(Install(args[1],args[2],profile,copy,desktop,menu,skip));
                return 0;
            }
            if (args.Length!=0) throw new ArgumentException("Unknown installer arguments.");
            Init();
            Application.Run(new Installer());
            return 0;
        } catch (Exception ex) {
            if (args.Length>0) Console.Error.WriteLine(ex.Message); else Error(ex);
            return 1;
        } finally {
#if !PORTABLE
            CleanUp(payload);
#endif
        }
    }
}
