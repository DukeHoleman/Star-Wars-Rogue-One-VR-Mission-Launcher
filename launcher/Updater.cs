// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Looks for a newer release on GitHub and puts it in place of this one.

using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace RogueOneVr
{
    public class Release
    {
        public string Version, Page, Url, Sha;
        public long Size;
    }

    public static class Updater
    {
        public const string Project = "DukeHoleman/Star-Wars-Rogue-One-VR-Mission-Launcher";
        /// <summary>"Star Wars Rogue One VR Mission Launcher.zip". GitHub puts a dot where a space is. The other is what it was called at first.</summary>
        public static bool IsLauncher(string asset)
        {
            string n = Regex.Replace(asset ?? "", "[^A-Za-z0-9]", "").ToLowerInvariant();
            return n == "starwarsrogueonevrmissionlauncherzip" || n == "rogueonevrlauncherzip";
        }

        public const string ExeName = "Star Wars Rogue One VR Mission Launcher.exe", FirstName = "Rogue One VR Launcher.exe";
#if TEST
        public static string Api = Environment.GetEnvironmentVariable("TEST_API");
#else
        public static readonly string Api = "https://api.github.com/repos/" + Project + "/releases/latest";
#endif

        public static string Current
        {
            get { return File.Exists(Places.VersionFile) ? File.ReadAllText(Places.VersionFile).Trim() : "0.0"; }
        }

        static WebRequest Ask(string url)
        {
            // 3072: TLS 1.2, which old settings of Windows leave out.
            ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072;
            HttpWebRequest r = (HttpWebRequest)WebRequest.Create(url);
            r.UserAgent = "Rogue-One-VR-Launcher";
            r.Timeout = 15000;
            r.ReadWriteTimeout = 30000;
            return r;
        }

        static Version Number(string s)
        {
            Match m = Regex.Match(s ?? "", "\\d+(\\.\\d+){1,3}");
            return m.Success ? new Version(m.Value) : new Version(0, 0);
        }

        public static bool Newer(string a, string b) { return Number(a) > Number(b); }

        /// <summary>The newest release if it is newer than this one and made for the launcher, or null.</summary>
        public static Release Find()
        {
            string text;
            using (WebResponse w = Ask(Api).GetResponse())
            using (StreamReader r = new StreamReader(w.GetResponseStream(), Encoding.UTF8)) text = r.ReadToEnd();
            Dictionary<string, object> j = (Dictionary<string, object>)new JavaScriptSerializer().DeserializeObject(text);
            Release found = new Release();
            found.Version = Number((string)j["tag_name"]).ToString();
            found.Page = (string)j["html_url"];
            foreach (object o in (IEnumerable)j["assets"])
            {
                Dictionary<string, object> a = (Dictionary<string, object>)o;
                if (!IsLauncher((string)a["name"])) continue;
                found.Url = (string)a["browser_download_url"];
                found.Size = Convert.ToInt64(a["size"]);
                object digest;
                if (a.TryGetValue("digest", out digest) && digest is string && ((string)digest).StartsWith("sha256:"))
                    found.Sha = ((string)digest).Substring(7);
            }
            return found.Url != null && found.Sha != null && Newer(found.Version, Current) ? found : null;
        }

        /// <summary>Downloads the release, checks it, and swaps the files. The launcher has to be started again.</summary>
        public static void Install(Release r, Action<string, double> report, Func<bool> stop)
        {
            string temp = Path.Combine(Places.Root, "update");
            if (Directory.Exists(temp)) Directory.Delete(temp, true);
            Directory.CreateDirectory(temp);
            string zip = Path.Combine(temp, "new.zip");
            using (WebResponse w = Ask(r.Url).GetResponse())
            using (Stream from = w.GetResponseStream())
            using (FileStream to = File.Create(zip))
            {
                byte[] b = new byte[1 << 17];
                long done = 0;
                int n;
                while ((n = from.Read(b, 0, b.Length)) > 0)
                {
                    to.Write(b, 0, n);
                    done += n;
                    if (stop()) throw new Cancelled();
                    report(string.Format("Downloading version {0}...", r.Version), r.Size > 0 ? Math.Min(1.0, (double)done / r.Size) : 0);
                }
            }
            if (!string.Equals(StartSettings.Sha(File.ReadAllBytes(zip)), r.Sha, StringComparison.OrdinalIgnoreCase))
                throw new UserError("The download was damaged on its way. Nothing was changed. Try again.");

            report("Installing...", 1);
            string files = Path.Combine(temp, "files");
            Unpack(zip, files);
            string[] exe = Directory.GetFiles(files, ExeName, SearchOption.AllDirectories);
            if (exe.Length != 1) throw new UserError("The new version is not complete. Nothing was changed.");
            string from2 = Path.GetDirectoryName(exe[0]);
            if (!File.Exists(Path.Combine(from2, "app", "version.txt")) || !File.Exists(Path.Combine(from2, "app", "vr-pieces.txt")) ||
                !File.Exists(Path.Combine(from2, "app", Path.GetFileName(Places.Emulator))))
                throw new UserError("The new version is not complete. Nothing was changed.");
            Swap(from2);
            try { Directory.Delete(temp, true); } catch (Exception) { }
        }

        static void Unpack(string zip, string to)
        {
            string root = Path.GetFullPath(to) + Path.DirectorySeparatorChar;
            using (ZipArchive z = ZipFile.OpenRead(zip))
                foreach (ZipArchiveEntry e in z.Entries)
                {
                    string name = e.FullName.Replace('\\', '/');
                    string f = Path.GetFullPath(Path.Combine(to, name.Replace('/', Path.DirectorySeparatorChar)));
                    if (!f.StartsWith(root, StringComparison.OrdinalIgnoreCase)) throw new UserError("The new version has a file in the wrong place. Nothing was changed.");
                    if (name.EndsWith("/")) { Directory.CreateDirectory(f); continue; }
                    Directory.CreateDirectory(Path.GetDirectoryName(f));
                    e.ExtractToFile(f, true);
                }
        }

        /// <summary>Only the launcher and its "app" folder are replaced. A running program can be renamed, not overwritten.</summary>
        static void Swap(string from)
        {
            List<string[]> moved = new List<string[]>();   // place, old one or null
            try
            {
                List<string> names = new List<string>();
                foreach (string f in Directory.GetFiles(from)) names.Add(Path.GetFileName(f));
                foreach (string f in Directory.GetFiles(Path.Combine(from, "app"), "*", SearchOption.AllDirectories)) names.Add(f.Substring(from.Length + 1));
                foreach (string n in names)
                {
                    string place = Path.Combine(Places.Root, n), old = null;
                    Directory.CreateDirectory(Path.GetDirectoryName(place));
                    if (File.Exists(place))
                    {
                        old = place + ".old";
                        if (File.Exists(old)) File.Delete(old);
                        File.Move(place, old);
                    }
                    moved.Add(new[] { place, old });
                    File.Move(Path.Combine(from, n), place);
                }
            }
            catch (Exception)
            {
                moved.Reverse();
                foreach (string[] m in moved)
                    try
                    {
                        if (File.Exists(m[0])) File.Delete(m[0]);
                        if (m[1] != null) File.Move(m[1], m[0]);
                    }
                    catch (Exception) { }
                throw;
            }
        }

        /// <summary>Removes what the last update left behind.</summary>
        public static void Tidy()
        {
            try
            {
                foreach (string f in Directory.GetFiles(Places.Root, "*.old")) File.Delete(f);
                // This program had another name before 1.2. Who copied this one over it has both.
                if (string.Equals(Path.GetFileName(System.Windows.Forms.Application.ExecutablePath), ExeName, StringComparison.OrdinalIgnoreCase))
                    File.Delete(Path.Combine(Places.Root, FirstName));
                if (Directory.Exists(Places.App))
                    foreach (string f in Directory.GetFiles(Places.App, "*.old", SearchOption.AllDirectories)) File.Delete(f);
            }
            catch (Exception) { }
        }
    }
}
