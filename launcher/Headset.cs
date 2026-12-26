// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Whether a VR headset is there, and which. The emulator is asked, so the answer is the one a game gets.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using Microsoft.Win32;

namespace RogueOneVr
{
    enum Seen { Looking, Found, None, NoSteamVr, NoSoftware, NoVulkan, Unknown }

    static class Headset
    {
        const int Often = 5000, Seldom = 30000, Longest = 15000;   // milliseconds
        static readonly AutoResetEvent wake = new AutoResetEvent(false);
        static Thread worker;
        static volatile bool paused;
        static volatile int asking;

        /// <summary>Held while the emulator is asked, so that nobody replaces it meanwhile.</summary>
        public static readonly object Gate = new object();
        /// <summary>The emulator that is only asked, not played with. 0 if none.</summary>
        public static int Asking { get { return asking; } }

        /// <summary>Not while the game runs, something is installed or nobody sees the window.</summary>
        public static bool Paused
        {
            get { return paused; }
            set { bool look = paused && !value; paused = value; if (look) wake.Set(); }
        }

        public static void Start(Action<Seen, string> tell)
        {
            if (worker != null) return;
            worker = new Thread((ThreadStart)delegate
            {
                Seen last = Seen.Looking;
                string lastName = "";
                int asked = 0;
                bool now = true;
                while (true)
                {
                    int since = unchecked(Environment.TickCount - asked);
                    if (!paused && (now || last != Seen.Found || since >= Seldom || since < 0))
                    {
                        string name = "";
                        Seen seen = Seen.Looking;
                        lock (Gate)
                            if (!paused)
                                try { seen = Ask(out name); } catch (Exception) { seen = Seen.Unknown; }
                        asked = Environment.TickCount;
                        if (seen != Seen.Looking && (seen != last || name != lastName))
                        {
                            last = seen;
                            lastName = name;
                            tell(seen, name);
                        }
                    }
                    now = wake.WaitOne(Often);
                }
            });
            worker.IsBackground = true;
            worker.Start();
        }

        static bool OnWindows { get { return Environment.OSVersion.Platform == PlatformID.Win32NT; } }

        /// <summary>SteamVR would be started by the question alone, again and again.</summary>
        static bool SteamVrSleeps()
        {
            string runtime = Environment.GetEnvironmentVariable("XR_RUNTIME_JSON");
            if (string.IsNullOrEmpty(runtime))
                using (RegistryKey k = Registry.LocalMachine.OpenSubKey("SOFTWARE\\Khronos\\OpenXR\\1")) runtime = k == null ? null : k.GetValue("ActiveRuntime") as string;
            if (runtime == null || runtime.IndexOf("steamxr", StringComparison.OrdinalIgnoreCase) < 0) return false;
            Process[] p = Process.GetProcessesByName("vrserver");
            foreach (Process x in p) x.Dispose();
            return p.Length == 0;
        }

        static Seen Ask(out string name)
        {
            name = "";
            if (OnWindows && SteamVrSleeps()) return Seen.NoSteamVr;
            if (!File.Exists(Places.Emulator)) return Seen.Unknown;
            Directory.CreateDirectory(Places.User);
            string answer = Path.Combine(Places.User, "headset.txt");
            File.Delete(answer);
            ProcessStartInfo i = new ProcessStartInfo(Places.Emulator, "--find-headset \"" + answer + "\"");
            i.WorkingDirectory = Places.Root;
            i.UseShellExecute = false;
            i.CreateNoWindow = true;
            using (Process p = Process.Start(i))
            {
                asking = p.Id;
                try
                {
                    if (!p.WaitForExit(Longest))
                    {
                        p.Kill();
                        p.WaitForExit(2000);
                        return Seen.Unknown;
                    }
                }
                finally { asking = 0; }
            }
            if (!File.Exists(answer)) return Seen.Unknown;
            string[] lines = File.ReadAllLines(answer, Encoding.UTF8);
            try { File.Delete(answer); } catch (IOException) { }
            string what = lines.Length > 0 ? lines[0] : "", runtime = lines.Length > 1 ? lines[1] : "", system = lines.Length > 2 ? lines[2] : "";
            if (what == "none") return Seen.None;
            if (what == "no-runtime") return Seen.NoSoftware;
            if (what == "no-vulkan") return Seen.NoVulkan;
            if (what != "found") return Seen.Unknown;
            name = Named(runtime, system, OnWindows ? Devices() : new List<string>());
            return Seen.Found;
        }

        /// <summary>The name on the box, as well as it can be known.</summary>
        public static string Named(string runtime, string system, List<string> devices)
        {
            runtime = runtime.Trim();
            system = system.Trim();
            if (system.StartsWith("SteamVR", StringComparison.OrdinalIgnoreCase)) return "SteamVR headset";
            if (system.Equals("Oculus Quest2", StringComparison.OrdinalIgnoreCase)) return "Meta Quest 2";
            if (system.StartsWith("Windows Mixed Reality", StringComparison.OrdinalIgnoreCase))
            {
                // That is all Windows says of any of them. The device itself has the maker's name.
                foreach (string d in devices)
                {
                    if (Has(d, "800ZBA")) return "Samsung Odyssey+";
                    if (Has(d, "800ZAA")) return "Samsung Odyssey";
                }
                foreach (string d in devices)
                {
                    int at = d.IndexOf("Windows Mixed Reality", StringComparison.OrdinalIgnoreCase);
                    if (at > 0 && !Has(d, "Controller") && !Has(d, "Audio") && !d.StartsWith("Microsoft", StringComparison.OrdinalIgnoreCase)) return d.Trim();
                }
                return "Windows Mixed Reality headset";
            }
            return system != "" ? system : runtime != "" ? runtime : "unknown model";
        }

        static bool Has(string text, string part) { return text.IndexOf(part, StringComparison.OrdinalIgnoreCase) >= 0; }

        [StructLayout(LayoutKind.Sequential)]
        struct DeviceData
        {
            public int Size;
            public Guid Class;
            public int Instance;
            public IntPtr Reserved;
        }

        [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern IntPtr SetupDiGetClassDevsW(IntPtr kind, string enumerator, IntPtr owner, uint flags);
        [DllImport("setupapi.dll", SetLastError = true)]
        static extern bool SetupDiEnumDeviceInfo(IntPtr set, int index, ref DeviceData data);
        [DllImport("setupapi.dll", SetLastError = true)]
        static extern bool SetupDiGetDeviceRegistryPropertyW(IntPtr set, ref DeviceData data, uint property, out uint type, byte[] buffer, int size, out int needed);
        [DllImport("setupapi.dll")]
        static extern bool SetupDiDestroyDeviceInfoList(IntPtr set);

        /// <summary>The names of everything that is plugged in.</summary>
        static List<string> Devices()
        {
            List<string> names = new List<string>();
            IntPtr set = SetupDiGetClassDevsW(IntPtr.Zero, null, IntPtr.Zero, 0x2 | 0x4);   // present, of every kind
            if (set == new IntPtr(-1)) return names;
            try
            {
                DeviceData d = new DeviceData();
                d.Size = Marshal.SizeOf(typeof(DeviceData));
                byte[] text = new byte[1024];
                for (int i = 0; SetupDiEnumDeviceInfo(set, i, ref d); i++)
                    foreach (uint property in new uint[] { 0xC, 0x0 })   // its own name, its description
                    {
                        uint type;
                        int size;
                        if (SetupDiGetDeviceRegistryPropertyW(set, ref d, property, out type, text, text.Length, out size) && type == 1)
                            names.Add(Encoding.Unicode.GetString(text, 0, Math.Min(size, text.Length) & ~1).TrimEnd('\0'));
                    }
            }
            finally { SetupDiDestroyDeviceInfoList(set); }
            return names;
        }
    }
}
