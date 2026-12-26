// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The window: choose the folders, build, choose a picture size, play.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("Rogue One VR Launcher")]
[assembly: AssemblyProduct("shadPS4 - Rogue One VR Mission")]
[assembly: AssemblyVersion("1.1.0.0")]
[assembly: AssemblyFileVersion("1.1.0.0")]

namespace RogueOneVr
{
    static class Look
    {
        public static readonly Color Back = Color.FromArgb(17, 20, 27);
        public static readonly Color Card = Color.FromArgb(27, 32, 42);
        public static readonly Color Field = Color.FromArgb(38, 45, 58);
        public static readonly Color Text = Color.FromArgb(232, 236, 243);
        public static readonly Color Dim = Color.FromArgb(152, 162, 179);
        public static readonly Color Accent = Color.FromArgb(232, 106, 51);
        public static readonly Color Good = Color.FromArgb(104, 201, 138);
        public static readonly Color Bad = Color.FromArgb(240, 122, 110);

        public static Font Make(float size, FontStyle style)
        {
            return new Font("Segoe UI", size, style, GraphicsUnit.Point);
        }

        public static Label Label(string text, float size, FontStyle style, Color color)
        {
            Label l = new Label();
            l.Text = text;
            l.Font = Make(size, style);
            l.ForeColor = color;
            l.BackColor = Color.Transparent;
            l.UseMnemonic = false;
            return l;
        }

        public static Button Button(string text, bool main)
        {
            Button b = new PlainButton();
            b.Text = text;
            b.FlatStyle = FlatStyle.Flat;
            b.FlatAppearance.BorderSize = 0;
            b.UseMnemonic = false;
            b.Cursor = Cursors.Hand;
            b.Font = Make(main ? 13f : 9.5f, main ? FontStyle.Bold : FontStyle.Regular);
            b.UseVisualStyleBackColor = false;
            b.BackColor = main ? Accent : Field;
            b.ForeColor = main ? Color.White : Text;
            b.FlatAppearance.MouseOverBackColor = main ? Color.FromArgb(245, 126, 72) : Color.FromArgb(52, 61, 78);
            b.EnabledChanged += delegate
            {
                b.BackColor = b.Enabled ? (main ? Accent : Field) : Color.FromArgb(45, 51, 63);
                b.ForeColor = b.Enabled ? (main ? Color.White : Text) : Dim;
            };
            return b;
        }

        public static LinkLabel Link(string text)
        {
            LinkLabel l = new LinkLabel();
            l.Text = text;
            l.AutoSize = true;
            l.Font = Make(9.5f, FontStyle.Regular);
            l.LinkColor = l.ActiveLinkColor = l.VisitedLinkColor = Color.FromArgb(126, 176, 240);
            l.BackColor = Color.Transparent;
            l.LinkBehavior = LinkBehavior.HoverUnderline;
            l.UseMnemonic = false;
            return l;
        }
    }

    /// <summary>Its text stays readable while it cannot be pressed.</summary>
    class PlainButton : Button
    {
        protected override void OnPaint(PaintEventArgs e)
        {
            if (Enabled) { base.OnPaint(e); return; }
            using (SolidBrush b = new SolidBrush(BackColor)) e.Graphics.FillRectangle(b, ClientRectangle);
            TextRenderer.DrawText(e.Graphics, Text, Font, ClientRectangle, Look.Dim, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
        }
    }

    /// <summary>A plain progress bar in the colors of the window.</summary>
    class Bar : Control
    {
        double at;
        public double At { get { return at; } set { at = value; Invalidate(); } }
        public Bar() { DoubleBuffered = true; }
        protected override void OnPaint(PaintEventArgs e)
        {
            using (SolidBrush b = new SolidBrush(Look.Field)) e.Graphics.FillRectangle(b, ClientRectangle);
            using (SolidBrush b = new SolidBrush(Look.Accent)) e.Graphics.FillRectangle(b, 0, 0, (int)(Width * at), Height);
        }
    }

    /// <summary>One folder to choose, with what is wrong with it.</summary>
    class FolderRow : Panel
    {
        public readonly string Key;
        public string Found;
        readonly Func<string, string> find;
        readonly string missing;
        readonly bool optional;
        readonly TextBox box = new TextBox();
        readonly Label state;
        public Action Changed = delegate { };

        public FolderRow(string key, string title, string help, bool optional, string missing, Func<string, string> find)
        {
            Key = key;
            this.find = find;
            this.missing = missing;
            this.optional = optional;
            BackColor = Look.Card;
            Size = new Size(700, 84);
            Label t = Look.Label(title, 10.5f, FontStyle.Bold, Look.Text);
            t.SetBounds(14, 7, 380, 21);
            state = Look.Label("", 9f, FontStyle.Regular, Look.Dim);
            state.TextAlign = ContentAlignment.TopRight;
            state.SetBounds(396, 9, 290, 19);
            Label h = Look.Label(help, 9f, FontStyle.Regular, Look.Dim);
            h.SetBounds(14, 28, 672, 19);
            box.BorderStyle = BorderStyle.FixedSingle;
            box.BackColor = Look.Field;
            box.ForeColor = Look.Text;
            box.Font = Look.Make(9.5f, FontStyle.Regular);
            box.SetBounds(16, 50, 566, 24);
            box.AccessibleName = title;
            Button b = Look.Button("Browse...", false);
            b.SetBounds(592, 49, 94, 26);
            b.Click += delegate { Browse(); };
            Controls.AddRange(new Control[] { t, state, h, box, b });
            box.TextChanged += delegate { Look2(); };
            AllowDrop = true;
            box.AllowDrop = true;
            DragEventHandler over = delegate(object s, DragEventArgs e) { e.Effect = e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None; };
            DragEventHandler drop = delegate(object s, DragEventArgs e)
            {
                string[] f = e.Data.GetData(DataFormats.FileDrop) as string[];
                if (f != null && f.Length > 0) Path = f[0];
            };
            foreach (Control c in new Control[] { this, box }) { c.DragEnter += over; c.DragDrop += drop; }
            Look2();
        }

        public string Path
        {
            get { return Finder.Clean(box.Text); }
            set { box.Text = value ?? ""; }
        }

        public bool Ready { get { return Found != null || (optional && Path == ""); } }

        void Look2()
        {
            Found = null;
            if (Path != "")
                try { Found = find(Path); } catch (Exception) { }
            if (Found != null) { state.Text = "Found"; state.ForeColor = Look.Good; }
            else if (Path != "") { state.Text = missing; state.ForeColor = Look.Bad; }
            else { state.Text = optional ? "Optional" : "Not chosen yet"; state.ForeColor = Look.Dim; }
            Changed();
        }

        void Browse()
        {
            using (FolderBrowserDialog d = new FolderBrowserDialog())
            {
                d.ShowNewFolderButton = false;
                d.Description = "Choose the folder. You can also paste its path into the box, or drag it onto the window.";
                if (Directory.Exists(Path)) d.SelectedPath = Path;
                if (d.ShowDialog(FindForm()) == DialogResult.OK) Path = d.SelectedPath;
            }
        }
    }

    class Size8
    {
        public string Scale, Text;
        public Size8(string scale, string text) { Scale = scale; Text = text; }
        public override string ToString() { return Text; }
    }

    class MainWindow : Form
    {
        static readonly Size8[] Sizes =
        {
            new Size8("1.0", "1    960 x 1080    As on the PS4"),
            new Size8("1.2", "2    1152 x 1296"),
            new Size8("1.4", "3    1344 x 1512    The most the game itself uses"),
            new Size8("1.5", "4    1440 x 1620"),
            new Size8("1.7", "5    1632 x 1836"),
            new Size8("2.0", "6    1920 x 2160    Four times the work of 1"),
            new Size8("2.5", "7    2400 x 2700    Experimental, needs a strong graphics card"),
            new Size8("3.0", "8    2880 x 3240    Experimental, needs a very strong graphics card")
        };

        // For testing: places of the mission to begin at. Every next start is at the menu again.
        static readonly Size8[] Starts =
        {
            new Size8("FrontEndFlow", "VR menu (normal)"),
            new Size8("HangarScene", "1  Hangar"),
            new Size8("LevelStart", "2  Start of the flight"),
            new Size8("Asteroids", "3  Asteroids"),
            new Size8("ChaseScene", "4  Chase"),
            new Size8("BattleScene", "5  Final battle"),
            new Size8("Epilogue", "6  Ending")
        };

        readonly Panel setup = new Panel(), play = new Panel();
        readonly FolderRow game, update, dlc, modules;
        readonly Button build, start, stopBuild, newVersion;
        readonly Label step, percent, playNote, versionText, setupTitle;
        readonly Bar bar = new Bar();
        readonly ComboBox size = new ComboBox();
        readonly TextBox player = new TextBox();
        readonly ComboBox place = new ComboBox();
        readonly RadioButton headset = new RadioButton(), monitor = new RadioButton();
        readonly LinkLabel back, logLink;
        readonly Dictionary<string, string> saved = new Dictionary<string, string>();
        Release found;
        Builder builder;
        volatile bool busy, stopUpdate, running;

        public MainWindow()
        {
            SuspendLayout();
            AutoScaleDimensions = new SizeF(96f, 96f);
            AutoScaleMode = AutoScaleMode.Dpi;
            Text = "Rogue One VR Launcher";
            BackColor = Look.Back;
            ForeColor = Look.Text;
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            ClientSize = new Size(740, 640);
            Stream icon = Assembly.GetExecutingAssembly().GetManifestResourceStream("icon.ico");
            try { if (icon != null) Icon = new Icon(icon); } catch (ArgumentException) { }

            Label name = Look.Label("Rogue One: X-wing VR Mission", 19f, FontStyle.Bold, Look.Text);
            name.SetBounds(20, 16, 700, 38);
            Label under = Look.Label("Unofficial launcher. Runs on shadPS4, built on AstroQuest by bigmak94.", 9.5f, FontStyle.Regular, Look.Dim);
            under.SetBounds(22, 54, 700, 22);
            versionText = Look.Label("", 9f, FontStyle.Regular, Look.Dim);
            versionText.SetBounds(22, 612, 380, 20);
            newVersion = Look.Button("", false);
            newVersion.SetBounds(500, 604, 220, 28);
            newVersion.Visible = false;
            newVersion.Click += delegate { StartUpdate(); };

            // ---- Choosing the folders ----
            setup.SetBounds(0, 84, 740, 514);
            setupTitle = Look.Label("Choose your own files, then press Build. They are only read, never changed.", 10f, FontStyle.Regular, Look.Text);
            setupTitle.SetBounds(22, 0, 700, 22);
            game = new FolderRow("game", "1. Battlefront (PS4)", "The dumped game, CUSA00640. The folder with \"Data\" in it.", false, "No CUSA00640 game here", Finder.Game);
            update = new FolderRow("update", "2. Update 01.12", "Leave this empty if the update is already in the game's folder.", true, "No update here", Finder.Update);
            dlc = new FolderRow("dlc", "3. Rogue One: X-wing VR Mission (DLC)", "The add-on's folder, or the \"addcont\" folder it is in.", false, "VR mission not found here", Finder.Dlc);
            modules = new FolderRow("modules", "4. PS4 system modules", "The \"sys_modules\" folder dumped from your console.", false, "libSceRtc.sprx not found here", Finder.Modules);
            int y = 28;
            foreach (FolderRow r in new[] { game, update, dlc, modules })
            {
                r.Location = new Point(20, y);
                r.Changed = SetupChanged;
                setup.Controls.Add(r);
                y += 92;
            }
            build = Look.Button("Build", true);
            build.SetBounds(20, 402, 700, 48);
            build.Click += delegate { StartBuild(); };
            step = Look.Label("", 10f, FontStyle.Regular, Look.Text);
            step.SetBounds(20, 402, 470, 22);
            percent = Look.Label("", 10f, FontStyle.Regular, Look.Text);
            percent.TextAlign = ContentAlignment.TopRight;
            percent.SetBounds(500, 402, 100, 22);
            bar.SetBounds(20, 428, 580, 16);
            stopBuild = Look.Button("Cancel", false);
            stopBuild.SetBounds(616, 410, 104, 34);
            stopBuild.Click += delegate { stopUpdate = true; if (builder != null) builder.Stop = true; };
            Label note = Look.Label("The build takes about 10 GB in this folder. You can move the whole folder afterwards.", 9f, FontStyle.Regular, Look.Dim);
            note.SetBounds(20, 458, 700, 20);
            back = Look.Link("Back");
            back.Location = new Point(20, 484);
            back.LinkClicked += delegate { ShowPage(false); };
            setup.Controls.AddRange(new Control[] { setupTitle, build, step, percent, bar, stopBuild, note, back });

            // ---- Playing ----
            play.SetBounds(0, 84, 740, 514);
            Panel card = new Panel();
            card.BackColor = Look.Card;
            card.SetBounds(20, 8, 700, 250);
            Label l1 = Look.Label("Resolution for each eye", 10.5f, FontStyle.Bold, Look.Text);
            l1.SetBounds(20, 18, 400, 22);
            size.DropDownStyle = ComboBoxStyle.DropDownList;
            size.FlatStyle = FlatStyle.Flat;
            size.BackColor = Look.Field;
            size.ForeColor = Look.Text;
            size.Font = Look.Make(11f, FontStyle.Regular);
            size.SetBounds(22, 44, 656, 30);
            size.AccessibleName = "Resolution for each eye";
            foreach (Size8 s in Sizes) size.Items.Add(s);
            Label l2 = Look.Label("If the game drops below 60 fps, choose a lower one.", 9f, FontStyle.Regular, Look.Dim);
            l2.SetBounds(20, 80, 660, 20);
            Label l3 = Look.Label("Play on", 10.5f, FontStyle.Bold, Look.Text);
            l3.SetBounds(20, 116, 360, 22);
            headset.Text = "VR headset";
            monitor.Text = "Monitor";
            int x = 22;
            foreach (RadioButton r in new[] { headset, monitor })
            {
                r.Font = Look.Make(11f, FontStyle.Regular);
                r.ForeColor = Look.Text;
                r.SetBounds(x, 142, 150, 28);
                r.CheckedChanged += delegate { ShowHelp(); };
                x += 160;
            }
            Label l4 = Look.Label("Player name", 10.5f, FontStyle.Bold, Look.Text);
            l4.SetBounds(400, 116, 278, 22);
            player.BorderStyle = BorderStyle.FixedSingle;
            player.BackColor = Look.Field;
            player.ForeColor = Look.Text;
            player.Font = Look.Make(11f, FontStyle.Regular);
            player.MaxLength = Player.Longest;
            player.SetBounds(402, 142, 276, 28);
            player.AccessibleName = "Player name";
            playNote = Look.Label("", 9f, FontStyle.Regular, Look.Dim);
            playNote.SetBounds(20, 176, 660, 62);
            card.Controls.AddRange(new Control[] { l1, size, l2, l3, headset, monitor, l4, player, playNote });
            start = Look.Button("Play", true);
            start.Font = Look.Make(17f, FontStyle.Bold);
            start.SetBounds(20, 276, 700, 66);
            start.Click += delegate { StartGame(); };
            LinkLabel again = Look.Link("Change folders or build again");
            again.Location = new Point(20, 362);
            again.LinkClicked += delegate { ShowPage(true); };
            LinkLabel open = Look.Link("Open this folder");
            open.Location = new Point(260, 362);
            open.LinkClicked += delegate { Open(Places.Root); };
            logLink = Look.Link("Open the log");
            logLink.Location = new Point(420, 362);
            logLink.LinkClicked += delegate { if (File.Exists(Places.Log)) Open(Places.Log); else Tell("There is no log yet. Play once first."); };
            LinkLabel debug = Look.Link("Debug");
            debug.Location = new Point(560, 362);
            Label l5 = Look.Label("Start this one time at", 10f, FontStyle.Regular, Look.Text);
            l5.SetBounds(20, 408, 170, 24);
            place.DropDownStyle = ComboBoxStyle.DropDownList;
            place.FlatStyle = FlatStyle.Flat;
            place.BackColor = Look.Field;
            place.ForeColor = Look.Text;
            place.Font = Look.Make(10f, FontStyle.Regular);
            place.SetBounds(192, 405, 240, 28);
            place.AccessibleName = "Start at";
            foreach (Size8 s in Starts) place.Items.Add(s);
            place.SelectedIndex = 0;
            l5.Visible = place.Visible = false;
            debug.LinkClicked += delegate { l5.Visible = place.Visible = !place.Visible; place.SelectedIndex = 0; };
            play.Controls.AddRange(new Control[] { card, start, again, open, logLink, debug, l5, place });

            Controls.AddRange(new Control[] { name, under, setup, play, versionText, newVersion });
            ResumeLayout(false);

            Read();
            foreach (FolderRow r in new[] { game, update, dlc, modules }) if (saved.ContainsKey(r.Key)) r.Path = saved[r.Key];
            size.SelectedIndex = 0;
            for (int i = 0; i < Sizes.Length; i++) if (Value("resolution") == Sizes[i].Scale) size.SelectedIndex = i;
            monitor.Checked = Value("play_on") == "monitor";
            headset.Checked = !monitor.Checked;
            player.Text = Player.Name;
            ShowHelp();
            Working(false);
            versionText.Text = "Version " + Updater.Current;
            ShowPage(Builder.State() != 2);
            Shown += delegate { ActiveControl = play.Visible ? (Control)start : build; LookForUpdate(); };
            FormClosing += Closing2;
        }

        string Value(string key) { string v; return saved.TryGetValue(key, out v) ? v : ""; }

        void Read()
        {
            try
            {
                foreach (string line in File.ReadAllLines(Places.Settings, Encoding.UTF8))
                {
                    int i = line.IndexOf('=');
                    if (i > 0) saved[line.Substring(0, i)] = line.Substring(i + 1);
                }
            }
            catch (IOException) { }
        }

        void Write()
        {
            foreach (FolderRow r in new[] { game, update, dlc, modules }) saved[r.Key] = r.Path;
            saved["resolution"] = ((Size8)size.SelectedItem).Scale;
            saved["play_on"] = monitor.Checked ? "monitor" : "headset";
            StringBuilder s = new StringBuilder();
            foreach (KeyValuePair<string, string> p in saved) s.Append(p.Key).Append('=').Append(p.Value).Append("\r\n");
            try { File.WriteAllText(Places.Settings, s.ToString(), new UTF8Encoding(false)); }
            catch (Exception e)
            {
                if (!(e is IOException) && !(e is UnauthorizedAccessException)) throw;
                Tell("The launcher cannot write in its own folder:\n" + Places.Root + "\n\nMove it to a normal folder, not Program Files.");
            }
        }

        void Tell(string text) { MessageBox.Show(this, text, "Rogue One VR Launcher", MessageBoxButtons.OK, MessageBoxIcon.Information); }

        static void Open(string what)
        {
            try { Process.Start(what); } catch (Exception) { }
        }

        void ShowPage(bool folders)
        {
            int state = Builder.State();
            setup.Visible = folders;
            play.Visible = !folders;
            back.Visible = state != 0;
            setupTitle.Text = state == 1
                ? "This version of the launcher needs other parts of the game. Press Build once more. Your saves are kept."
                : "Choose your own files, then press Build. They are only read, never changed.";
            SetupChanged();
        }

        void SetupChanged()
        {
            if (build == null) return;   // still being made
            build.Enabled = !busy && game.Ready && update.Ready && dlc.Ready && modules.Ready;
            build.Text = build.Enabled || busy ? "Build" : "Choose the folders above first";
        }

        void ShowHelp()
        {
            playNote.Text = headset.Checked
                ? "Start your headset's software first, and set it to 60 Hz if it can do that.\nHold OPTIONS or press Home to reset the view."
                : "Right mouse button and drag: look around.  Home: reset the view.\nF8: one eye or both.  F9 / F10: zoom.";
        }

        void Working(bool on)
        {
            busy = on;
            step.Visible = percent.Visible = bar.Visible = stopBuild.Visible = on;
            build.Visible = !on;
            foreach (FolderRow r in new[] { game, update, dlc, modules }) r.Enabled = !on;
            back.Enabled = !on;
            newVersion.Enabled = !on;
            SetupChanged();
        }

        int lastTick;
        void Progress(string what, double at)
        {
            int now = Environment.TickCount;
            if (at < 1 && now - lastTick < 60 && now >= lastTick && at > 0) return;
            lastTick = now;
            Later(delegate { step.Text = what; bar.At = at; percent.Text = (int)(at * 100) + "%"; });
        }

        void Later(Action a)
        {
            try { if (IsHandleCreated && !IsDisposed) BeginInvoke(a); }
            catch (InvalidOperationException) { }
        }

        /// <summary>Runs something long, and shows what went wrong in words.</summary>
        void Work(Action job, Action done)
        {
            Working(true);
            Thread t = new Thread((ThreadStart)delegate
            {
                string bad = null;
                bool ok = false;
                try { job(); ok = true; }
                catch (Cancelled) { }
                catch (UserError e) { bad = e.Message; }
                catch (UnauthorizedAccessException e) { bad = "Windows did not allow this:\n" + e.Message; }
                catch (System.Net.WebException e) { bad = "GitHub could not be reached:\n" + e.Message; }
                catch (Exception e) { bad = "Something went wrong:\n" + e.Message; }
                Later(delegate
                {
                    Working(false);
                    if (bad != null) Tell(bad);
                    if (ok) done(); else ShowPage(setup.Visible);
                });
            });
            t.IsBackground = true;
            t.Start();
        }

        static bool GameRuns()
        {
            foreach (Process p in Process.GetProcesses())
                try { if (p.ProcessName.StartsWith("shadPS4-Rogue_One", StringComparison.OrdinalIgnoreCase)) return true; }
                catch (Exception) { }
            return false;
        }

        void StartBuild()
        {
            if (GameRuns()) { Tell("Close the game first."); return; }
            Write();
            builder = new Builder();
            builder.Game = game.Found;
            builder.Update = update.Path == "" ? Finder.UpdateBeside(game.Found) : update.Found;
            builder.Dlc = dlc.Found;
            builder.Modules = modules.Found;
            builder.Report = Progress;
            Builder b = builder;
            Work(b.Run, delegate
            {
                ShowPage(false);
                Tell("Ready to play.\n\nThe launcher no longer needs the folders you chose. Keep them somewhere safe: a later version may have to build again.");
            });
        }

        void StartGame()
        {
            if (running || GameRuns()) { Tell("The game is already running."); return; }
            Write();
            string system = Environment.GetFolderPath(Environment.SpecialFolder.System);
            if (Environment.OSVersion.Platform == PlatformID.Win32NT &&
                (!File.Exists(Path.Combine(system, "vcruntime140_1.dll")) || !File.Exists(Path.Combine(system, "msvcp140.dll"))))
            {
                if (MessageBox.Show(this, "Microsoft's Visual C++ runtime is missing. Open the download page?", "Rogue One VR Launcher", MessageBoxButtons.YesNo) == DialogResult.Yes)
                    Open("https://aka.ms/vs/17/release/vc_redist.x64.exe");
                return;
            }
            Process p;
            try
            {
                if (!File.Exists(Places.Emulator)) throw new UserError("The emulator is missing:\n" + Places.Emulator + "\n\nIf your antivirus removed it, allow it and unzip the launcher again.");
                byte[] now = File.ReadAllBytes(Places.StartFile);
                byte[] want = StartSettings.WithScale(now, ((Size8)size.SelectedItem).Scale);
                want = StartSettings.WithStart(want, ((Size8)place.SelectedItem).Scale);
                if (StartSettings.Sha(now) != StartSettings.Sha(want)) File.WriteAllBytes(Places.StartFile, want);
                Player.Name = player.Text;
                player.Text = Player.Name;
                p = Process.Start(Command(Places.Emulator, Path.Combine(Places.Game, "eboot.bin"), headset.Checked));
            }
            catch (Exception e)
            {
                Tell(e is UserError ? e.Message : "The game could not be started:\n" + e.Message);
                return;
            }
            running = true;
            start.Enabled = false;
            start.Text = "Playing...";
            DateTime began = DateTime.Now;
            Thread t = new Thread((ThreadStart)delegate
            {
                p.WaitForExit();
                double seconds = (DateTime.Now - began).TotalSeconds;
                Later(delegate
                {
                    running = false;
                    start.Enabled = true;
                    start.Text = "Play";
                    place.SelectedIndex = 0;
                    if (WindowState == FormWindowState.Minimized) WindowState = FormWindowState.Normal;
                    Activate();
                    if (seconds < 15) Tell("The game closed right after it started. \"Open the log\" shows why, in its last lines.");
                });
            });
            t.IsBackground = true;
            t.Start();
            WindowState = FormWindowState.Minimized;
        }

        public static ProcessStartInfo Command(string exe, string eboot, bool vr)
        {
            ProcessStartInfo i = new ProcessStartInfo(exe, "-g \"" + eboot + "\"");
            i.WorkingDirectory = Places.Root;   // its "user" folder is looked for here
            i.UseShellExecute = false;
            i.CreateNoWindow = true;
            List<string> old = new List<string>();
            foreach (string k in i.EnvironmentVariables.Keys) if (k.StartsWith("SHADPS4_", StringComparison.OrdinalIgnoreCase)) old.Add(k);
            foreach (string k in old) i.EnvironmentVariables.Remove(k);
            i.EnvironmentVariables["SHADPS4_OPENXR"] = vr ? "1" : "0";
            i.EnvironmentVariables["SDL_JOYSTICK_HIDAPI_PS4"] = "1";
            i.EnvironmentVariables["SDL_JOYSTICK_ENHANCED_REPORTS"] = "1";
            Directory.CreateDirectory(Places.User);
            return i;
        }

        void LookForUpdate()
        {
            Thread t = new Thread((ThreadStart)delegate
            {
                Release r = null;
                try { r = Updater.Find(); } catch (Exception) { }   // no connection is no reason to bother anyone
                if (r == null) return;
                Later(delegate
                {
                    found = r;
                    newVersion.Text = "Update to version " + r.Version;
                    newVersion.Visible = true;
                });
            });
            t.IsBackground = true;
            t.Start();
        }

        void StartUpdate()
        {
            if (running || GameRuns()) { Tell("Close the game first."); return; }
            Write();
            ShowPage(true);
            stopUpdate = false;
            builder = null;
            Work(delegate { Updater.Install(found, Progress, delegate { return stopUpdate; }); }, delegate
            {
                try { Process.Start(Path.Combine(Places.Root, Updater.ExeName)); }
                catch (Exception) { Tell("The update is installed. Start the launcher again."); }
                busy = false;
                Close();
            });
        }

        void Closing2(object sender, FormClosingEventArgs e)
        {
            if (busy)
            {
                if (MessageBox.Show(this, "Stop what is being done and close?", "Rogue One VR Launcher", MessageBoxButtons.YesNo) != DialogResult.Yes) { e.Cancel = true; return; }
                stopUpdate = true;
                if (builder != null) builder.Stop = true;
            }
            else
            {
                Write();
                try { if (Builder.State() != 0 && !running) Player.Name = player.Text; } catch (Exception) { }
            }
        }
    }

    static class Program
    {
        [STAThread]
        static int Main(string[] args)
        {
#if TEST
            if (Environment.GetEnvironmentVariable("TEST_ROOT") != null) Places.Root = Environment.GetEnvironmentVariable("TEST_ROOT");
            if (args.Length > 0) return Tests.Run(args);
#endif
            bool first;
            using (Mutex one = new Mutex(true, "RogueOneVrLauncher", out first))
            {
                if (!first) Thread.Sleep(1500);   // an update starts the new one while the old one closes
                Updater.Tidy();
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                Application.Run(new MainWindow());
            }
            return 0;
        }
    }
}
