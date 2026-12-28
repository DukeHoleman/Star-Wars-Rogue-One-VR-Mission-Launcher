// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Makes the small copy of the game that holds only what the X-wing VR mission uses.
// Only the language of C# 5 is used, so the compiler that comes with Windows can build it.

using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

namespace RogueOneVr
{
    /// <summary>Something the user can put right. The message is shown as it is.</summary>
    public class UserError : Exception
    {
        public UserError(string message) : base(message) { }
    }

    public class Cancelled : Exception { }

    /// <summary>The folders of the launcher. Everything it makes stays beside it.</summary>
    public static class Places
    {
        public const string Title = "CUSA00640";
        public const string Dlc = "BATTLEFRONTPSVR0";
        public static string Root = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\', '/');
        public static string App { get { return Path.Combine(Root, "app"); } }
        public static string Emulator { get { return Path.Combine(App, "shadPS4-Rogue_One_VR_Mission.exe"); } }
        public static string PieceList { get { return Path.Combine(App, "vr-pieces.txt"); } }
        public static string VersionFile { get { return Path.Combine(App, "version.txt"); } }
        public static string GameHome { get { return Path.Combine(Root, "game"); } }
        public static string Game { get { return Path.Combine(GameHome, Title); } }
        public static string StartFile { get { return Path.Combine(Game, "Patch", "initfs_Gen4b"); } }
        /// <summary>Tells the emulator what the big files hold, see packed_file.h.</summary>
        public static string PartList { get { return Path.Combine(Game, "vr-parts.txt"); } }
        public static string Built { get { return Path.Combine(GameHome, "built.txt"); } }
        public static string User { get { return Path.Combine(Root, "user"); } }
        public static string Addons { get { return Path.Combine(User, "addcont", Title); } }
        public static string Modules { get { return Path.Combine(User, "sys_modules"); } }
        public static string Log { get { return Path.Combine(User, "log", "shad_log.txt"); } }
        public static string Settings { get { return Path.Combine(Root, "launcher.ini"); } }
    }

    /// <summary>Finds what is meant when a folder near the right one is chosen.</summary>
    public static class Finder
    {
        public static string Clean(string path)
        {
            if (path == null) return "";
            path = path.Trim().Trim('"').Trim();
            if (path.Length > 3) path = path.TrimEnd('\\', '/');
            return path;
        }

        static string FolderOf(string path)
        {
            path = Clean(path);
            if (path == "") return null;
            if (File.Exists(path)) return Path.GetDirectoryName(path);
            return Directory.Exists(path) ? path : null;
        }

        static IEnumerable<string> Around(string from, int depth)
        {
            yield return from;
            string up = Path.GetDirectoryName(from);
            if (up != null) yield return up;
            foreach (string s in Below(from, depth)) yield return s;
        }

        static IEnumerable<string> Below(string from, int depth)
        {
            if (depth == 0) yield break;
            string[] subs;
            try { subs = Directory.GetDirectories(from); }
            catch (Exception) { yield break; }
            if (subs.Length > 400) yield break;
            foreach (string s in subs) yield return s;
            foreach (string s in subs)
                foreach (string t in Below(s, depth - 1)) yield return t;
        }

        static string First(string path, int depth, Predicate<string> test)
        {
            string from = FolderOf(path);
            if (from == null) return null;
            foreach (string s in Around(from, depth))
                if (test(s)) return s;
            return null;
        }

        public static bool HasGame(string f)
        {
            return File.Exists(Path.Combine(f, "Data", "Gen4b", "installation", "initialexperience", "cas.cat"));
        }

        public static bool HasUpdate(string f)
        {
            return File.Exists(Path.Combine(f, "eboot.bin")) &&
                   File.Exists(Path.Combine(f, "Patch", "Gen4b", "installation", "initialexperience", "cas.cat"));
        }

        public static bool HasDlc(string f)
        {
            return File.Exists(Path.Combine(f, "Data", "Gen4b", "xp_vr", "xp_vr", "cas.cat")) &&
                   File.Exists(Path.Combine(f, "sce_sys", "param.sfo"));
        }

        public static string Game(string path) { return First(path, 2, HasGame); }
        public static string Update(string path) { return First(path, 2, HasUpdate); }
        public static string Dlc(string path) { return First(path, 3, HasDlc); }

        public static string Modules(string path)
        {
            return First(path, 2, delegate(string f) { return File.Exists(Path.Combine(f, "libSceRtc.sprx")); });
        }

        /// <summary>An update kept in a folder of its own beside the game, the way shadPS4 does it.</summary>
        public static string UpdateBeside(string game)
        {
            foreach (string end in new[] { "-UPDATE", "-patch" })
                if (HasUpdate(game + end)) return game + end;
            return null;
        }
    }

    /// <summary>Patch\initfs_Gen4b: where the game starts, and how large it draws.</summary>
    public static class StartSettings
    {
        const string Stock = "b19c52b6cb736f70d44afd57b58eb6e9a28069510439b6c9f90d2cf183f64360";
        const string Ready = "6186170be5d7904060b5b123e4361bca418776ad5ee74635d6f40e118e52c6ee";
        const string Points = "Game\\.StartPoint +(?:FrontEndFlow|HangarScene|LevelStart|Asteroids|ChaseScene|BattleScene|Epilogue)\\r\\n";
        const string Sizes = "Render\\.ResolutionScale \\d\\.\\d\\r\\n\\tRender\\.ResolutionScaleMax 1\\.4\\r\\n\\tRender\\.ResolutionScaleDynamicEnabled (?:true |false)\\r\\n";
        const string Line = "Render.ResolutionScale 1.0\r\n\tRender.ResolutionScaleMax 1.4\r\n";
        // How far behind the game's own clock the mission shows its world, in seconds.
        const string Behind = "# Interpolation Networking Fix\r\n\tNetwork.SinglePlayerTimeNudge 0.1\r\n";
        const string AnyBehind = "# Interpolation Networking Fix?\r\n\tNetwork\\.SinglePlayerTimeNudge 0\\.\\d{1,2}\\r\\n";
        static readonly Encoding Latin = Encoding.GetEncoding(28591);

        // Where, what is there, and what it becomes.
        static readonly string[][] Edits =
        {
            new[] { "1", "d688", "ae89" },
            new[] { "180874", "7472756520", "66616c7365" },
            new[] { "186849", "bc9a02022466696c6500b19a02076e616d650011536372697074732f47616d652e63666700137061796c6f6164008c", "949b02022466696c6500899b02076e616d650011536372697074732f47616d652e63666700137061796c6f616400e4" },
            new[] { "187707", "4c6576656c732f46726f6e74456e642f46726f6e74456e64", "58505f56522f4c6576656c732f53706163652f53706163655f56522f53706163655f56520d0a0947616d652e5374617274506f696e742046726f6e74456e64466c6f770d0a0947616d652e44656661756c744c61796572496e636c7573696f6e2047616d654d6f64653d436f6f703170" },
            new[] { "203944", "30", "37" }
        };

        public static string Sha(byte[] data)
        {
            using (SHA256 sha = SHA256.Create()) return Hex(sha.ComputeHash(data));
        }

        public static string Hex(byte[] data)
        {
            StringBuilder s = new StringBuilder(data.Length * 2);
            foreach (byte b in data) s.Append(b.ToString("x2"));
            return s.ToString();
        }

        static byte[] FromHex(string s)
        {
            byte[] b = new byte[s.Length / 2];
            for (int i = 0; i < b.Length; i++) b[i] = Convert.ToByte(s.Substring(i * 2, 2), 16);
            return b;
        }

        /// <summary>The settings that start at the VR menu at normal size, or null if this is another file.</summary>
        public static byte[] Prepare(byte[] now)
        {
            byte[] done;
            if (Sha(now) == Stock)
            {
                MemoryStream to = new MemoryStream();
                int at = 0;
                foreach (string[] e in Edits)
                {
                    int where = int.Parse(e[0]);
                    byte[] old = FromHex(e[1]), fresh = FromHex(e[2]);
                    to.Write(now, at, where - at);
                    for (int i = 0; i < old.Length; i++) if (now[where + i] != old[i]) return null;
                    to.Write(fresh, 0, fresh.Length);
                    at = where + old.Length;
                }
                to.Write(now, at, now.Length - at);
                done = to.ToArray();
            }
            else
            {
                string text = Latin.GetString(now);
                text = Regex.Replace(text, Points, "Game.StartPoint FrontEndFlow\r\n");
                text = Regex.Replace(text, Sizes, Line + "\tRender.ResolutionScaleDynamicEnabled false\r\n");
                text = Regex.Replace(text, AnyBehind, Behind);
                done = Latin.GetBytes(text);
            }
            return Sha(done) == Ready ? done : null;
        }

        /// <summary>The same with another picture size, such as "1.4".</summary>
        public static byte[] WithScale(byte[] now, string scale)
        {
            byte[] done = Prepare(now);
            if (done == null) throw new UserError("The game files were changed by something else. Build them again.");
            if (!Regex.IsMatch(scale, "^[1-3]\\.\\d$")) throw new ArgumentException("scale");
            string text = Latin.GetString(done);
            int at = text.IndexOf(Line, StringComparison.Ordinal);
            if (at < 0 || text.IndexOf(Line, at + 1, StringComparison.Ordinal) >= 0) throw new UserError("The picture setting was not found in the game files.");
            return Latin.GetBytes(text.Remove(at + 23, 3).Insert(at + 23, scale));
        }

        /// <summary>The same, with the world shown this many hundredths of a second late (10 as made). A letter of the note above makes room.</summary>
        public static byte[] WithDelay(byte[] now, int hundredths)
        {
            if (hundredths == 10) return now;
            if (hundredths < 0 || hundredths > 99) throw new ArgumentException("delay");
            string text = Latin.GetString(now), line = Behind.Replace("Fix\r", "Fi\r").Replace("0.1\r", "0." + hundredths.ToString("00") + "\r");
            int at = text.IndexOf(Behind, StringComparison.Ordinal);
            if (at < 0 || line.Length != Behind.Length) throw new UserError("The delay setting was not found in the game files.");
            return Latin.GetBytes(text.Remove(at, Behind.Length).Insert(at, line));
        }

        /// <summary>The same, starting at another place of the mission. The name takes the same room, so nothing else moves.</summary>
        public static byte[] WithStart(byte[] now, string point)
        {
            const string Usual = "Game.StartPoint FrontEndFlow\r\n";
            string text = Latin.GetString(now), line = "Game.StartPoint" + point.PadLeft(13) + "\r\n";
            int at = text.IndexOf(Usual, StringComparison.Ordinal);
            if (at < 0 || line.Length != Usual.Length) throw new UserError("The start setting was not found in the game files.");
            return Latin.GetBytes(text.Remove(at, Usual.Length).Insert(at, line));
        }
    }

    /// <summary>Which parts of the big files are needed. Blocks of 65536 bytes.</summary>
    public class PieceList
    {
        public const long Block = 65536;

        public class Big
        {
            public string Name;
            public long Length;
            public long Kept;
            public List<long[]> Parts = new List<long[]>();   // from, to
        }

        public List<string[]> Marks = new List<string[]>();   // file, SHA-256
        public List<Big> Files = new List<Big>();
        public long Kept;
        public string Id;

        /// <summary>The same for the same list, however its lines end.</summary>
        public static string Mark(byte[] raw)
        {
            return StartSettings.Sha(Encoding.ASCII.GetBytes(Encoding.ASCII.GetString(raw).Replace("\r", "").TrimEnd('\n')));
        }

        public static PieceList Load(string path)
        {
            if (!File.Exists(path)) throw new UserError("A file of the launcher is missing: " + path + "\n\nUnzip the launcher again.");
            byte[] raw = File.ReadAllBytes(path);
            PieceList list = new PieceList();
            list.Id = Mark(raw);
            foreach (string line in Encoding.ASCII.GetString(raw).Split('\n'))
            {
                string[] p = line.TrimEnd('\r').Split('|');
                if (p[0] == "cat") list.Marks.Add(p[1].Split('='));
                else if (p[0] == "cas")
                {
                    Big b = new Big();
                    b.Name = p[1];
                    b.Length = long.Parse(p[2]);
                    long at = 0;
                    foreach (string x in p[3].Split(new[] { ',' }, StringSplitOptions.RemoveEmptyEntries))
                    {
                        string[] n = x.Split('+');
                        long from = at + long.Parse(n[0]);
                        at = from + long.Parse(n[1]);
                        long[] part = { from * Block, Math.Min(at * Block, b.Length) };
                        b.Parts.Add(part);
                        b.Kept += part[1] - part[0];
                    }
                    list.Kept += b.Kept;
                    list.Files.Add(b);
                }
            }
            if (list.Files.Count == 0) throw new UserError("A file of the launcher is damaged: " + path);
            return list;
        }
    }

    public class Builder
    {
        public string Game, Update, Dlc, Modules;
        /// <summary>What is being done, and how far it is from 0 to 1.</summary>
        public Action<string, double> Report = delegate { };
        public volatile bool Stop;

        // The parts of the console's software this emulator can use for a game. The rest is built in.
        static readonly string[] ModuleNames =
        {
            "libSceRtc", "libSceSystemGesture", "libSceLibcInternal", "libSceNgs2", "libSceJson", "libSceJson2",
            "libSceUlt", "libSceXml", "libSceFont", "libSceFontFt", "libSceFreeTypeOt", "libSceAudiodec"
        };
        const string DlcMark = "e75848b19950cc1a67f80f81c6a18174f60a37418ee9ba8e4eed09b970d06424";
        const long DlcCas1 = 1077738857, DlcCas2 = 834595542;

        readonly byte[] one = new byte[4 << 20];
        readonly byte[] two = new byte[4 << 20];
        long total = 1, sofar;
        string doing = "";

        static bool OnWindows { get { return Environment.OSVersion.Platform == PlatformID.Win32NT; } }

        static string P(string folder, string name)
        {
            return Path.Combine(folder, name.Replace('/', Path.DirectorySeparatorChar));
        }

        /// <summary>A file of the game: the update goes before the game itself.</summary>
        string Source(string name)
        {
            if (!string.IsNullOrEmpty(Update))
            {
                string u = P(Update, name);
                if (File.Exists(u)) return u;
            }
            return P(Game, name);
        }

        void Say(string what) { doing = what; Report(doing, Math.Min(1.0, (double)sofar / total)); }

        void Moved(long bytes)
        {
            sofar += bytes;
            Report(doing, Math.Min(1.0, (double)sofar / total));
            if (Stop) throw new Cancelled();
        }

        static void ReadFull(Stream s, byte[] to, int want)
        {
            int got = 0;
            while (got < want)
            {
                int r = s.Read(to, got, want - got);
                if (r <= 0) throw new IOException("A file ended too early.");
                got += r;
            }
        }

        static string FileSha(string path)
        {
            using (SHA256 sha = SHA256.Create())
            using (FileStream f = File.OpenRead(path)) return StartSettings.Hex(sha.ComputeHash(f));
        }

        void Copy(string from, string to)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(to));
            if (File.Exists(to)) File.SetAttributes(to, FileAttributes.Normal);
            using (FileStream a = new FileStream(from, FileMode.Open, FileAccess.Read, FileShare.Read))
            using (FileStream b = new FileStream(to, FileMode.Create, FileAccess.Write))
            {
                int n;
                while ((n = a.Read(one, 0, one.Length)) > 0) { b.Write(one, 0, n); Moved(n); }
            }
        }

        void Same(string a, string b)
        {
            using (FileStream x = File.OpenRead(a))
            using (FileStream y = File.OpenRead(b))
            {
                if (x.Length != y.Length) throw new IOException("The copy is not the same as the original: " + b);
                SamePart(x, y, 0, x.Length, b);
            }
        }

        /// <summary>From here on in both files.</summary>
        void SamePart(FileStream x, FileStream y, long from, long to, string name)
        {
            x.Seek(from, SeekOrigin.Begin);
            for (long left = to - from; left > 0;)
            {
                int n = (int)Math.Min(left, one.Length);
                ReadFull(x, one, n);
                ReadFull(y, two, n);
                for (int i = 0; i < n; i++)
                    if (one[i] != two[i]) throw new IOException("The copy is not the same as the original: " + name);
                left -= n;
                Moved(n);
            }
        }

        static bool Inside(string path, string folder)
        {
            string a = Path.GetFullPath(path).TrimEnd('\\', '/') + Path.DirectorySeparatorChar;
            string b = Path.GetFullPath(folder).TrimEnd('\\', '/') + Path.DirectorySeparatorChar;
            return a.StartsWith(b, StringComparison.OrdinalIgnoreCase);
        }

        /// <summary>Is everything there, and is it the version the list was made for?</summary>
        public void Check(PieceList list)
        {
            foreach (string f in new[] { Game, Update, Dlc, Modules })
                if (!string.IsNullOrEmpty(f) && (Inside(f, Places.GameHome) || Inside(f, Places.User)))
                    throw new UserError("Choose your original folders, not the ones the launcher made:\n" + f);
            if (!File.Exists(Source("eboot.bin"))) throw new UserError("eboot.bin was not found in the game folder.");
            foreach (string[] m in list.Marks)
            {
                string f = Source(m[0]);
                if (!File.Exists(f))
                {
                    if (m[0].StartsWith("Patch")) throw new UserError("Update 01.12 was not found.\n\nIf your update is in a folder of its own, choose it under \"Update\".");
                    throw new UserError("A file of the game is missing:\n" + f);
                }
                if (FileSha(f) != m[1])
                    throw new UserError((m[0].StartsWith("Patch") ? "This is not update 01.12 of CUSA00640." : "This is another release of the game than CUSA00640.") + "\n\nDifferent file: " + f);
            }
            foreach (PieceList.Big b in list.Files)
            {
                FileInfo f = new FileInfo(Source(b.Name));
                if (!f.Exists) throw new UserError("A file of the game is missing:\n" + f.FullName);
                if (f.Length != b.Length) throw new UserError("A file of the game is not complete:\n" + f.FullName);
            }
            string vr = Path.Combine(Dlc, "Data", "Gen4b", "xp_vr", "xp_vr");
            if (FileSha(Path.Combine(vr, "cas.cat")) != DlcMark) throw new UserError("This is another version of the VR mission:\n" + Dlc);
            foreach (object[] x in new[] { new object[] { "cas_01.cas", DlcCas1 }, new object[] { "cas_02.cas", DlcCas2 } })
            {
                FileInfo f = new FileInfo(Path.Combine(vr, (string)x[0]));
                if (!f.Exists || f.Length != (long)x[1]) throw new UserError("The VR mission is not complete:\n" + f.FullName);
            }
        }

        byte[] StartFile()
        {
            string f = Source("Patch/initfs_Gen4b");
            foreach (string s in new[] { f, f + ".original" })
            {
                if (!File.Exists(s)) continue;
                byte[] done = StartSettings.Prepare(File.ReadAllBytes(s));
                if (done != null) return done;
            }
            throw new UserError("This file of the game was changed by something else, or is not of update 01.12:\n" + f);
        }

        /// <summary>Everything but the big files, by name.</summary>
        SortedDictionary<string, string> SmallFiles()
        {
            SortedDictionary<string, string> all = new SortedDictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (string root in new[] { Game, Update })
            {
                if (string.IsNullOrEmpty(root)) continue;
                string full = Path.GetFullPath(root).TrimEnd('\\', '/');
                foreach (string f in Directory.GetFiles(full, "*", SearchOption.AllDirectories))
                {
                    string name = f.Substring(full.Length + 1);
                    if (name.EndsWith(".cas", StringComparison.OrdinalIgnoreCase)) continue;
                    if (Path.GetFileName(name).StartsWith("initfs_Gen4b", StringComparison.OrdinalIgnoreCase)) continue;
                    all[name] = f;
                }
            }
            return all;
        }

        public void Run()
        {
            Say("Checking your files...");
            PieceList list = PieceList.Load(Places.PieceList);
            Check(list);
            byte[] start = StartFile();
            SortedDictionary<string, string> small = SmallFiles();
            string dlc = Path.GetFullPath(Dlc).TrimEnd('\\', '/');
            string[] extra = Directory.GetFiles(dlc, "*", SearchOption.AllDirectories);

            long smallBytes = 0, extraBytes = 0;
            foreach (string f in small.Values) smallBytes += new FileInfo(f).Length;
            foreach (string f in extra) extraBytes += new FileInfo(f).Length;
            if (OnWindows)
            {
                DriveInfo drive = new DriveInfo(Path.GetPathRoot(Places.Root));
                long need = smallBytes + extraBytes + list.Kept + (300L << 20);
                if (!File.Exists(Places.PartList) && !File.Exists(Places.StartFile) && drive.AvailableFreeSpace < need)
                    throw new UserError(string.Format("Not enough room on {0}\n\nNeeded: {1:0.0} GB. Free: {2:0.0} GB.", drive.Name, need / 1e9, drive.AvailableFreeSpace / 1e9));
            }
            total = 2 * (smallBytes + extraBytes + list.Kept);
            sofar = 0;

            // Until the end this is not a finished build, whatever was there before.
            if (File.Exists(Places.Built)) File.Delete(Places.Built);
            Directory.CreateDirectory(Places.Game);

            Say("Copying the game's small files...");
            foreach (KeyValuePair<string, string> f in small) Copy(f.Value, Path.Combine(Places.Game, f.Key));

            Say("Copying the parts the VR mission uses...");
            foreach (PieceList.Big b in list.Files) CopyParts(b);

            Say("Copying the VR mission...");
            string toDlc = Path.Combine(Places.Addons, Places.Dlc);
            foreach (string f in extra) Copy(f, Path.Combine(toDlc, f.Substring(dlc.Length + 1)));

            Say("Comparing the copy with your files...");
            foreach (KeyValuePair<string, string> f in small) Same(f.Value, Path.Combine(Places.Game, f.Key));
            foreach (PieceList.Big b in list.Files)
            {
                string t = P(Places.Game, b.Name);
                using (FileStream x = File.OpenRead(Source(b.Name)))
                using (FileStream y = File.OpenRead(t))
                {
                    if (y.Length != b.Kept) throw new IOException("Wrong length: " + t);
                    foreach (long[] p in b.Parts) SamePart(x, y, p[0], p[1], t);
                }
            }
            foreach (string f in extra) Same(f, Path.Combine(toDlc, f.Substring(dlc.Length + 1)));

            Say("Finishing...");
            Directory.CreateDirectory(Path.GetDirectoryName(Places.StartFile));
            File.WriteAllBytes(Places.StartFile, start);
            File.Copy(Places.PieceList, Places.PartList, true);
            Directory.CreateDirectory(Places.Modules);
            foreach (string n in ModuleNames)
            {
                string f = Path.Combine(Modules, n + ".sprx");
                if (File.Exists(f)) Copy(f, Path.Combine(Places.Modules, n + ".sprx"));
            }
            string config = Path.Combine(Places.User, "config.json");
            if (!File.Exists(config))
                // The rest is filled in by the emulator. The gamepad has to work while the headset has the focus.
                File.WriteAllText(config, "{\n  \"Input\": {\n    \"background_controller_input\": true\n  }\n}\n");
            File.WriteAllText(Places.Built, Finished(list.Id));
            Report("Done.", 1);
        }

        /// <summary>Only the needed parts, one after the other. The emulator puts them in their places.</summary>
        void CopyParts(PieceList.Big b)
        {
            string t = P(Places.Game, b.Name);
            Directory.CreateDirectory(Path.GetDirectoryName(t));
            if (File.Exists(t)) { File.SetAttributes(t, FileAttributes.Normal); File.Delete(t); }
            using (FileStream from = new FileStream(Source(b.Name), FileMode.Open, FileAccess.Read, FileShare.Read))
            using (FileStream to = new FileStream(t, FileMode.Create, FileAccess.Write))
                foreach (long[] p in b.Parts)
                {
                    from.Seek(p[0], SeekOrigin.Begin);
                    for (long left = p[1] - p[0]; left > 0;)
                    {
                        int n = (int)Math.Min(left, one.Length);
                        ReadFull(from, one, n);
                        to.Write(one, 0, n);
                        left -= n;
                        Moved(n);
                    }
                }
        }

        /// <summary>What a finished build is marked with. "packed": how the big files are kept.</summary>
        static string Finished(string id) { return "packed " + id; }

        /// <summary>0: nothing built. 1: built, but for an older list of parts. 2: ready.</summary>
        public static int State()
        {
            if (!File.Exists(Places.Built) || !File.Exists(Places.StartFile) || !File.Exists(Path.Combine(Places.Game, "eboot.bin"))) return 0;
            if (!File.Exists(Places.PieceList)) return 2;
            return File.ReadAllText(Places.Built).Trim() == Finished(PieceList.Mark(File.ReadAllBytes(Places.PieceList))) ? 2 : 1;
        }
    }
}
