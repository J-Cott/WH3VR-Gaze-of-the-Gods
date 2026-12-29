using System;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.Win32;

internal static class Package {
    internal const string Version = "0.47.1 alpha";
    // Stable on-disk IDs for the Lua link, ReShade and in-place upgrades.
    internal const string Config = @"BattlefieldVR\settings.ini";
    internal const string Log = @"BattlefieldVR\session.log";
    internal const string Addon = "BattlefieldVR.addon64";
    internal const string Pack = @"data\BattlefieldVR.pack";
    internal const string Notices = @"BattlefieldVR\THIRD-PARTY.txt";
    // Hashes of the files Setup last wrote. Lets it replace its own work,
    // including test builds, and still refuse anything it did not install.
    internal const string Receipt = @"BattlefieldVR\installed.txt";
    internal static readonly string[] Files = { Config, Notices, Pack, Addon };
    internal static readonly string[] Resources = { "Settings", "Notices", "Pack", "Addon" };
    internal static byte[] Data(int i) {
        using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream(Resources[i]))
        using (var ms = new MemoryStream()) {
            stream.CopyTo(ms);
            return ms.ToArray();
        }
    }
    internal static bool Valid(string root) {
        return !String.IsNullOrWhiteSpace(root) && Path.IsPathRooted(root) &&
            File.Exists(Path.Combine(root, "Warhammer3.exe")) &&
            File.Exists(Path.Combine(root, @"data\data_script.pack"));
    }
    static string ReadKey(string key,string name) {
        try {return Registry.GetValue(key,name,null) as string;}
        catch (System.Security.SecurityException) {return null;}
        catch (UnauthorizedAccessException) {return null;}
        catch (IOException) {return null;}
    }
    internal static string FindGame() {
        var roots = new List<string>();
        foreach (string value in new [] {
            ReadKey(@"HKEY_CURRENT_USER\Software\Valve\Steam", "SteamPath"),
            ReadKey(@"HKEY_LOCAL_MACHINE\SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "Steam")
        }) {
            if (String.IsNullOrEmpty(value)) continue;
            roots.Add(value);
            try {
                var path = Path.Combine(value, @"steamapps\libraryfolders.vdf");
                if (!File.Exists(path)) continue;
                foreach (Match m in Regex.Matches(File.ReadAllText(path), "\"path\"\\s+\"([^\"]+)\""))
                    roots.Add(m.Groups[1].Value.Replace(@"\\", @"\"));
            } catch (IOException) {} catch (UnauthorizedAccessException) {}
        }
        foreach (var folder in roots.Distinct(StringComparer.OrdinalIgnoreCase)) {
            var game = Path.Combine(folder, @"steamapps\common\Total War WARHAMMER III");
            if (Valid(game)) return Path.GetFullPath(game);
        }
        return "";
    }
    internal static string Runtime() {
        string path = ReadKey(@"HKEY_LOCAL_MACHINE\SOFTWARE\Khronos\OpenXR\1", "ActiveRuntime");
        return File.Exists(path) ? Path.GetFileName(path) : "";
    }
    internal static string ReShade(string root) {
        foreach (var name in new [] {"dxgi.dll", "d3d11.dll"}) {
            string file = Path.Combine(root, name);
            if (!File.Exists(file) || new FileInfo(file).Length > 50000000) continue;
            string binary = Encoding.ASCII.GetString(File.ReadAllBytes(file));
            if (!binary.Contains("ReShadeRegisterAddon")) continue;
            if (binary.Contains("only limited add-on functionality") || !binary.Contains("Loading add-on from")) continue;
            return FileVersionInfo.GetVersionInfo(file).FileVersion ?? name;
        }
        return "";
    }
    static void CheckPath(string path) {
        if (Directory.Exists(path) || File.Exists(path)) {
            if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                throw new IOException("A linked file or directory needs manual review.\n" + path);
        }
    }
    internal static bool Same(string path, int i) {
        var payload = Data(i);
        return File.Exists(path) && new FileInfo(path).Length == payload.Length &&
               File.ReadAllBytes(path).SequenceEqual(payload);
    }
    static string Digest(byte[] data) {
        using (var hash=System.Security.Cryptography.SHA256.Create())
            return BitConverter.ToString(hash.ComputeHash(data)).Replace("-","");
    }
    static bool Receipted(string path, int i) {
        if (!path.EndsWith(Files[i],StringComparison.OrdinalIgnoreCase)) return false;
        string file=path.Substring(0,path.Length-Files[i].Length)+Receipt;
        try {
            if (!File.Exists(file) || new FileInfo(file).Length>4096) return false;
            return File.ReadAllLines(file).Contains(i+" "+Digest(File.ReadAllBytes(path)));
        } catch (IOException) {return false;} catch (UnauthorizedAccessException) {return false;}
    }
    // Only upgrade payloads from earlier releases or from this installer.
    internal static bool Previous(string path, int i) {
        if (i>3 || !File.Exists(path) || new FileInfo(path).Length>4000000) return false;
        if (Receipted(path,i)) return true;
        var expected=i==2?"2DFD7B404D9A8102A02A0FBA190BDECDC341B518D39899CBAC5F7601A0875B43":
            "602318AC1BD5957C528CC05507512AE4BE9C70E07AC4AEA3528046DEEB983DEB";
        var second=i==2?"829915218E5A4BDAE78E003D8FECA31C58FB744B9433235FE55DF7276AA3481A":
            "0377659E855D823741C6E5251CAFFD7520424CDDB17A5F70584DCD2CD3A7EBDF";
        using (var hash=System.Security.Cryptography.SHA256.Create()) {
            var digest=BitConverter.ToString(hash.ComputeHash(File.ReadAllBytes(path))).Replace("-","");
            if(i==1) return digest=="A69FCEB560B3368EC4CD47C8DD683752B79D2A307C67E001A6A88991CE76DE55" ||
                             digest=="8CCFD644710CF26C359746C2C4FFEE05D022720C62DF3B253101E5468A6B353E" ||
                             digest=="A9E50BE18910324C8B1984F3F7AB8DFADBB39BF6652799660CBCD1EFAEFB24F0";
            if(i==0) return digest=="D4BFF1AA4D6203B746452B63ACE9DC23B814C195E8188A35E23B188834C26A75" ||
                             digest=="409A02073349FAF3E9745077F4D288489BBA7B661FF84A79BE3D3334D7414E78" ||
                             digest=="1EB6085A88D18AB623FCA6565FF17E4AC84F7548515F61E24955D113F17A3DBC" ||
                             digest=="152CB565AC3D0EDE2E82074A589BE5755B5F25024BFC326CB4A6B10172B3ECC2" || digest=="C84AD256CAB6303DE84F0FF8355DA65E980C63B8BB9E269834D482E77BA0046C" ||
                             digest=="A6DC7B8BEF477499C3473D9DB7907A1AFF0FCFD97548B52B97236498A51E2386" ||
                             digest=="CA84A96F0152773B1E17DBE6D8F0EDED40091E848EB416F50B4D2CAED7CE9503" ||
                             digest=="7297DC6A5A90272A72EF796BC9A79CA8C6858B449CC9A836B344219F059624DF" ||
                             digest=="4B76F76F37556180CAD9C0593B72D9A2ED85E7FB27F4481E1544C7ECC52B6ED3" ||
                             digest=="60B69E7A6840AE5823C54E5BE0E9BB5706A057CD61EFB93A77C24DAA034AE6E3" ||
                             digest=="9F616F26D8E9748B7D0AC48BAD2898A76875E0E67345A45773F43B590396FBB0" ||
                             digest=="286E35549EE889EB7FC2E3D256AC078069473A2566C29483BBA7E35890AC01C1" ||
                             digest=="B0E5F8A71C67E708CCE69C07D0478132DFBF2406B7444ED0397A83702ABC54BC" ||
                             digest=="14F5104031943D14C10C9204399E83B2E686DD5E56BD8EC4C43639ED96F684D2" ||
                             digest=="E1B1852B409998DB33E10F9E516457F5AE4D3665158D21CA93F65BD0B89786EE" ||
                             digest=="92D8D5903EAD50636992ACE7B59EB3364BD248F5774569C58EB0DFDAC13B069D" ||
                             digest=="EC4C7AE2FEE7252FC18CBF2D79F4BFDAAC7A0DE595C3C971A50DE159E6B6177D" ||
                             digest=="BB4E3BE07F3A002E292C554F9427C9C258770EBFD246AD0FD1A22F2B8C3CA663" ||
                             digest=="6C8A25FA42508986690CE8EAED82D106F9AD2BF3FC277B39B70BEBA2D639F693" ||
                             digest=="ADE01F49CDC2A9A3A2CBC5B78A82F8727471059FFFC3C9EE3FF23A770AAB2059" ||
                             digest=="4A6C6DBE42E816970AB9EE20B6B42F6DB67A99CD2F097B15F67B568D555B669D" ||
                             digest=="10B3E081D3F628EC079E9F2F44287C3D4EDEB1991E07BBA7595C6AC87B8DCE30" ||
                             digest=="53D92D9C2196B18427058DEB32AD46FFA3680D7F3B7125F7D9D704828C8C957B" ||
                             digest=="5488B6D0A734B6688A91EF4A1A20C71B16D9063D22B7B63682633008B14D826B" ||
                             digest=="54FBC35F06B4EC8019D17428150C4B33ECE64481862D0E5B391BABB43CFB1B32" ||
                             digest=="D708C7542B948C40B4FF01C58E048B2790466958848774E8F22D15F99798E6CB" ||
                             digest=="A890BFF7D6260D72BD37EF59C9F5973AE5BFD8B6D7D6164F776CF9688E361C7C" ||
                             digest=="0471A7C713CF6CF810C193E33F305ADD782ECEAAA9CD4C6A678D747B253507F5" ||
                             digest=="99AE33110A20F6EDBAC35B443B535C885DBDD7F6D3CCC6918EFF965D520F691C" ||
                             digest=="5897A055AB090923A11AFE5A2E2A88615E70956ACACAF48E40859413089DEDFC" ||
                             digest=="849953A46C3BC1C2D589F90788CA18E46B7006A246B1026CF62AD7DD2006374D" ||
                             digest=="A08674D0480C6F5D3425BC873005443609EAFB77FE964BEA44C50ED861E2B159" ||
                             digest=="3DA64060F02E1245C11E7217228CCBD796D01F858FE90DD8366382D6C64E28DF";
            var third=i==2?"8F9E8ABE955E20AA15018F61720A28BCEAEC2964AE1D489E2E6176FBF817CC88":
                "F5E9DE5C61AB8896F7DD099A754A02ADD60A7D5389B8861CA48880692B6CC9FD";
            var fourth=i==2?"605D2F84CAFCEEBA344BAEEE98EAB503AB8916FC3691CB2FCBCFEE377A10EB74":
                "BDD8A8E53C8E64F8401A7CBD383CBCC5D1B94370B589D24D7536CCBFDC5A43A0";
            var fifth=i==2?"B2FD229A7F100AA4F4C51A7AA8FC1162F2D778FFDB7C5AF261B10B24891C411D":
                "8A33040E34A98BFBC0FA109CE81C014C06CA55CB4E714BAD9D59BBE338BE31C2";
            var sixth=i==2?"6B4B113818B85A89BF38846EBBBE934AD91812E206151FF016BC629E54208BFA":
                "D369A8745240296BB0C679338D36351D8F3C38B6593BA41DCDEA7391DBE543CF";
            var seventh=i==2?"D5EC2D6ECD824E0E4AAF8F979F9C4FA19E0E584FAA48372A115DBD644B771965":
                "9911EB3A707EC8C80B80C5218E29E3EE06F791908949E5D8EC70E4C5B78BD83D";
            var eighth=i==2?"FBE0749D35C3D6751662DD81F4D44142E2A004911878ED46F39AE15AFE5FD34F":
                "58B01F0EE6B7CFD1EDB350CF66769C7FC008A6525F534515421E2E7026B08F9C";
            var ninth=i==2?"0765ADB76EB802F5CC00FE0B2AE7699A6DF4C76E56395B532242750BCCEB9811":
                "3284B58183D03E737F4CF3717E677910DD57D1193BBCA86B993E0D452D2CD727";
            var tenth=i==2?"E41DE03890D3791025B93691D432D00C2D2E2BF9E428087C07DBD4B8A955136F":
                "C6E7E0BA6B87559FAF84019F98F5B4D95E7CFB45663882F28216CAF53ECA2EFC";
            var eleventh=i==2?"7159A11110DCCDC7492227115B584B6F13BF5E8A7B17E2736C7D2FE4ABFFE920":
                "DB10577D658AD66ECA78913A01533A0E96B5770BC686BA060CC4687EF32124B2";
            var twelfth=i==2?"45AFF6D85718FAAF8CE9459FFD212A3187BE92C45F4737F63D1034AABC5E4505":
                "34A52433BC4BE7978F769BF14DB86429B7A25FBDFB7DA9A97DECAE8378B0F427";
            var thirteenth=i==2?"42AC8BE4A9B5D93236165CB1A9BFDD7FB442B3C786D435EDA83879736A3ECC5C":
                "FDD80734AF610D681F2F6E14C9D49BE7EEC3A605EB0CD68EC91A377756824099";
            var fourteenth=i==2?"83DE6001435D3096DFDF6C25C5931E6907A6D36BCD1536F1E9FF56595C1C2D99":
                "336129EC75289AE264F0B5E5B2547F1FCCE987C73ED809E98293719C2D69DDF5";
            var fifteenth=i==2?"B1CCF836403316AF08906B1ED0EF1FABFC3386F9BEB03A11A0572889DA4B611E":
                "B5CD3FD78666C31D78784BFC91846C6364407AA5AB8625C8814B3EF78A2D1AEC";
            var sixteenth=i==2?"6B1ECD8B20C9D1693C9F00B40C67D8E284357D4F94DF6A4D8AD6FDAE66912C43":
                "2BAE8A44D7DC3A9981B6C7103266836DBAB15EA7133AEB0B26B00A87AFC6867B";
            var seventeenth=i==2?"F63B3191B425D1A6A08A5ECAF8CB4BB240B9AA78FE5F999BD1457641835BD054":
                "D6F5FD917C597B52AA96639F207AA8D5319CA94176F00CBE5BE111F1006F984B";
            var eighteenth=i==2?"F6E551F5F0312158E690BC6D566B06255320AF439E9D072EACE2A0C487F62C29":
                "08195F38C38F3315CBE82E5FBC2922EDAB9AF747F452BA65ED9818824466F5BA";
            var nineteenth=i==2?"2F2355A38C85EBE422CD87F07DF97CADB2439D8411BEF7840B93428D533E23FD":
                "8B23E8DE31B8A062B8D45DB235172F199F27B0C09262A0FD5D84A930AEFB60E0";
            var twentieth=i==2?"628E2C6001CE17A51269A28A48AE31710B311AD5E925F8540F9980F935E5E1E2":
                "F65534ECCCA7D6FC86F1B1DF2D4DD2275065389E05600459AB046D0187F17086";
            var partialBase=i==2?"C5532A069FABF7752745FAD89989F0F77FFE0E51274A889BBA1097B3641D8835":
                "5EA0B5A003B99A61BC5CA3F570605C1F2CA6C2F4BD798C3CD8420AF4BDBC03AB";
            var desktop=i==2?"38646F43C5DA18CAAE35F69063970C3020607D6B0AC9FF2DE22217BEF0223851":
                "82AD0869042D8FD448D636D68A4D1027D84D682F7FC5A3F0F8A43C4841F25340";
            var scroll=i==2?"D9B92DADA7DA77810025D4547A299E6C9288568172ACEBA135D605D4151FB8D2":
                "9069C058FE87803D9763785D8208B39179FD3A2D77D54551E99E0152F9CF5880";
            var scene=i==2?"8BE107AC327D34148981F52D122706AFE4B3ECEA1E14AFAF790FDABF9AA33048":
                "FC798318C8AB3C76DD6A534A68118D843290E9684579730B7633F5F6D2C4D4EF";
            var draw=i==2?"6823F133E3B2AAA2AADDBDD148DD4B8438F61E4B485395F622717ADD3BCC0CB7":
                "E717B744009EFFB88A3C61BD2DED158EBFE9F5050203390F54CB7AA9783BE4A4";
            var hud=i==2?"2BE8348824852F31DBDB6DD1808B5677466B23ABA8E0BC252DB1CB81DE8BBA33":
                "AA922D236C36ED05A73D6F7F6B8087FBF6FE10E350660EE34CE109CD2C0A652E";
            var paired=i==2?"75422B20B3044A7586F16379565CD677E9B3EBDFF9245A5B0C031DFE7D55812F":
                "FB16CD7D88C071463DFB2FD0319DC5EA464347BFA251ACD7B68ABB7696536AE0";
            var rolling=i==2?"B3FE8D54D871DE1F4817AE351EE75F9CF3E5D5A330C332C56E73220DA90638C4":
                "34A9E2496BC830BFD002AC31629FDA3E058BEF51F2F0971E842FC563FCFDBF6C";
            var flat=i==2?"738077CD4C086DA0F1DE8F8225147CF3CAD073B5C39310D9BFB855BA63ECC8B2":
                "D83C83831A975BC8BEF3FDB3A2796DE9FDC759617141E63AE318316AB58999C1";
            var shoulder=i==2?"564BAC2E34430B96FC97769AD0107B40AD10B9FB3DDE3777823BF684CC29A5A6":
                "2BE61696A46B5E34AF9F6EF79245B0B3A2FFC6CC6436C237D269495DA3E51B0C";
            var clock=i==2?"2F5668CEF505163906AE65EFE1A79823A27E2A5DD3FA76453B95F9416FCD0C2E":
                "F53E845DE6B244797E40E13AAE09D1D487B14B33E8AB170F8F24FFA0A9FD7CA8";
            var matrices=i==2?"4984766C7E8BEA39DA3E07661C17F6C5F70DCEA85FB3D2D2698BEF7D9A47B55E":
                "181E575C79A6F8F8588190A30367F5567B759F5423C86372DFD13BBA47C81034";
            var previousName=i==2?"68302494C9230118384360145B052073F7C12E9F0637C1663E5A476CAAF2A9CB":
                "054BBF496480A858E4DE7212E96DA66571D5263E3D282A7D52112096C51771C1";
            var v32=i==2?"80E430D2E034B0D3D307BA40F8410F20B27F95AFE7821BA9708A3E348D6C6D5C":
                          "0A169B7C59285899429C9F6E17F52FDC6D42E1465F45D0990ABF608AB437DBCD";
            var v33=i==2?"6D04E992B6F78A77CEB9A61BC2AD4B255B7A3838422D3A9BEEA7F7EE36E652A8":
                          "EB1BFB92E34F2E318894C04B6D716051A3AB3096DA8B55546463E3EC72CB7F63";
            var v34=i==2?"10BC9E2C3D18101D781A7D38444B9EDDB0D15298896FBC22E717FD9B3B810CB3":
                          "A1B1B3544EFFF7A911867F41E4FAF05384A660FBE03C96F57CC8D97B8E5F05EB";
            var v35=i==2?"7562C0EB5373839693C0CE79CBD3904DE112EE87CAF1CBDE3E4291764212C4BE":
                          "120C424B140A6E1E4E25149D15D6ABACB868C3AC18BCEADDBB388DDA8AC42A3E";
            var v36=i==2?"651068073A2DBB8F9F124F92E08D0D9EECA9B8F4879ECF24961E5268D62D7757":
                          "2BD054AAE2ABD392180F58D07EC45976E82C70BBB1FAB7E5BDA01640C4E5A77E";
            var v451=i==2?"DE47E1F3574A7A066777298965870E045DB538B351C9A20AC014BA96718A12E5":"142124DEE82A4344079C2BD27C7C032E324A50FBE851ADDEF094A21259AFFEAC";
            var v45=i==2?"2EFF33B1562321AA1F63E9A1AFF63E5C1309E01EB4A8FD7C7BA0292C4A8D247C":"8C48949E84902E7B1BD0A8B1F32ADD1DF251E811BEBF422DCC3CD24A2C0CEBAC";
            var v441=i==2?"7E2F6A06CC6F9298D25F300CF9AE5CF40232C7540391D072FEDE4357C3CEE8D6":"3EC9CA1BAB5FB44DF7719E825AF7E9CACAA00D1AB2F5F9A1D02D56458412D19B";
            var v44=i==2?"B888209EEEA3C45C33CDABBA14BD991BC854907D2AA192E415B0199735D68638":
                          "7BA865933BF80D288CD63094E2FA783FE5381056BEEED113B79E282622F1C263";
            var v43=i==2?"6B541AD019755FE32BCE0C8E166F45165307BD2783003AED8526C8FA4EEDDED1":
                          "8250770E195A0653DA86421F1C646C65515FC10AD76A14D44604F78473435ED6";
            var v42=i==2?"9EBDF309F50FCEC1DE9D73B58260D1C080ACEEF7036A02D42CA3351FCB3BCE6C":
                          "F84757BC65F9C81EB5307E0A9D9607C726279D0F230974F3BA196025EEFA3459";
            var v41=i==2?"3F053432E471328FCCD6B9E4062EEF9DE0F1D013610BF7D90DE6D7F1F72A2FBF":
                          "4A544BD8F1F3F5DE069A31013985420DE1D8428EB8AC10170BBD1C7E49FD1230";
            var v40=i==2?"4D37F5EA079904D6F5ECB2EBCBF7098F0322E5D8FECCF13AA735E96C84821EB1":
                          "8AD05B4C6356B1D11BE59B3AEC993CC1710BCD969C6DF1EE579B9B853B49122B";
            var v39=i==2?"28FE5345383596203410D495F123497406902621C64C044A3B9BB42326A6BF24":
                          "B5BA1D3FC334B12198CBE66D2BFFBB9F708B6FAB9A8888F204B1078805D4501A";
            var v38=i==2?"60D05281D8B8060E2D13A852DF407292C4A0C2F8D078D34BA99521A696034B84":
                          "18AA5FD95DB3CCCAAC3CB2B363C904FC99E0976EAE4993606AD9CC687B6B3DE7";
            var v37=i==2?"5625F1915F6C082A8ADF61D973C88FEBAE9C6514E0610908260116E8DAA1B37A":
                          "C42D03253DF7206547359B08297EB6DA4C061F3EAD7D56A075D62D283964AF35";
            var v470=i==2?"C51443C9809D2E7AC96A63852C9E8FB5F92C3E0F323A50C9684CF1F72641B0CC":"F5FA61D4ECDC7CB7BB5C5652D416B0FFB0A383F8119A03B2461FF5402546672B";
            var v461=i==2?"9BC3E7D9B1167DC97E26DEE142FF4F28068E1BE388FC7A72DDBACCC1B190B9C2":"24E50D1C078B20FE1C457F7F1080199D768771F8EEF818E55345C84C1EBDD7F9";
            var v460=i==2?"ABD35DA108B35FCD0C3EEA6C10AB1866147DDC9A6573BF2BC115327E40B10DC7":"1D6AD4703B7F240317B67907ED49B5E38C76BD1DC868F9F2250D09BF6DDE4A95";
            var v452=i==2?"F523AC9605E24A3CEF12C47718D93D3B55AD72C1DBFD1E2C0F7F50EE85AC68CD":"8EEAB9AC7FDA8E17225846014BCF9F9C415E8E069BD64A92423D2B528680AC79";
            return digest==v470 || digest==v461 || digest==v460 || digest==v452 || digest==v451 || digest==v45 || digest==v441 || digest==v44 || digest==v43 || digest==v42 || digest==v41 || digest==v40 || digest==v39 || digest==v38 || digest==v37 || digest==v36 || digest==v35 || digest==v34 || digest==v33 || digest==v32 || digest==previousName || digest==matrices || digest==clock || digest==shoulder || digest==flat || digest==rolling || digest==paired || digest==hud || digest==draw || digest==scene || digest==scroll || digest==desktop || digest==partialBase || digest==twentieth || digest==nineteenth || digest==eighteenth || digest==seventeenth || digest==sixteenth || digest==fifteenth || digest==fourteenth || digest==thirteenth || digest==twelfth || digest==eleventh || digest==tenth || digest==ninth || digest==eighth || digest==seventh || digest==sixth || digest==expected || digest==second || digest==third || digest==fourth || digest==fifth;
        }
    }
    internal static void Change(string root, bool install) {
        if (!Valid(root)) throw new IOException("Select the game folder containing Warhammer3.exe and the data folder.");
        if (Process.GetProcessesByName("Warhammer3").Length != 0)
            throw new IOException("Close Warhammer III before changing files.");
        var work = Path.Combine(root, "BattlefieldVR");
        CheckPath(root);
        CheckPath(Path.Combine(root, "data"));
        CheckPath(work);
        foreach (string p in new [] {Log, Receipt, @"BattlefieldVR\pose.txt", @"BattlefieldVR\reply.txt"})
            CheckPath(Path.Combine(root,p));
        // Never accept arbitrary paths from a local manifest. Only these embedded files are managed.
        var change = new List<int>();
        var originals = new Dictionary<int,byte[]>();
        for (int i=0; i<Files.Length; ++i) {
            string path=Path.Combine(root, Files[i]);
            CheckPath(path);
            if (Directory.Exists(path)) throw new IOException("A folder is in the way.\n" + path);
            if (!File.Exists(path)) {
                if (install) change.Add(i);
            } else if (Same(path,i)) {
                if (!install) change.Add(i);
            } else if (install && Previous(path,i)) {
                originals.Add(i,File.ReadAllBytes(path));
                change.Add(i);
            } else if (i != 0) {
                throw new IOException("Different file found. Back it up or remove its version with the original installer first.\n" + path);
            }
        }
        bool created = install && !Directory.Exists(work);
        if (created) Directory.CreateDirectory(work);
        var changed = new Stack<int>();
        try {
            if (!install) change.Reverse();
            foreach (int i in change) {
                string path = Path.Combine(root,Files[i]);
                if (install) {
                    if (originals.ContainsKey(i) && !Previous(path,i))
                        throw new IOException("File changed during update.\n"+path);
                    var mode=originals.ContainsKey(i)?FileMode.Truncate:FileMode.CreateNew;
                    using (var f = new FileStream(path,mode,FileAccess.Write)) {
                        changed.Push(i);
                        byte[] data = Data(i);
                        f.Write(data,0,data.Length);
                    }
                    if (!Same(path,i)) throw new IOException("Verification failed.\n" + path);
                } else {
                    if (!Same(path,i)) throw new IOException("File changed.\n" + path);
                    File.Delete(path);
                    changed.Push(i);
                }
            }
            string receipt=Path.Combine(root,Receipt);
            if (install) File.WriteAllLines(receipt,Enumerable.Range(0,Files.Length)
                .Where(i=>Same(Path.Combine(root,Files[i]),i)).Select(i=>i+" "+Digest(Data(i))));
            else File.Delete(receipt);
            if (!install && Directory.Exists(work) && !Directory.EnumerateFileSystemEntries(work).Any())
                Directory.Delete(work);
        } catch (Exception ex) {
            var errors = new List<string>();
            foreach (int i in changed) {
                string path = Path.Combine(root,Files[i]);
                try {
                    if (originals.ContainsKey(i)) File.WriteAllBytes(path,originals[i]);
                    else if (install) File.Delete(path);
                    else using (var file=new FileStream(path,FileMode.CreateNew,FileAccess.Write)) {
                        byte[] data=Data(i);
                        file.Write(data,0,data.Length);
                    }
                } catch (Exception e) {errors.Add(e.Message);}
            }
            if (created && Directory.Exists(work) && !Directory.EnumerateFileSystemEntries(work).Any())
                Directory.Delete(work);
            if (errors.Count>0) throw new IOException(ex.Message + "\nCheck files manually.\n" + String.Join("\n", errors));
            throw;
        }
    }
}
