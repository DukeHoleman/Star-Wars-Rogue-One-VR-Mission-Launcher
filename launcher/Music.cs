// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The theme of the player's own copy of the game. The emulator turns it into a file Windows can play.

using System;
using System.Diagnostics;
using System.IO;
using System.Media;
using System.Threading;

namespace RogueOneVr
{
    static class Music
    {
        static SoundPlayer player;
        static bool wanted;
        static readonly object one = new object();

        static string Theme { get { return Path.Combine(Places.User, "theme.wav"); } }
        /// <summary>The game's folder that was chosen, for as long as none has been built.</summary>
        public static volatile string Beside;

        static string Source
        {
            get
            {
                string built = Path.Combine(Places.Game, "sce_sys", "snd0.at9");
                return File.Exists(built) || string.IsNullOrEmpty(Beside) ? built : Path.Combine(Beside, "sce_sys", "snd0.at9");
            }
        }

        static bool Make()
        {
            if (File.Exists(Theme)) return true;
            if (!File.Exists(Source) || !File.Exists(Places.Emulator)) return false;
            Directory.CreateDirectory(Places.User);
            string part = Theme + ".new";
            ProcessStartInfo i = new ProcessStartInfo(Places.Emulator, "--at9-to-wav \"" + Source + "\" \"" + part + "\"");
            i.WorkingDirectory = Places.Root;
            i.UseShellExecute = false;
            i.CreateNoWindow = true;
            using (Process p = Process.Start(i))
            {
                if (!p.WaitForExit(20000)) { p.Kill(); return false; }
                if (p.ExitCode != 0 || !File.Exists(part)) return false;
            }
            File.Move(part, Theme);
            return true;
        }

        public static void Play()
        {
            wanted = true;
            Thread t = new Thread((ThreadStart)delegate
            {
                lock (one)
                    try
                    {
                        if (!wanted || player != null || !Make()) return;
                        SoundPlayer p = new SoundPlayer(Theme);
                        p.Load();
                        if (!wanted) return;
                        p.PlayLooping();
                        player = p;
                    }
                    catch (Exception) { }   // no sound is no reason to stop anything
            });
            t.IsBackground = true;
            t.Start();
        }

        public static void Stop()
        {
            wanted = false;
            Thread t = new Thread((ThreadStart)delegate
            {
                lock (one)
                {
                    if (wanted || player == null) return;
                    try { player.Stop(); player.Dispose(); } catch (Exception) { }
                    player = null;
                }
            });
            t.IsBackground = true;
            t.Start();
        }
    }
}
