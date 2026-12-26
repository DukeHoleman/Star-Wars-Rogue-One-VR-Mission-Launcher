// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The short sound of the game's menu when something is highlighted, read from the player's own copy.
// It has its own way to the speakers, because the one the music uses plays only one thing at a time.

using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;

namespace RogueOneVr
{
    static class Click
    {
        // Sound/UX/Navigation/SW01_UX_Navigation_Move_01. All but its last 3 ms is stored as plain samples.
        const string Name = "Data/Gen4b/installation/extracontent_01/cas_01.cas";
        const string Mark = "d54384ae725e059f3b0649eca4d491d633278697e198ba7d14ef69ada9a59b74";
        const long At = 689765944;
        const int Size = 2608, First = 202, Samples = 1152, Rate = 48000, Fade = 160;
        const float Level = 0.4f;

        static readonly AutoResetEvent wake = new AutoResetEvent(false);
        static volatile string beside;
        static volatile bool play;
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
            play = true;
            wake.Set();
        }

        /// <summary>The samples from a game folder, whole or built by this launcher. Null if they are not there.</summary>
        public static byte[] Read(string game)
        {
            if (string.IsNullOrEmpty(game)) return null;
            string file = Path.Combine(game, Name.Replace('/', Path.DirectorySeparatorChar)), list = Path.Combine(game, "vr-parts.txt");
            if (!File.Exists(file)) return null;
            long at = At;
            if (File.Exists(list))
            {
                at = -1;
                foreach (PieceList.Big b in PieceList.Load(list).Files)
                {
                    if (!b.Name.Equals(Name, StringComparison.OrdinalIgnoreCase)) continue;
                    long before = 0;
                    foreach (long[] p in b.Parts)
                    {
                        if (At >= p[0] && At + Size <= p[1]) at = before + At - p[0];
                        before += p[1] - p[0];
                    }
                }
                if (at < 0) return null;
            }
            byte[] raw = new byte[Size];
            using (FileStream s = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            {
                s.Position = at;
                for (int got = 0; got < Size; )
                {
                    int n = s.Read(raw, got, Size - got);
                    if (n <= 0) return null;
                    got += n;
                }
            }
            if (StartSettings.Sha(raw) != Mark) return null;
            byte[] sound = new byte[Samples * 2];
            for (int i = 0; i < Samples; i++)
            {
                float v = BitConverter.ToInt16(raw, First + i * 2) * Level * Math.Min(1f, (Samples - i) / (float)Fade);
                BitConverter.GetBytes((short)v).CopyTo(sound, i * 2);
            }
            return sound;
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

        static IntPtr device, header, data;
        static readonly uint HeaderSize = (uint)Marshal.SizeOf(typeof(Header));

        static bool Open(int length)
        {
            if (device != IntPtr.Zero) return true;
            Format f = new Format();
            f.Tag = f.Channels = 1;
            f.Rate = Rate;
            f.Bytes = Rate * 2;
            f.Align = 2;
            f.Bits = 16;
            if (waveOutOpen(out device, 0xFFFFFFFF, ref f, IntPtr.Zero, IntPtr.Zero, 0) != 0) { device = IntPtr.Zero; return false; }
            Header h = new Header();
            h.Data = data;
            h.Length = (uint)length;
            Marshal.StructureToPtr(h, header, false);
            if (waveOutPrepareHeader(device, header, HeaderSize) == 0) return true;
            Shut();
            return false;
        }

        static void Shut()
        {
            waveOutReset(device);
            waveOutUnprepareHeader(device, header, HeaderSize);
            waveOutClose(device);
            device = IntPtr.Zero;
        }

        static void Run()
        {
            byte[] sound = null;
            while (true)
            {
                wake.WaitOne();
                bool now = play;
                play = false;
                try
                {
                    if (sound == null)
                    {
                        sound = Read(Places.Game) ?? Read(beside);
                        if (sound == null) continue;
                        header = Marshal.AllocHGlobal((int)HeaderSize);
                        data = Marshal.AllocHGlobal(sound.Length);
                        Marshal.Copy(sound, 0, data, sound.Length);
                    }
                    if (!Open(sound.Length) || !now) continue;
                    waveOutReset(device);   // quickly over many buttons: each one is heard
                    if (waveOutWrite(device, header, HeaderSize) == 0) continue;
                    Shut();   // the speakers were changed
                    if (Open(sound.Length)) waveOutWrite(device, header, HeaderSize);
                }
                catch (Exception) { }   // no sound is no reason to stop anything
            }
        }
    }
}
