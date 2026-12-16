// OpenJamboree: with no arguments on Windows, the start screen (LauncherForm.cs); "--play" starts the game straight
// away when it is built. With other arguments, the command line the setup step uses on every system:
//   OpenJamboree info    --keys prod.keys [--title-keys title.keys] <package>...
//       prints "meta <title id> <version> <Application|Patch|...> <package>" for every game and update inside, then
//       "version <title id> <title version> <display version>" and
//       "code <title id> <title version> <sha256 of exefs/main> <build id>" for each game and update
//   OpenJamboree extract --keys prod.keys [--title-keys title.keys] --title <id> --out <folder> <package>...
//       unpacks exefs/ and romfs/ (the newest update applied, or none with --base-only) and prints
//       "progress <0..1> <text>" lines
//   OpenJamboree prepare --game=<.nsp/.xci or folder> [--keys=prod.keys] [--data=<folder>]
//       builds the game: runs launcher/prepare.py with the release's Python (the Recomp Launcher's setup step)
//   OpenJamboree update [--undo]   (Windows, a release package outside the Recomp Launcher)
//       installs the latest release in place (Updater.cs), or goes back to the one the last update replaced
// Exit codes: 0 ok, 1 failed, 2 usage, 3 the keys can't open the package, 4 the game isn't in the packages.
using System.Globalization;

namespace OpenJamboree;

public static class Program
{
#if SETUP_GUI
    [System.Runtime.InteropServices.DllImport("kernel32.dll")] static extern bool AttachConsole(int pid);
#endif
    static void Say(string m) { Console.Out.WriteLine(m); Console.Out.Flush(); }

    [STAThread]
    public static int Main(string[] args)
    {
        // the copy launcher/build_launcher.ps1 renamed aside while it was running
        try { var old = Path.Combine(AppContext.BaseDirectory, "OpenJamboree.old.exe"); if (File.Exists(old)) File.Delete(old); } catch { }
#if SETUP_GUI
        // a window program: from a terminal, print to it (the Recomp Launcher reads our output through pipes anyway)
        if (args.Length > 0 && !Console.IsOutputRedirected && AttachConsole(-1)) {
            var o = new StreamWriter(Console.OpenStandardOutput()) { AutoFlush = true };
            Console.SetOut(o); Console.SetError(o); Console.WriteLine();
        }
        if (Environment.GetEnvironmentVariable("OPENJAMBOREE_SHOT") is { Length: > 0 } shot) { LauncherForm.Shot(shot); return 0; }
        Updater.CleanUp();   // what an update or Undo moved aside while the last start screen was running
        if (args.Length > 0 && args[0] == "update") {
            try { return Updater.Cli(args, Say); }
            catch (Exception e) { Say("The update failed: " + e.Message + " Nothing was changed."); return 1; }
        }
        if (args.Length > 0 && args[0] == "--play" && Paths.Built != null && !Paths.Stale) {   // straight into the game, no start screen
            if (Paths.NeedsVulkanShaders(args.Skip(1))) {
                int result = Prepare.Run(new[] { "--data=" + Paths.Data, "--prepare-vulkan-preview" }, Say);
                if (result != 0) {
                    Say("Retry Play to finish preparing Vulkan shaders, or select OpenGL in Settings.");
                    return result;
                }
            }
            var psi = new System.Diagnostics.ProcessStartInfo(Paths.GameExe) { WorkingDirectory = Paths.GameDir, UseShellExecute = false };
            foreach (var a in args.Skip(1)) psi.ArgumentList.Add(a);   // the player's launch options (--key=value overrides)
            var game = System.Diagnostics.Process.Start(psi);
            // the Recomp Launcher times the session, backs saves up and reads the exit code when the program it
            // started ends, so stay until the game closes
            if (Environment.GetEnvironmentVariable("RECOMPLAUNCHER") == "1" && game != null) { game.WaitForExit(); return game.ExitCode; }
            return 0;
        }
        if (args.Length == 0 || args[0] == "--play" || args[0] == "--setup") {
            System.Windows.Forms.Application.EnableVisualStyles();
            System.Windows.Forms.Application.SetHighDpiMode(System.Windows.Forms.HighDpiMode.PerMonitorV2);
            System.Windows.Forms.Application.Run(new LauncherForm(args));
            return 0;
        }
#endif
        try { return Cli(args); }
        catch (SetupError e) { Say(e.Message); return e.Code; }
        catch (Exception e) { Say("Setup failed: " + e.Message); return 1; }
    }

    static int Cli(string[] args)
    {
        if (args.Length == 0) { Usage(); return 2; }
        if (args[0] == "prepare") return Prepare.Run(args.Skip(1), Say);
        string cmd = args[0], keys = null, titleKeys = null, outDir = null, title = null;
        bool baseOnly = false; uint? patchVersion = null;
        var files = new List<string>();
        for (int i = 1; i < args.Length; i++) {
            string a = args[i];
            string Val() { int eq = a.IndexOf('='); if (eq > 0) return a[(eq + 1)..]; if (i + 1 >= args.Length) throw new SetupError("missing value for " + a, 2); return args[++i]; }
            if (a == "--base-only") baseOnly = true;
            else if (a.StartsWith("--patch-version")) patchVersion = uint.Parse(Val(), CultureInfo.InvariantCulture);
            else if (a.StartsWith("--keys")) keys = Val();
            else if (a.StartsWith("--title-keys")) titleKeys = Val();
            else if (a.StartsWith("--out")) outDir = Val();
            else if (a.StartsWith("--title")) title = Val();
            else files.Add(a);
        }
        if (files.Count == 0) { Usage(); return 2; }
        foreach (var f in files) if (!File.Exists(f)) throw new SetupError("The file is missing: " + f);
        var ks = Dump.LoadKeys(keys, titleKeys);
        var metas = new List<Meta>();
        foreach (var f in files) metas.AddRange(Dump.ReadMetas(ks, f));
        foreach (var m in metas) Say($"meta {m.TitleId:x16} {m.Version} {m.Type} {Path.GetFileName(m.Package)}");
        if (cmd == "info") {
            // what setup checks before unpacking 5 GB: the version the game shows and its code
            foreach (var m in metas.Where(m => m.Type is LibHac.Ncm.ContentMetaType.Application or LibHac.Ncm.ContentMetaType.Patch)) {
                if (Dump.DisplayVersion(Dump.ReadNacp(ks, m)) is { } v) Say($"version {m.TitleId:x16} {m.Version} {v}");
                if (Dump.MainCode(ks, m) is { } c) Say($"code {m.TitleId:x16} {m.Version} {c.sha256} {c.buildId}");
            }
            return 0;
        }
        if (cmd != "extract" || outDir == null || title == null) { Usage(); return 2; }

        ulong tid = ulong.Parse(title, NumberStyles.HexNumber);
        var (app, patch) = Dump.Pick(metas, tid);
        if (baseOnly) patch = null;
        // a given update (setup picks the one whose code it supports, not always the newest)
        if (patchVersion is { } pv) {
            patch = metas.FirstOrDefault(m => m.Type == LibHac.Ncm.ContentMetaType.Patch && m.TitleId == (tid | 0x800) && m.Version == pv);
            if (patch == null) throw new SetupError($"The update with version {pv} isn't in the files you picked.", 4);
        }
        if (app == null) throw new SetupError($"The base game ({tid:x16}) isn't in the files you picked.", 4);
        Say("game: " + app.Display + (patch != null ? ", update: " + patch.Display : ", no update"));
        Directory.CreateDirectory(outDir);
        Dump.Extract(ks, app, patch, Path.GetFullPath(outDir), (f, text) => Say(string.Format(CultureInfo.InvariantCulture, "progress {0:0.000} {1}", f, text)));
        Say("done");
        return 0;
    }

    static void Usage() =>
        Say("usage: OpenJamboree info --keys prod.keys [--title-keys title.keys] <package>...\n" +
            "       OpenJamboree prepare --game=<.nsp/.xci or folder> [--keys=prod.keys] [--data=<folder>]\n" +
            "       OpenJamboree extract --keys prod.keys [--title-keys title.keys] --title <id> [--base-only] --out <folder> <package>...");
}
