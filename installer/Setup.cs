using System;
using System.Drawing;
using System.IO;
using System.Diagnostics;
using System.Windows.Forms;
using System.Reflection;
using System.Runtime.InteropServices;
[assembly: AssemblyTitle("WH3VR - Gaze of the Gods Setup")]
[assembly: AssemblyProduct("WH3VR - Gaze of the Gods")]
[assembly: AssemblyDescription("Experimental OpenXR battle camera for Total War WARHAMMER III")]
[assembly: AssemblyVersion("0.44.1.0")]

internal sealed class Setup : Form {
    static Color bg=Color.FromArgb(20,25,30), panel=Color.FromArgb(34,41,48),
        gold=Color.FromArgb(245,196,116), muted=Color.FromArgb(175,191,203),
        green=Color.FromArgb(133,223,193);
    TextBox path=new TextBox();
    Label host, xr, mod, status;
    Button install, remove, settings, log, play, apply, highRes, restore;
    Label Caption(string text, int x, int y, int w, int h, float size, Color fg, bool strong) {
        var c = new Label {Text=text, ForeColor=fg, Font=new Font("Segoe UI",size,strong?FontStyle.Bold:FontStyle.Regular),
            AutoSize=false, AutoEllipsis=true, TextAlign=ContentAlignment.MiddleLeft, UseMnemonic=false};
        c.SetBounds(x,y,w,h);
        Controls.Add(c);
        return c;
    }
    Button ActionButton(string title,int x,int y,int w,Action action,bool accent=false) {
        var c=new Button {Text=title, FlatStyle=FlatStyle.Flat, BackColor=accent?gold:panel, ForeColor=accent?bg:Color.White,
            Font=new Font("Segoe UI",10,FontStyle.Bold), Cursor=Cursors.Hand};
        c.FlatAppearance.BorderSize=0;
        c.SetBounds(x,y,w,40);
        c.Click+=delegate {
            try {action();}
            catch(Exception e) {MessageBox.Show(this,e.Message,Text,MessageBoxButtons.OK,MessageBoxIcon.Warning);}
        };
        Controls.Add(c);
        return c;
    }
    void Browse() {
        using (var picker=new OpenFileDialog {Title="Choose the Total War WARHAMMER III executable",
            Filter="Warhammer III|Warhammer3.exe",CheckFileExists=true,RestoreDirectory=true}) {
            if (Directory.Exists(path.Text)) picker.InitialDirectory=path.Text;
            if (picker.ShowDialog(this)==DialogResult.OK) {
                path.Text=Path.GetDirectoryName(picker.FileName);
                Inspect();
            }
        }
    }
    void Inspect() {
        install.Enabled=remove.Enabled=settings.Enabled=log.Enabled=play.Enabled=false;
        apply.Enabled=File.Exists(GraphicsProfile.Target);
        highRes.Enabled=apply.Enabled;
        restore.Enabled=apply.Enabled && File.Exists(GraphicsProfile.Backup);
        host.Text=xr.Text=mod.Text="Select game first";
        host.ForeColor=xr.ForeColor=mod.ForeColor=muted;
        status.ForeColor=gold;
        status.Text="Select the folder containing Warhammer3.exe and data.";
        var root=path.Text;
        if (!Package.Valid(root)) return;
        try {
            string version=Package.ReShade(root), runtime=Package.Runtime();
            bool addon=Package.Same(Path.Combine(root,Package.Addon),3);
            bool pack=Package.Same(Path.Combine(root,Package.Pack),2);
            bool upgrade=Package.Previous(Path.Combine(root,Package.Pack),2)||Package.Previous(Path.Combine(root,Package.Addon),3);
            bool any=File.Exists(Path.Combine(root,Package.Addon))||File.Exists(Path.Combine(root,Package.Pack));
            host.Text=version.Length==0?"Full add-ons not detected":"Detected  /  "+version;
            host.ForeColor=version.Length==0?gold:green;
            xr.Text=runtime.Length==0?"No manifest found":runtime;
            xr.ForeColor=runtime.Length==0?gold:green;
            mod.Text=addon&&pack?"Installed":upgrade?"Update available":any?"Check version":"Ready to install";
            mod.ForeColor=addon&&pack?green:muted;
            install.Text=addon&&pack?"Verify / repair":upgrade?"Update to 0.44.1":"Install alpha";
            install.Enabled=true;
            remove.Enabled=any&&!upgrade;
            play.Enabled=addon&&pack;
            settings.Enabled=File.Exists(Path.Combine(root,Package.Config));
            log.Enabled=File.Exists(Path.Combine(root,Package.Log));
            status.Text=version.Length==0?"Install ReShade with full add-on support for DirectX 11 first.":
                runtime.Length==0?"Camera test available. Select an active OpenXR runtime for VR.":
                addon&&pack?"In a single-player battle, use Ctrl + Space for VR or Ctrl + Alt + F for a flat Touch screen.":
                "The pack loads automatically on every launch. Use Remove to disable it.";
            if (version.Length>0 && runtime.Length>0) status.ForeColor=muted;
        } catch (Exception e) {status.Text=e.Message;}
    }
    void Change(bool add) {
        if (!add && MessageBox.Show(this,"Remove this build? Edited settings, logs and camera data will be kept.",
            Text,MessageBoxButtons.OKCancel,MessageBoxIcon.Question)!=DialogResult.OK) return;
        Package.Change(path.Text,add);
        Inspect();
        if(!add) {status.Text="Removed this build. Edited settings and diagnostic files are preserved.";status.ForeColor=green;}
    }
    void Profile(bool undo,bool high=false) {
        string message=undo?"Restore the five original graphics settings from the backup? Other settings will stay in place.":
            "Use "+(high?"3840 x 2160":"2048 x 1536")+" and "+(high?"TAA High":"FXAA")+" with VSync and depth of field off? These changes also apply outside VR. Setup keeps the first backup for restoration.";
        if(MessageBox.Show(this,message,Text,MessageBoxButtons.OKCancel,MessageBoxIcon.Question)!=DialogResult.OK) return;
        GraphicsProfile.Apply(undo,high);
        Inspect();
        status.ForeColor=green;
        status.Text=undo?"Restored your original graphics settings.":"VR graphics applied. Use Restore graphics to revert the five changes.";
    }
    void OpenText(string file) {
        Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory,"notepad.exe"),
            "\"" + Path.Combine(path.Text,file) + "\"") {UseShellExecute=false});
    }
    internal Setup() {
        Text="WH3VR - Gaze of the Gods  /  Setup";
        BackColor=bg;
        Font=new Font("Segoe UI",10);
        FormBorderStyle=FormBorderStyle.FixedSingle;
        MaximizeBox=false;
        AutoScaleMode=AutoScaleMode.None;
        ClientSize=new Size(720,598);
        StartPosition=FormStartPosition.CenterScreen;
        Caption("TOTAL WAR    /    WARHAMMER III                                      OPENXR    +    DX11",28,16,666,26,9,gold,true);
        Caption("WH3VR - Gaze of the Gods",26,39,665,44,22,Color.White,true);
        Caption("v"+Package.Version+"    /    Experimental build",28,80,645,25,10,muted,false);
        Caption("GAME LOCATION",28,112,171,23,9,muted,true);
        path.SetBounds(30,145,537,28);
        path.BackColor=panel;
        path.ForeColor=Color.White;
        path.BorderStyle=BorderStyle.FixedSingle;
        path.ReadOnly=true;
        path.Font=new Font("Segoe UI",11);
        Controls.Add(path);
        ActionButton("Browse...",578,138,112,Browse);
        Caption("RESHADE",28,200,180,23,9,muted,true);
        Caption("OPENXR RUNTIME",245,200,220,23,9,muted,true);
        Caption("BATTLE MOD",512,200,180,23,9,muted,true);
        host=Caption("",28,222,212,30,10,green,true);
        xr=Caption("",245,222,262,30,10,green,true);
        mod=Caption("",512,222,184,30,10,green,true);
        status=Caption("",28,254,665,50,10,muted,false);
        install=ActionButton("Install alpha",30,312,168,delegate {Change(true);},true);
        remove=ActionButton("Remove",208,312,124,delegate {Change(false);});
        ActionButton("Refresh",342,312,120,Inspect);
        play=ActionButton("Launch via Steam",472,312,218,delegate {
            Process.Start(new ProcessStartInfo("steam://rungameid/1142710"){UseShellExecute=true});
        });
        Caption("SINGLE-PLAYER BATTLES ONLY",28,383,380,25,9,gold,true);
        Caption("Ctrl + Space   VR     Left grip + stick click   VR\r\nCtrl + Alt + F9   Reset    F10   HUD    F11   Sharpness\r\nQ / E   Turn     WASD   Move     Wheel   Height     [ ]   FoV\r\nY  Menu    Hold L stick  2.5x    Hold R stick  HUD",28,407,442,84,10,Color.White,false);
        settings=ActionButton("Settings",476,418,102,delegate {OpenText(Package.Config);});
        log=ActionButton("View log",588,418,102,delegate {OpenText(Package.Log);});
        Caption("OPTIONAL GAME GRAPHICS",28,492,520,22,9,gold,true);
        apply=ActionButton("2048   /   FXAA",30,516,197,delegate {Profile(false);});
        highRes=ActionButton("4K    /    TAA High",237,516,228,delegate {Profile(false,true);});
        restore=ActionButton("Restore graphics",475,516,215,delegate {Profile(true);});
        Caption("Both profiles affect regular play too. Choose 2048 x 1536 if 4K slows the game.",28,565,670,26,9,muted,false);
        path.Text=Package.FindGame();
        Inspect();
        Activated+=delegate {log.Enabled=Package.Valid(path.Text)&&File.Exists(Path.Combine(path.Text,Package.Log));};
    }
    [STAThread]
    internal static int Main(string[] args) {
        // update.cmd installs a tested build without opening the window.
        if (args.Length>0 && args[0]=="--install") {
            string result;int code=1;
            try {
                string game=Package.FindGame();
                if (game=="") throw new IOException("Warhammer III was not found in a Steam library.");
                if (Package.ReShade(game)=="") throw new IOException("Install ReShade with full add-on support for DirectX 11 first.");
                Package.Change(game,true);
                result="Installed "+Package.Version+" in "+game;code=0;
            } catch (Exception e) {result=e.Message;}
            if (args.Length>1) File.WriteAllText(args[1],result);
            return code;
        }
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new Setup());
        return 0;
    }
}
