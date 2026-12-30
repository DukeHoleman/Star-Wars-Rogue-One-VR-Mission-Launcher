// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A flight stick in place of a gamepad: which one there is, what it says, and what does what.
// The emulator reads the same file, see src/input/flight_stick.h.

using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;
using Microsoft.Win32;

namespace RogueOneVr
{
    class StickDevice
    {
        public int Id, Vendor, Product;
        public string Name;
        public string Key { get { return Vendor.ToString("x4") + ":" + Product.ToString("x4"); } }
    }

    class StickNow
    {
        public float[] Axes = new float[6];   // -1 to 1
        public uint Buttons;
        public int Hat = -1;                  // hundredths of a degree from the top, -1 if free
    }

    static class Sticks
    {
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        struct Caps
        {
            public ushort Vendor, Product;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string Name;
            public uint XMin, XMax, YMin, YMax, ZMin, ZMax, Buttons, PeriodMin, PeriodMax;
            public uint RMin, RMax, UMin, UMax, VMin, VMax, Has, MaxAxes, Axes, MaxButtons;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string RegKey;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string Oem;
        }

        [StructLayout(LayoutKind.Sequential)]
        struct Info
        {
            public uint Size, Flags, X, Y, Z, R, U, V, Buttons, ButtonNumber, Hat, Reserved1, Reserved2;
        }

        [DllImport("winmm.dll")]
        static extern uint joyGetNumDevs();
        [DllImport("winmm.dll", CharSet = CharSet.Unicode)]
        static extern uint joyGetDevCapsW(IntPtr id, ref Caps caps, uint size);
        [DllImport("winmm.dll")]
        static extern uint joyGetPosEx(uint id, ref Info info);

        [DllImport("winmm.dll")]
        static extern uint joyConfigChanged(uint flags);
        [DllImport("user32.dll")]
        static extern uint GetRawInputDeviceList(IntPtr list, ref uint count, uint size);

        static uint devices;
        static int lookAgain;

        /// <summary>Windows makes its list of sticks once for each program. One that is connected later is not in it until Windows is told to look again.</summary>
        static void LookAgain()
        {
            uint count = 0;
            if (GetRawInputDeviceList(IntPtr.Zero, ref count, (uint)(IntPtr.Size == 8 ? 16 : 8)) != 0) return;
            if (devices != 0 && count != devices) lookAgain = 3;   // it may take a moment until the new one answers
            devices = count;
            if (lookAgain > 0) { lookAgain--; joyConfigChanged(0); }
        }

        static readonly Dictionary<int, Caps> known = new Dictionary<int, Caps>();
#if TEST
        static readonly string Pretend = Environment.GetEnvironmentVariable("TEST_STICK");
#endif

        static bool Ask(int id, out Info info)
        {
            info = new Info();
            info.Size = (uint)Marshal.SizeOf(typeof(Info));
            info.Flags = 0xFF;
            return joyGetPosEx((uint)id, ref info) == 0;
        }

        /// <summary>Everything Windows has as a joystick, without the gamepads and wheels.</summary>
        public static List<StickDevice> All()
        {
            List<StickDevice> all = new List<StickDevice>();
#if TEST
            if (Pretend != null)
            {
                if (File.Exists(Pretend)) { StickDevice p = new StickDevice(); p.Vendor = 0x44f; p.Product = 0xb67b; p.Name = "T.Flight Hotas 4"; all.Add(p); }
                return all;
            }
#endif
            if (Environment.OSVersion.Platform != PlatformID.Win32NT) return all;
            lock (known) LookAgain();
            uint count = joyGetNumDevs();
            for (int i = 0; i < count; i++)
            {
                Info info;
                Caps c = new Caps();
                if (!Ask(i, out info) || joyGetDevCapsW((IntPtr)i, ref c, (uint)Marshal.SizeOf(typeof(Caps))) != 0) continue;
                lock (known) known[i] = c;
                // Microsoft, Sony, Nintendo, Valve, 8BitDo: gamepads, which work as they are.
                if (Array.IndexOf(new[] { 0x045e, 0x054c, 0x057e, 0x28de, 0x2dc8 }, (int)c.Vendor) >= 0) continue;
                StickDevice d = new StickDevice();
                d.Id = i;
                d.Vendor = c.Vendor;
                d.Product = c.Product;
                d.Name = NameOf(c);
                string low = d.Name.ToLowerInvariant();
                bool other = false;
                foreach (string w in new[] { "wheel", "pedal", "shifter", "handbrake", "racing" }) other |= low.Contains(w);
                if (!other) all.Add(d);
            }
            return all;
        }

        public const string Generic = "Flight Stick";

        /// <summary>Names that any device could have, like "USB Joystick".</summary>
        public static bool SaysNothing(string name)
        {
            foreach (string w in name.ToLowerInvariant().Split(' ', '-', '_', '(', ')', '.', ','))
                if (w != "" && Array.IndexOf(new[] { "usb", "joystick", "stick", "flight", "generic", "hid", "pc", "game", "controller", "device", "driver", "microsoft", "compliant", "for", "windows" }, w) < 0) return false;
            return true;
        }

        static string NameOf(Caps c)
        {
            string key = "System\\CurrentControlSet\\Control\\MediaProperties\\PrivateProperties\\Joystick\\OEM\\VID_" + c.Vendor.ToString("X4") + "&PID_" + c.Product.ToString("X4");
            foreach (RegistryKey root in new[] { Registry.CurrentUser, Registry.LocalMachine })
                try
                {
                    using (RegistryKey k = root.OpenSubKey(key))
                    {
                        string name = k == null ? null : k.GetValue("OEMName") as string;
                        if (!string.IsNullOrEmpty(name) && !SaysNothing(name)) return name.Trim();
                    }
                }
                catch (Exception) { }
            // Windows does not know its name: some common ones.
            switch (c.Vendor << 16 | c.Product)
            {
                case 0x044fb67b: case 0x044fb67c: return "T.Flight Hotas 4";
                case 0x044fb108: return "T.Flight Hotas X";
                case 0x044fb10a: return "T.16000M";
                case 0x044f0402: return "HOTAS Warthog";
                case 0x046dc215: return "Extreme 3D Pro";
            }
            return Generic;
        }

        static float Part(uint value, uint low, uint high)
        {
            return high <= low ? 0 : Math.Max(-1f, Math.Min(1f, ((float)value - low) / ((float)high - low) * 2 - 1));
        }

        public static StickNow Read(StickDevice d)
        {
            StickNow n = new StickNow();
#if TEST
            if (Pretend != null)
            {
                if (!File.Exists(Pretend)) return null;
                string[] p = File.ReadAllText(Pretend).Trim().Split(' ');
                for (int i = 0; i < 6; i++) n.Axes[i] = float.Parse(p[i], System.Globalization.CultureInfo.InvariantCulture);
                n.Buttons = uint.Parse(p[6]);
                n.Hat = int.Parse(p[7]);
                return n;
            }
#endif
            Info f;
            Caps c;
            lock (known) if (!known.TryGetValue(d.Id, out c)) return null;
            if (!Ask(d.Id, out f)) return null;
            n.Axes[0] = Part(f.X, c.XMin, c.XMax);
            n.Axes[1] = Part(f.Y, c.YMin, c.YMax);
            n.Axes[2] = (c.Has & 1) != 0 ? Part(f.Z, c.ZMin, c.ZMax) : 0;
            n.Axes[3] = (c.Has & 2) != 0 ? Part(f.R, c.RMin, c.RMax) : 0;
            n.Axes[4] = (c.Has & 4) != 0 ? Part(f.U, c.UMin, c.UMax) : 0;
            n.Axes[5] = (c.Has & 8) != 0 ? Part(f.V, c.VMin, c.VMax) : 0;
            n.Buttons = f.Buttons;
            n.Hat = (c.Has & 16) != 0 && f.Hat <= 35999 ? (int)f.Hat : -1;
            return n;
        }
    }

    /// <summary>What does what. Kept in user\flightstick.ini.</summary>
    class StickSettings
    {
        public const string Hotas = "Default (T.Flight Hotas 4)", Standard = "Standard";
        public bool On, Keyboard, GamepadNoDeadZone, Roll, MouseReversed, HeadTilt = true;
        public int MouseSpeed = 100;   // percent
        public string Device = "", Profile = Standard;
        public readonly PadSettings Pad = new PadSettings();
        public readonly KeySettings Keys = new KeySettings();
        public readonly Dictionary<string, string> Map = new Dictionary<string, string>();

        static string PathOf { get { return Path.Combine(Places.User, "flightstick.ini"); } }
        static string Folder { get { return Path.Combine(Places.User, "controls"); } }
        public static bool Exists { get { return File.Exists(PathOf); } }

        /// <summary>The T.Flight Hotas 4 has one model number for each place of its switch.</summary>
        public static bool IsHotas4(string device) { return device == "044f:b67b" || device == "044f:b67c"; }

        /// <summary>What a device begins with.</summary>
        public static string BuiltIn(string device) { return IsHotas4(device) ? Hotas : Standard; }

        static bool IsBuiltIn(string name) { return name.Equals(Hotas, StringComparison.OrdinalIgnoreCase) || name.Equals(Standard, StringComparison.OrdinalIgnoreCase); }

        /// <summary>For any other flight stick: what is under the fingers first, then the rest in order.</summary>
        static readonly string[] Others =
        {
            "right_x=X+", "right_y=Y+", "left_y=Z+", "left_x=R+", "r2=B1", "l2=B2", "r3=B12", "l3=B11", "square=B9", "cross=B6",
            "circle=B7", "triangle=B5", "r1=B3", "l1=B4", "touchpad=B10", "options=B8", "up=HU", "right=HR", "down=HD", "left=HL"
        };

        /// <summary>Only for the T.Flight Hotas 4.</summary>
        static readonly string[] Hotas4 =
        {
            "right_x=X+", "right_y=Y+", "left_y=Z+", "left_x=R+", "r2=B1", "l2=B3", "r3=B10", "l3=B4", "square=B5", "cross=B6",
            "circle=B7", "triangle=B8", "r1=B2", "l1=B9", "touchpad=B11", "options=B12", "up=HU", "right=HR", "down=HD", "left=HL"
        };

        public StickSettings() { Usually(Standard); }

        void Usually(string name)
        {
            Map.Clear();
            foreach (string l in name == Hotas ? Hotas4 : Others) Map[l.Substring(0, l.IndexOf('='))] = l.Substring(l.IndexOf('=') + 1);
        }

        void Take(string path)
        {
            foreach (string line in File.ReadAllLines(path, Encoding.UTF8))
            {
                int i = line.IndexOf('=');
                if (i <= 0) continue;
                string k = line.Substring(0, i).Trim(), v = line.Substring(i + 1).Trim();
                if (k == "on") On = v == "1";
                else if (k == "device") Device = v;
                else if (k == "profile") Profile = v.StartsWith("Duke's Default") ? Hotas : v;   // as it was called at first
                else if (k.StartsWith("pad_")) Pad.Take(k, v);
                else if (k.StartsWith("key_")) Keys.Take(k.Substring(4), v);
                else if (k == "keyboard") Keyboard = v == "1";
                else if (k == "mouse_speed") { int n; if (int.TryParse(v, out n) && n >= 10 && n <= 500) MouseSpeed = n; }
                else if (k == "mouse_reverse") MouseReversed = v == "1";
                else if (k == "roll") Roll = v == "1";
                else if (k == "head_tilt") HeadTilt = v != "0";
                else if (k == "gamepad_no_dead_zone") GamepadNoDeadZone = v == "1";
                else if (Map.ContainsKey(k)) Map[k] = v;
            }
        }

        public static StickSettings Load()
        {
            StickSettings s = new StickSettings();
            s.Profile = "";
            try { if (Exists) s.Take(PathOf); } catch (IOException) { }
            if (!PadSettings.Profiles().Contains(s.Pad.Profile)) s.Pad.Profile = PadSettings.Default;
            s.Pad.NameIt();   // the game may have changed it too
            if (!Profiles().Contains(s.Profile)) s.Profile = BuiltIn(s.Device);
            return s;
        }

        string Controls()
        {
            StringBuilder b = new StringBuilder("no_dead_zone=1\r\ndirect_throttle=1\r\n");
            foreach (KeyValuePair<string, string> p in Map) b.Append(p.Key).Append('=').Append(p.Value).Append("\r\n");
            return b.ToString();
        }

        public void Save()
        {
            Directory.CreateDirectory(Places.User);
            File.WriteAllText(PathOf, "on=" + (On ? "1" : "0") + "\r\nkeyboard=" + (Keyboard && !On ? "1" : "0") + "\r\nmouse_speed=" + MouseSpeed + "\r\nmouse_reverse=" + (MouseReversed ? "1" : "0") + "\r\n" + Keys.Controls() + "device=" + Device + "\r\nprofile=" + Profile + "\r\ngamepad_no_dead_zone=" + (GamepadNoDeadZone ? "1" : "0") + "\r\nroll=" + (Roll ? "1" : "0") + "\r\nhead_tilt=" + (HeadTilt ? "1" : "0") + "\r\npad_profile=" + Pad.Profile + "\r\n" + Pad.Controls() + Controls(), new UTF8Encoding(false));
        }

        /// <summary>Another device than before: its own profile, unless the player chose one he made.</summary>
        public void For(string device)
        {
            bool own = Profile != "" && !IsBuiltIn(Profile);
            string was = BuiltIn(Device);
            bool first = Device == "";
            Device = device;
            if (!own && (first || was != BuiltIn(device))) UseProfile(BuiltIn(device));
        }

        /// <summary>Those that come with the launcher first, then the player's own.</summary>
        public static List<string> Profiles()
        {
            List<string> all = new List<string>();
            try
            {
                if (Directory.Exists(Folder)) foreach (string f in Directory.GetFiles(Folder, "*.ini"))
                    if (!IsBuiltIn(Path.GetFileNameWithoutExtension(f))) all.Add(Path.GetFileNameWithoutExtension(f));
            }
            catch (Exception) { }
            all.Sort(StringComparer.CurrentCultureIgnoreCase);
            all.Insert(0, Standard);
            all.Insert(0, Hotas);
            return all;
        }

        public void UseProfile(string name)
        {
            Usually(name);
            string on = Device;
            bool was = On;
            if (!IsBuiltIn(name)) Take(Path.Combine(Folder, name + ".ini"));
            Device = on;
            On = was;
            Profile = name;
        }

        /// <summary>Whether anything is different from the profile that was chosen.</summary>
        public bool Differs()
        {
            StickSettings s = new StickSettings();
            s.Device = Device;
            try { s.UseProfile(Profile); } catch (Exception) { return true; }
            return s.Controls() != Controls();
        }

        /// <summary>A name that can be a file's, or "" if nothing is left of it.</summary>
        public static string Clean(string name)
        {
            StringBuilder b = new StringBuilder();
            foreach (char c in name) if (c >= ' ' && Array.IndexOf(Path.GetInvalidFileNameChars(), c) < 0 && "\\/:*?\"<>|=".IndexOf(c) < 0) b.Append(c);
            string s = b.ToString().Trim().TrimEnd('.', ' ');
            return s.Length > 30 ? s.Substring(0, 30).Trim() : s;
        }

        /// <summary>One that comes with the launcher.</summary>
        public bool Fixed { get { return IsBuiltIn(Profile); } }
        public static bool Taken(string name) { return IsBuiltIn(name); }

        public void SaveProfile(string name)
        {
            Directory.CreateDirectory(Folder);
            File.WriteAllText(Path.Combine(Folder, name + ".ini"), Controls(), new UTF8Encoding(false));
            Profile = name;
        }

        public void DeleteProfile()
        {
            if (Fixed) return;
            File.Delete(Path.Combine(Folder, Profile + ".ini"));
            UseProfile(BuiltIn(Device));
        }

        public static string Words(string source)
        {
            if (string.IsNullOrEmpty(source)) return "nothing";
            if (source[0] == 'B') return "Button " + source.Substring(1);
            if (source[0] == 'H') return "Hat " + (source == "HU" ? "up" : source == "HR" ? "right" : source == "HD" ? "down" : "left");
            return "Axis " + source[0];
        }

        /// <summary>Where the axis stands, as the controller's stick: 1 is right or down.</summary>
        public float Axis(string key, StickNow n)
        {
            string s = Map[key];
            int i = s.Length == 2 ? "XYZRUV".IndexOf(s[0]) : -1;
            return i < 0 || n == null ? 0 : s[1] == '-' ? -n.Axes[i] : n.Axes[i];
        }

        public bool Held(string key, StickNow n)
        {
            string s = Map[key];
            if (n == null || s.Length < 2) return false;
            int b;
            if (s[0] == 'B') return int.TryParse(s.Substring(1), out b) && b >= 1 && b <= 32 && (n.Buttons >> (b - 1) & 1) != 0;
            return s[0] == 'H' && HatHeld(n.Hat, "URDL".IndexOf(s[1]));
        }

        public static bool HatHeld(int hat, int side)
        {
            if (hat < 0 || side < 0) return false;
            int away = Math.Abs(hat - side * 9000);
            return Math.Min(away, 36000 - away) <= 4500;
        }
    }

    /// <summary>Which of the gamepad's sticks does what. Kept in the same file.</summary>
    class PadSettings
    {
        public const string Default = "Default", Alternate = "Alternate";
        public static readonly string[] Keys = { "pad_right_x", "pad_right_y", "pad_left_y", "pad_left_x" };
        public static readonly string[] Axes = { "LX", "LY", "RX", "RY" };
        public string Profile = Default;
        /// <summary>The button that turns auto level on and off.</summary>
        public string Level = "r3";
        /// <summary>And the one for the targeting computer in the cockpit.</summary>
        public string Target = "up";
        static readonly string[] Buttons = { "r3", "l3", "square", "up", "down", "left", "right" };
        /// <summary>For each stick of the game the gamepad's, + the same way or - the other way.</summary>
        public readonly Dictionary<string, string> Map = new Dictionary<string, string>();

        static string Folder { get { return Path.Combine(Path.Combine(Places.User, "controls"), "gamepad"); } }

        public PadSettings() { Usually(Default); }

        static bool IsBuiltIn(string name) { return name.Equals(Default, StringComparison.OrdinalIgnoreCase) || name.Equals(Alternate, StringComparison.OrdinalIgnoreCase); }

        void Usually(string name)
        {
            bool other = name == Alternate;
            Level = "r3";
            Target = "up";
            Map["pad_left_x"] = other ? "RX+" : "LX+";    // roll
            Map["pad_left_y"] = "LY+";                    // energy
            Map["pad_right_x"] = other ? "LX+" : "RX+";   // left and right
            Map["pad_right_y"] = "RY+";                   // up and down
        }

        public void Take(string key, string value)
        {
            if (key == "pad_profile") Profile = value;
            else if (key == "pad_level") { if (Array.IndexOf(Buttons, value) >= 0) Level = value; }
            else if (key == "pad_target") { if (value == "none" || Array.IndexOf(Buttons, value) >= 0) Target = value; }
            else if (Map.ContainsKey(key) && value.Length == 3 && Array.IndexOf(Axes, value.Substring(0, 2)) >= 0) Map[key] = value;
        }

        /// <summary>What did it before takes over what this one did.</summary>
        public void Choose(string key, string axis)
        {
            string old = Map[key].Substring(0, 2);
            foreach (string k in Keys) if (k != key && Map[k].StartsWith(axis)) Map[k] = old + Map[k][2];
            Map[key] = axis + Map[key][2];
        }

        /// <summary>And if that makes it one of the two that come with the launcher, it is called so.</summary>
        public void RollWith(string axis)
        {
            Choose("pad_left_x", axis);
            NameIt();
        }

        public void NameIt()
        {
            string was = Profile;
            if (!IsBuiltIn(was) || !Differs()) return;
            Profile = was == Default ? Alternate : Default;
            if (Differs()) Profile = was;
        }

        public void Reverse(string key) { Map[key] = Map[key].Substring(0, 2) + (Map[key][2] == '-' ? "+" : "-"); }

        public string Controls()
        {
            StringBuilder b = new StringBuilder();
            foreach (string k in Keys) b.Append(k).Append('=').Append(Map[k]).Append("\r\n");
            return b.Append("pad_level=").Append(Level).Append("\r\npad_target=").Append(Target).Append("\r\n").ToString();
        }

        public static List<string> Profiles()
        {
            List<string> all = new List<string>();
            try
            {
                if (Directory.Exists(Folder)) foreach (string f in Directory.GetFiles(Folder, "*.ini"))
                    if (!IsBuiltIn(Path.GetFileNameWithoutExtension(f))) all.Add(Path.GetFileNameWithoutExtension(f));
            }
            catch (Exception) { }
            all.Sort(StringComparer.CurrentCultureIgnoreCase);
            all.Insert(0, Alternate);
            all.Insert(0, Default);
            return all;
        }

        public void UseProfile(string name)
        {
            Usually(name);
            if (!IsBuiltIn(name))
                foreach (string line in File.ReadAllLines(Path.Combine(Folder, name + ".ini"), Encoding.UTF8))
                {
                    int i = line.IndexOf('=');
                    if (i > 0) Take(line.Substring(0, i).Trim(), line.Substring(i + 1).Trim());
                }
            Profile = name;
        }

        public bool Differs()
        {
            PadSettings s = new PadSettings();
            try { s.UseProfile(Profile); } catch (Exception) { return true; }
            return s.Controls() != Controls();
        }

        public bool Fixed { get { return IsBuiltIn(Profile); } }
        public static bool Taken(string name) { return IsBuiltIn(name); }

        public void SaveProfile(string name)
        {
            Directory.CreateDirectory(Folder);
            File.WriteAllText(Path.Combine(Folder, name + ".ini"), Controls(), new UTF8Encoding(false));
            Profile = name;
        }

        public void DeleteProfile()
        {
            if (Fixed) return;
            File.Delete(Path.Combine(Folder, Profile + ".ini"));
            UseProfile(Default);
        }
    }

    /// <summary>A bar from its middle, with what its ends mean.</summary>
    class Level : Control
    {
        readonly string low, high;
        float at;
        public float At { get { return at; } set { if (Math.Abs(at - value) > 0.004f) { at = value; Invalidate(); } } }

        public Level(string low, string high)
        {
            this.low = low;
            this.high = high;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.SupportsTransparentBackColor, true);
            SetStyle(ControlStyles.Selectable, false);
            BackColor = Color.Transparent;
            Font = Look.Make(8.5f, FontStyle.Regular);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            int side = Width * 13 / 100, h = Height * 45 / 100, wide = Width - side * 2, mid = side + wide / 2;
            Rectangle all = new Rectangle(side, (Height - h) / 2, wide, h);
            Look.Words(e.Graphics, low, Font, new Rectangle(0, 0, side, Height), Look.Dim, TextFormatFlags.Left | TextFormatFlags.NoPadding);
            Look.Words(e.Graphics, high, Font, new Rectangle(Width - side, 0, side, Height), Look.Dim, TextFormatFlags.Right | TextFormatFlags.NoPadding);
            Look.Box(e.Graphics, all, Look.Box1, Look.Line, 1f);
            int w = (int)(Math.Abs(at) * (wide / 2 - 2));
            using (SolidBrush b = new SolidBrush(Look.Gold)) e.Graphics.FillRectangle(b, at < 0 ? mid - w : mid, all.Y + 2, Math.Max(w, 2), h - 4);
        }
    }

    /// <summary>One thing the game knows, and what plays it.</summary>
    class StickRow
    {
        public string Key, Say;
        public Push Choose, Turn;
        public Level Bar;
        public bool Flipped;   // the bar grows to the other side than the controller's stick
        public Light Lamp;
    }

    /// <summary>Which key does what. A key is the code of its place, see src/input/keyboard_mouse.h.</summary>
    class KeySettings
    {
        public static readonly string[][] All =
        {
            new[] { "fire", "Fire", "f001" }, new[] { "lock", "Soft Lock (hold)", "f002" }, new[] { "look", "Free Look (hold)", "39" }, new[] { "shield", "Shield", "10" },
            new[] { "missile", "Missile", "f003" }, new[] { "boost", "Boost", "2a" }, new[] { "level", "Auto Level (hold)", "21" }, new[] { "faster", "Energy: faster", "11" },
            new[] { "slower", "Energy: slower", "1f" }, new[] { "roll_left", "Roll left", "1e" }, new[] { "roll_right", "Roll right", "20" }, new[] { "select", "Select", "1c" },
            new[] { "back", "Back", "e" }, new[] { "options", "Options Menu", "f" }, new[] { "up", "D-Pad up", "e048" }, new[] { "down", "D-Pad down", "e050" },
            new[] { "left", "D-Pad left", "e04b" }, new[] { "right", "D-Pad right", "e04d" }, new[] { "target", "Targeting", "13" }
        };
        public readonly Dictionary<string, int> Map = new Dictionary<string, int>();

        public KeySettings() { Usually(); }
        public void Usually() { foreach (string[] k in All) Map[k[0]] = Convert.ToInt32(k[2], 16); }

        public void Take(string key, string value)
        {
            int n;
            if (!Map.ContainsKey(key) || !int.TryParse(value, System.Globalization.NumberStyles.HexNumber, System.Globalization.CultureInfo.InvariantCulture, out n)) return;
            if (n == 1) n = 0xf;   // Once Esc could be chosen, and Tab let go of the mouse.
            if (MayBe(n)) Map[key] = n;
        }

        /// <summary>What had it before gets what this one had.</summary>
        public void Choose(string key, int code)
        {
            foreach (string[] k in All) if (k[0] != key && Map[k[0]] == code) Map[k[0]] = Map[key];
            Map[key] = code;
        }

        public string Controls()
        {
            StringBuilder b = new StringBuilder();
            foreach (string[] k in All) b.Append("key_").Append(k[0]).Append('=').Append(Map[k[0]].ToString("x2")).Append("\r\n");
            return b.ToString();
        }

        // As a PC keyboard counts its keys, from Esc on. A space is one that is not for the player.
        const string Plain = "   1 2 3 4 5 6 7 8 9 0 - = BACKSPACE TAB Q W E R T Y U I O P [ ] ENTER LEFT?CTRL A S D F G H J K L ; ' ` LEFT?SHIFT \\ Z X C V B N M , . / RIGHT?SHIFT NUM?* LEFT?ALT SPACE CAPS?LOCK             NUM?7 NUM?8 NUM?9 NUM?- NUM?4 NUM?5 NUM?6 NUM?+ NUM?1 NUM?2 NUM?3 NUM?0 NUM?.";
        static readonly string[] names = Plain.Substring(1).Split(' ');
        static readonly int[] longer = { 0x56, 0xe01c, 0xe01d, 0xe035, 0xe038, 0xe048, 0xe049, 0xe04b, 0xe04d, 0xe050, 0xe051, 0xe053, 0xf001, 0xf002, 0xf003, 0xf004, 0xf005 };
        static readonly string[] longerNames = { "< >", "NUM ENTER", "RIGHT CTRL", "NUM /", "RIGHT ALT", "ARROW UP", "PAGE UP", "ARROW LEFT", "ARROW RIGHT", "ARROW DOWN", "PAGE DOWN", "DELETE", "LEFT MOUSE", "RIGHT MOUSE", "MIDDLE MOUSE", "MOUSE BUTTON 4", "MOUSE BUTTON 5" };

        static string Name(int code)
        {
            if (code > 0 && code < names.Length) return names[code].Replace('?', ' ');
            int i = Array.IndexOf(longer, code);
            return i >= 0 ? longerNames[i] : "";
        }

        public static bool MayBe(int code) { return Name(code) != ""; }

        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        static extern int GetKeyNameTextW(int code, StringBuilder name, int size);

        /// <summary>What is printed on it: a German keyboard has its Z elsewhere.</summary>
        public static string Words(int code)
        {
            string usual = Name(code);
            if (usual.Length == 1 && Environment.OSVersion.Platform == PlatformID.Win32NT)
                try
                {
                    StringBuilder b = new StringBuilder(40);
                    if (GetKeyNameTextW(code << 16, b, b.Capacity) > 0) return b.ToString().ToUpperInvariant();
                }
                catch (Exception) { }
            return usual == "" ? "NOTHING" : usual;
        }

        public static int CodeOf(long l, int key)
        {
            if (Environment.OSVersion.Platform == PlatformID.Win32NT) { int code = (int)(l >> 16 & 0xff) | ((l >> 24 & 1) != 0 ? 0xe000 : 0); return code == 0xe036 ? 0x36 : code; }
            string n = ((Keys)key).ToString();   // only where the launcher is tested
            return n == "Escape" ? 1 : Math.Max(0, Array.IndexOf(names, n.ToUpperInvariant()));
        }
    }

    /// <summary>What can be changed about the game, and what each of it is for.</summary>
    class OptionsPage : Page
    {
        readonly Card card = new Card();
        readonly Either roll = new Either("Roll", "OFF", "ON"), middle = new Either("No dead zone", "OFF", "ON"), tilt = new Either("Head tilt", "OFF", "ON"),
            delay = new Either("Control delay", "ORIGINAL", "SHORT", "SHORTEST"), head = new Either("Head movement", "ORIGINAL", "OFF"), stick = new Either("Roll stick", "LEFT", "RIGHT");
        /// <summary>How much faster it rolls and turns, in steps of 5 percent.</summary>
        readonly Slide faster = new Slide("Roll speed", 5, More), aim = new Slide("Aim speed", 5, More);
        static string More(int n) { return n == 0 ? "NORMAL" : "+" + n * 5 + "%"; }
        static readonly string[] Delays = { "10", "5", "3" }, Heads = { "100", "0" };
        /// <summary>Hundredths of a second that the world is shown late. The game's makers chose 10.</summary>
        public const int UsualDelay = 5;
        /// <summary>How much the ship moves the head in the cockpit, in percent of the original.</summary>
        public const int UsualHead = 0;
        public Func<string, string> Value = delegate { return ""; };
        public Action<string, string> Keep2 = delegate { };
        readonly Label tell;
        bool opening;
        public Action Done = delegate { }, Controls2 = delegate { }, Credits = delegate { };

        public OptionsPage() : base(true)
        {
            Label big = Look.Label("Options", 20f, FontStyle.Bold, Look.Text);
            big.SetBounds(38, 20, 400, 40);
            Label under = Look.Label("For the headset and the desktop alike.", 10f, FontStyle.Regular, Look.Dim);
            under.SetBounds(41, 60, 640, 22);
            card.SetBounds(40, 92, 920, 430);
            Push controls = new Push("CONTROLS", Kind.Normal);
            controls.Click += delegate { Controls2(); };
            Row(0, "Controls", "Controller, flight stick, or keyboard and mouse: change what each button does, and save profiles.", controls, 150);
            Row(1, "Roll", "With a thumbstick, by twisting a flight stick, or with A and D. In VR it can make you feel sick.", roll, 150);
            Row(2, "Roll stick", "The controller's thumbstick that rolls, left and right. The other one aims left and right.", stick, 219);
            Row(3, "Roll speed", "Rolls up to 25% faster, when Roll is on. How you aim stays the same.", faster, 330);
            Row(4, "Aim speed", "Turns up to 25% faster to where you aim. In VR it can make you feel sick.", aim, 330);
            Row(5, "Control delay", "The original shows the world 0.1 seconds late. If ships jump or stutter, go back a step.", delay, 330);
            Row(6, "No dead zone", "A gamepad's sticks work from the middle. Switch it off if the ship turns by itself.", middle, 150);
            Row(7, "Head movement", "In a headset, the original pushes your head around as the ship turns. Off, it stays where it is.", head, 219);
            Row(8, "Head tilt", "On the desktop, your head turns and tips a little to where you steer.", tilt, 150);
            roll.Changed = middle.Changed = tilt.Changed = Keep;
            roll.Changed += delegate { faster.Enabled = roll.Index == 1; };
            faster.Changed = delegate { if (!opening) { Keep2("roll_speed", (100 + faster.At * 5).ToString()); Tell(Usual, false); } };
            aim.Changed = delegate { if (!opening) { Keep2("aim_speed", (100 + aim.At * 5).ToString()); Tell(Usual, false); } };
            stick.Changed = delegate { if (!opening) Keep(delegate(StickSettings set) { set.Pad.RollWith(stick.Index == 1 ? "RX" : "LX"); }); };
            head.Changed = delegate { if (!opening) { Keep2("head", Heads[head.Index]); Tell(Usual, false); } };
            delay.Changed = delegate { if (!opening) { Keep2("delay", Delays[delay.Index]); Tell(Usual, false); } };
            Push original = new Push("ORIGINAL", Kind.Normal);
            original.SetBounds(180, 534, 128, 44);
            original.Click += delegate
            {
                opening = true;
                roll.Index = middle.Index = tilt.Index = 0;
                opening = false;
                faster.At = aim.At = delay.Index = head.Index = stick.Index = 0;
                Keep();
                if (tell.Text == Usual) Tell("Now it plays as on the PS4: no rolling, the original aim speed, delay and head\nmovement, the dead zone, and no head tilt. The ship comes back to level by itself.", true);
            };
            tell = Look.Label(Usual, 9.5f, FontStyle.Regular, Look.Dim);
            tell.SetBounds(322, 536, 520, 40);
            Push back = new Push("BACK", Kind.Normal);
            back.SetBounds(40, 534, 128, 44);
            back.Click += delegate { Done(); };
            Link thanks = new Link("Credits", 9f, FontStyle.Regular);
            thanks.SetBounds(910, 547, 60, 20);
            thanks.Click += delegate { Credits(); };
            Controls.AddRange(new Control[] { big, under, card, back, original, tell, thanks });
            Visible = false;
        }

        public void Row(int i, string title, string words, Control what, int wide)
        {
            int y = 5 + i * 47;
            Label name = Look.Label(title, 12f, FontStyle.Bold, Look.Text), about = Look.Label(words, 9.5f, FontStyle.Regular, Look.Dim);
            name.SetBounds(18, y, 400, 26);
            about.SetBounds(18, y + 23, 870 - wide, 22);
            what.Font = Look.Make(9.5f, FontStyle.Bold);
            what.SetBounds(902 - wide, y + 5, wide, 36);
            card.Controls.AddRange(new Control[] { name, about, what });
        }

        public void Open()
        {
            StickSettings set = StickSettings.Load();
            opening = true;
            roll.Index = set.Roll ? 1 : 0;
            middle.Index = set.GamepadNoDeadZone ? 1 : 0;
            tilt.Index = set.HeadTilt ? 1 : 0;
            int fast;
            faster.At = int.TryParse(Value("roll_speed"), out fast) ? (fast - 100) / 5 : 0;
            faster.Enabled = roll.Index == 1;
            aim.At = int.TryParse(Value("aim_speed"), out fast) ? (fast - 100) / 5 : 0;
            stick.Index = set.Pad.Map["pad_left_x"].StartsWith("RX") ? 1 : 0;
            delay.Index = Nearest(Delays, Value("delay"), UsualDelay);
            head.Index = Nearest(Heads, Value("head"), UsualHead);
            opening = false;
            Tell(Usual, false);
        }

        static int Nearest(string[] all, string value, int usual)
        {
            int v, best = 0;
            if (!int.TryParse(value, out v)) v = usual;
            for (int i = 1; i < all.Length; i++) if (Math.Abs(int.Parse(all[i]) - v) < Math.Abs(int.Parse(all[best]) - v)) best = i;
            return best;
        }

        void Keep()
        {
            Keep(delegate(StickSettings set)
            {
                set.Roll = roll.Index == 1;
                set.GamepadNoDeadZone = middle.Index == 1;
                set.HeadTilt = tilt.Index == 1;
            });
        }

        void Keep(Action<StickSettings> change)
        {
            if (opening) return;
            StickSettings set = StickSettings.Load();
            change(set);
            try { set.Save(); Tell(Usual, false); }
            catch (Exception e) { Tell("This could not be saved: " + e.Message, true); }
        }

        /// <summary>Beside the button, what it does.</summary>
        const string Usual = "Plays as on the PS4: Roll, No dead zone and Head tilt off, the original\naim speed, delay and head movement. The ship levels itself again.";

        void Tell(string words, bool news) { tell.Text = words; tell.ForeColor = news ? Look.Gold : Look.Dim; }
    }

    class StickPage : Page, IMessageFilter
    {
        readonly List<StickRow> rows = new List<StickRow>();
        readonly Label under, tell;
        readonly Push done, other, keep, drop;
        readonly Choice profile = new Choice("Profile", new[] { new Item("", "", "") });
        readonly Entry name = new Entry("Name of the profile", 10.5f);
        readonly Label profileTitle;
        bool naming;
        readonly Either which = new Either("Play with", "CONTROLLER", "FLIGHT STICK", "KEYBOARD + MOUSE");
        readonly Card moves = new Card(), presses = new Card(), sticks = new Card(), pad = new Card(), keys = new Card(), mouse = new Card();
        Choice speed;
        Push turned, usual;
        readonly Dictionary<string, Push> keyChoice = new Dictionary<string, Push>();
        string waitingKey;
        readonly Dictionary<string, Choice> padAxis = new Dictionary<string, Choice>();
        readonly Dictionary<string, Push> padTurn = new Dictionary<string, Push>();
        Label padRoll;
        Choice level, target;
        bool opening;
        readonly Timer clock = new Timer();
        StickSettings set = StickSettings.Load();
        List<StickDevice> devices = new List<StickDevice>();
        StickDevice device;
        StickRow waiting;
        StickNow began;
        int since, looked;
        public Action Done = delegate { };

        const string Free = "Move the stick and press its buttons to see what they do. Click a white box to change it.";

        const string Own = "Choose which stick does what. Choosing one that is in use swaps the two.";

        const string Fixed2 = "Click a white box to change it. In menus: left mouse button selects, right goes back, wheel up and down. ESC frees the mouse.";

        string Usual { get { return set.On ? Free : set.Keyboard ? Fixed2 : Own; } }

        // The gamepad and the flight stick each have profiles of their own.
        string ProfileNow { get { return set.On ? set.Profile : set.Pad.Profile; } }
        bool FixedNow { get { return set.On ? set.Fixed : set.Pad.Fixed; } }
        List<string> ProfilesNow() { return set.On ? StickSettings.Profiles() : PadSettings.Profiles(); }

        public StickPage() : base(true)
        {
            Label big = Look.Label("Controls", 20f, FontStyle.Bold, Look.Text);
            big.SetBounds(38, 20, 400, 40);
            under = Look.Label("", 10f, FontStyle.Regular, Look.Dim);
            under.SetBounds(41, 60, 440, 22);
            which.SetBounds(492, 34, 468, 42);
            which.Changed = delegate
            {
                if (opening) return;
                set.On = which.Index == 1;
                set.Keyboard = which.Index == 2;
                Stop();
                Save();
            };
            which.Font = Look.Make(9.5f, FontStyle.Bold);
            MakePad();
            MakeKeys();
            moves.SetBounds(40, 92, 440, 372);
            presses.SetBounds(492, 92, 468, 372);
            int y = 12;
            y = AxisRow(moves, y, "right_x", "Aim left and right", "left", "right", false, "Push the stick all the way to the RIGHT");
            y = AxisRow(moves, y, "right_y", "Aim up and down", "push", "pull", false, "PULL the stick all the way toward you");
            Label hint = Look.Label("Leave this as default (not reversed) and reverse the stick in the game,\nfor proper control and animation.", 8f, FontStyle.Regular, Look.Gold);
            hint.SetBounds(14, y - 18, 412, 30);
            moves.Controls.Add(hint);
            y += 24;
            y = AxisRow(moves, y, "left_y", "Energy Distribution", "slower", "faster", true, "Put the throttle in its middle, then push it all the way FORWARD");
            AxisRow(moves, y, "left_x", "Roll", "left", "right", false, "Twist the stick, or push the rocker, all the way to the RIGHT");
            string[] names =
            {
                // As the game's own picture of the gamepad has them. What it leaves out has the button's name.
                "r2=Fire", "l2=Soft Lock (Hold)", "l1=Shield", "r1=Missile", "triangle=Boost", "cross=Select", "circle=Back", "options=Options Menu",
                "touchpad=Touchpad", "square=\u25A1  Square", "up=Targeting / \u2191", "down=D-Pad  \u2193", "left=D-Pad  \u2190", "right=D-Pad  \u2192", "l3=L3", "r3=Auto Level (Hold)"
            };
            for (int i = 0; i < names.Length; i++)
            {
                StickRow r = new StickRow();
                int eq = names[i].IndexOf('='), x = 14 + i / 8 * 228, top = 12 + i % 8 * 44;
                r.Key = names[i].Substring(0, eq);
                r.Say = "Press the button for \"" + names[i].Substring(eq + 1) + "\"";
                r.Lamp = new Light();
                r.Lamp.Font = Look.Make(9.5f, FontStyle.Regular);
                r.Lamp.SetBounds(x, top + 5, 122, 22);
                r.Choose = Chooser(r, 8f);
                r.Choose.SetBounds(x + 124, top, 86, 32);
                presses.Controls.Add(r.Lamp);
                presses.Controls.Add(r.Choose);
                r.Lamp.Show(names[i].Substring(eq + 1), Look.Dim);
                rows.Add(r);
            }

            tell = Look.Label("", 10f, FontStyle.Bold, Look.Text);
            tell.SetBounds(41, 470, 920, 24);
            done = new Push("DONE", Kind.Normal);
            done.SetBounds(40, 520, 80, 40);
            done.Click += delegate { Done(); };
            profileTitle = Look.Label("PROFILE", 8.5f, FontStyle.Bold, Look.Text);
            profileTitle.SetBounds(500, 500, 300, 18);
            profile.Font = Look.Make(10f, FontStyle.Bold);
            profile.SetBounds(500, 520, 300, 40);
            profile.Chosen2 = delegate
            {
                string bad = null;
                try { if (set.On) set.UseProfile(profile.Value); else set.Pad.UseProfile(profile.Value); }
                catch (Exception e) { if (set.On) set.UseProfile(StickSettings.BuiltIn(set.Device)); else set.Pad.UseProfile(PadSettings.Default); bad = "This profile could not be read: " + e.Message; }
                Stop();
                Save();
                if (bad != null) tell.Text = bad;
            };
            name.SetBounds(500, 520, 300, 40);
            name.Box.MaxLength = 30;
            name.Visible = false;
            name.Box.KeyDown += delegate(object o, KeyEventArgs e) { if (e.KeyCode == Keys.Enter) { e.Handled = e.SuppressKeyPress = true; Keep(); } };
            keep = new Push("SAVE", Kind.Normal);
            keep.SetBounds(808, 520, 68, 40);
            keep.Click += delegate { Keep(); };
            Explain(keep, "Keeps these controls under a name of your own.");
            drop = new Push("DELETE", Kind.Normal);
            drop.SetBounds(884, 520, 76, 40);
            drop.Click += delegate
            {
                if (naming) { Stop(); return; }
                if (MessageBox.Show(FindForm(), "Delete the profile \"" + ProfileNow + "\"?", "Star Wars Rogue One VR Mission Launcher", MessageBoxButtons.YesNo) != DialogResult.Yes) return;
                try { if (set.On) set.DeleteProfile(); else set.Pad.DeleteProfile(); } catch (Exception e) { tell.Text = e.Message; }
                Save();
            };
            other = new Push("OTHER DEVICE", Kind.Normal);
            other.SetBounds(330, 40, 150, 32);
            other.Click += delegate
            {
                if (devices.Count < 2 || device == null) return;
                int at = devices.FindIndex(delegate(StickDevice d) { return d.Id == device.Id; });
                device = devices[(at + 1) % devices.Count];
                set.For(device.Key);
                Stop();
                Save();
            };
            Controls.AddRange(new Control[] { big, under, which, moves, presses, sticks, pad, keys, mouse, usual, tell, done, profileTitle, profile, name, keep, drop, other });
            clock.Interval = 33;
            clock.Tick += delegate { Tick(); };
            Visible = false;
        }

        /// <summary>What a button is for, while the mouse is on it.</summary>
        void Explain(Push p, string words)
        {
            p.MouseEnter += delegate { if (waiting == null && waitingKey == null && !naming) tell.Text = words; };
            p.MouseLeave += delegate { if (waiting == null && waitingKey == null && !naming) tell.Text = Usual; };
        }

        void Keep()
        {
            if (!naming)
            {
                Stop();
                naming = true;
                name.Box.Text = FixedNow ? "" : ProfileNow;
                tell.Text = "Type a name for this profile, then press SAVE.   (Esc: do not save)";
                tell.ForeColor = Look.Gold;
                ShowAll();
                name.Box.Focus();
                name.Box.SelectAll();
                return;
            }
            string n = StickSettings.Clean(name.Box.Text);
            if (n == "") { tell.Text = "Type a name first."; return; }
            if (set.On ? StickSettings.Taken(n) : PadSettings.Taken(n)) { tell.Text = "\"" + n + "\" comes with the launcher and cannot be changed. Choose another name."; return; }
            foreach (string p in ProfilesNow())
                if (p.Equals(n, StringComparison.OrdinalIgnoreCase) && p != ProfileNow &&
                    MessageBox.Show(FindForm(), "Replace the profile \"" + p + "\"?", "Star Wars Rogue One VR Mission Launcher", MessageBoxButtons.YesNo) != DialogResult.Yes) return;
            try { if (set.On) set.SaveProfile(n); else set.Pad.SaveProfile(n); } catch (Exception e) { tell.Text = "This could not be saved: " + e.Message; return; }
            Stop();
            Save();
        }

        /// <summary>The gamepad: its sticks can change places, the rest is as the game itself tells it.</summary>
        void MakePad()
        {
            sticks.SetBounds(40, 92, 440, 372);
            int y = PadRow(13, "pad_right_x", "Aim left and right");
            y = PadRow(y, "pad_right_y", "Aim up and down");
            Label hint = Look.Label("Leave this as default (not reversed) and reverse the stick in the game,\nfor proper control and animation.", 8f, FontStyle.Regular, Look.Gold);
            hint.SetBounds(14, y - 26, 412, 30);
            sticks.Controls.Add(hint);
            y = PadRow(y + 10, "pad_left_y", "Energy Distribution");
            y = PadRow(y, "pad_left_x", "Roll");
            Label name = Look.Label("Auto Level", 10.5f, FontStyle.Bold, Look.Text);
            name.SetBounds(13, y + 5, 154, 24);
            level = new Choice("Auto Level", new[] { new Item("r3", "R3", ""), new Item("l3", "L3", ""), new Item("square", "SQUARE", ""), new Item("up", "D-PAD UP", ""), new Item("down", "D-PAD DOWN", ""), new Item("left", "D-PAD LEFT", ""), new Item("right", "D-PAD RIGHT", "") });
            level.Font = Look.Make(8.5f, FontStyle.Bold);
            level.SetBounds(168, y, 152, 34);
            level.Chosen2 = delegate { if (set.Pad.Target == level.Value) set.Pad.Target = set.Pad.Level; set.Pad.Level = level.Value; Save(); };
            Label name2 = Look.Label("Targeting", 10.5f, FontStyle.Bold, Look.Text);
            name2.SetBounds(13, y + 43, 154, 24);
            target = new Choice("Targeting", new[] { new Item("up", "D-PAD UP", ""), new Item("down", "D-PAD DOWN", ""), new Item("left", "D-PAD LEFT", ""), new Item("right", "D-PAD RIGHT", ""), new Item("l3", "L3", ""), new Item("r3", "R3", ""), new Item("square", "SQUARE", ""), new Item("none", "NONE", "") });
            target.Font = level.Font;
            target.SetBounds(168, y + 38, 152, 34);
            target.Chosen2 = delegate { if (set.Pad.Level == target.Value) set.Pad.Level = set.Pad.Target == "none" ? "r3" : set.Pad.Target; if (set.Pad.Level == target.Value) set.Pad.Level = "l3"; set.Pad.Target = target.Value; Save(); };
            Label how2 = Look.Label("The computer\nin the cockpit", 8f, FontStyle.Regular, Look.Dim);
            how2.SetBounds(330, y + 40, 104, 32);
            Label how = Look.Label("Hold 1 s: on\nPress: off", 8f, FontStyle.Regular, Look.Dim);
            how.SetBounds(330, y + 2, 104, 32);
            sticks.Controls.AddRange(new Control[] { name, level, how, name2, target, how2 });
            pad.SetBounds(492, 92, 468, 372);
            string[] lines =
            {
                "Fire=R2", "Soft Lock=L2 (hold)", "Shield=L1, or swipe left on the touchpad", "Missile=R1, or swipe right on the touchpad",
                "Boost=\u25B3  Triangle, or swipe up on the touchpad", "Select=\u2715  Cross", "Back=\u25CB  Circle", "Options Menu=OPTIONS", "Reset the view=OPTIONS (hold)"
            };
            for (int i = 0; i < lines.Length; i++)
            {
                int eq = lines[i].IndexOf('='), top = 14 + i * 39;
                Label what = Look.Label(lines[i].Substring(0, eq), 10.5f, FontStyle.Bold, Look.Text), key = Look.Label(lines[i].Substring(eq + 1), 10f, FontStyle.Regular, Look.Gold);
                what.SetBounds(18, top, 130, 28);
                key.SetBounds(150, top, 314, 28);
                pad.Controls.Add(what);
                pad.Controls.Add(key);
            }
        }

        static void Lines(Card card, int step, int left, params string[] lines)
        {
            for (int i = 0; i < lines.Length; i++)
            {
                int eq = lines[i].IndexOf('='), top = 14 + i * step;
                Label what = Look.Label(lines[i].Substring(0, eq), 10.5f, FontStyle.Bold, Look.Text), key = Look.Label(lines[i].Substring(eq + 1), 10f, FontStyle.Regular, Look.Gold);
                what.SetBounds(18, top, left - 22, 28);
                key.SetBounds(left, top, card.Width - left - 8, 28);
                card.Controls.Add(what);
                card.Controls.Add(key);
            }
        }

        /// <summary>Keyboard and mouse, see src/input/keyboard_mouse.h.</summary>
        void MakeKeys()
        {
            keys.SetBounds(40, 92, 440, 372);
            mouse.SetBounds(492, 92, 468, 372);
            Lines(keys, 32, 190, "Aim=Mouse (desktop menus: look)");
            for (int i = 0; i < KeySettings.All.Length; i++)
            {
                string key = KeySettings.All[i][0], say = KeySettings.All[i][1];
                Card card = i < 10 ? keys : mouse;
                int y = i < 10 ? 45 + i * 32 : 13 + (i - 10) * 32;
                Label what = Look.Label(say, 10.5f, FontStyle.Bold, Look.Text);
                what.SetBounds(18, y + 1, 168, 24);
                Push p = new Push("", Kind.Normal);
                p.Font = Look.Make(8.5f, FontStyle.Bold);
                p.SetBounds(190, y, 170, 27);
                p.Click += delegate
                {
                    if (waitingKey == key) { Stop(); return; }
                    Stop();
                    waitingKey = key;
                    tell.Text = "Press a key or a mouse button for \"" + say + "\".   (Esc: leave it as it is)";
                    tell.ForeColor = Look.Gold;
                    ShowAll();
                    Application.AddMessageFilter(this);
                };
                keyChoice[key] = p;
                card.Controls.Add(what);
                card.Controls.Add(p);
            }
            Label fast = Look.Label("Mouse speed", 10.5f, FontStyle.Bold, Look.Text);
            fast.SetBounds(18, 308, 160, 24);
            List<Item> all = new List<Item>();
            foreach (int n in new[] { 25, 50, 75, 100, 125, 150, 200, 300 }) all.Add(new Item(n.ToString(), n + "%", n == 100 ? "Usual" : ""));
            speed = new Choice("Mouse speed", all.ToArray());
            speed.Font = Look.Make(9f, FontStyle.Bold);
            speed.SetBounds(190, 306, 170, 28);
            speed.Chosen2 = delegate { set.MouseSpeed = int.Parse(speed.Value); Save(); };
            Label way = Look.Label("Up and down", 10.5f, FontStyle.Bold, Look.Text);
            way.SetBounds(18, 340, 160, 24);
            turned = new Push("", Kind.Normal);
            turned.Font = Look.Make(8.5f, FontStyle.Bold);
            turned.SetBounds(190, 338, 170, 28);
            turned.Click += delegate { set.MouseReversed = !set.MouseReversed; Save(); };
            Explain(turned, "For steering. As it is, the mouse works like a stick: pull it toward you for what pulling the stick back does.");
            mouse.Controls.AddRange(new Control[] { fast, speed, way, turned });
            usual = new Push("DEFAULT KEYS", Kind.Normal);
            usual.SetBounds(128, 520, 150, 40);
            usual.Click += delegate { Stop(); set.Keys.Usually(); Save(); };
            Explain(usual, "Puts every key back as it was at first.");
        }

        /// <summary>While a key is waited for, all keys and mouse buttons come here first.</summary>
        public bool PreFilterMessage(ref Message m)
        {
            if (waitingKey == null) { Application.RemoveMessageFilter(this); return false; }
            int code = 0;
            switch (m.Msg)
            {
                case 0x100: case 0x104: code = KeySettings.CodeOf(m.LParam.ToInt64(), (int)m.WParam.ToInt64()); break;
                case 0x201: case 0x203: code = 0xf001; break;
                case 0x204: case 0x206: code = 0xf002; break;
                case 0x207: case 0x209: code = 0xf003; break;
                case 0x20b: case 0x20d: code = (m.WParam.ToInt64() >> 16 & 3) == 2 ? 0xf005 : 0xf004; break;
                default: return false;
            }
            if (code == 1) { Stop(); return true; }
            if (!KeySettings.MayBe(code)) { tell.Text = "This one cannot be used: Home, End, Insert and F1 to F12 belong to the emulator. Press another."; return true; }
            set.Keys.Choose(waitingKey, code);
            Stop();
            Save();
            return true;
        }

        int PadRow(int y, string key, string title)
        {
            Label l = Look.Label(title, 10.5f, FontStyle.Bold, Look.Text);
            l.SetBounds(13, y + 5, 154, 24);
            if (key == "pad_left_x") padRoll = l;
            Choice c = new Choice(title, new[] { new Item("LX", "LEFT STICK X", ""), new Item("LY", "LEFT STICK Y", ""), new Item("RX", "RIGHT STICK X", ""), new Item("RY", "RIGHT STICK Y", "") });
            c.Font = Look.Make(8.5f, FontStyle.Bold);
            c.SetBounds(168, y, 152, 34);
            c.Chosen2 = delegate { set.Pad.Choose(key, c.Value); Save(); };
            Push turn = new Push("REVERSE", Kind.Normal);
            turn.Font = Look.Make(8f, FontStyle.Bold);
            turn.SetBounds(328, y, 96, 34);
            turn.Click += delegate { set.Pad.Reverse(key); Save(); };
            padAxis[key] = c;
            padTurn[key] = turn;
            sticks.Controls.AddRange(new Control[] { l, c, turn });
            return y + 62;
        }

        Push Chooser(StickRow r, float size)
        {
            Push p = new Push("", Kind.Normal);
            p.Font = Look.Make(size, FontStyle.Bold);
            p.Click += delegate { if (waiting == r) Stop(); else Wait(r); };
            return p;
        }

        int AxisRow(Card card, int y, string key, string title, string low, string high, bool flipped, string say)
        {
            StickRow r = new StickRow();
            r.Key = key;
            r.Say = say;
            r.Flipped = flipped;
            Label l = Look.Label(title, 10.5f, FontStyle.Bold, Look.Text);
            l.SetBounds(13, y + 5, 190, 24);
            r.Choose = Chooser(r, 8.5f);
            r.Choose.SetBounds(210, y, 110, 32);
            r.Turn = new Push("REVERSE", Kind.Normal);
            r.Turn.Font = Look.Make(8f, FontStyle.Bold);
            r.Turn.SetBounds(328, y, 96, 32);
            r.Turn.Click += delegate
            {
                string s = set.Map[key];
                if (s.Length == 2 && "XYZRUV".IndexOf(s[0]) >= 0) set.Map[key] = s[0] + (s[1] == '+' ? "-" : "+");
                Save();
            };
            r.Bar = new Level(low, high);
            r.Bar.SetBounds(16, y + 38, 408, 26);
            card.Controls.AddRange(new Control[] { l, r.Choose, r.Turn, r.Bar });
            rows.Add(r);
            return y + 85;
        }

        /// <summary>The one that is used, or the likeliest of those that are there.</summary>
        public static StickDevice Pick(List<StickDevice> all, string wanted)
        {
            foreach (StickDevice d in all) if (d.Key == wanted) return d;
            foreach (StickDevice d in all) if (d.Vendor == 0x44f) return d;
            return all.Count > 0 ? all[0] : null;
        }

        /// <summary>With "stick" the flight stick is chosen at once.</summary>
        public void Open(bool stick)
        {
            set = StickSettings.Load();
            Look2();
            if (device != null && set.Device != device.Key) set.For(device.Key);
            if (stick) set.On = true;
            if (set.On) set.Keyboard = false;
            opening = true;
            which.Index = set.On ? 1 : set.Keyboard ? 2 : 0;
            opening = false;
            Stop();
            if (stick) Save(); else ShowAll();
            clock.Start();
        }

        protected override void OnVisibleChanged(EventArgs e)
        {
            if (!Visible) { clock.Stop(); waiting = null; waitingKey = null; naming = false; }
            base.OnVisibleChanged(e);
        }

        void Look2()
        {
            looked = Environment.TickCount;
            devices = Sticks.All();
            device = Pick(devices, set.Device);
            Name2();
        }

        void Save()
        {
            if (device != null && set.Device != device.Key) set.For(device.Key);
            try { set.Save(); }
            catch (Exception e) { tell.Text = "This could not be saved: " + e.Message; return; }
            ShowAll();
        }

        void Name2()
        {
            under.Text = set.Keyboard ? "For the desktop and the headset. There you look with your own head." : !set.On ? "The gamepad connected to this PC plays." :
                device == null ? "No flight stick is connected. Plug it in, with its switch on PC." :
                device.Name;
        }

        void ShowAll()
        {
            moves.Visible = presses.Visible = set.On;
            profile.Visible = !naming && !set.Keyboard;
            profileTitle.Visible = keep.Visible = !set.Keyboard;
            keys.Visible = mouse.Visible = usual.Visible = set.Keyboard;
            foreach (KeyValuePair<string, Push> k in keyChoice) k.Value.Text = k.Key == waitingKey ? "NOW..." : KeySettings.Words(set.Keys.Map[k.Key]);
            speed.Value = set.MouseSpeed.ToString();
            turned.Text = set.MouseReversed ? "REVERSED" : "REVERSE";
            name.Visible = naming;
            drop.Visible = !set.Keyboard && (naming || !FixedNow);
            drop.Text = naming ? "CANCEL" : "DELETE";
            List<string> all = ProfilesNow();
            bool changed = set.On ? set.Differs() : set.Pad.Differs();
            profileTitle.Text = changed ? "PROFILE (CHANGED, NOT SAVED)" : "PROFILE";
            profile.Fill(all.ConvertAll(delegate(string p) { return new Item(p, p, ""); }).ToArray(), Math.Max(0, all.IndexOf(ProfileNow)));
            sticks.Visible = pad.Visible = !set.On && !set.Keyboard;
            foreach (string k in PadSettings.Keys)
            {
                padAxis[k].Value = set.Pad.Map[k].Substring(0, 2);
                padTurn[k].Text = set.Pad.Map[k].EndsWith("-") ? "REVERSED" : "REVERSE";
            }
            padRoll.Text = set.Roll ? "Roll" : "Roll (off)";
            level.Value = set.Pad.Level;
            target.Value = set.Pad.Target;
            other.Visible = set.On && devices.Count > 1;
            Name2();
            foreach (StickRow r in rows) if (r.Turn != null) r.Turn.Text = set.Map[r.Key].EndsWith("-") ? "REVERSED" : "REVERSE";
            foreach (StickRow r in rows) r.Choose.Text = r == waiting ? "NOW..." : StickSettings.Words(set.Map[r.Key]).ToUpperInvariant();
        }

        void Wait(StickRow r)
        {
            if (device == null) return;
            began = Sticks.Read(device);
            if (began == null) return;
            waiting = r;
            since = Environment.TickCount;
            tell.Text = r.Say + ".   (Esc: leave it as it is)";
            tell.ForeColor = Look.Gold;
            ShowAll();
        }

        /// <summary>True if something was being waited for.</summary>
        public bool Stop()
        {
            bool was = waiting != null || naming || waitingKey != null;
            waiting = null;
            waitingKey = null;
            naming = false;
            tell.Text = Usual;
            tell.ForeColor = Look.Dim;
            ShowAll();
            return was;
        }

        void Tick()
        {
            int now = Environment.TickCount;
            StickNow n = device == null ? null : Sticks.Read(device);
            if (n == null && unchecked(now - looked) > 1500) { Look2(); if (device != null) n = Sticks.Read(device); }
            foreach (StickRow r in rows)
                if (r.Bar != null) { float v = set.Axis(r.Key, n); r.Bar.At = r.Flipped ? -v : v; }
                else
                {
                    Color c = set.Held(r.Key, n) ? Look.Gold : Look.Dim;
                    if (r.Lamp.Now != c) r.Lamp.Show(r.Lamp.Text, c);
                }
            if (waiting == null || !set.On) return;
            if (n == null || unchecked(now - since) > 15000) { Stop(); return; }
            string found = waiting.Bar != null ? Moved(began, n, waiting.Flipped) : Pressed(began, n);
            if (found == null) return;
            // One control does one thing: what had it before gives it up.
            string old = set.Map[waiting.Key];
            foreach (StickRow r in rows)
                if (r != waiting && (waiting.Bar != null ? set.Map[r.Key].Length == 2 && set.Map[r.Key][0] == found[0] && r.Bar != null : set.Map[r.Key] == found)) set.Map[r.Key] = old;
            set.Map[waiting.Key] = found;
            Stop();
            Save();
        }

        /// <summary>The axis that was moved most. "up" of the controller's stick is its lowest.</summary>
        public static string Moved(StickNow a, StickNow b, bool up)
        {
            int best = 0;
            for (int i = 1; i < 6; i++) if (Math.Abs(b.Axes[i] - a.Axes[i]) > Math.Abs(b.Axes[best] - a.Axes[best])) best = i;
            float far = b.Axes[best] - a.Axes[best];
            if (Math.Abs(far) < 0.7f) return null;
            return "XYZRUV"[best] + (far > 0 != up ? "+" : "-");
        }

        public static string Pressed(StickNow a, StickNow b)
        {
            uint n = b.Buttons & ~a.Buttons;
            for (int i = 0; i < 32; i++) if ((n >> i & 1) != 0) return "B" + (i + 1);
            if (a.Hat < 0 && b.Hat >= 0 && b.Hat % 9000 == 0) return "H" + "URDL"[b.Hat / 9000 % 4];
            return null;
        }
    }
}
