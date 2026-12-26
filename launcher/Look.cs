// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// How the launcher looks: colors, the picture behind everything, and the parts drawn over it.
// The picture is the one in the player's own copy of the mission. None comes with the launcher.

using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Windows.Forms;

namespace RogueOneVr
{
    static class Look
    {
        public static readonly Color Back = Color.FromArgb(8, 11, 18);
        public static readonly Color Text = Color.FromArgb(236, 240, 247);
        public static readonly Color Dim = Color.FromArgb(158, 169, 188);
        public static readonly Color Field = Color.FromArgb(24, 30, 43);
        public static readonly Color FieldOver = Color.FromArgb(36, 45, 63);
        public static readonly Color Line = Color.FromArgb(58, 70, 94);
        public static readonly Color Accent = Color.FromArgb(226, 78, 44);
        public static readonly Color AccentOver = Color.FromArgb(243, 102, 66);
        public static readonly Color Blue = Color.FromArgb(118, 190, 255);
        public static readonly Color Good = Color.FromArgb(106, 211, 146);
        public static readonly Color Bad = Color.FromArgb(255, 132, 116);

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

        public static GraphicsPath Round(RectangleF r, float radius)
        {
            float d = Math.Max(1, Math.Min(radius * 2, Math.Min(r.Width, r.Height)));
            GraphicsPath p = new GraphicsPath();
            p.AddArc(r.X, r.Y, d, d, 180, 90);
            p.AddArc(r.Right - d, r.Y, d, d, 270, 90);
            p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
            p.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
            p.CloseFigure();
            return p;
        }

        public static void Box(Graphics g, Rectangle area, Color fill, Color line, float radius)
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            using (GraphicsPath p = Round(new RectangleF(area.X + 0.5f, area.Y + 0.5f, area.Width - 1.5f, area.Height - 1.5f), radius))
            {
                using (SolidBrush b = new SolidBrush(fill)) g.FillPath(b, p);
                if (line.A > 0) using (Pen n = new Pen(line)) g.DrawPath(n, p);
            }
        }

        public static void Words(Graphics g, string text, Font font, Rectangle area, Color color, TextFormatFlags how)
        {
            TextRenderer.DrawText(g, text, font, area, color, how | TextFormatFlags.NoPrefix | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis);
        }

        /// <summary>The picture of the mission in a folder of the add-on, or null.</summary>
        public static Image Art(string dlc)
        {
            if (string.IsNullOrEmpty(dlc)) return null;
            try
            {
                string f = Path.Combine(dlc, "sce_sys", "icon0.png");
                if (!File.Exists(f)) return null;
                using (MemoryStream m = new MemoryStream(File.ReadAllBytes(f)))
                using (Image i = Image.FromStream(m)) return new Bitmap(i);
            }
            catch (Exception) { return null; }
        }

        /// <summary>What is behind the controls. Without a picture there are stars.</summary>
        public static Bitmap Backdrop(Image art, Size size, bool covered)
        {
            Bitmap b = new Bitmap(Math.Max(1, size.Width), Math.Max(1, size.Height), PixelFormat.Format32bppRgb);
            using (Graphics g = Graphics.FromImage(b))
            {
                g.Clear(Back);
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                g.SmoothingMode = SmoothingMode.AntiAlias;
                int w = size.Width, h = size.Height;
                Rectangle side = new Rectangle(w - h, 0, h, h);   // the picture is a square
                if (art != null) g.DrawImage(art, side);
                else
                {
                    using (LinearGradientBrush sky = new LinearGradientBrush(new Rectangle(0, 0, w, h), Color.FromArgb(10, 15, 28), Color.FromArgb(20, 38, 66), 35f)) g.FillRectangle(sky, 0, 0, w, h);
                    Random r = new Random(1977);
                    for (int i = 0; i < 260; i++)
                    {
                        float s = (float)(0.5 + r.NextDouble() * r.NextDouble() * 2.6) * h / 600f;
                        using (SolidBrush star = new SolidBrush(Color.FromArgb(60 + r.Next(170), 214, 228, 255))) g.FillEllipse(star, (float)r.NextDouble() * w, (float)r.NextDouble() * h, s, s);
                    }
                    return b;
                }
                int from = side.X - 2, wide = (int)(h * (covered ? 1.0 : 0.42));
                using (LinearGradientBrush fade = new LinearGradientBrush(new Rectangle(from - 1, 0, wide + 2, h), Back, Color.FromArgb(covered ? 150 : 0, Back), 0f))
                {
                    fade.WrapMode = WrapMode.TileFlipX;
                    g.FillRectangle(fade, from, 0, wide, h);
                }
                if (covered && from + wide < w) using (SolidBrush rest = new SolidBrush(Color.FromArgb(150, Back))) g.FillRectangle(rest, from + wide, 0, w - from - wide, h);
            }
            return b;
        }
    }

    /// <summary>One page of the window, with the picture behind it.</summary>
    class Page : Control
    {
        Image art;
        Bitmap drawn;
        readonly bool covered;

        public Page(bool covered)
        {
            this.covered = covered;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ContainerControl, true);
            SetStyle(ControlStyles.Selectable, false);
            BackColor = Look.Back;
        }

        public Image Art { get { return art; } set { art = value; Forget(); Invalidate(true); } }

        void Forget() { if (drawn != null) { drawn.Dispose(); drawn = null; } }

        protected override void OnResize(EventArgs e) { Forget(); base.OnResize(e); }

        protected override void OnPaintBackground(PaintEventArgs e)
        {
            if (drawn == null || drawn.Size != ClientSize) { Forget(); drawn = Look.Backdrop(art, ClientSize, covered); }
            e.Graphics.DrawImageUnscaled(drawn, 0, 0);
        }
    }

    /// <summary>What everything that is drawn here has in common.</summary>
    abstract class Drawn : Control
    {
        protected bool Over, Down;

        protected Drawn()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.SupportsTransparentBackColor | ControlStyles.ResizeRedraw | ControlStyles.Selectable, true);
            BackColor = Color.Transparent;
            ForeColor = Look.Text;
            TabStop = true;
            Cursor = Cursors.Hand;
        }

        protected float Radius { get { return Font.Height * 0.32f; } }
        protected override void OnMouseEnter(EventArgs e) { Over = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { Over = Down = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseDown(MouseEventArgs e) { if (e.Button == MouseButtons.Left) { Down = true; Focus(); Invalidate(); } base.OnMouseDown(e); }
        protected override void OnMouseUp(MouseEventArgs e) { Down = false; Invalidate(); base.OnMouseUp(e); }
        protected override void OnGotFocus(EventArgs e) { Invalidate(); base.OnGotFocus(e); }
        protected override void OnLostFocus(EventArgs e) { Invalidate(); base.OnLostFocus(e); }
        protected override void OnEnabledChanged(EventArgs e) { Invalidate(); base.OnEnabledChanged(e); }
        protected override void OnTextChanged(EventArgs e) { Invalidate(); base.OnTextChanged(e); }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) { e.Handled = true; OnClick(EventArgs.Empty); }
            base.OnKeyDown(e);
        }

        protected override bool IsInputKey(Keys k) { return (k & Keys.KeyCode) == Keys.Enter || base.IsInputKey(k); }

        /// <summary>The ring around what the keyboard is on.</summary>
        protected Color Edge(Color usual) { return Focused && ShowFocusCues ? Look.Blue : usual; }
    }

    enum Kind { Main, Normal, Quiet }

    class Push : Drawn
    {
        readonly Kind kind;

        public Push(string text, Kind kind)
        {
            this.kind = kind;
            Text = text;
            AccessibleRole = AccessibleRole.PushButton;
            Font = Look.Make(kind == Kind.Main ? 15f : 9.5f, kind == Kind.Main ? FontStyle.Bold : FontStyle.Regular);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Color fill, line = Color.Transparent, word = Enabled ? Look.Text : Look.Dim;
            if (kind == Kind.Main)
            {
                fill = !Enabled ? Look.Field : Down ? Look.Accent : Over ? Look.AccentOver : Look.Accent;
                line = Enabled ? Color.Transparent : Look.Line;
                word = Enabled ? Color.White : Look.Dim;
            }
            else if (kind == Kind.Normal) { fill = Over && Enabled ? Look.FieldOver : Look.Field; line = Look.Line; }
            else { fill = Over && Enabled ? Color.FromArgb(150, Look.FieldOver) : Color.Transparent; word = Over && Enabled ? Look.Text : Look.Dim; }
            Look.Box(e.Graphics, ClientRectangle, fill, Edge(line), Radius);
            Look.Words(e.Graphics, Text, Font, ClientRectangle, word, TextFormatFlags.HorizontalCenter);
        }
    }

    class Item
    {
        public string Value, Text, Note;
        public Item(string value, string text, string note) { Value = value; Text = text; Note = note; }
    }

    class DarkMenu : ProfessionalColorTable
    {
        public override Color ToolStripDropDownBackground { get { return Look.Field; } }
        public override Color MenuBorder { get { return Look.Line; } }
        public override Color MenuItemBorder { get { return Look.FieldOver; } }
        public override Color MenuItemSelected { get { return Look.FieldOver; } }
        public override Color MenuItemSelectedGradientBegin { get { return Look.FieldOver; } }
        public override Color MenuItemSelectedGradientEnd { get { return Look.FieldOver; } }
        public override Color ImageMarginGradientBegin { get { return Look.Field; } }
        public override Color ImageMarginGradientMiddle { get { return Look.Field; } }
        public override Color ImageMarginGradientEnd { get { return Look.Field; } }
    }

    /// <summary>A list to choose one thing from.</summary>
    class Choice : Drawn
    {
        readonly Item[] items;
        readonly Font small = Look.Make(8.5f, FontStyle.Regular);
        int at;

        public Choice(string name, Item[] items)
        {
            this.items = items;
            AccessibleName = name;
            AccessibleRole = AccessibleRole.ComboBox;
            Font = Look.Make(11.5f, FontStyle.Regular);
        }

        public int Index { get { return at; } set { at = Math.Max(0, Math.Min(items.Length - 1, value)); AccessibleDescription = items[at].Text; Invalidate(); } }
        public string Value { get { return items[at].Value; } set { for (int i = 0; i < items.Length; i++) if (items[i].Value == value) Index = i; } }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            Look.Box(g, ClientRectangle, Over ? Look.FieldOver : Look.Field, Edge(Look.Line), Radius);
            int pad = Font.Height / 2, arrow = Font.Height;
            Rectangle r = new Rectangle(pad, 0, Width - pad * 2 - arrow, Height);
            Look.Words(g, items[at].Text, Font, r, Look.Text, TextFormatFlags.Left);
            Look.Words(g, items[at].Note, small, r, Look.Dim, TextFormatFlags.Right);
            float x = Width - pad - arrow * 0.32f, y = Height / 2f, s = arrow * 0.2f;
            using (Pen p = new Pen(Look.Dim, Math.Max(1.4f, arrow / 14f))) g.DrawLines(p, new[] { new PointF(x - s, y - s / 2), new PointF(x, y + s / 2), new PointF(x + s, y - s / 2) });
        }

        protected override void OnClick(EventArgs e)
        {
            base.OnClick(e);
            ContextMenuStrip m = new ContextMenuStrip();
            m.Renderer = new ToolStripProfessionalRenderer(new DarkMenu());
            m.ShowImageMargin = false;
            m.Font = Look.Make(10.5f, FontStyle.Regular);
            m.BackColor = Look.Field;
            m.MinimumSize = new Size(Width, 0);
            for (int i = 0; i < items.Length; i++)
            {
                int me = i;
                ToolStripMenuItem t = new ToolStripMenuItem(items[i].Text + (items[i].Note == "" ? "" : "     " + items[i].Note));
                t.ForeColor = i == at ? Look.Blue : Look.Text;
                t.Padding = new Padding(2, 5, 2, 5);
                t.Click += delegate { Index = me; };
                m.Items.Add(t);
            }
            m.Closed += delegate { if (IsHandleCreated) BeginInvoke((Action)delegate { m.Dispose(); }); };
            m.Show(this, new Point(0, Height + 2));
            m.Items[at].Select();
        }

        protected override bool IsInputKey(Keys k) { return k == Keys.Up || k == Keys.Down || base.IsInputKey(k); }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Up) Index--;
            if (e.KeyCode == Keys.Down) Index++;
            base.OnKeyDown(e);
        }

        protected override void OnMouseWheel(MouseEventArgs e) { if (Focused) Index -= Math.Sign(e.Delta); base.OnMouseWheel(e); }
    }

    /// <summary>Two things of which one is on.</summary>
    class Either : Drawn
    {
        readonly string[] names;
        int at;
        public Action Changed = delegate { };

        public Either(string name, params string[] names)
        {
            this.names = names;
            AccessibleName = name;
            Font = Look.Make(10.5f, FontStyle.Regular);
        }

        public int Index { get { return at; } set { at = Math.Max(0, Math.Min(names.Length - 1, value)); AccessibleDescription = names[at]; Invalidate(); Changed(); } }

        protected override void OnPaint(PaintEventArgs e)
        {
            Look.Box(e.Graphics, ClientRectangle, Look.Field, Edge(Look.Line), Radius);
            int one = Width / names.Length, gap = Math.Max(3, Height / 12);
            for (int i = 0; i < names.Length; i++)
            {
                Rectangle r = new Rectangle(i * one, 0, one, Height), inner = Rectangle.Inflate(r, -gap, -gap);
                if (i == at) Look.Box(e.Graphics, inner, Color.FromArgb(52, 78, 116), Color.Transparent, Radius * 0.8f);
                Look.Words(e.Graphics, names[i], Font, r, i == at ? Color.White : Look.Dim, TextFormatFlags.HorizontalCenter);
            }
        }

        protected override void OnMouseClick(MouseEventArgs e) { Index = e.X * names.Length / Math.Max(1, Width); base.OnMouseClick(e); }
        protected override bool IsInputKey(Keys k) { return k == Keys.Left || k == Keys.Right || base.IsInputKey(k); }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Left) Index--;
            if (e.KeyCode == Keys.Right) Index++;
            base.OnKeyDown(e);
        }
    }

    /// <summary>A line to write on.</summary>
    class Entry : Control
    {
        public readonly TextBox Box = new TextBox();

        public Entry(string name, float size)
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.SupportsTransparentBackColor | ControlStyles.ResizeRedraw | ControlStyles.ContainerControl, true);
            SetStyle(ControlStyles.Selectable, false);
            BackColor = Color.Transparent;
            Font = Look.Make(size, FontStyle.Regular);
            Box.BorderStyle = BorderStyle.None;
            Box.BackColor = Look.Field;
            Box.ForeColor = Look.Text;
            Box.Font = Font;
            Box.AccessibleName = name;
            Box.GotFocus += delegate { Invalidate(); };
            Box.LostFocus += delegate { Invalidate(); };
            Controls.Add(Box);
        }

        protected override void OnLayout(LayoutEventArgs e)
        {
            int pad = Font.Height / 2;
            Box.SetBounds(pad, Math.Max(0, (Height - Box.Height) / 2), Math.Max(10, Width - pad * 2), Box.Height);
            base.OnLayout(e);
        }

        protected override void OnMouseDown(MouseEventArgs e) { Box.Focus(); base.OnMouseDown(e); }

        protected override void OnPaint(PaintEventArgs e)
        {
            Look.Box(e.Graphics, ClientRectangle, Look.Field, Box.Focused ? Look.Blue : Look.Line, Font.Height * 0.32f);
        }
    }

    class Bar : Control
    {
        double at;
        public double At { get { return at; } set { at = value; Invalidate(); } }

        public Bar()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.SupportsTransparentBackColor, true);
            SetStyle(ControlStyles.Selectable, false);
            BackColor = Color.Transparent;
            AccessibleRole = AccessibleRole.ProgressBar;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Look.Box(e.Graphics, ClientRectangle, Look.Field, Look.Line, Height / 2f);
            int w = (int)(Width * at);
            if (w > Height) Look.Box(e.Graphics, new Rectangle(0, 0, w, Height), Look.Accent, Color.Transparent, Height / 2f);
        }
    }

    /// <summary>One folder to choose, with whether it is the right one.</summary>
    class FolderRow : Control
    {
        public readonly string Key;
        public string Found;
        public Action Changed = delegate { };
        readonly Func<string, string> find;
        readonly string title, missing;
        readonly bool optional;
        readonly Entry box;
        readonly Push browse = new Push("Browse", Kind.Normal);
        readonly Font head = Look.Make(10.5f, FontStyle.Bold), small = Look.Make(8.5f, FontStyle.Regular);

        public FolderRow(string key, string title, string help, bool optional, string missing, Func<string, string> find)
        {
            Key = key;
            this.title = title;
            Text = help;
            this.optional = optional;
            this.missing = missing;
            this.find = find;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.SupportsTransparentBackColor | ControlStyles.ContainerControl, true);
            SetStyle(ControlStyles.Selectable, false);
            BackColor = Color.Transparent;
            Size = new Size(640, 88);
            box = new Entry(title, 9.5f);
            box.SetBounds(16, 48, 510, 30);
            browse.SetBounds(534, 48, 90, 30);
            browse.AccessibleName = "Browse for " + title;
            browse.Click += delegate { Browse(); };
            Controls.AddRange(new Control[] { box, browse });
            box.Box.TextChanged += delegate { Test(); };
            DragEventHandler over = delegate(object s, DragEventArgs e) { e.Effect = e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None; };
            DragEventHandler drop = delegate(object s, DragEventArgs e)
            {
                string[] f = e.Data.GetData(DataFormats.FileDrop) as string[];
                if (f != null && f.Length > 0) Folder = f[0];
            };
            foreach (Control c in new Control[] { this, box.Box }) { c.AllowDrop = true; c.DragEnter += over; c.DragDrop += drop; }
        }

        public string Folder
        {
            get { return Finder.Clean(box.Box.Text); }
            set { box.Box.Text = value ?? ""; }
        }

        public bool Ready { get { return Found != null || (optional && Folder == ""); } }

        void Test()
        {
            Found = null;
            if (Folder != "")
                try { Found = find(Folder); } catch (Exception) { }
            Invalidate();
            Changed();
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            float unit = Height / 88f;
            Look.Box(g, ClientRectangle, Color.FromArgb(200, 14, 19, 30), Color.FromArgb(120, Look.Line), 7 * unit);
            int pad = (int)(16 * unit), line = (int)(22 * unit);
            string state = Found != null ? "Found" : Folder != "" ? missing : optional ? "Optional" : "";
            Color color = Found != null ? Look.Good : Folder != "" ? Look.Bad : Look.Dim;
            Look.Words(g, title, head, new Rectangle(pad, (int)(6 * unit), Width * 6 / 10, line), Look.Text, TextFormatFlags.Left);
            Look.Words(g, state, small, new Rectangle(Width / 2, (int)(6 * unit), Width / 2 - pad, line), color, TextFormatFlags.Right);
            Look.Words(g, Text, small, new Rectangle(pad, (int)(26 * unit), Width - pad * 2, (int)(18 * unit)), Look.Dim, TextFormatFlags.Left);
        }

        void Browse()
        {
            using (FolderBrowserDialog d = new FolderBrowserDialog())
            {
                d.ShowNewFolderButton = false;
                d.Description = title + "\n\nYou can also paste the path into the box, or drag the folder onto it.";
                if (Directory.Exists(Folder)) d.SelectedPath = Folder;
                if (d.ShowDialog(FindForm()) == DialogResult.OK) Folder = d.SelectedPath;
            }
        }
    }
}
