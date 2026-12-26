using System;
using System.IO;
using System.Windows.Forms;
using System.Drawing;
using System.Drawing.Imaging;
using System.Collections.Generic;
using System.Diagnostics;

internal static class LauncherSmoke {
    static void Check(bool ok,string name) { if(!ok) throw new Exception(name); }
    static void Find(Control parent,List<RuntimeTile> result) {
        foreach(Control c in parent.Controls) {
            if(c is RuntimeTile) result.Add((RuntimeTile)c);
            Find(c,result);
        }
    }
    static bool HasText(Control parent,string text) {
        foreach(Control c in parent.Controls)
            if(c.Text==text || HasText(c,text)) return true;
        return false;
    }
    static void PumpUntil(Func<bool> done,string name) {
        var clock=Stopwatch.StartNew();
        while(!done() && clock.ElapsedMilliseconds<8000) {
            Application.DoEvents();
            System.Threading.Thread.Sleep(10);
        }
        Check(done(),name);
    }
    static void CheckPolling(string path) {
        int calls=0;
        string actual=null;
        using(var release=new System.Threading.ManualResetEventSlim(false))
        using(var form=new FC5VR("VDXR",false,delegate(string manifest) {
            actual=manifest;
            int n=System.Threading.Interlocked.Increment(ref calls);
            return n>1 && release.Wait(5000);
        })) {
            var status=new FC5VR.Status { runtime="VDXR",runtimePath=path,layout="0" };
            Check(form.recheck.Interval==3000 && !form.recheck.Enabled,"Idle timer");
            form.ShowHeadsetStatus(status,false);
            Check(form.recheck.Enabled && HasText(form,"Headset not detected"),"Disconnected polling");
            PumpUntil(() => calls==1 && form.recheck.Enabled,"First timed retry");
            form.recheck.Interval=50;
            PumpUntil(() => calls>=2,"Retry after negative result");
            var hold=Stopwatch.StartNew();
            PumpUntil(() => hold.ElapsedMilliseconds>=200,"Blocked probe");
            Check(calls==2 && !form.recheck.Enabled && actual==path,"No overlapping probes");
            Check(HasText(form,"Headset not detected") && HasText(form,"CHECK SETUP"),"Silent recheck");
            release.Set();
            PumpUntil(() => HasText(form,"Headset connected") && HasText(form,"READY"),"Connected update");
            Check(!form.recheck.Enabled && !form.Visible,"Polling stopped");
            status.layout="2";
            form.ShowHeadsetStatus(status,true);
            Check(HasText(form,"CHECK SETUP"),"Layout gate");
            status.layout="0";
            status.missing="ViGEmBus";
            form.ShowHeadsetStatus(status,true);
            Check(HasText(form,"CHECK SETUP"),"Prerequisite gate");
            form.ShowHeadsetStatus(status,false);
            form.Dispose();
            Check(!form.recheck.Enabled,"Disposed timer");
        }
    }
    [STAThread] static int Main(string[] args) {
        try {
            if(args.Length>0 && args[0]=="--wait") {
                File.WriteAllText(Path.Combine(Application.StartupPath,"worker.txt"),Process.GetCurrentProcess().Id.ToString());
                System.Threading.Thread.Sleep(12000);
                return 8;
            }
            if(args.Length==0 || args[0]=="--probe" || args[0]=="1") {
                string manifest=Environment.GetEnvironmentVariable("XR_RUNTIME_JSON");
                if(args.Length==1 && args[0]=="1")
                    File.AppendAllText(Path.Combine(Application.StartupPath,"probes.txt"),manifest+Environment.NewLine);
                string expected=File.ReadAllText(Path.Combine(Application.StartupPath,"target.txt"));
                return manifest==expected ? 0 : 7;
            }
            Application.EnableVisualStyles();
            var root=Path.Combine(args[0],"icons");
            var png=Path.Combine(root,@"content\vrmonitor\icons\app_icon.png");
            Directory.CreateDirectory(Path.GetDirectoryName(png));
            using(var sample=new Bitmap(128,128)) sample.Save(png,ImageFormat.Png);
            using(var icon=RuntimeTile.LoadIcon(true,root)) Check(icon!=null && icon.Width==128,"PNG");
            File.Copy(Application.ExecutablePath,Path.Combine(root,"VirtualDesktop.Streamer.exe"),true);
            using(var icon=RuntimeTile.LoadIcon(false,Path.Combine(root,"OpenXR"))) Check(icon!=null,"EXE icon");
            File.Delete(png);
            var steamBin=Directory.CreateDirectory(Path.Combine(root,@"bin\win64"));
            File.Copy(Application.ExecutablePath,Path.Combine(steamBin.FullName,"vrmonitor.exe"),true);
            using(var icon=RuntimeTile.LoadIcon(true,root)) Check(icon!=null,"SteamVR EXE fallback");
            Check(RuntimeTile.LoadIcon(true,Path.Combine(root,"missing"))==null,"Missing icon fallback");
            foreach(string target in new string[]{"VDXR","SteamVR"}) {
                using(var form=new FC5VR(target)) {
                    form.PerformLayout();
                    var tiles=new List<RuntimeTile>();
                    Find(form,tiles);
                    Check(tiles.Count==2 && tiles[0].Chosen==(target=="VDXR") && tiles[0].Chosen!=tiles[1].Chosen,"Default");
                    Check(tiles[0].Right<=tiles[1].Left && tiles[0].Top==tiles[1].Top,"Tile positions");
                    foreach(var tile in tiles) {
                        Check(tile.Text.Length==0 && tile.Width==210 && tile.Height==210,"Icon-only square");
                        using(var bitmap=new Bitmap(tile.Width,tile.Height)) {
                            tile.DrawToBitmap(bitmap,tile.ClientRectangle);
                            Check(bitmap.GetPixel(105,105).A!=0,"Fallback paint");
                        }
                    }
                    Check(form.AcceptButton!=null && !form.Visible,"Hidden construction");
                    Check(form.PlayArguments(false)=="--play","Remembered default allows fallback");
                }
                using(var pinned=new FC5VR(target,true))
                    Check(pinned.PlayArguments(false)=="--play -Runtime "+target,"Pinned runtime");
            }
            var probe=FC5VR.Probe(png);
            Check(probe.Arguments=="1" && probe.CreateNoWindow && !probe.UseShellExecute && probe.EnvironmentVariables["XR_RUNTIME_JSON"]==png,"Probe");
            Console.WriteLine("PASS icon extraction, vector fallback, two-tile form and readiness probe");
            CheckPolling(png);
            Console.WriteLine("PASS quiet 3000 ms timer, serialized retries, READY, setup gates and disposal");
            return 0;
        } catch(Exception e) { Console.Error.WriteLine(e); return 1; }
    }
}
