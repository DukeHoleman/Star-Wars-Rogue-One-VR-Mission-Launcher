// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The name of the first player in user\users.json, which the emulator gives to the game.

using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Web.Script.Serialization;

namespace RogueOneVr
{
    public static class Player
    {
        /// <summary>The game makes room for this many bytes.</summary>
        public const int Longest = 16;
        const string Usual = "shadPS4";

        static string FileName { get { return Path.Combine(Places.User, "users.json"); } }

        static Dictionary<string, object> Read()
        {
            try
            {
                if (File.Exists(FileName))
                    return new JavaScriptSerializer().DeserializeObject(File.ReadAllText(FileName, Encoding.UTF8)) as Dictionary<string, object>;
            }
            catch (ArgumentException) { }
            catch (InvalidOperationException) { }
            return null;
        }

        static Dictionary<string, object> First(Dictionary<string, object> all)
        {
            object users, list;
            if (all == null || !all.TryGetValue("Users", out users) || !(users is Dictionary<string, object>)) return null;
            if (!((Dictionary<string, object>)users).TryGetValue("user", out list) || !(list is IEnumerable)) return null;
            foreach (object o in (IEnumerable)list) return o as Dictionary<string, object>;
            return null;
        }

        /// <summary>What a name becomes: no control signs, not longer than the game takes.</summary>
        public static string Tidy(string name)
        {
            StringBuilder s = new StringBuilder();
            foreach (char c in (name ?? "").Trim()) if (!char.IsControl(c)) s.Append(c);
            while (Encoding.UTF8.GetByteCount(s.ToString()) > Longest) s.Length -= s.Length > 1 && char.IsLowSurrogate(s[s.Length - 1]) ? 2 : 1;
            string done = s.ToString().Trim();
            return done == "" ? Usual : done;
        }

        public static string Name
        {
            get
            {
                Dictionary<string, object> f = First(Read());
                object n;
                return f != null && f.TryGetValue("user_name", out n) && n is string && (string)n != "" ? (string)n : Usual;
            }
            set
            {
                string name = Tidy(value);
                if (name == Name) return;
                Dictionary<string, object> all = Read();
                Dictionary<string, object> f = First(all);
                if (f == null)
                {
                    // Not made by the emulator yet. It fills in the rest of each player.
                    List<object> list = new List<object>();
                    for (int i = 0; i < 4; i++)
                    {
                        Dictionary<string, object> u = new Dictionary<string, object>();
                        u["user_id"] = 1000 + i;
                        u["user_color"] = 1 + i;
                        u["player_index"] = 1 + i;
                        u["user_name"] = i == 0 ? name : Usual + "-" + (i + 1);
                        list.Add(u);
                        Directory.CreateDirectory(Path.Combine(Places.User, "home", (1000 + i).ToString()));
                    }
                    all = new Dictionary<string, object>();
                    all["Users"] = new Dictionary<string, object> { { "user", list } };
                }
                else f["user_name"] = name;
                Directory.CreateDirectory(Places.User);
                File.WriteAllText(FileName + ".new", new JavaScriptSerializer().Serialize(all), new UTF8Encoding(false));
                if (File.Exists(FileName)) File.Delete(FileName);
                File.Move(FileName + ".new", FileName);
            }
        }
    }
}
