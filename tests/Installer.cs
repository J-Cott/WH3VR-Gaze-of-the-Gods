using System;
using System.IO;
using System.Linq;
using System.Windows.Forms;
using System.Drawing;

class InstallTest {
    static void Check(bool valid) {
        if(!valid) throw new Exception("Installer assertion failed");
    }
    static void Reject(Action fn) {
        try {fn();} catch(IOException) {return;}
        throw new Exception("Expected a conflict");
    }
    [STAThread]
    static void Main() {
        var detected=Package.FindGame();
        Console.WriteLine("Steam discovery (read only)  " + (detected==""?"no game":detected));
        if (detected!="") Console.WriteLine("ReShade  "+Package.ReShade(detected));
        Console.WriteLine("OpenXR manifest  "+Package.Runtime());
        string root=Path.GetFullPath(Path.Combine("build","test",Guid.NewGuid().ToString("N")));
        Directory.CreateDirectory(Path.Combine(root,"data"));
        Action add=delegate {Package.Change(root,true);};
        Action remove=delegate {Package.Change(root,false);};
        Reject(add);
        File.WriteAllText(Path.Combine(root,"Warhammer3.exe"),"fixture");
        File.WriteAllText(Path.Combine(root,@"data\data_script.pack"),"fixture");
        string addon=Path.Combine(root,Package.Addon),pack=Path.Combine(root,Package.Pack);
        string cfg=Path.Combine(root,Package.Config);
        File.WriteAllText(addon,"foreign");
        Reject(add);
        Check(!File.Exists(pack) && File.ReadAllText(addon)=="foreign");
        File.Delete(addon);
        foreach(string old in new [] {@"build\previous-0.1.0",@"build\previous-0.1.1",@"build\previous-0.1.2",@"build\previous-0.2.0",@"build\previous-0.3.0",@"build\previous-0.4.0",@"build\previous-0.5.0",@"build\previous-0.6.0",@"build\previous-0.7.0",@"build\previous-0.8.0",@"build\previous-0.9.0",@"build\previous-0.10.0",@"build\previous-0.11.0",@"build\previous-0.12.0",@"build\previous-0.13.0",@"build\previous-0.14.0",@"build\previous-0.15.0",@"build\previous-0.16.0",@"build\previous-0.17.0",@"build\previous-0.18.0",@"build\previous-0.19.0",@"build\previous-0.20.0",@"build\previous-0.21.0",@"build\previous-0.22.0",@"build\previous-0.23.0",@"build\previous-0.24.0",@"build\previous-0.25.0",@"build\previous-0.26.0",@"build\previous-0.27.0",@"build\previous-0.28.0",@"build\previous-0.29.0",@"build\previous-0.30.0",@"build\previous-0.31.0",@"build\previous-0.32.0",@"build\previous-0.33.0",@"build\previous-0.34.0",@"build\previous-0.35.0",@"build\previous-0.36.0",@"build\previous-0.37.0",@"build\previous-0.38.0",@"build\previous-0.39.0",@"build\previous-0.40.0",@"build\previous-0.41.0",@"build\previous-0.42.0",@"build\previous-0.43.0",@"build\previous-0.44.0",@"build\previous-0.44.1",@"build\previous-0.45.0",@"build\previous-0.45.1",@"build\previous-0.45.2",@"build\previous-0.46.0",@"build\previous-0.46.1",@"build\previous-0.47.0"})
        if (File.Exists(Path.Combine(old,"BattlefieldVR.pack"))) {
            File.Copy(Path.Combine(old,"BattlefieldVR.pack"),pack);
            File.Copy(Path.Combine(old,"BattlefieldVR.addon64"),addon);
            if(File.Exists(Path.Combine(old,"settings.ini"))) {
                Directory.CreateDirectory(Path.GetDirectoryName(cfg));
                File.Copy(Path.Combine(old,"settings.ini"),cfg);
            }
            if (File.Exists(Path.Combine(old,"THIRD-PARTY.txt")))
                File.Copy(Path.Combine(old,"THIRD-PARTY.txt"),Path.Combine(root,Package.Notices));
            Check(Package.Previous(pack,2) && Package.Previous(addon,3));
            using (var locked=File.Open(addon,FileMode.Open,FileAccess.Read,FileShare.Read)) {
                Reject(add);
                Check(Package.Previous(pack,2) && Package.Previous(addon,3));
            }
            add();
            Check(Package.Same(pack,2) && Package.Same(addon,3) && Package.Same(cfg,0));
            remove();
            Console.WriteLine("PASS  upgrade from " + old + " and rollback on a locked add-on");
        }
        add();add();
        // A newer test build may replace files which Setup itself wrote.
        File.WriteAllText(pack,"rebuilt");
        Reject(add);
        using (var sha=System.Security.Cryptography.SHA256.Create())
            File.AppendAllText(Path.Combine(root,Package.Receipt),"2 "+BitConverter.ToString(
                sha.ComputeHash(File.ReadAllBytes(pack))).Replace("-","")+"\r\n");
        add();
        Check(Package.Same(pack,2));
        for(int i=0;i<4;i++) Check(Package.Same(Path.Combine(root,Package.Files[i]),i));
        using (var locked=File.Open(cfg,FileMode.Open,FileAccess.Read,FileShare.Read)) {
            Reject(remove);
            Check(File.Exists(addon)&&File.Exists(pack)&&File.Exists(Path.Combine(root,Package.Notices)));
        }
        remove();
        Check(!File.Exists(addon)&&!File.Exists(pack)&&!Directory.Exists(Path.Combine(root,"BattlefieldVR")));
        add();
        File.WriteAllText(cfg,"custom");
        File.WriteAllText(Path.Combine(root,Package.Log),"log");
        File.WriteAllText(pack,"different build");
        Reject(remove);
        Check(File.Exists(addon));
        File.Delete(pack);
        add();
        remove();remove();
        Check(File.ReadAllText(cfg)=="custom" && File.ReadAllText(Path.Combine(root,Package.Log))=="log");
        Check(File.ReadAllText(Path.Combine(root,@"data\data_script.pack"))=="fixture");
        Check(!File.Exists(addon)&&!File.Exists(pack));
        string pref=Path.Combine(root,"prefs.txt"),backup=Path.Combine(root,"prefs.bak");
        string original="x_res 1440; # x #\r\ny_res 1080;\r\ngfx_vsync true;\r\ngfx_aa 3;\r\ngfx_depth_of_field 1;\r\n";
        File.WriteAllText(pref,original);
        GraphicsProfile.SetValues(pref,backup,false);
        Check(File.ReadAllText(pref).Contains("2048; # x #") && File.ReadAllText(pref).Contains("gfx_aa 1;"));
        GraphicsProfile.SetValues(pref,backup,false,true);
        Check(File.ReadAllText(pref).Contains("3840; # x #") && File.ReadAllText(pref).Contains("y_res 2160;") && File.ReadAllText(pref).Contains("gfx_aa 3;"));
        Check(File.ReadAllText(backup)==original);
        GraphicsProfile.SetValues(pref,backup,false);
        Check(File.ReadAllText(pref).Contains("2048; # x #") && File.ReadAllText(pref).Contains("y_res 1536;"));
        Console.WriteLine("PASS  4K, 2048 x 1536 fallback and unchanged original backup");
        File.AppendAllText(pref,"unrelated true;\r\n");
        GraphicsProfile.SetValues(pref,backup,false);
        GraphicsProfile.SetValues(pref,backup,true);
        Check(File.ReadAllText(backup)==original && File.ReadAllText(pref)==original+"unrelated true;\r\n");
        File.WriteAllText(pref,"invalid");
        Reject(delegate {GraphicsProfile.SetValues(pref,backup,false);});
        Check(File.ReadAllText(pref)=="invalid");
        Console.WriteLine("PASS  graphics profile, backup, selective restore and malformed input");
        Directory.Delete(root,true);
        Console.WriteLine("PASS  install, verify, conflict handling, rollback, repair, preserve settings and removal");
        if (Environment.GetEnvironmentVariable("BVR_PREVIEW")=="1") {
            Application.EnableVisualStyles();
            using (var form=new Setup())
            using (var image=new Bitmap(form.ClientSize.Width,form.ClientSize.Height))
            using (var canvas=Graphics.FromImage(image)) {
                canvas.Clear(form.BackColor);
                foreach (Control c in form.Controls) {
                    using (var child=new Bitmap(c.Width,c.Height)) {
                        c.DrawToBitmap(child,c.ClientRectangle);
                        canvas.DrawImageUnscaled(child,c.Location);
                    }
                }
                image.Save(@"build\preview.png",System.Drawing.Imaging.ImageFormat.Png);
            }
        }
    }
}
