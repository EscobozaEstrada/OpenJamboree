// Where the start screen finds everything. The release folder (the project folder in a source checkout) holds
// OpenJamboree.exe; everything made for the player goes in recompdata/ beside it (the Recomp Launcher's {data}).
using System.Text.Json;
using System.Text.Json.Serialization;

namespace OpenJamboree;

public static class Paths
{
    public const string Repo = "ZabianGaming/OpenJamboree";
    public const string Game = "Jamboree";           // the built game: recompdata/game/Jamboree.exe

    public static string Home => Prepare.Home;
    public static string Data => Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA") is { Length: > 0 } d ? d : Path.Combine(Home, "recompdata");
    public static string GameDir => Path.Combine(Data, "game");
    public static string GameExe => Path.Combine(GameDir, Game + ".exe");
    public static string Ini => Path.Combine(GameDir, Game + ".ini");
    public static string Saves => Path.Combine(GameDir, Game + "_data", "save");
    public static string Log => Path.Combine(GameDir, Game + ".log");
    public static string Marker => Path.Combine(GameDir, "openjamboree_build.json");
    public static string Backups => Path.Combine(Data, "backups");
    static string StateFile => Path.Combine(Data, "launcher.json");

    public static string Version
    {
        get {
            try { var v = File.ReadAllText(Path.Combine(Home, "VERSION.txt")).Trim(); if (v.Length > 0) return v; } catch { }
            return "dev";
        }
    }

    public static bool IsVulkanPreview => Updater.PreviewVersion(Version) != null;

    public static bool NeedsVulkanShaders(IEnumerable<string> launchOptions)
    {
        if (!IsVulkanPreview) return false;
        const string prefix = "--renderer=";
        var renderer = launchOptions.LastOrDefault(a => a.StartsWith(prefix, StringComparison.Ordinal));
        if ((renderer == null ? OpenJamboree.Ini.Get("renderer", "opengl") : renderer[prefix.Length..]) != "vulkan") return false;
        var vk = Path.Combine(GameDir, Game + "_nvn", "cache", "vk");
        try {
            var receipt = File.ReadAllLines(Path.Combine(vk, "preview-setup.txt"));
            var chain = File.ReadAllText(Path.Combine(vk, "CHAIN")).Trim();
            return receipt.Length != 2 || receipt[0] != Version || chain.Length == 0 || receipt[1] != chain;
        } catch (IOException) { return true; }
          catch (UnauthorizedAccessException) { return true; }
    }

    /// <summary>The finished build: its game version and what it was built from, or null when not set up.</summary>
    public static (string version, string source)? Built
    {
        get {
            if (!File.Exists(Marker) || !File.Exists(GameExe)) return null;
            try {
                var j = JsonDocument.Parse(File.ReadAllText(Marker)).RootElement;
                string ver = j.TryGetProperty("version", out var v) ? v.GetString() : "?";
                string src = "";
                if (j.TryGetProperty("source", out var s)) {
                    if (s.TryGetProperty("folder", out var f)) src = f.GetString();
                    else if (s.TryGetProperty("package", out var p) && p.ValueKind == JsonValueKind.Array) src = p[0].GetString();
                    else src = "the copy kept from the last setup";
                }
                return (ver, src);
            } catch { return ("?", ""); }
        }
    }

    /// <summary>True when the game was built by another release (one unzipped over this folder since, or a build from
    /// before releases were recorded): the setup step must run again before playing, to put in the new runtime or
    /// recompile from the kept copy. The Recomp Launcher runs it after every update by itself.</summary>
    public static bool Stale
    {
        get {
            if (Built == null) return false;
            try {
                var j = JsonDocument.Parse(File.ReadAllText(Marker)).RootElement;
                return !(j.TryGetProperty("release", out var r) && r.GetString() == Version);
            } catch { return true; }
        }
    }

    /// <summary>The start screen's own choices (picked files, answered cards), in recompdata/launcher.json.</summary>
    public static Dictionary<string, string> LoadState()
    {
        try { if (File.Exists(StateFile)) return JsonSerializer.Deserialize(File.ReadAllText(StateFile), StateJson.Default.DictionaryStringString) ?? new(); } catch { }
        return new();
    }

    public static void SaveState(Dictionary<string, string> s)
    {
        try { Directory.CreateDirectory(Data); File.WriteAllText(StateFile, JsonSerializer.Serialize(s, StateJson.Default.DictionaryStringString)); } catch { }
    }
}

// the state file's JSON, made at build time: the trimmed release has no reflection-based serializer
[JsonSourceGenerationOptions(WriteIndented = true)]
[JsonSerializable(typeof(Dictionary<string, string>))]
internal partial class StateJson : JsonSerializerContext { }
