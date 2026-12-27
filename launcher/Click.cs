// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The short sounds of the game's menu when something is highlighted and when it is pressed, read from
// the player's own copy. They have their own way to the speakers, because the one the music uses plays only one
// thing at a time.

using System;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;

namespace RogueOneVr
{
    static class Click
    {
        // Sound/UX/Navigation/SW01_UX_Navigation_Move_01. All but its last 3 ms is stored as plain samples.
        // The second one is SW01_UX_Navigation_Activate_01. The emulator decodes it.
        const string Name = "Data/Gen4b/installation/extracontent_01/cas_01.cas";
        const string PressMark = "543b11923898d915b6fd0b276304e939320300356be62b8794f14143ff3e625b";
        const string Mark = "d54384ae725e059f3b0649eca4d491d633278697e198ba7d14ef69ada9a59b74";
        const long At = 689765944, PressAt = 690533328;
        const int Size = 2608, PressSize = 4128, First = 202, Samples = 1152, Rate = 48000, Fade = 160;
        const float Level = 0.08f;

        static readonly AutoResetEvent wake = new AutoResetEvent(false);
        static volatile string beside;
        static volatile int wanted;   // 1 highlight, 2 press
        static int pressed;
        static Thread worker;

        /// <summary>Gets the sound ready. The folder is used while no game has been built yet.</summary>
        public static void Prepare(string game)
        {
            if (game != null) beside = game;
            if (Environment.OSVersion.Platform != PlatformID.Win32NT) return;
            if (worker == null)
            {
                worker = new Thread(Run);
                worker.IsBackground = true;
                worker.Start();
            }
            wake.Set();
        }

        public static void Play()
        {
            if (worker == null) return;
            // What is under the mouse after a page changes does not cut off the press.
            if (wanted == 2 || unchecked((uint)(Environment.TickCount - pressed)) < 200) return;
            wanted = 1;
            wake.Set();
        }

        public static void Press()
        {
            if (worker == null) return;
            pressed = Environment.TickCount;
            wanted = 2;
            wake.Set();
        }

        static string Pressing { get { return Path.Combine(Places.User, "press.wav"); } }

        /// <summary>The samples of the press, which the emulator decodes once. Null if there are none.</summary>
        static byte[] Second()
        {
            if (!File.Exists(Pressing))
            {
                byte[] raw = Stored(Places.Game, PressAt, PressSize, PressMark) ?? Stored(beside, PressAt, PressSize, PressMark);
                if (raw == null || !File.Exists(Places.Emulator)) return null;
                Directory.CreateDirectory(Places.User);
                string from = Pressing + ".sound", part = Pressing + ".new";
                byte[] sound = new byte[raw.Length - 8];   // without the head of the block
                Array.Copy(raw, 8, sound, 0, sound.Length);
                File.WriteAllBytes(from, sound);
                try
                {
                    ProcessStartInfo i = new ProcessStartInfo(Places.Emulator, "--ea-sound-to-wav \"" + from + "\" \"" + part + "\"");
                    i.WorkingDirectory = Places.Root;
                    i.UseShellExecute = false;
                    i.CreateNoWindow = true;
                    using (Process p = Process.Start(i))
                    {
                        if (!p.WaitForExit(20000)) { p.Kill(); return null; }
                        if (p.ExitCode != 0 || !File.Exists(part)) return null;
                    }
                    File.Move(part, Pressing);
                }
                finally { File.Delete(from); }
            }
            byte[] wav = File.ReadAllBytes(Pressing);
            if (wav.Length <= 44 || wav.Length > 1 << 20) return null;
            byte[] made = new byte[(wav.Length - 44) & ~1];
            for (int i = 0; i < made.Length; i += 2) BitConverter.GetBytes((short)(BitConverter.ToInt16(wav, 44 + i) * Level)).CopyTo(made, i);
            return made;
        }

        /// <summary>The samples from a game folder, whole or built by this launcher. Null if they are not there.</summary>
        public static byte[] Read(string game)
        {
            byte[] raw = Stored(game, At, Size, Mark);
            if (raw == null) return null;
            byte[] sound = new byte[Samples * 2];
            for (int i = 0; i < Samples; i++)
            {
                float v = BitConverter.ToInt16(raw, First + i * 2) * Level * Math.Min(1f, (Samples - i) / (float)Fade);
                BitConverter.GetBytes((short)v).CopyTo(sound, i * 2);
            }
            return sound;
        }

        /// <summary>A piece of the big file as it is stored, or null if it is not the right one.</summary>
        public static byte[] Stored(string game, long place, int size, string mark)
        {
            if (string.IsNullOrEmpty(game)) return null;
            string file = Path.Combine(game, Name.Replace('/', Path.DirectorySeparatorChar)), list = Path.Combine(game, "vr-parts.txt");
            if (!File.Exists(file)) return null;
            long at = place;
            if (File.Exists(list))
            {
                at = -1;
                foreach (PieceList.Big b in PieceList.Load(list).Files)
                {
                    if (!b.Name.Equals(Name, StringComparison.OrdinalIgnoreCase)) continue;
                    long before = 0;
                    foreach (long[] p in b.Parts)
                    {
                        if (place >= p[0] && place + size <= p[1]) at = before + place - p[0];
                        before += p[1] - p[0];
                    }
                }
                if (at < 0) return null;
            }
            byte[] raw = new byte[size];
            using (FileStream s = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            {
                s.Position = at;
                for (int got = 0; got < size; )
                {
                    int n = s.Read(raw, got, size - got);
                    if (n <= 0) return null;
                    got += n;
                }
            }
            return StartSettings.Sha(raw) == mark ? raw : null;
        }

        [StructLayout(LayoutKind.Sequential, Pack = 1)]
        struct Format
        {
            public ushort Tag, Channels;
            public uint Rate, Bytes;
            public ushort Align, Bits, Extra;
        }

        [StructLayout(LayoutKind.Sequential)]
        struct Header
        {
            public IntPtr Data;
            public uint Length, Recorded;
            public IntPtr User;
            public uint Flags, Loops;
            public IntPtr Next, Reserved;
        }

        [DllImport("winmm.dll")]
        static extern uint waveOutOpen(out IntPtr device, uint id, ref Format format, IntPtr callback, IntPtr instance, uint flags);
        [DllImport("winmm.dll")]
        static extern uint waveOutPrepareHeader(IntPtr device, IntPtr header, uint size);
        [DllImport("winmm.dll")]
        static extern uint waveOutUnprepareHeader(IntPtr device, IntPtr header, uint size);
        [DllImport("winmm.dll")]
        static extern uint waveOutWrite(IntPtr device, IntPtr header, uint size);
        [DllImport("winmm.dll")]
        static extern uint waveOutReset(IntPtr device);
        [DllImport("winmm.dll")]
        static extern uint waveOutClose(IntPtr device);

        static IntPtr device;
        static readonly uint HeaderSize = (uint)Marshal.SizeOf(typeof(Header));

        /// <summary>One sound in memory that Windows can read at any time.</summary>
        class Sound
        {
            public IntPtr Head = IntPtr.Zero;
            readonly IntPtr data;
            readonly int length;

            public Sound(byte[] samples)
            {
                length = samples.Length;
                data = Marshal.AllocHGlobal(length);
                Marshal.Copy(samples, 0, data, length);
                Head = Marshal.AllocHGlobal((int)HeaderSize);
            }

            public bool Ready()
            {
                Header h = new Header();
                h.Data = data;
                h.Length = (uint)length;
                Marshal.StructureToPtr(h, Head, false);
                return waveOutPrepareHeader(device, Head, HeaderSize) == 0;
            }
        }

        static Sound over, press;

        static bool Start()
        {
            if (device != IntPtr.Zero) return true;
            Format f = new Format();
            f.Tag = f.Channels = 1;
            f.Rate = Rate;
            f.Bytes = Rate * 2;
            f.Align = 2;
            f.Bits = 16;
            if (waveOutOpen(out device, 0xFFFFFFFF, ref f, IntPtr.Zero, IntPtr.Zero, 0) != 0) { device = IntPtr.Zero; return false; }
            if ((over == null || over.Ready()) && (press == null || press.Ready())) return true;
            Shut();
            return false;
        }

        static void Shut()
        {
            if (device == IntPtr.Zero) return;
            waveOutReset(device);
            foreach (Sound s in new[] { over, press }) if (s != null) waveOutUnprepareHeader(device, s.Head, HeaderSize);
            waveOutClose(device);
            device = IntPtr.Zero;
        }

        static void Run()
        {
            int tries = 0;
            while (true)
            {
                wake.WaitOne();
                int now = wanted;
                wanted = 0;
                try
                {
                    if (over == null)
                    {
                        byte[] s = Read(Places.Game) ?? Read(beside);
                        if (s == null) continue;
                        Shut();
                        over = new Sound(s);
                    }
                    if (press == null && tries < 3)
                    {
                        // The first time the emulator has to be started for it.
                        tries++;
                        byte[] s = null;
                        try { s = Second(); } catch (Exception) { }
                        if (s != null) { Shut(); press = new Sound(s); }
                    }
                    if (!Start() || now == 0) continue;
                    Sound one = now == 2 && press != null ? press : over;
                    waveOutReset(device);   // quickly over many buttons: each one is heard
                    if (waveOutWrite(device, one.Head, HeaderSize) == 0) continue;
                    Shut();   // the speakers were changed
                    if (Start()) waveOutWrite(device, one.Head, HeaderSize);
                }
                catch (Exception) { }   // no sound is no reason to stop anything
            }
        }
    }
}
