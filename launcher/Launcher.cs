// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The window: choose the folders, build, choose a picture size, play.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("Star Wars Rogue One VR Mission Launcher")]
[assembly: AssemblyProduct("shadPS4 - Rogue One VR Mission")]
[assembly: AssemblyVersion("1.3.2.0")]
[assembly: AssemblyFileVersion("1.3.2.0")]

namespace RogueOneVr
{
    class MainWindow : Form
    {
        static readonly Item[] Sizes =
        {
            new Item("1.0", "960 x 1080", "as on the PS4"),
            new Item("1.2", "1152 x 1296", ""),
            new Item("1.4", "1344 x 1512", "the game's own best"),
            new Item("1.5", "1440 x 1620", ""),
            new Item("1.7", "1632 x 1836", ""),
            new Item("2.0", "1920 x 2160", "sharp"),
            new Item("2.5", "2400 x 2700", "very sharp"),
            new Item("3.0", "2880 x 3240", "experimental")
        };

        // How many pictures a second. The game's own clock does not depend on it.
        static readonly Item[] Rates = { new Item("auto", "AUTO", ""), new Item("", "60 FPS", ""), new Item("72", "72 FPS", ""), new Item("80", "80 FPS", ""), new Item("90", "90 FPS", "") };
        static readonly Item[] ScreenRates = { new Item("", "60 FPS", ""), new Item("90", "90 FPS", ""), new Item("120", "120 FPS", ""), new Item("144", "144 FPS", ""), new Item("165", "165 FPS", "") };

        // The launcher's own window, by how much larger it is than 1000 x 600. Those that fit are shown.
        static Item[] Windows()
        {
            List<Item> all = new List<Item>();
            all.Add(new Item("", "Automatic", "up to 1200 x 720"));
            float fits = Look.Fits();
            foreach (int p in new[] { 80, 100, 120, 140, 160, 180, 200, 220, 250, 300 })
                if (p == 80 || p / 100f <= fits + 0.001f) all.Add(new Item((p / 100f).ToString("0.0", System.Globalization.CultureInfo.InvariantCulture), p * 10 + " x " + p * 6, ""));
            return all.ToArray();
        }

        // For the monitor. The game draws at its normal scale then, and is told how large that is.
        static readonly Item[] Screens =
        {
            new Item("1280x720", "1280 x 720", "720p"),
            new Item("1600x900", "1600 x 900", "900p"),
            new Item("1920x1080", "1920 x 1080", "1080p"),
            new Item("2560x1440", "2560 x 1440", "1440p"),
            new Item("3200x1800", "3200 x 1800", "experimental"),
            new Item("3840x2160", "3840 x 2160", "4K, experimental")
        };

        // For testing: places of the mission to begin at. Every next start is at the menu again.
        static readonly Item[] Starts =
        {
            new Item("FrontEndFlow", "VR menu", "normal"),
            new Item("HangarScene", "1  Hangar", ""),
            new Item("LevelStart", "2  Start of the flight", ""),
            new Item("Asteroids", "3  Asteroids", ""),
            new Item("ChaseScene", "4  Chase", ""),
            new Item("BattleScene", "5  Final battle", ""),
            new Item("Epilogue", "6  Ending", "")
        };

        const string Yours = "Music, sounds and artwork come from your own copy of the game. None of it is included in this launcher.";
        const string Project = "https://github.com/DukeHoleman/Star-Wars-Rogue-One-VR-Mission-Launcher";
        readonly Page setup = new Page(true), play = new Page(false), credits = new Page(true);
        readonly StickPage flight = new StickPage();
        readonly OptionsPage options = new OptionsPage();
        bool fromOptions, setupFromOptions;
        readonly Link stick = new Link("", 9f, FontStyle.Regular);
        readonly System.Windows.Forms.Timer lookForStick = new System.Windows.Forms.Timer();
        readonly FolderRow game, update, dlc, modules;
        readonly Choice window;
        readonly Push build, start, stopBuild, newVersion, back;
        readonly Label step, percent, playNote, setupTitle, debugLabel, sizeLabel;
        readonly Light vr = new Light();
        readonly Link check = new Link("Check for updates", 8.5f, FontStyle.Regular);
        Seen seen = Seen.Looking;
        string headset = "";
        readonly Bar bar = new Bar();
        readonly Choice size = new Choice("Resolution for each eye", Sizes), wide = new Choice("Resolution", Screens), rate = new Choice("Frame rate", Rates), screenRate = new Choice("Frame rate", ScreenRates), place = new Choice("Start at", Starts);
        readonly Either screen = new Either("Play on", "VR HEADSET", "DESKTOP");
        readonly Tick full = new Tick("FULLSCREEN"), sound = new Tick("MUSIC"), sound2 = new Tick("MUSIC");
        readonly Entry player = new Entry("Player name", 11.5f);
        readonly Dictionary<string, string> saved = new Dictionary<string, string>();
        Release found;
        Builder builder;
        volatile bool busy, stopUpdate, running;

        public MainWindow(bool folders, bool atOptions)
        {
            SuspendLayout();
            AutoScaleDimensions = new SizeF(96f / Look.Zoom, 96f / Look.Zoom);
            AutoScaleMode = AutoScaleMode.Dpi;
            Text = "Star Wars Rogue One VR Mission Launcher";
            BackColor = Look.Back;
            ForeColor = Look.Text;
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            KeyPreview = true;
            ClientSize = new Size(1000, 600);
            Stream icon = Assembly.GetExecutingAssembly().GetManifestResourceStream("window.ico");
            try { if (icon != null) Icon = new Icon(icon); } catch (ArgumentException) { }

            // ---- Choosing the folders ----
            setup.SetBounds(0, 0, 1000, 600);
            Label big = Look.Label("Set up", 20f, FontStyle.Bold, Look.Text);
            big.SetBounds(38, 20, 400, 40);
            setupTitle = Look.Label("", 10f, FontStyle.Regular, Look.Dim);
            setupTitle.SetBounds(41, 60, 640, 22);
            game = new FolderRow("game", "Battlefront (PS4)", "Your dumped game, CUSA00640. The folder with \"Data\" in it.", false, "No CUSA00640 game here", Finder.Game);
            update = new FolderRow("update", "Update 01.12", "Leave this empty if the update is already in the game's folder.", true, "No update here", Finder.Update);
            dlc = new FolderRow("dlc", "Rogue One: X-wing VR Mission", "The add-on's folder, or the \"addcont\" folder it is in.", false, "VR mission not found here", Finder.Dlc);
            modules = new FolderRow("modules", "PS4 system modules", "The \"sys_modules\" folder dumped from your console.", false, "libSceRtc.sprx not found here", Finder.Modules);
            int y = 92;
            foreach (FolderRow r in new[] { game, update, dlc, modules })
            {
                r.Location = new Point(40, y);
                r.Changed = SetupChanged;
                setup.Controls.Add(r);
                y += 98;
            }
            build = new Push("BUILD", Kind.Main);
            build.SetBounds(40, 490, 500, 54);
            build.Click += delegate { StartBuild(); };
            back = new Push("BACK", Kind.Normal);
            back.SetBounds(552, 490, 128, 54);
            back.Click += delegate { if (setupFromOptions) ShowOptions(); else ShowPage(false); };
            step = Look.Label("", 10f, FontStyle.Regular, Look.Text);
            step.SetBounds(40, 488, 400, 22);
            percent = Look.Label("", 10f, FontStyle.Bold, Look.Text);
            percent.TextAlign = ContentAlignment.TopRight;
            percent.SetBounds(440, 488, 100, 22);
            bar.SetBounds(40, 516, 500, 14);
            stopBuild = new Push("CANCEL", Kind.Normal);
            stopBuild.SetBounds(552, 490, 128, 54);
            stopBuild.Click += delegate { stopUpdate = true; if (builder != null) builder.Stop = true; };
            Label note = Look.Label("Takes about 10 GB in the launcher's own folder. Your files are only read, never changed.", 9f, FontStyle.Regular, Look.Dim);
            note.SetBounds(41, 554, 640, 18);
            Label yours = Look.Label(Yours, 9f, FontStyle.Regular, Look.Dim);
            yours.SetBounds(41, 572, 700, 18);
            sound2.SetBounds(580, 39, 100, 22);
            sound2.Click += delegate { SwitchMusic(); };
            window = new Choice("Launcher window size", Windows());
            window.Chosen2 = delegate
            {
                if (busy || running || window.Value == Value("window")) return;
                // Everything is laid out once, when it starts: so it starts again, on this page.
                saved["window"] = window.Value;
                Write();
                try { Process.Start(Application.ExecutablePath, "--options"); } catch (Exception) { return; }
                Close();
            };
            setup.Controls.AddRange(new Control[] { sound2, big, setupTitle, build, back, step, percent, bar, stopBuild, note, yours });

            // ---- Playing ----
            play.SetBounds(0, 0, 1000, 600);
            Heading title = new Heading();
            title.SetBounds(40, 34, 360, 112);
            screen.Font = Look.Make(9.5f, FontStyle.Bold);
            screen.SetBounds(40, 160, 360, 36);
            sizeLabel = Look.Label("", 9f, FontStyle.Bold, Look.Text);
            sizeLabel.SetBounds(41, 210, 230, 20);
            full.SetBounds(270, 207, 130, 22);
            size.SetBounds(40, 231, 360, 40);
            wide.SetBounds(40, 231, 360, 40);
            Label l4 = Look.Label("PLAYER NAME", 9f, FontStyle.Bold, Look.Text);
            l4.SetBounds(41, 282, 220, 20);
            player.SetBounds(40, 303, 228, 40);
            Label l5 = Look.Label("FRAME RATE", 9f, FontStyle.Bold, Look.Text);
            l5.SetBounds(281, 282, 118, 20);
            rate.SetBounds(280, 303, 120, 40);
            screenRate.SetBounds(280, 303, 120, 40);
            rate.Chosen2 = ShowVr;
            player.Box.MaxLength = Player.Longest;
            playNote = Look.Label("", 9f, FontStyle.Regular, Look.Dim);
            playNote.SetBounds(41, 368, 360, 40);
            stick.SetBounds(41, 409, 360, 20);
            stick.Visible = false;
            stick.Click += delegate { fromOptions = false; ShowFlight(true); };
            vr.SetBounds(41, 347, 360, 21);
            start = new Push("PLAY", Kind.Main);
            start.Font = Look.Make(19f, FontStyle.Bold);
            start.SetBounds(40, 432, 360, 68);
            start.Click += delegate { StartGame(); };
            debugLabel = Look.Label("Debug: start this one time at", 9f, FontStyle.Regular, Look.Gold);
            debugLabel.SetBounds(41, 354, 360, 18);
            place.Font = Look.Make(9.5f, FontStyle.Regular);
            place.SetBounds(40, 374, 360, 30);
            debugLabel.Visible = place.Visible = false;
            Push open = new Push("FOLDER", Kind.Normal), log = new Push("LOG", Kind.Normal), more = new Push("OPTIONS", Kind.Normal);
            sound.SetBounds(880, 540, 100, 22);
            more.Click += delegate { ShowOptions(); };
            int x = 40;
            foreach (Push p in new[] { open, log, more })
            {
                int w = p == log ? 114 : 115;
                p.SetBounds(x, 512, w, 32);
                x += w + 8;
            }
            open.Click += delegate { Open(Places.Root); };
            log.Click += delegate { if (File.Exists(Places.Log)) Open(Places.Log); else Tell("There is no log yet. Play once first."); };
            sound.Click += delegate { SwitchMusic(); };
            Label version = Look.Label("Version " + Updater.Current, 8.5f, FontStyle.Regular, Look.Dim);
            version.SetBounds(41, 552, 80, 18);
            Label yours2 = Look.Label(Yours, 8f, FontStyle.Regular, Look.Dim);
            yours2.SetBounds(41, 574, 552, 18);
            Link project = new Link("GitHub", Project, 8.5f, FontStyle.Regular);
            project.SetBounds(290, 551, 150, 20);
            check.SetBounds(126, 551, 156, 20);
            check.Click += delegate { if (found != null) StartUpdate(); else LookForUpdate(true); };
            Label made = Look.Label("Launcher created by", 8.5f, FontStyle.Regular, Look.Dim);
            Link maker = new Link("Duke Holeman", "https://github.com/DukeHoleman", 8.5f, FontStyle.Regular);
            made.SetBounds(760, 572, 120, 18);
            maker.SetBounds(890, 571, 90, 20);
            Shown += delegate
            {
                // Together at the right end, however wide the words are here.
                maker.Width = TextRenderer.MeasureText(maker.Text, maker.Font, Size.Empty, TextFormatFlags.NoPadding | TextFormatFlags.SingleLine).Width + 3;
                maker.Left = sound.Right - maker.Width;
                made.Width = TextRenderer.MeasureText(made.Text, made.Font).Width;
                made.Left = maker.Left - made.Width;
            };
            project.AccessibleName = "Project page on GitHub";
            // One row, as wide as the buttons above it, with the same room between them.
            Action row = delegate
            {
                Control[] all = { version, check, project };
                int[] widths = new int[all.Length];
                int left = open.Left, room = more.Right - left;
                for (int i = 0; i < all.Length; i++) room -= widths[i] = TextRenderer.MeasureText(all[i].Text, all[i].Font, Size.Empty, TextFormatFlags.NoPadding | TextFormatFlags.SingleLine).Width + 3;
                for (int i = 0; i < all.Length; i++)
                {
                    all[i].Left = left;
                    all[i].Width = widths[i];
                    left += widths[i] + Math.Max(4, room / (all.Length - 1));
                }
            };
            check.TextChanged += delegate { row(); };
            Shown += delegate { row(); };
            newVersion = new Push("", Kind.Normal);
            newVersion.SetBounds(700, 535, 160, 32);
            newVersion.Visible = false;
            newVersion.Click += delegate { StartUpdate(); };
            play.Controls.AddRange(new Control[] { stick, title, screen, sizeLabel, full, size, wide, l4, player, l5, rate, screenRate, vr, playNote, debugLabel, place, start, open, log, more, sound, made, maker, version, yours2, check, project, newVersion });
            MakeCredits();

            flight.SetBounds(0, 0, 1000, 600);
            flight.Done = delegate { LeaveFlight(); };
            options.SetBounds(0, 0, 1000, 600);
            options.Row(8, "Launcher window", "How large this window is. The launcher starts again to change it.", window, 220);
            Push again = new Push("SET UP", Kind.Normal);
            again.Click += delegate { ShowPage(true); setupFromOptions = true; };
            options.Row(9, "Set up", "The folders of your game, and BUILD. Only needed again if a new version asks for it.", again, 150);
            options.Value = Value;
            options.Keep2 = delegate(string key, string value) { saved[key] = value; Write(); };
            options.Done = delegate { ShowPage(false); };
            options.Credits = delegate { ShowCredits(); };
            options.Controls2 = delegate { fromOptions = true; ShowFlight(false); };
            Controls.AddRange(new Control[] { setup, play, credits, flight, options });
            ResumeLayout(false);

            Read();
            foreach (FolderRow r in new[] { game, update, dlc, modules }) if (saved.ContainsKey(r.Key)) r.Folder = saved[r.Key];
            window.Value = Value("window");
            wide.Value = "1920x1080";
            ShowSaved();
            player.Box.Text = Player.Name;
            screen.Changed = ShowVr;
            ShowVr();
            Working(false);
            ShowPage(folders || Builder.State() != 2);
            if (atOptions) ShowOptions();
            Shown += delegate { ActiveControl = play.Visible ? start : build; ShowSound(); NewIcon(); lookForStick.Interval = 4000; lookForStick.Tick += delegate { LookForStick(); }; lookForStick.Start(); LookForStick(); RogueOneVr.Click.Prepare(game.Found); LookForUpdate(false); Headset.Start(delegate(Seen s, string n) { Later(delegate { seen = s; headset = n; ShowVr(); }); }); };
            Resize += delegate { Pause(); };
            Activated += delegate { if (seen != Seen.Found && !Headset.Paused) { Headset.Paused = true; Pause(); } };
            FormClosing += Closing2;
        }

        /// <summary>The same thanks as in the README.</summary>
        void MakeCredits()
        {
            const string hub = "https://github.com/";
            credits.SetBounds(0, 0, 1000, 600);
            Label big = Look.Label("Credits", 20f, FontStyle.Bold, Look.Text);
            big.SetBounds(38, 20, 400, 40);
            Label under2 = Look.Label("Thank you to everyone whose work this is built on.", 10f, FontStyle.Regular, Look.Dim);
            under2.SetBounds(41, 60, 640, 22);
            Card card = new Card();
            card.SetBounds(40, 92, 640, 364);
            // Names and pages, how wide each is, and what it is for.
            object[][] rows =
            {
                new object[] { "Most of the PlayStation VR support in this build comes from that project, which brought ASTRO BOT Rescue Mission to PC VR and the Quest 3. Without it, this would not exist. Thank you!",
                    "AstroQuest", hub + "bigmak94/AstroQuest", 100, "by bigmak94", hub + "bigmak94", 120 },
                new object[] { "The team and contributors, who made the emulator everything here is built on.", "shadPS4", hub + "shadps4-emu/shadPS4", 100 },
                new object[] { "The version of shadPS4 that AstroQuest started from.", "zenithblue-oss/shadps4-arm64", hub + "zenithblue-oss/shadps4-arm64", 260 },
                new object[] { "For their contributions to AstroQuest.",
                    "evertec82", hub + "evertec82", 90, "elliotttate", hub + "elliotttate", 90, "ODevStudio", hub + "ODevStudio", 100, "Clodo76", hub + "Clodo76", 90 },
                new object[] { "For Vulkan and the OpenXR SDK (Apache 2.0).", "The Khronos Group", "https://www.khronos.org/", 150, "OpenXR SDK", hub + "KhronosGroup/OpenXR-SDK", 110 }
            };
            int y = 14;
            for (int i = 0; i < rows.Length; i++)
            {
                int x = 18, lines = i == 0 ? 2 : 1;
                for (int k = 1; k < rows[i].Length; k += 3)
                {
                    Link l = new Link((string)rows[i][k], (string)rows[i][k + 1], i == 0 ? 11.5f : 10.5f, FontStyle.Bold);
                    l.SetBounds(x, y, (int)rows[i][k + 2], 24);
                    x += (int)rows[i][k + 2] + 10;
                    card.Controls.Add(l);
                }
                Label what = Look.Label((string)rows[i][0], 9.5f, FontStyle.Regular, Look.Dim);
                what.SetBounds(15, y + 25, 606, 19 * lines + 3);
                card.Controls.Add(what);
                y += 47 + 19 * lines;
            }
            Label note = Look.Label("None of them are responsible for this build. Please report its problems on its own page, not to them.\nLicence: GPL-2.0-or-later. Star Wars and Battlefront belong to their owners.\n" + Yours, 9f, FontStyle.Regular, Look.Dim);
            note.SetBounds(41, 464, 700, 56);
            Push home = new Push("BACK", Kind.Normal), page = new Push("PROJECT PAGE", Kind.Normal);
            home.SetBounds(40, 530, 128, 44);
            home.Click += delegate { ShowOptions(); };
            page.SetBounds(180, 530, 160, 44);
            page.Click += delegate { Open(Project); };
            credits.Controls.AddRange(new Control[] { big, under2, card, note, home, page });
            credits.Visible = false;
        }

        void ShowCredits()
        {
            credits.Visible = true;
            setup.Visible = play.Visible = options.Visible = false;
        }

        void ShowFlight(bool stick)
        {
            flight.Open(stick);
            flight.Visible = true;
            setup.Visible = play.Visible = options.Visible = false;
        }

        /// <summary>Back to where it was opened from.</summary>
        void LeaveFlight() { if (fromOptions) ShowOptions(); else ShowPage(false); }

        void ShowOptions()
        {
            options.Open();
            options.Visible = true;
            setup.Visible = play.Visible = flight.Visible = credits.Visible = false;
        }

        StickDevice stickThere;

        /// <summary>Asked beside the window: some devices take their time to answer.</summary>
        void LookForStick()
        {
            if (running || !play.Visible) return;
            ThreadPool.QueueUserWorkItem(delegate
            {
                StickDevice d = null;
                try { d = StickPage.Pick(Sticks.All(), StickSettings.Exists ? StickSettings.Load().Device : ""); } catch (Exception) { }
                Later(delegate { stickThere = d; ShowStick(); });
            });
        }

        void ShowStick()
        {
            // (The options are in the same file. It is only set up once there is a device in it.)
            StickSettings set = StickSettings.Exists ? StickSettings.Load() : null;
            bool ready = set != null && set.Device != "", on = set != null && set.On;
            stick.Visible = !place.Visible && (on || (stickThere != null && !ready));
            string named = stickThere == null || stickThere.Name == Sticks.Generic ? "" : ": " + stickThere.Name;
            stick.Text = stickThere == null ? "The flight stick is not connected" : on ? "Playing with the flight stick" + named : "Flight stick found" + named + ". Set it up";
        }

        void SwitchMusic() { saved["music"] = MusicOn ? "off" : "on"; ShowSound(); }

        bool InVr { get { return screen.Index == 0; } }
        bool MusicOn { get { return Value("music") != "off"; } }

        /// <summary>Insert shows where to begin, for testing.</summary>
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyData == Keys.Insert && play.Visible)
            {
                e.Handled = e.SuppressKeyPress = true;
                debugLabel.Visible = place.Visible = !place.Visible;
                playNote.Visible = vr.Visible = !place.Visible;
                ShowStick();
                place.Index = 0;
            }
            if (e.KeyCode == Keys.Escape && flight.Visible) { e.Handled = true; if (!flight.Stop()) LeaveFlight(); }
            else if (e.KeyCode == Keys.Escape && options.Visible) { e.Handled = true; ShowPage(false); }
            else if (e.KeyCode == Keys.Escape && credits.Visible) { e.Handled = true; ShowOptions(); }
            base.OnKeyDown(e);
        }

        [DllImport("dwmapi.dll")]
        static extern int DwmSetWindowAttribute(IntPtr window, int what, ref int value, int size);

        [DllImport("shell32.dll")]
        static extern void SHChangeNotify(int what, uint how, IntPtr one, IntPtr two);

        /// <summary>Windows remembers the icon of a file. Once for each new one it is told to look again.</summary>
        void NewIcon()
        {
            const string icon = "x-wing";
            if (Value("icon") == icon || Environment.OSVersion.Platform != PlatformID.Win32NT) return;
            try { SHChangeNotify(0x08000000, 0, IntPtr.Zero, IntPtr.Zero); } catch (Exception) { return; }
            saved["icon"] = icon;
        }

        protected override void OnHandleCreated(EventArgs e)
        {
            base.OnHandleCreated(e);
            // A dark title bar, where Windows has one.
            int on = 1;
            try { if (DwmSetWindowAttribute(Handle, 20, ref on, 4) != 0) DwmSetWindowAttribute(Handle, 19, ref on, 4); } catch (Exception) { }
        }

        string artFrom, heard;
        void ShowArt()
        {
            string built = Path.Combine(Places.Addons, Places.Dlc);
            string from = File.Exists(Path.Combine(built, "sce_sys", "icon0.png")) ? built : dlc.Found;
            if (from == artFrom && setup.Art != null) return;
            artFrom = from;
            Image art = Look.Art(from);
            setup.Art = play.Art = credits.Art = flight.Art = options.Art = art;
        }

        void ShowSound()
        {
            sound.On = sound2.On = MusicOn;
            Music.Beside = game.Found;
            if (MusicOn && !running) Music.Play(); else Music.Stop();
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

        void ShowSaved()
        {
            size.Value = Value("resolution");
            full.On = Value("fullscreen") == "on";
            wide.Value = Value("resolution_monitor");
            // As the headset refreshes, until something else is chosen.
            rate.Value = saved.ContainsKey("fps") ? Value("fps") : "auto";
            screenRate.Value = Value("fps_monitor");
            screen.Index = Value("play_on") == "monitor" ? 1 : 0;
        }

        void Write()
        {
            foreach (FolderRow r in new[] { game, update, dlc, modules }) saved[r.Key] = r.Folder;
            saved["resolution"] = size.Value;
            saved["resolution_monitor"] = wide.Value;
            saved["fps"] = rate.Value;
            saved["fps_monitor"] = screenRate.Value;
            saved["fullscreen"] = full.On ? "on" : "off";
            saved["play_on"] = InVr ? "headset" : "monitor";
            if (Value("music") == "") saved["music"] = "on";
            StringBuilder s = new StringBuilder();
            foreach (KeyValuePair<string, string> p in saved) s.Append(p.Key).Append('=').Append(p.Value).Append("\r\n");
            try { File.WriteAllText(Places.Settings, s.ToString(), new UTF8Encoding(false)); }
            catch (Exception e)
            {
                if (!(e is IOException) && !(e is UnauthorizedAccessException)) throw;
                Tell("The launcher cannot write in its own folder:\n" + Places.Root + "\n\nMove it to a normal folder, not Program Files.");
            }
        }

        void Tell(string text) { MessageBox.Show(this, text, "Star Wars Rogue One VR Mission Launcher", MessageBoxButtons.OK, MessageBoxIcon.Information); }

        static void Open(string what)
        {
            try { Process.Start(what); } catch (Exception) { }
        }

        void ShowPage(bool folders)
        {
            int state = Builder.State();
            setupFromOptions = false;
            setup.Visible = folders;
            play.Visible = !folders;
            credits.Visible = false;
            flight.Visible = options.Visible = false;
            LookForStick();
            back.Visible = state != 0 && !busy;
            setupTitle.Text = state == 1
                ? "This version needs other parts of the game. Press Build once more. Your saves are kept."
                : "Choose your own files, then press Build. It is needed only once.";
            SetupChanged();
            ShowArt();
            ShowSound();
        }

        void SetupChanged()
        {
            if (build == null || modules == null) return;   // still being made
            build.Enabled = !busy && game.Ready && update.Ready && dlc.Ready && modules.Ready;
            build.Text = build.Enabled || busy ? "BUILD" : "CHOOSE THE FOLDERS FIRST";
            if (setup.Visible) ShowArt();
            if (IsHandleCreated && game.Found != null && game.Found != heard)
            {
                // The sounds are in the game that was just chosen.
                heard = game.Found;
                RogueOneVr.Click.Prepare(heard);
                ShowSound();
            }
        }

        /// <summary>No question about the headset now, or the next one at once.</summary>
        void Pause() { Headset.Paused = busy || running || WindowState == FormWindowState.Minimized; }

        /// <summary>Says whether there is a headset, which only matters when it is played on one.</summary>
        void ShowVr()
        {
            string hertz = rate.Value == "" ? "60" : rate.Value;
            string help = (rate.Value == "auto" ? "The game runs at your headset's own rate" : "Set it to " + hertz + " Hz" + (rate.Value == "" ? " if it can do that" : ", or choose another frame rate")) + ".\nHold OPTIONS or press Home to reset the view.";
            const string itself = "\nPLAY can be pressed as soon as it is found.";
            string say = "";
            Color color = Look.Bad;
            bool can = false;
            switch (seen)
            {
                case Seen.Looking: say = "Looking for a VR headset..."; color = Look.Dim; break;
                case Seen.Found: say = "VR Headset Found - " + headset; color = Look.Good; can = true; break;
                case Seen.None: say = "No VR Headset Found"; help = "Connect your headset and start its software." + itself; break;
                case Seen.NoSteamVr: say = "SteamVR Is Not Running"; help = "Start SteamVR with your headset connected." + itself; break;
                case Seen.NoSoftware: say = "No VR Software Found"; help = "Install your headset's software and make it the\nOpenXR runtime of Windows in its settings."; break;
                case Seen.NoVulkan: say = "This VR Software Cannot Be Used"; help = "It does not support Vulkan through OpenXR. Choose\nanother OpenXR runtime, such as SteamVR."; break;
                default: say = "VR headset could not be checked"; color = Look.Dim; can = true; help = "Start your headset's software first" + (rate.Value == "auto" ? "" : ", at " + hertz + " Hz if it can") + ".\nHold OPTIONS or press Home to reset the view."; break;
            }
            if (!InVr)
            {
                say = "A normal flat picture on your desktop";
                color = Look.Good;
                help = "In the hangar, look around with a stick or the mouse.\nR3 faces the front again.";
            }
            sizeLabel.Text = InVr ? "RESOLUTION FOR EACH EYE" : "RESOLUTION";
            size.Visible = rate.Visible = InVr;
            wide.Visible = full.Visible = screenRate.Visible = !InVr;
            vr.Show(say, color);
            playNote.Text = help;
            can |= !InVr;
            start.Enabled = can && !running;
            start.Text = running ? "PLAYING" : can || seen == Seen.Looking ? "PLAY" : "NO VR HEADSET";
        }

        void Working(bool on)
        {
            busy = on;
            Pause();
            step.Visible = percent.Visible = bar.Visible = stopBuild.Visible = on;
            build.Visible = !on;
            foreach (FolderRow r in new[] { game, update, dlc, modules }) r.Enabled = !on;
            back.Visible = !on && Builder.State() != 0;
            newVersion.Enabled = window.Enabled = !on;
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
                try { if (p.Id != Headset.Asking && p.ProcessName.StartsWith("shadPS4-Rogue_One", StringComparison.OrdinalIgnoreCase)) return true; }
                catch (Exception) { }
            return false;
        }

        void StartBuild()
        {
            if (GameRuns()) { Tell("Close the game first."); return; }
            Write();
            builder = new Builder();
            builder.Game = game.Found;
            builder.Update = update.Folder == "" ? Finder.UpdateBeside(game.Found) : update.Found;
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
            if (!start.Enabled) return;
            if (running || GameRuns()) { Tell("The game is already running."); return; }
            Write();
            string system = Environment.GetFolderPath(Environment.SpecialFolder.System);
            if (Environment.OSVersion.Platform == PlatformID.Win32NT &&
                (!File.Exists(Path.Combine(system, "vcruntime140_1.dll")) || !File.Exists(Path.Combine(system, "msvcp140.dll"))))
            {
                if (MessageBox.Show(this, "Microsoft's Visual C++ runtime is missing. Open the download page?", "Star Wars Rogue One VR Mission Launcher", MessageBoxButtons.YesNo) == DialogResult.Yes)
                    Open("https://aka.ms/vs/17/release/vc_redist.x64.exe");
                return;
            }
            Process p;
            try
            {
                if (!File.Exists(Places.Emulator)) throw new UserError("The emulator is missing:\n" + Places.Emulator + "\n\nIf your antivirus removed it, allow it and unzip the launcher again.");
                byte[] now = File.ReadAllBytes(Places.StartFile);
                byte[] want = StartSettings.WithScale(now, InVr ? size.Value : "1.0");
                want = StartSettings.WithStart(want, place.Value);
                int late;
                want = StartSettings.WithDelay(want, int.TryParse(Value("delay"), out late) && late >= 0 && late <= 99 ? late : OptionsPage.UsualDelay);

                if (StartSettings.Sha(now) != StartSettings.Sha(want)) File.WriteAllBytes(Places.StartFile, want);
                Player.Name = player.Box.Text;
                player.Box.Text = Player.Name;
                ProcessStartInfo how = Command(Places.Emulator, Path.Combine(Places.Game, "eboot.bin"), InVr, wide.Value, full.On, InVr ? rate.Value : screenRate.Value);
                int head;   // in percent too
                if (!int.TryParse(Value("head"), out head) || head < 0 || head > 100) head = OptionsPage.UsualHead;
                if (InVr) how.EnvironmentVariables["SHADPS4_VR_HEAD_MOVES"] = head.ToString();
                // The cockpit tips a little further instead when the ship goes up or down.
                if (InVr && head < 100) how.EnvironmentVariables["SHADPS4_VR_HEAD_TIPS"] = "125";
                how.EnvironmentVariables["SHADPS4_VR_RECENTER_HINT"] = "0";
                how.EnvironmentVariables["SHADPS4_VR_LAUNCHER"] = "1";
                int fast;   // in percent
                if (int.TryParse(Value("roll_speed"), out fast) && fast > 100) how.EnvironmentVariables["SHADPS4_VR_ROLL_SPEED"] = Math.Min(fast, 125).ToString();
                if (int.TryParse(Value("aim_speed"), out fast) && fast > 100) how.EnvironmentVariables["SHADPS4_VR_AIM_SPEED"] = Math.Min(fast, 125).ToString();
                p = Process.Start(how);
            }
            catch (Exception e)
            {
                Tell(e is UserError ? e.Message : "The game could not be started:\n" + e.Message);
                return;
            }
            running = true;
            ShowVr();
            Music.Stop();
            DateTime began = DateTime.Now;
            Thread t = new Thread((ThreadStart)delegate
            {
                p.WaitForExit();
                double seconds = (DateTime.Now - began).TotalSeconds;
                Later(delegate
                {
                    running = false;
                    // The game's own menu has the same options, and keeps them in the same file.
                    Read();
                    ShowSaved();
                    ShowVr();
                    place.Index = 0;
                    ShowSound();
                    if (WindowState == FormWindowState.Minimized) WindowState = FormWindowState.Normal;
                    Activate();
                    Pause();
                    if (seconds < 15) Tell("The game closed right after it started. \"Open the log\" shows why, in its last lines.");
                });
            });
            t.IsBackground = true;
            t.Start();
            WindowState = FormWindowState.Minimized;
        }

        public static ProcessStartInfo Command(string exe, string eboot, bool vr, string screen, bool full, string fps)
        {
            ProcessStartInfo i = new ProcessStartInfo(exe, "-g \"" + eboot + "\"" + (vr ? "" : full ? " -f true" : " -f false"));
            i.WorkingDirectory = Places.Root;   // its "user" folder is looked for here
            i.UseShellExecute = false;
            i.CreateNoWindow = true;
            List<string> old = new List<string>();
            foreach (string k in i.EnvironmentVariables.Keys) if (k.StartsWith("SHADPS4_", StringComparison.OrdinalIgnoreCase)) old.Add(k);
            foreach (string k in old) i.EnvironmentVariables.Remove(k);
            i.EnvironmentVariables["SHADPS4_OPENXR"] = vr ? "1" : "0";
            if (!vr) i.EnvironmentVariables["SHADPS4_VR_FLAT_SIZE"] = screen;
            if (fps != "") i.EnvironmentVariables["SHADPS4_VR_FPS"] = fps;
            i.EnvironmentVariables["SDL_JOYSTICK_HIDAPI_PS4"] = "1";
            i.EnvironmentVariables["SDL_JOYSTICK_ENHANCED_REPORTS"] = "1";
            Directory.CreateDirectory(Places.User);
            return i;
        }

        /// <summary>At the start only a newer version is mentioned. When asked for, every answer is.</summary>
        void LookForUpdate(bool asked)
        {
            check.Enabled = false;
            check.Text = "Checking for updates...";
            Thread t = new Thread((ThreadStart)delegate
            {
                Release r = null;
                bool reached = true;
                try { r = Updater.Find(); } catch (Exception) { reached = false; }
                Later(delegate
                {
                    check.Enabled = true;
                    check.Text = r != null ? "Version " + r.Version + " is available" : reached ? "You have the latest version" : asked ? "Could not check for updates" : "Check for updates";
                    if (r == null) return;
                    found = r;
                    newVersion.Text = "UPDATE TO " + r.Version;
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
            Work(delegate { lock (Headset.Gate) Updater.Install(found, Progress, delegate { return stopUpdate; }); }, delegate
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
                if (MessageBox.Show(this, "Stop what is being done and close?", "Star Wars Rogue One VR Mission Launcher", MessageBoxButtons.YesNo) != DialogResult.Yes) { e.Cancel = true; return; }
                stopUpdate = true;
                if (builder != null) builder.Stop = true;
            }
            else
            {
                if (!running) Write();   // else the game may have changed it since
                try { if (Builder.State() != 0 && !running) Player.Name = player.Box.Text; } catch (Exception) { }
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
            if (args.Length > 0 && args[0] != "--setup" && args[0] != "--options") return Tests.Run(args);
#endif
            bool first;
            using (Mutex one = new Mutex(true, "RogueOneVrLauncher", out first))
            {
                // An update or another window size starts the new one while the old one closes.
                if (!first) try { one.WaitOne(1500); } catch (AbandonedMutexException) { }
                Updater.Tidy();
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                Application.Run(new MainWindow(Array.IndexOf(args, "--setup") >= 0, Array.IndexOf(args, "--options") >= 0));
            }
            return 0;
        }
    }
}
