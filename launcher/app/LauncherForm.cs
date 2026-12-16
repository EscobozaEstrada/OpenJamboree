// The start screen (Windows): OpenJamboree.exe without arguments. Laid out like mkw-recomp's launcher: the port's
// mark and title, Play, the controller, Settings, Game files, Tools and Quit on the left; an update offered at the upper
// right; the game files' state at the lower left; the project link, version and keys at the lower right.
// Drawn by itself (GDI+), so the mouse, the keyboard (arrows, Enter, Esc, Q/E) and an XInput controller (D-pad,
// A, B, LB/RB) all work the same. Game files runs launcher/prepare.py, the same build as the Recomp Launcher's.
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO.Compression;
using System.Text.Json;
using System.Windows.Forms;

namespace OpenJamboree;

public sealed class LauncherForm : Form
{
    enum Page { Main, Files, Settings, Tools }

    sealed class W { public RectangleF R; public string Id; public Action Ok; public Action<int> Change; public float Split; }

    sealed record Opt(string Section, string Key, string Name, string Help, string Def, (string v, string label)[] Values);

    Page page = Page.Main;
    readonly List<W> ws = new();
    string focus;
    bool keyMode;
    float s = 1, Wd = 1280;
    const float H = 720;
    Bitmap backdrop;
    readonly Pad pad = new();
    int padCount = -1;
    readonly System.Windows.Forms.Timer timer = new() { Interval = 16 };
    readonly Dictionary<string, string> state;
    FormWindowState savedState = FormWindowState.Normal;

    // update offered at the upper right, installed in place by Updater.cs
    string updTag, updUrl, updMsg;
    long updSize;
    bool updDismissed, updChecking;
    Release updRel;
    bool updating;           // downloading or installing: the window waits for it
    string updStatus;        // the card's second line while updating, or why the update failed
    bool updFailed;

    // Game files
    string pickGame, pickKeys, foundGame;
    string pickUpdate = "";   // the game's 1.1.0 update (.nsp), for a base game older than 1.1.0
    bool PickHasUpdate => pickUpdate.Length > 0 && File.Exists(pickUpdate);
    Process running;
    bool cancelled, showLog;
    double prog;
    string progText;
    Color progColor = Ui.Text2;
    readonly List<string> log = new();
    readonly List<string> lastLines = new();

    // Settings and Tools
    int tab;
    string toolMsg;
    Color toolColor = Ui.Text2;

    public LauncherForm(string[] args)
    {
        Text = "OpenJamboree";
        Icon = Ui.AppIcon() ?? Icon;
        SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
        BackColor = Ui.Bg;
        KeyPreview = true;
        StartPosition = FormStartPosition.CenterScreen;
        float k = DeviceDpi / 96f;
        var area = Screen.FromPoint(Cursor.Position).WorkingArea;
        int cw = Math.Min((int)(1280 * k), (int)(area.Width * 0.9)), ch = Math.Min((int)(720 * k), (int)(area.Height * 0.9));
        ClientSize = new Size(Math.Min(cw, ch * 16 / 9), Math.Min(ch, cw * 9 / 16));
        MinimumSize = new Size((int)(860 * k), (int)(540 * k));

        state = Paths.LoadState();
        pickGame = state.GetValueOrDefault("game", "");
        pickKeys = state.GetValueOrDefault("keys", "");
        pickUpdate = state.GetValueOrDefault("update", "");
        if (pickKeys.Length == 0 || !File.Exists(pickKeys)) pickKeys = FindKeys() ?? pickKeys;
        if (pickGame.Length == 0) Task.Run(FindGame);

        timer.Tick += (_, _) => Tick();
        timer.Start();
        if (Paths.Version != "dev" && !RecompLauncher && state.GetValueOrDefault("update_check", "1") != "0")
            _ = CheckUpdates(false);
        if (Paths.Built == null && (pickGame.Length > 0 || args.Contains("--setup"))) page = Page.Main;
        if (args.Contains("--play") && Paths.Stale) Shown += (_, _) => Play();   // updated since the build: catch up, then play
        FormClosing += (_, e) => {
            if (updating) {
                MessageBox.Show(this, "An update is being installed. Wait a moment for it to finish.", "OpenJamboree", MessageBoxButtons.OK, MessageBoxIcon.Information);
                e.Cancel = true; return;
            }
            if (running != null && !running.HasExited) {
                if (MessageBox.Show(this, "The build is still running. Stop it and quit?", "OpenJamboree", MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes) { e.Cancel = true; return; }
                Kill();
            }
            SaveState();
        };
    }

    /// <summary>Test: draws a page into a PNG without showing a window (OPENJAMBOREE_SHOT=<file.png>[:main|files|settings|tools[:tab]]).</summary>
    public static void Shot(string spec)
    {
        var parts = spec.Split('|');
        string file = parts[0];
        using var f = new LauncherForm(Array.Empty<string>());
        f.timer.Stop();
        f.ClientSize = new Size(1280, 720);
        if (parts.Length > 1) f.page = Enum.Parse<Page>(parts[1], true);
        if (parts.Length > 2) f.tab = int.Parse(parts[2]);
        if (parts.Length > 3) { f.focus = parts[3]; f.keyMode = true; }
        using var bmp = new Bitmap(1280, 720);
        using (var g = Graphics.FromImage(bmp)) {
            var r = new Rectangle(0, 0, 1280, 720);
            f.OnPaint(new PaintEventArgs(g, r));          // first pass lays out the widgets and the focus
            g.Clear(Ui.Bg); f.OnPaint(new PaintEventArgs(g, r));
        }
        bmp.Save(file, System.Drawing.Imaging.ImageFormat.Png);
    }

    // ---------------------------------------------------------------- input

    void Tick()
    {
        var n = pad.Poll();
        if (pad.Connected != padCount) { padCount = pad.Connected; Invalidate(); }
        if (n != Nav.None && ContainsFocus) { keyMode = true; Navigate(n); }
    }

    protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
    {
        if (keyData == Keys.F11) { ToggleFullscreen(); return true; }
        Nav n = keyData switch {
            Keys.Up or Keys.W => Nav.Up, Keys.Down or Keys.S => Nav.Down, Keys.Left or Keys.A => Nav.Left, Keys.Right or Keys.D => Nav.Right,
            Keys.Enter or Keys.Space => Nav.Ok, Keys.Escape or Keys.Back => Nav.Back,
            Keys.Q or (Keys.Tab | Keys.Shift) => Nav.PrevTab, Keys.E or Keys.Tab => Nav.NextTab, _ => Nav.None,
        };
        if (n == Nav.None) return base.ProcessCmdKey(ref msg, keyData);
        keyMode = true; Navigate(n);
        return true;
    }

    void Navigate(Nav n)
    {
        int i = ws.FindIndex(w => w.Id == focus);
        var cur = i >= 0 ? ws[i] : null;
        switch (n) {
            case Nav.Up: if (i > 0) focus = ws[i - 1].Id; else if (ws.Count > 0) focus = ws[0].Id; break;
            case Nav.Down: if (i >= 0 && i < ws.Count - 1) focus = ws[i + 1].Id; else if (i < 0 && ws.Count > 0) focus = ws[0].Id; break;
            case Nav.Left: case Nav.Right:
                if (cur?.Change != null) cur.Change(n == Nav.Left ? -1 : 1);
                else if (cur != null) {   // side by side buttons: move along the row
                    int j = n == Nav.Left ? i - 1 : i + 1;
                    if (j >= 0 && j < ws.Count && Math.Abs(ws[j].R.Y - cur.R.Y) < 4) focus = ws[j].Id;
                }
                break;
            case Nav.Ok: cur?.Ok?.Invoke(); break;
            case Nav.Back: if (page != Page.Main) Go(Page.Main, page switch { Page.Files => "files", Page.Settings => "settings", _ => "tools" }); break;
            case Nav.PrevTab: case Nav.NextTab:
                if (page == Page.Settings) { tab = (tab + (n == Nav.NextTab ? 1 : 2)) % 3; focus = "opt:" + Tabs[tab][0].Key; }
                break;
        }
        Invalidate();
    }

    W Hit(Point p) { var q = new PointF(p.X / s, p.Y / s); return ws.LastOrDefault(w => w.R.Contains(q)); }

    protected override void OnMouseMove(MouseEventArgs e)
    {
        base.OnMouseMove(e);
        var w = Hit(e.Location);
        Cursor = w != null ? Cursors.Hand : Cursors.Default;
        if (w != null && (w.Id != focus || keyMode)) { focus = w.Id; keyMode = false; Invalidate(); }
    }

    protected override void OnMouseDown(MouseEventArgs e)
    {
        base.OnMouseDown(e);
        if (e.Button != MouseButtons.Left) { if (e.Button == MouseButtons.XButton1) Navigate(Nav.Back); return; }
        var w = Hit(e.Location);
        if (w == null) return;
        focus = w.Id; keyMode = false;
        if (w.Change != null) w.Change(e.X / s < w.Split ? -1 : 1);
        else w.Ok?.Invoke();
        Invalidate();
    }

    void Go(Page p, string focusId = null) { page = p; focus = focusId; Invalidate(); }

    void ToggleFullscreen()
    {
        if (FormBorderStyle == FormBorderStyle.None) { FormBorderStyle = FormBorderStyle.Sizable; WindowState = savedState; }
        else { savedState = WindowState; FormBorderStyle = FormBorderStyle.None; WindowState = FormWindowState.Normal; WindowState = FormWindowState.Maximized; }
    }

    // ---------------------------------------------------------------- drawing helpers (design units: 720 high)

    W Add(string id, RectangleF r, Action ok, Action<int> change = null, float split = 0)
    {
        var w = new W { Id = id, R = r, Ok = ok, Change = change, Split = split };
        ws.Add(w);
        return w;
    }

    bool Foc(string id) => focus == id;

    void Button(Graphics g, string id, RectangleF r, string text, bool primary, Action ok, bool enabled = true, float size = 15)
    {
        bool f = enabled && Foc(id);
        var fill = !enabled ? Ui.Card : primary ? (f ? Ui.AccentHi : Ui.Accent) : (f ? Ui.CardHi : Ui.Card);
        Ui.Fill(g, r, fill, 7);
        if (!primary) Ui.Stroke(g, r, f ? Ui.Accent : Ui.Edge, 7, 1);
        Ui.TextIn(g, text, Ui.F(size, primary), enabled ? Ui.Text : Ui.Text3, r, StringAlignment.Center);
        if (enabled) Add(id, r, ok);
    }

    void Link(Graphics g, string id, float x, float y, string text, Action ok, float size = 14, Color? color = null, bool right = false)
    {
        var f = Ui.F(size);
        float w = Ui.Width(g, text, f) + 2;
        var r = new RectangleF(right ? x - w : x, y, w, size * 1.5f);
        Ui.TextIn(g, text, f, Foc(id) ? Ui.Focus : color ?? Ui.AccentHi, r, StringAlignment.Near, StringAlignment.Center, false);
        if (Foc(id)) using (var p = new Pen(Ui.Focus, 1)) g.DrawLine(p, r.X, r.Bottom - 1, r.Right - 2, r.Bottom - 1);
        Add(id, RectangleF.Inflate(r, 4, 2), ok);
    }

    void Header(Graphics g, string title, string sub)
    {
        Link(g, "back", 64, 40, "‹  Back", () => Navigate(Nav.Back), 15, Ui.Text2);
        Ui.Text_(g, title, Ui.F(32, true), Ui.Text, 62, 74);
        if (sub != null) Ui.Text_(g, sub, Ui.F(15), Ui.Text2, 65, 122);
    }

    // ---------------------------------------------------------------- paint

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Ui.Setup(g);
        s = Math.Max(0.5f, ClientSize.Height / H);
        Wd = ClientSize.Width / s;
        if (backdrop == null || backdrop.Width != ClientSize.Width || backdrop.Height != ClientSize.Height) { backdrop?.Dispose(); backdrop = Ui.Backdrop(ClientSize.Width, ClientSize.Height); }
        g.DrawImageUnscaled(backdrop, 0, 0);
        if (page != Page.Main) using (var dim = new SolidBrush(Color.FromArgb(215, Ui.Bg))) g.FillRectangle(dim, ClientRectangle);
        g.ScaleTransform(s, s);
        ws.Clear();
        switch (page) {
            case Page.Main: PaintMain(g); break;
            case Page.Files: PaintFiles(g); break;
            case Page.Settings: PaintSettings(g); break;
            case Page.Tools: PaintTools(g); break;
        }
        if (ws.Count > 0 && (focus == null || !ws.Any(w => w.Id == focus))) {
            string want = page switch {
                Page.Main => "play",
                Page.Files => ws.Any(w => w.Id == "setup") && Paths.Built == null && (PickIsFolder || PickIsFile) ? "setup" : "gamefile",
                Page.Settings => "opt:" + Tabs[tab][0].Key,
                _ => ws.FirstOrDefault(w => w.Id != "back")?.Id,
            };
            focus = ws.Any(w => w.Id == want) ? want : ws[0].Id;
        }
        if (keyMode && ws.FirstOrDefault(w => w.Id == focus) is { } fw) Ui.Stroke(g, RectangleF.Inflate(fw.R, 4, 4), Ui.Focus, 10, 2);
    }

    void PaintMain(Graphics g)
    {
        const float x = 64;
        var built = Paths.Built;
        Ui.Logo(g, new RectangleF(x, 150, 66, 66));
        Ui.Text_(g, "OpenJamboree", Ui.F(36, true), Ui.Text, x + 80, 148);
        Ui.Text_(g, "Super Mario Party Jamboree · static recompilation for PC", Ui.F(15), Ui.Text2, x + 83, 196);

        Button(g, "play", new RectangleF(x, 248, 300, 60), built != null ? "▶   Play" : "Set up the game", true, Play, true, 22);

        var cr = new RectangleF(x, 318, 300, 38);
        Ui.Fill(g, cr, Color.FromArgb(200, Ui.Card), 6); Ui.Stroke(g, cr, Ui.Edge, 6, 1);
        bool pc = pad.Connected > 0;
        Ui.Dot(g, cr.X + 14, cr.Y + cr.Height / 2, 4, pc ? Ui.Good : Ui.Text3);
        string pt = pc ? (pad.Connected > 1 ? $"Controllers: {pad.Connected} connected" : "Controller: connected") + (pad.BatteryLevel >= 0 ? $" · battery {new[] { "empty", "low", "half", "full" }[pad.BatteryLevel]}" : "")
                       : "No controller connected";
        Ui.TextIn(g, pt, Ui.F(14), Ui.Text2, new RectangleF(cr.X + 26, cr.Y, cr.Width - 110, cr.Height));
        Link(g, "configure", cr.Right - 12, cr.Y + 8, "Configure", () => { tab = 2; Go(Page.Settings, "opt:" + Tabs[2][0].Key); }, 14, null, true);

        float y = 378;
        foreach (var (id, label, p) in new[] { ("settings", "Settings", Page.Settings), ("files", "Game files", Page.Files), ("tools", "Tools", Page.Tools) }) {
            MenuItem(g, id, label, y, () => Go(p)); y += 46;
        }
        MenuItem(g, "quit", "Quit", y + 18, Close);

        if (built != null && state.GetValueOrDefault("shortcut_asked") != "1") {
            var r = new RectangleF(x, 592, 300, 78);   // below Quit (which ends at 574) with a gap
            Ui.Fill(g, r, Color.FromArgb(230, Ui.Card), 8); Ui.Stroke(g, r, Ui.Edge, 8, 1);
            Ui.Text_(g, "Start the game from your desktop", Ui.F(15, true), Ui.Text, r.X + 14, r.Y + 10);
            Button(g, "shortcut", new RectangleF(r.X + 14, r.Y + 38, 140, 30), "Create shortcut", false, () => { CreateShortcut(); state["shortcut_asked"] = "1"; SaveState(); }, true, 14);
            Button(g, "notnow", new RectangleF(r.X + 162, r.Y + 38, 90, 30), "Not now", false, () => { state["shortcut_asked"] = "1"; SaveState(); Invalidate(); }, true, 14);
        }

        // lower left: the game files
        string st = built != null ? $"Game files ready (game code {built.Value.version})  ›" : running != null ? $"Setting up: {progText ?? "starting"}  ›" : "Game files not set up yet  ›";
        Ui.Dot(g, x + 5, H - 24, 4, built != null ? Ui.Good : running != null ? Ui.Accent : Ui.Warn);
        Link(g, "status", x + 16, H - 35, st, () => Go(Page.Files), 14, Ui.Text2);

        // upper right: an update
        if (updTag != null && !updDismissed) {
            var r = new RectangleF(Wd - 344, 56, 310, 104);
            Ui.Fill(g, r, Color.FromArgb(235, Ui.Bg2), 8); Ui.Stroke(g, r, Ui.Accent, 8, 1.5f);
            Ui.Text_(g, "Update available: " + updTag, Ui.F(15, true), Ui.Text, r.X + 14, r.Y + 12);
            string line = updStatus ?? $"You have {Paths.Version}" + (updSize > 0 ? $" · {updSize / 1048576} MB to download" : "");
            Ui.TextIn(g, line, Ui.F(13.5f), updFailed ? Ui.Bad : Ui.Text2, new RectangleF(r.X + 14, r.Y + 36, r.Width - 28, 20), StringAlignment.Near, StringAlignment.Near);
            if (!updating) {
                Button(g, "update", new RectangleF(r.X + 14, r.Y + 62, 90, 30), updFailed ? "Try again" : "Update", true, InstallUpdate, true, 14);
                Button(g, "whatsnew", new RectangleF(r.X + 112, r.Y + 62, 110, 30), "What's new", false, () => Open(updUrl), true, 14);
            }
        }

        // lower right: the project, the credit for this screen's design, the version and the keys
        float rx = Wd - 34;
        Link(g, "github", rx, H - 92, "github.com/" + Paths.Repo, () => Open("https://github.com/" + Paths.Repo), 14, Ui.Text, true);
        Link(g, "credit", rx, H - 68, "Start screen based on mkw-recomp's launcher by adriadam10", () => Open("https://github.com/adriadam10/mkw-recomp"), 13.5f, Ui.Text3, true);
        RightText(g, $"OpenJamboree {Paths.Version} · Enter or A: select · Esc or B: back · F11: fullscreen", rx, H - 42);
    }

    void RightText(Graphics g, string t, float rx, float y)
    {
        var f = Ui.F(13.5f);
        Ui.Text_(g, t, f, Ui.Text3, rx - Ui.Width(g, t, f), y);
    }

    void MenuItem(Graphics g, string id, string label, float y, Action ok)
    {
        var r = new RectangleF(64, y, 300, 40);
        if (Foc(id)) Ui.Fill(g, r, Color.FromArgb(150, Ui.CardHi), 7);
        Ui.TextIn(g, label, Ui.F(18), Foc(id) ? Ui.Text : Color.FromArgb(0xD6, 0xD9, 0xE6), new RectangleF(r.X + 16, r.Y, r.Width - 20, r.Height));
        Add(id, r, ok);
    }

    // ---------------------------------------------------------------- Game files

    bool PickIsFolder => pickGame.Length > 0 && Directory.Exists(pickGame);
    bool PickIsFile => pickGame.Length > 0 && File.Exists(pickGame);
    bool Busy { get; set; }
    bool playAfter, preparingShaders;

    void PaintFiles(Graphics g)
    {
        Header(g, "Game files", "Build Super Mario Party Jamboree from your own copy. Your game and keys stay on this PC.");
        float x = 64, cw = Math.Min(Wd - 128, 880);
        var built = Paths.Built;

        var sr = new RectangleF(x, 158, cw, 58);
        Ui.Fill(g, sr, Ui.Card, 8); Ui.Stroke(g, sr, Ui.Edge, 8, 1);
        Ui.Dot(g, sr.X + 18, sr.Y + 29, 5, built != null ? Ui.Good : Ui.Warn);
        string st = built != null ? $"Ready to play · game code {built.Value.version} · built from {built.Value.source}"
                                  : "Not set up yet · the first build takes 10 to 30 minutes and about 15 GB of space";
        Ui.TextIn(g, st, Ui.F(15), Ui.Text, new RectangleF(sr.X + 34, sr.Y, sr.Width - 48, sr.Height));

        // 1. the game
        Ui.Text_(g, "1   Your game", Ui.F(18, true), Ui.Text, x, 240);
        Ui.Text_(g, ".nsp or .xci of the base game, or a folder with exefs and romfs", Ui.F(14), Ui.Text2, x + 30, 268);
        PathBox(g, new RectangleF(x, 296, cw - 300, 40), pickGame, "Nothing picked yet");
        Button(g, "gamefile", new RectangleF(x + cw - 290, 296, 140, 40), "Choose file…", false, () => PickFile(true), !Busy, 14);
        Button(g, "gamefolder", new RectangleF(x + cw - 140, 296, 140, 40), "Choose folder…", false, PickFolder, !Busy, 14);
        if (pickGame.Length == 0 && foundGame != null) {
            Ui.Text_(g, "Found on this PC: " + Path.GetFileName(foundGame), Ui.F(14), Ui.Text2, x + 30, 346);
            Link(g, "usefound", x + 40 + Ui.Width(g, "Found on this PC: " + Path.GetFileName(foundGame), Ui.F(14)), 344, "Use it", () => { pickGame = foundGame; SaveState(); Invalidate(); }, 14);
        } else if (PickIsFile) {
            // a base game older than 1.1.0 (the launch build) needs the 1.1.0 update: setup checks which one it is
            string ut = PickHasUpdate ? "Update: " + Path.GetFileName(pickUpdate) : "Game version 1.0.0? Add its 1.1.0 update too.";
            Ui.Text_(g, ut, Ui.F(14), Ui.Text2, x + 30, 346);
            float lx = x + 40 + Ui.Width(g, ut, Ui.F(14));
            if (PickHasUpdate) Link(g, "noupdate", lx, 344, "Remove", () => { pickUpdate = ""; progText = null; SaveState(); Invalidate(); }, 14);
            else Link(g, "addupdate", lx, 344, "Add the 1.1.0 update…", PickUpdate, 14);
        }

        // 2. the keys
        Ui.Text_(g, "2   Your prod.keys", Ui.F(18, true), Ui.Text, x, 378);
        string kh = PickIsFolder ? "Not needed for an unpacked folder." : "From your own Switch. title.keys beside it is used too.";
        bool keysBad = !PickIsFolder && pickKeys.Length > 0 && !File.Exists(pickKeys);
        Ui.Text_(g, keysBad ? "That file doesn't exist." : kh, Ui.F(14), keysBad ? Ui.Bad : Ui.Text2, x + 30, 406);
        PathBox(g, new RectangleF(x, 434, cw - 150, 40), PickIsFolder ? "" : pickKeys, PickIsFolder ? "Not needed" : "Nothing picked yet");
        Button(g, "keysfile", new RectangleF(x + cw - 140, 434, 140, 40), "Choose file…", false, () => PickFile(false), !Busy && !PickIsFolder, 14);

        // 3. build
        bool ready = (PickIsFolder || (PickIsFile && File.Exists(pickKeys))) || (built != null && pickGame.Length == 0);
        Button(g, "setup", new RectangleF(x, 504, 210, 50), Busy ? "Cancel" : built != null ? "Build again" : "Set up", !Busy, StartOrCancel, Busy || ready, 17);
        var tr = new RectangleF(x + 230, 506, cw - 230, 24);
        string pt = Busy ? progText ?? "Starting…" : progText ?? (ready ? (built != null ? "Builds again from your copy." : "Ready to set up.") : "Pick your game" + (PickIsFile ? " and your prod.keys." : "."));
        Ui.TextIn(g, pt, Ui.F(15), Busy ? Ui.Text : progColor, tr);
        var bar = new RectangleF(x + 230, 538, cw - 230, 6);
        Ui.Fill(g, bar, Ui.Card, 3);
        if (prog > 0) Ui.Fill(g, new RectangleF(bar.X, bar.Y, (float)(bar.Width * Math.Clamp(prog, 0, 1)), bar.Height), Ui.Accent, 3);

        Link(g, "details", x, 568, showLog ? "Hide details" : "Show details", () => { showLog = !showLog; Invalidate(); }, 14, Ui.Text2);
        if (showLog) {
            var lr = new RectangleF(x, 596, cw, H - 596 - 24);
            Ui.Fill(g, lr, Ui.Bg2, 6); Ui.Stroke(g, lr, Ui.Edge, 6, 1);
            var f = Ui.Mono(12.5f);
            int n = Math.Max(1, (int)((lr.Height - 12) / 17));
            List<string> lines;
            lock (log) lines = log.Skip(Math.Max(0, log.Count - n)).ToList();
            float ly = lr.Y + 6;
            foreach (var l in lines) { Ui.TextIn(g, l, f, Ui.Text2, new RectangleF(lr.X + 10, ly, lr.Width - 20, 17)); ly += 17; }
        }
    }

    void PathBox(Graphics g, RectangleF r, string path, string empty)
    {
        Ui.Fill(g, r, Ui.Bg2, 6); Ui.Stroke(g, r, Ui.Edge, 6, 1);
        Ui.TextIn(g, path.Length > 0 ? path : empty, Ui.F(14), path.Length > 0 ? Ui.Text : Ui.Text3, new RectangleF(r.X + 12, r.Y, r.Width - 24, r.Height), path: true);
    }

    void PickFile(bool game)
    {
        using var d = new OpenFileDialog {
            Filter = game ? "Your game (*.nsp;*.xci)|*.nsp;*.xci|All files|*.*" : "prod.keys|prod.keys;*.keys|All files|*.*", CheckFileExists = true,
            Title = game ? "Your Super Mario Party Jamboree (.nsp or .xci)" : "Your prod.keys",
        };
        var cur = game ? pickGame : pickKeys;
        if (File.Exists(cur)) d.InitialDirectory = Path.GetDirectoryName(cur);
        if (d.ShowDialog(this) != DialogResult.OK) return;
        if (game) pickGame = d.FileName; else pickKeys = d.FileName;
        progText = null; SaveState(); Invalidate();
    }

    void PickUpdate()
    {
        if (Busy) return;
        using var d = new OpenFileDialog {
            Filter = "The game's update (*.nsp)|*.nsp|All files|*.*", CheckFileExists = true,
            Title = "The 1.1.0 update of Super Mario Party Jamboree (.nsp)",
        };
        if (File.Exists(pickUpdate)) d.InitialDirectory = Path.GetDirectoryName(pickUpdate);
        else if (File.Exists(pickGame)) d.InitialDirectory = Path.GetDirectoryName(pickGame);
        if (d.ShowDialog(this) != DialogResult.OK) return;
        pickUpdate = d.FileName; progText = null; SaveState(); Invalidate();
    }

    void PickFolder()
    {
        using var d = new FolderBrowserDialog { Description = "The folder that holds exefs and romfs", UseDescriptionForTitle = true };
        if (Directory.Exists(pickGame)) d.SelectedPath = pickGame;
        if (d.ShowDialog(this) != DialogResult.OK) return;
        pickGame = d.SelectedPath; progText = null; SaveState(); Invalidate();
    }

    void StartOrCancel() => StartSetup(false);

    void StartSetup(bool update, bool shadersOnly = false)
    {
        if (Busy) { cancelled = true; Kill(); return; }
        Busy = true;
        playAfter = update || shadersOnly;
        preparingShaders = shadersOnly;
        SaveState();
        lock (log) log.Clear();
        lastLines.Clear();
        prog = 0; progText = "Starting…"; progColor = Ui.Text; cancelled = false;
        var args = new List<string> { "--data=" + Paths.Data };
        if (shadersOnly) args.Add("--prepare-vulkan-preview");
        else if (!update) {   // an update rebuilds from what the last setup kept, without asking for the copy again
            if (pickGame.Length > 0) args.Add("--game=" + pickGame);
            if (PickIsFile) args.Add("--keys=" + pickKeys);
            if (PickIsFile && PickHasUpdate) args.Add("--update=" + pickUpdate);
        }
        var t = new Thread(() => {
            int code = Prepare.Run(args, line => BeginInvoke(() => OnLine(line)), p => BeginInvoke(() => {
                running = p;
                if (cancelled) Kill();
                Invalidate();
            }), fromStartScreen: true);
            BeginInvoke(() => Finished(code));
        }) { IsBackground = true };
        t.Start();
        Invalidate();
    }

    void OnLine(string line)
    {
        if (line.StartsWith("progress ")) {
            var parts = line.Split(' ', 3);
            if (double.TryParse(parts[1], NumberStyles.Float, CultureInfo.InvariantCulture, out var f)) prog = f;
            if (parts.Length > 2) progText = parts[2];
        } else {
            lock (log) { log.Add(line); if (log.Count > 2000) log.RemoveRange(0, 500); }
            if (line.Trim().Length > 0) { lastLines.Add(line); if (lastLines.Count > 4) lastLines.RemoveAt(0); }
        }
        Invalidate();
    }

    void Finished(int code)
    {
        running = null;
        Busy = false;
        if (code == 0 && playAfter && !cancelled) { playAfter = false; Play(); return; }
        playAfter = false;
        if (preparingShaders && cancelled) { progText = "Stopped. Press Play to resume shader preparation."; progColor = Ui.Text2; }
        else if (preparingShaders && code != 0) {
            progText = "Couldn’t prepare Vulkan shaders. Retry Play or select OpenGL in Settings.";
            progColor = Ui.Bad;
            showLog = true;
        }
        else if (code == 0) { prog = 1; progText = "Ready to play."; progColor = Ui.Good; }
        else if (cancelled) { progText = "Stopped. Press Set up to continue; finished parts are kept."; progColor = Ui.Text2; }
        else { progText = lastLines.Count > 0 ? lastLines[^1] : "The setup stopped with code " + code + "."; progColor = Ui.Bad; showLog = true; }
        Invalidate();
    }

    // started by the Recomp Launcher, which installs and updates OpenJamboree itself: no update check of our own
    static bool RecompLauncher => Environment.GetEnvironmentVariable("RECOMPLAUNCHER") == "1";

    void Kill() { try { running?.Kill(true); } catch { } }

    // ---------------------------------------------------------------- Settings

    static (string, string)[] OnOff => new[] { ("0", "Off"), ("1", "On") };

    static readonly Opt[][] Tabs = {
        new[] {
            new Opt("Display", "fullscreen", "Fullscreen", "Start in fullscreen. F11 or Alt+Enter switches in game.", "1", OnOff),
            new Opt("Display", "docked", "Console mode", "TV renders at 1920x1080 like a docked Switch, handheld at 1280x720. The resolution scale multiplies either.", "0",
                    new[] { ("0", "Handheld (720p)"), ("1", "TV (1080p)") }),
            new Opt("Display", "language", "Game language", "The game's language. Applies the next time the game starts.", "1",
                    new[] { ("1", "English (US)"), ("12", "English (UK)"), ("2", "French"), ("13", "French (Canada)"), ("3", "German"), ("4", "Italian"),
                             ("5", "Spanish"), ("14", "Spanish (Latin America)"), ("8", "Dutch"), ("9", "Portuguese"), ("10", "Russian"), ("0", "Japanese"),
                             ("7", "Korean"), ("6", "Chinese"), ("11", "Taiwanese") }),
            new Opt("Audio", "audio_slowdown", "Smooth audio slowdown", "When the PC can't keep up, slow the sound down smoothly instead of crackling.", "1", OnOff),
        },
        new[] {
            new Opt("Graphics", "resolution", "Resolution scale", "Internal 3D resolution. Above 100% is sharper and needs a faster graphics card. Also F1 in game.", "1",
                    new[] { ("0.25", "25%"), ("0.5", "50%"), ("0.75", "75%"), ("1", "100%"), ("1.25", "125%"), ("1.5", "150%"), ("2", "200%"), ("2.5", "250%"), ("3", "300%"), ("4", "400%") }),
            new Opt("Graphics", "dynamic_resolution", "Dynamic resolution", "Lowers the resolution by itself when the graphics card can't keep up.", "0", OnOff),
            new Opt("Graphics", "anisotropic_filtering", "Texture filtering", "Sharper textures on floors and roads seen at an angle.", "0",
                    new[] { ("0", "Game default"), ("2", "2x"), ("4", "4x"), ("8", "8x"), ("16", "16x") }),
            new Opt("Graphics", "shadows", "Shadows", "Turning shadows off gives more FPS on slow graphics cards.", "1", OnOff),
            new Opt("Performance", "fps_limit", "FPS limit", "The game runs at its normal speed at every limit. 30 shows every other image.", "60",
                    new[] { ("30", "30"), ("60", "60"), ("90", "90"), ("120", "120"), ("0", "Unlimited") }),
            new Opt("Graphics", "show_fps", "FPS counter", "Shows the frame rate in the top-left corner while playing.", "0", OnOff),
        }.Concat(Paths.IsVulkanPreview ? new[] {
            new Opt("Graphics", "renderer", "Renderer", "Vulkan prepares shaders before first play. Switch back to OpenGL here if needed.", "opengl",
                    new[] { ("opengl", "OpenGL"), ("vulkan", "Vulkan (preview)") }),
        } : Array.Empty<Opt>()).ToArray(),
        new[] {
            new Opt("Controls", "mouse_right_stick", "Right stick", "Which keys move the right stick on the keyboard: IJKL, or the mouse.", "0", new[] { ("0", "IJKL keys"), ("1", "Mouse") }),
            new Opt("Controls", "mouse_sensitivity", "Mouse sensitivity", "How fast the mouse turns the right stick.", "1.00",
                    Enumerable.Range(1, 50).Select(i => ((i / 10.0).ToString("0.00", CultureInfo.InvariantCulture), (i * 10) + "%")).ToArray()),
            new Opt("Controls", "mouse_invert", "Mouse direction", "Inverts the mouse for the right stick.", "0", new[] { ("0", "Normal"), ("1", "Inverted X"), ("2", "Inverted Y"), ("3", "Inverted X and Y") }),
            new Opt("Controls", "pad_buttons", "Button layout", "Follow the controller: Xbox A confirms on an Xbox pad. Switch positions: the right button confirms on any pad.", "0",
                    new[] { ("0", "Follow the controller"), ("1", "Switch positions") }),
            new Opt("Controls", "multi_controller", "Controllers", "One per player: each controller is its own player, in the order they connect. All as player 1: every controller plays for player 1.", "1",
                    new[] { ("1", "One per player"), ("0", "All as player 1") }),
        },
    };

    static int IndexOf(Opt o, string v)
    {
        if (o.Key == "fps_limit" && v == "1") v = "60";
        for (int i = 0; i < o.Values.Length; i++) if (o.Values[i].v == v) return i;
        if (double.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out var d)) {
            int best = 0; double bd = double.MaxValue;
            for (int i = 0; i < o.Values.Length; i++)
                if (double.TryParse(o.Values[i].v, NumberStyles.Float, CultureInfo.InvariantCulture, out var x) && Math.Abs(x - d) < bd) { bd = Math.Abs(x - d); best = i; }
            return best;
        }
        return Math.Max(0, Array.FindIndex(o.Values, t => t.v == o.Def));
    }

    void PaintSettings(Graphics g)
    {
        Header(g, "Settings", "Saved to the game's .ini. Most of them also change in game with F1.");
        float x = 64, cw = Math.Min(Wd - 128, 800);
        string[] names = { "General", "Graphics", "Controls" };
        float tx = x;
        for (int i = 0; i < 3; i++) {
            int ti = i;
            var f = Ui.F(15, true);
            var r = new RectangleF(tx, 160, Ui.Width(g, names[i], f) + 36, 36);
            Ui.Fill(g, r, tab == i ? Ui.Accent : Foc("tab" + i) ? Ui.CardHi : Ui.Card, 18);
            Ui.TextIn(g, names[i], f, tab == i ? Ui.Text : Ui.Text2, r, StringAlignment.Center);
            Add("tab" + i, r, () => { tab = ti; focus = "opt:" + Tabs[ti][0].Key; Invalidate(); });
            tx = r.Right + 10;
        }
        Ui.Text_(g, "Q / E, LB / RB", Ui.F(13), Ui.Text3, tx + 8, 170);

        var opts = Tabs[tab];
        float y = 216;
        Opt focused = null;
        foreach (var o in opts) {
            var r = new RectangleF(x, y, cw, 46);
            string id = "opt:" + o.Key;
            bool f = Foc(id);
            if (f) focused = o;
            Ui.Fill(g, r, f ? Ui.CardHi : Ui.Card, 7);
            if (f) Ui.Stroke(g, r, Ui.Accent, 7, 1);
            Ui.TextIn(g, o.Name, Ui.F(16), Ui.Text, new RectangleF(r.X + 16, r.Y, r.Width * 0.45f, r.Height));
            int idx = IndexOf(o, Ini.Get(o.Key, o.Def));
            var vr = new RectangleF(r.X + r.Width * 0.45f, r.Y, r.Width * 0.55f - 14, r.Height);
            string val = (idx > 0 ? "‹   " : "     ") + o.Values[idx].label + (idx < o.Values.Length - 1 ? "   ›" : "     ");
            Ui.TextIn(g, val, Ui.F(16), f ? Ui.Text : Ui.Text2, vr, StringAlignment.Far);
            var oo = o;
            // a click left of the value's middle (the ‹ side, or anywhere further left) lowers it, right of it raises it.
            // The value is right-aligned, so its middle is measured rather than taken from the value box
            float mid = vr.Right - Math.Min(Ui.Width(g, val, Ui.F(16)), vr.Width) / 2;
            Add(id, r, null, d => SetOpt(oo, d), mid);
            y += 52;
        }
        if (focused != null) {
            using var b = new SolidBrush(Ui.Text2);
            g.DrawString(focused.Help, Ui.F(14), b, new RectangleF(x + 4, y + 8, cw - 8, 48));
        }
        Button(g, "openini", new RectangleF(x, H - 84, 200, 40), "Open the .ini file", false, () => Open(Paths.Ini), File.Exists(Paths.Ini), 14);
        if (!File.Exists(Paths.Ini)) Ui.Text_(g, "Settings are saved once the game is set up or a value is changed.", Ui.F(13.5f), Ui.Text3, x + 214, H - 72);
    }

    void SetOpt(Opt o, int d)
    {
        int idx = IndexOf(o, Ini.Get(o.Key, o.Def)), n = Math.Clamp(idx + d, 0, o.Values.Length - 1);
        if (n == idx) return;
        try { Ini.Set(o.Section, o.Key, o.Values[n].v); }
        catch (Exception e) { toolMsg = "Couldn't save the setting: " + e.Message; }
        Invalidate();
    }

    // ---------------------------------------------------------------- Tools

    void PaintTools(Graphics g)
    {
        Header(g, "Tools", null);
        float x = 64, cw = Math.Min(Wd - 128, 800), y = 150;
        bool built = Paths.Built != null;
        var rows = new (string id, string title, string desc, Action ok, bool on)[] {
            ("backup", "Back up saves", "A zip of your saves in recompdata\\backups", BackupSaves, Directory.Exists(Paths.Saves)),
            ("saves", "Open the saves folder", Paths.Saves, () => Open(Paths.Saves), Directory.Exists(Paths.Saves)),
            ("deskshortcut", "Create a desktop shortcut", "Starts OpenJamboree from your desktop", CreateShortcut, true),
            ("gamefolder", "Open the game folder", "The built game with its .ini, log and caches", () => Open(Paths.GameDir), Directory.Exists(Paths.GameDir)),
            ("gamelog", "Open the game's log", "Jamboree.log from the last time the game ran", () => Open(Paths.Log), File.Exists(Paths.Log)),
            RecompLauncher
                ? ("checkupdate", "Updates", $"You have OpenJamboree {Paths.Version}. RecompLauncher keeps it up to date.", () => { }, false)
                : updRel != null && Updater.Allowed
                ? ("checkupdate", "Update to " + updTag, updStatus ?? $"You have OpenJamboree {Paths.Version}. Downloads {updSize / 1048576} MB and installs it here; your game, saves and settings stay.", InstallUpdate, !updating)
                : ("checkupdate", "Check for updates", updChecking ? "Checking…" : $"You have OpenJamboree {Paths.Version}", () => _ = CheckUpdates(true), !updChecking),
            ("undo", "Undo the last update", $"Go back to OpenJamboree {Updater.PreviousVersion}", UndoUpdate, !updating),
            ("report", "Report a problem", "Opens the issue form on GitHub with your versions filled in, and shows the log to attach.", Report, true),
        };
        foreach (var (id, title, desc, ok, on) in rows) {
            if (id == "undo" && (RecompLauncher || !Updater.Allowed || Updater.PreviousVersion == null)) continue;
            var r = new RectangleF(x, y, cw, 56);
            bool f = on && Foc(id);
            Ui.Fill(g, r, f ? Ui.CardHi : Ui.Card, 7);
            if (f) Ui.Stroke(g, r, Ui.Accent, 7, 1);
            Ui.Text_(g, title, Ui.F(16, true), on ? Ui.Text : Ui.Text3, r.X + 16, r.Y + 8);
            Ui.TextIn(g, desc, Ui.F(13.5f), on ? Ui.Text2 : Ui.Text3, new RectangleF(r.X + 16, r.Y + 30, r.Width - 32, 20), StringAlignment.Near, StringAlignment.Near);
            if (on) Add(id, r, ok);
            y += 62;
        }
        string msg = toolMsg ?? updMsg;
        if (msg != null) Ui.TextIn(g, msg, Ui.F(14.5f), toolMsg != null ? toolColor : Ui.Text2, new RectangleF(x, y + 6, cw, 24));
        if (!built) Ui.Text_(g, "Set up the game files first: most tools need the built game.", Ui.F(13.5f), Ui.Text3, x, H - 50);
    }

    void BackupSaves()
    {
        try {
            Directory.CreateDirectory(Paths.Backups);
            var zip = Path.Combine(Paths.Backups, "saves-" + DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".zip");
            ZipFile.CreateFromDirectory(Paths.Saves, zip);
            toolMsg = "Saved " + zip; toolColor = Ui.Good;
        } catch (Exception e) { toolMsg = "The backup failed: " + e.Message; toolColor = Ui.Bad; }
        Invalidate();
    }

    void CreateShortcut()
    {
        try {
            var lnk = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), "OpenJamboree.lnk");
            Shortcut.Create(lnk, Environment.ProcessPath, Paths.Home, "Super Mario Party Jamboree (OpenJamboree)");
            toolMsg = "Shortcut created on your desktop."; toolColor = Ui.Good;
        } catch (Exception e) { toolMsg = "The shortcut couldn't be created: " + e.Message; toolColor = Ui.Bad; }
        Invalidate();
    }

    // ---------------------------------------------------------------- actions

    void Play()
    {
        if (Busy) return;
        if (Paths.Built == null) { Go(Page.Files, "setup"); return; }
        if (Paths.Stale) {   // a new release was unzipped over the built game: bring the build up to it first
            Go(Page.Files); StartSetup(true); progText = "Updating the game for OpenJamboree " + Paths.Version + "…";
            return;
        }
        if (Paths.NeedsVulkanShaders(Array.Empty<string>())) {
            Go(Page.Files);
            StartSetup(false, shadersOnly: true);
            return;
        }
        try {
            Process.Start(new ProcessStartInfo(Paths.GameExe) { WorkingDirectory = Paths.GameDir, UseShellExecute = false });
            Close();
        } catch (Exception e) { progText = "The game couldn't start: " + e.Message; progColor = Ui.Bad; Go(Page.Files); }
    }

    static void Open(string path) { try { Process.Start(new ProcessStartInfo(path) { UseShellExecute = true }); } catch { } }

    /// <summary>Report a problem: the issue form with the OpenJamboree version, graphics card and Windows filled in
    /// (GitHub fills form fields from the link), and Explorer on the log to attach (the game's, else setup's).</summary>
    static void Report()
    {
        var q = new List<string> { "template=bug_report.yml", "version=" + Uri.EscapeDataString(Paths.Version ?? "") };
        if (GpuText() is { Length: > 0 } gpu) q.Add("gpu=" + Uri.EscapeDataString(gpu));
        if (WindowsText() is { Length: > 0 } win) q.Add("windows=" + Uri.EscapeDataString(win));
        Open($"https://github.com/{Paths.Repo}/issues/new?" + string.Join("&", q));
        var setup = Path.Combine(Paths.Data, "setup.log");
        var log = File.Exists(Paths.Log) ? Paths.Log : File.Exists(setup) ? setup : null;
        if (log != null) try { Process.Start("explorer.exe", "/select,\"" + log + "\""); } catch { }
    }

    /// <summary>The graphics card and driver: the game log's "OpenGL:" line when the game has run, else Windows'
    /// first display adapter.</summary>
    static string GpuText()
    {
        try {
            if (File.Exists(Paths.Log))
                using (var r = new StreamReader(new FileStream(Paths.Log, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))) {
                    for (int i = 0; i < 80 && r.ReadLine() is { } l; i++) {
                        int k = l.IndexOf("OpenGL: ", StringComparison.Ordinal);
                        if (k >= 0 && l.Contains(" / ")) {
                            var parts = l[(k + 8)..].Split(" / ");   // vendor / renderer / version (with the driver)
                            return parts.Length >= 3 ? parts[1] + ", " + parts[2] : l[(k + 8)..];
                        }
                    }
                }
            using var key = Microsoft.Win32.Registry.LocalMachine.OpenSubKey(@"SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}\0000");
            if (key?.GetValue("DriverDesc") is string d) return d + (key.GetValue("DriverVersion") is string v ? ", driver " + v : "");
        } catch { }
        return null;
    }

    /// <summary>"Windows 11 24H2 (build 26100)".</summary>
    static string WindowsText()
    {
        try {
            using var key = Microsoft.Win32.Registry.LocalMachine.OpenSubKey(@"SOFTWARE\Microsoft\Windows NT\CurrentVersion");
            var build = key?.GetValue("CurrentBuild") as string ?? Environment.OSVersion.Version.Build.ToString();
            var name = int.TryParse(build, out var b) && b >= 22000 ? "Windows 11" : "Windows 10";   // ProductName says 10 on 11
            var disp = key?.GetValue("DisplayVersion") as string;
            return name + (disp != null ? " " + disp : "") + " (build " + build + ")";
        } catch { return null; }
    }

    void SaveState() { state["game"] = pickGame; state["keys"] = pickKeys; state["update"] = pickUpdate; Paths.SaveState(state); }

    static string FindKeys()
    {
        var appdata = Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData);
        foreach (var rel in new[] { @"Ryujinx\system", @"eden\keys", @"citron\keys", @"sudachi\keys", @"suyu\keys", @"yuzu\keys" }) {
            var p = Path.Combine(appdata, rel, "prod.keys");
            if (File.Exists(p)) return p;
        }
        return null;
    }

    /// <summary>A Jamboree .nsp/.xci in the usual places (named for the game or its title ID), offered on Game files.</summary>
    void FindGame()
    {
        try {
            var home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
            var dirs = new[] { Path.Combine(home, "Downloads"), Path.Combine(home, "Desktop"), Path.Combine(home, "Documents"), Path.Combine(home, "Games"),
                               Path.GetDirectoryName(Paths.Home) ?? "" };
            var opt = new EnumerationOptions { RecurseSubdirectories = true, MaxRecursionDepth = 3, IgnoreInaccessible = true };
            foreach (var d in dirs.Where(Directory.Exists))
                foreach (var f in Directory.EnumerateFiles(d, "*.*", opt)) {
                    var n = Path.GetFileName(f).ToLowerInvariant();
                    if ((n.EndsWith(".nsp") || n.EndsWith(".xci")) && (n.Contains("jamboree") || n.Contains("0100965017338000"))) {
                        foundGame = f; BeginInvoke(Invalidate); return;
                    }
                }
        } catch { }
    }

    async Task CheckUpdates(bool manual)
    {
        updChecking = true; updMsg = null; toolMsg = null; Invalidate();
        try {
            var r = await Updater.Latest();
            if (r == null) updMsg = "No release has been published yet.";
            else if (Updater.Newer(r.Tag, Paths.Version)) {
                updRel = r; updTag = r.Tag; updUrl = r.Page; updSize = r.Size; updDismissed = false;
                updMsg = Updater.Allowed ? $"Update available: {r.Tag}. Update installs it here." : $"Update available: {r.Tag}.";
            } else updMsg = Paths.Version == "dev" ? $"This is a development build. The latest release is {r.Tag}." : $"You have the latest version ({Paths.Version}).";
        } catch (Exception) { updMsg = manual ? "Couldn't check for updates. Are you online?" : null; }
        updChecking = false;
        if (IsHandleCreated) BeginInvoke(Invalidate);
    }

    // Update: download, check, unpack and swap in the new release (Updater.cs), then start it in place of this window.
    // A source checkout or a release without a Windows package opens the release page instead.
    void InstallUpdate()
    {
        if (updating || updRel == null) return;
        if (!Updater.Allowed || updRel.Url == null) { Open(updUrl); return; }
        if (Busy) { updFailed = true; updStatus = "Wait for the game setup to finish, then update."; Invalidate(); return; }
        updating = true; updFailed = false; updStatus = "Starting the download…"; Invalidate();
        var r = updRel;
        Task.Run(async () => {
            try {
                long shown = -1;
                var zip = await Updater.Download(r, (d, t) => {
                    long mb = d / 1048576;
                    if (mb != shown) { shown = mb; Status($"Downloading: {mb} of {Math.Max(1, t / 1048576)} MB"); }
                });
                Status("Checking and unpacking…");
                var dir = Updater.Unpack(zip, r.Tag);
                Status("Installing…");
                Updater.Apply(dir);
                BeginInvoke(() => { updating = false; Restart(); });
            } catch (Exception e) {
                BeginInvoke(() => {
                    updating = false; updFailed = true;
                    updStatus = "The update failed: " + e.Message + " Nothing was changed.";
                    Invalidate();
                });
            }
        });
    }

    void Status(string t) => BeginInvoke(() => { updStatus = t; Invalidate(); });

    void UndoUpdate()
    {
        string to = Updater.PreviousVersion;
        if (to == null || updating) return;
        if (MessageBox.Show(this, $"Go back to OpenJamboree {to}? The start screen restarts, and the next Play sets the game up for {to} first.",
                            "Undo the last update", MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
        try { Updater.Undo(); Restart(); }
        catch (Exception e) { toolMsg = "Couldn't undo the update: " + e.Message + " Nothing was changed."; toolColor = Ui.Bad; Invalidate(); }
    }

    // the new OpenJamboree.exe in place of this one (the running one was moved aside, so the path holds the new program)
    void Restart()
    {
        SaveState();
        try { Process.Start(new ProcessStartInfo(Path.Combine(Paths.Home, "OpenJamboree.exe")) { WorkingDirectory = Paths.Home, UseShellExecute = false }); }
        catch (Exception e) { toolMsg = "Updated. Start OpenJamboree.exe again (" + e.Message + ")."; toolColor = Ui.Good; Invalidate(); return; }
        Close();
    }
}
