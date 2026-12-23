using System;
using System.IO;
using System.Text.RegularExpressions;
using System.Text;
using System.Diagnostics;
using System.Runtime.InteropServices;

// A separate, opt-in game preference profile. Preserve all other values and comments.
internal static class GraphicsProfile {
    static readonly string[] Keys={"x_res","y_res","gfx_vsync","gfx_depth_of_field","gfx_aa"};
    static readonly string[] Values={"2048","1536","false","0","1"};
    static readonly Encoding Bytes=Encoding.GetEncoding(28591);
    internal static string Target {
        get {return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            @"The Creative Assembly\Warhammer3\scripts\preferences.script.txt");}
    }
    internal static string Backup {
        get {return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            @"BattlefieldVR\preferences.before-vr.txt");}
    }
    [DllImport("user32.dll",CharSet=CharSet.Unicode)]
    static extern bool EnumDisplaySettings(string name, int index, IntPtr data);
    static bool SupportsMode(int width,int height) {
        IntPtr d=Marshal.AllocHGlobal(220);
        try {
            for(int i=0;i<3000;i++) {
                Marshal.WriteInt16(d,68,220);
                Marshal.WriteInt16(d,70,0);
                if(!EnumDisplaySettings(null,i,d)) break;
                if(Marshal.ReadInt32(d,168)==32 && Marshal.ReadInt32(d,172)==width &&
                   Marshal.ReadInt32(d,176)==height && Marshal.ReadInt32(d,184)>=59) return true;
            }
            return false;
        } finally {Marshal.FreeHGlobal(d);}
    }
    internal static void Apply(bool restore,bool high=false) {
        if(Process.GetProcessesByName("Warhammer3").Length!=0) throw new IOException("Close Warhammer III first.");
        if(!restore && !SupportsMode(high?3840:2048,high?2160:1536))
            throw new IOException("The current display does not advertise the selected resolution at 59 Hz or higher.");
        SetValues(Target,Backup,restore,high);
    }
    static void Check(string file) {
        if((File.GetAttributes(file)&FileAttributes.ReparsePoint)!=0 || new FileInfo(file).Length>2097152)
            throw new IOException("Unexpected preferences file. No changes made.");
    }
    internal static void SetValues(string file,string backup,bool restore,bool high=false) {
        Check(file);
        var initial=File.ReadAllBytes(file);
        string current=Bytes.GetString(initial);
        string old=null;
        if(restore) {
            Check(backup);
            old=Bytes.GetString(File.ReadAllBytes(backup));
        }
        for(int i=0;i<Keys.Length;i++) {
            Regex rx=new Regex(@"(?m)^("+Keys[i]+@"[ \t]+)([0-9]+|true|false)(?=;)");
            if(rx.Matches(current).Count!=1 || (restore && rx.Matches(old).Count!=1))
                throw new IOException("Unrecognised setting "+Keys[i]+". No changes made.");
            string value=restore?rx.Match(old).Groups[2].Value:Values[i];
            if(!restore && high && Keys[i]=="gfx_aa") value="3";
            if(!restore && high && i<2) value=i==0?"3840":"2160";
            current=rx.Replace(current,m=>m.Groups[1].Value+value);
        }
        if(!restore) {
            Directory.CreateDirectory(Path.GetDirectoryName(backup));
            if(!File.Exists(backup)) {
                using(var f=new FileStream(backup,FileMode.CreateNew,FileAccess.Write)) f.Write(initial,0,initial.Length);
            } else Check(backup);
        }
        string tmp=file+"."+Guid.NewGuid().ToString("N")+".tmp";
        var updated=Bytes.GetBytes(current);
        using(var f=new FileStream(tmp,FileMode.CreateNew,FileAccess.Write)) f.Write(updated,0,updated.Length);
        try {File.Replace(tmp,file,null);}
        finally {if(File.Exists(tmp)) File.Delete(tmp);}
    }
}
