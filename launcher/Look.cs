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
        public static readonly Color Text = Color.FromArgb(240, 242, 246);
        public static readonly Color Dim = Color.FromArgb(172, 180, 194);
        // The boxes of the game's own menu: dark, with a gold line. Gold words are for what is chosen.
        public static readonly Color Box1 = Color.FromArgb(35, 31, 32);
        public static readonly Color BoxOver = Color.FromArgb(56, 50, 48);
        public static readonly Color Gold = Color.FromArgb(255, 200, 28);
        public static readonly Color GoldDim = Color.FromArgb(190, 158, 66);
        public static readonly Color White = Color.FromArgb(250, 250, 251);
        public static readonly Color Black = Color.FromArgb(28, 25, 26);
        public static readonly Color Line = Color.FromArgb(92, 98, 112);
        public static readonly Color Good = Color.FromArgb(106, 211, 146);
        public static readonly Color Bad = Color.FromArgb(255, 132, 116);

        public static Font Make(float size, FontStyle style)
        {
            return new Font("Segoe UI", size * Zoom, style, GraphicsUnit.Point);
        }

        /// <summary>How much larger everything is than it was laid out, 1000 x 600. Less where the screen is small.</summary>
        public static readonly float Zoom = Larger();

        static float Larger()
        {
            float most = 1.2f, fits = Fits();
            // What the player chose is only made smaller where it does not fit.
            try
            {
                if (File.Exists(Places.Settings)) foreach (string line in File.ReadAllLines(Places.Settings))
                    if (line.StartsWith("window=")) { float z; if (float.TryParse(line.Substring(7), System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out z) && z >= 0.8f && z <= 3f) most = z; }
            }
            catch (Exception) { }
            return Math.Max(0.8f, Math.Min(most, fits));
        }

        /// <summary>The largest that this screen has room for.</summary>
        public static float Fits()
        {
            try
            {
                float dots;
                using (Graphics g = Graphics.FromHwnd(IntPtr.Zero)) dots = g.DpiX / 96f;
                Size room = Screen.PrimaryScreen.WorkingArea.Size;
                return Math.Min((room.Width / dots - 20) / 1000f, (room.Height / dots - 44) / 600f);
            }
            catch (Exception) { return 1f; }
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

        public static void Box(Graphics g, Rectangle area, Color fill, Color line, float thick)
        {
            float t = line.A > 0 ? Math.Max(1f, thick) : 0;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            using (GraphicsPath p = Round(new RectangleF(area.X + t / 2, area.Y + t / 2, area.Width - t - 0.5f, area.Height - t - 0.5f), 2.5f))
            {
                using (SolidBrush b = new SolidBrush(fill)) g.FillPath(b, p);
                if (t > 0) using (Pen n = new Pen(line, t)) g.DrawPath(n, p);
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
                if (!covered)
                {
                    // Darker towards the bottom, for the words there.
                    int low = (int)(h * 0.8), deep = (int)(h * 0.115);
                    using (LinearGradientBrush dusk = new LinearGradientBrush(new Rectangle(0, low - 1, w, deep + 2), Color.FromArgb(0, Back), Color.FromArgb(215, Back), 90f))
                    {
                        dusk.WrapMode = WrapMode.TileFlipY;
                        g.FillRectangle(dusk, 0, low, w, deep);
                    }
                    using (SolidBrush night = new SolidBrush(Color.FromArgb(215, Back))) g.FillRectangle(night, 0, low + deep, w, h - low - deep);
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

        /// <summary>How thick the gold line is.</summary>
        protected float Thick { get { return Math.Max(2f, Height / 21f); } }
        protected bool Chosen { get { return Enabled && (Over || Down || (Focused && ShowFocusCues)); } }
        protected override void OnMouseEnter(EventArgs e) { Over = true; RogueOneVr.Click.Play(); Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { Over = Down = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseDown(MouseEventArgs e) { if (e.Button == MouseButtons.Left) { Down = true; Focus(); Invalidate(); } base.OnMouseDown(e); }
        protected override void OnMouseUp(MouseEventArgs e) { Down = false; Invalidate(); base.OnMouseUp(e); }
        protected override void OnGotFocus(EventArgs e) { if (ShowFocusCues && !Over) RogueOneVr.Click.Play(); Invalidate(); base.OnGotFocus(e); }
        protected override void OnLostFocus(EventArgs e) { Invalidate(); base.OnLostFocus(e); }
        protected override void OnEnabledChanged(EventArgs e) { Invalidate(); base.OnEnabledChanged(e); }
        protected override void OnTextChanged(EventArgs e) { Invalidate(); base.OnTextChanged(e); }

        protected override void OnClick(EventArgs e) { RogueOneVr.Click.Press(); base.OnClick(e); }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) { e.Handled = true; OnClick(EventArgs.Empty); }
            base.OnKeyDown(e);
        }

        protected override bool IsInputKey(Keys k) { return (k & Keys.KeyCode) == Keys.Enter || base.IsInputKey(k); }
    }

    enum Kind { Main, Normal }

    class Push : Drawn
    {
        public Push(string text, Kind kind)
        {
            Text = text;
            AccessibleRole = AccessibleRole.PushButton;
            Font = Look.Make(kind == Kind.Main ? 15f : 9f, FontStyle.Bold);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            // White with black words. The one that is chosen looks like the boxes.
            Color word = !Enabled ? Color.FromArgb(120, 122, 128) : Chosen ? Look.Gold : Look.Black;
            Color fill = !Enabled ? Color.FromArgb(196, 199, 206) : Chosen ? Look.Box1 : Look.White;
            Look.Box(e.Graphics, ClientRectangle, fill, Chosen ? Look.Gold : Color.Transparent, Math.Min(4f, Thick));
            Look.Words(e.Graphics, Text, Font, ClientRectangle, word, TextFormatFlags.HorizontalCenter);
        }
    }

    /// <summary>A box to tick, with its words to the left of it, at the right end.</summary>
    class Tick : Drawn
    {
        bool on;

        public Tick(string text)
        {
            Text = AccessibleName = text;
            AccessibleRole = AccessibleRole.CheckButton;
            Font = Look.Make(9f, FontStyle.Bold);
        }

        public bool On { get { return on; } set { on = value; AccessibleDescription = on ? "On" : "Off"; Invalidate(); } }

        protected override void OnClick(EventArgs e) { On = !on; base.OnClick(e); }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            int d = Height - 4;
            Rectangle box = new Rectangle(Width - d - 1, 2, d, d);
            Look.Words(g, Text, Font, new Rectangle(0, 0, box.X - Height / 3, Height), Chosen ? Look.Gold : Look.Text, TextFormatFlags.Right | TextFormatFlags.NoPadding);
            Look.Box(g, box, on ? Look.White : Chosen ? Look.BoxOver : Look.Box1, Look.Gold, Math.Max(1.5f, Height / 14f));
            if (!on) return;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            using (Pen p = new Pen(Look.Black, Math.Max(2f, d / 7f)))
                g.DrawLines(p, new[] { new PointF(box.X + d * 0.24f, box.Y + d * 0.52f), new PointF(box.X + d * 0.43f, box.Y + d * 0.72f), new PointF(box.X + d * 0.77f, box.Y + d * 0.3f) });
        }
    }

    /// <summary>Words that open a page on the internet.</summary>
    class Link : Drawn
    {
        public Link(string text, string page, float size, FontStyle style)
            : this(text, size, style)
        {
            Click += delegate { try { System.Diagnostics.Process.Start(page); } catch (Exception) { } };
        }

        /// <summary>One that does something in the launcher itself.</summary>
        public Link(string text, float size, FontStyle style)
        {
            Text = text;
            AccessibleRole = AccessibleRole.Link;
            Font = Look.Make(size, style | FontStyle.Underline);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Look.Words(e.Graphics, Text, Font, new Rectangle(1, 0, Width - 1, Height), !Enabled ? Look.Dim : Chosen ? Look.Gold : Look.Text, TextFormatFlags.Left | TextFormatFlags.NoPadding);
        }
    }

    /// <summary>The name on the first page. The second line is as wide as the boxes below it, the first is centred over it.</summary>
    class Heading : Control
    {
        const string Mission = "ROGUE ONE: X-WING VR MISSION";

        public Heading()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.SupportsTransparentBackColor | ControlStyles.ResizeRedraw, true);
            SetStyle(ControlStyles.Selectable, false);
            BackColor = Color.Transparent;
            Text = "STAR WARS " + Mission;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            const TextFormatFlags how = TextFormatFlags.HorizontalCenter | TextFormatFlags.NoPadding;
            float size = 26f;
            Font second = Look.Make(size, FontStyle.Bold);
            while (size > 6f && TextRenderer.MeasureText(e.Graphics, Mission, second, Size.Empty, TextFormatFlags.NoPadding).Width > Width - 2)
            {
                second.Dispose();
                size -= 0.25f;
                second = Look.Make(size, FontStyle.Bold);
            }
            using (second)
            using (Font big = Look.Make(size * 2.3f, FontStyle.Bold))
            {
                int one = Height * 62 / 100;
                Look.Words(e.Graphics, "STAR WARS", big, new Rectangle(0, 0, Width, one), Look.Text, how);
                Look.Words(e.Graphics, Mission, second, new Rectangle(0, one, Width, Height * 26 / 100), Look.Text, how);
            }
        }
    }

    /// <summary>A small light with words beside it.</summary>
    class Light : Control
    {
        Color color = Look.Dim;

        public Light()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.SupportsTransparentBackColor, true);
            SetStyle(ControlStyles.Selectable, false);
            BackColor = Color.Transparent;
            AccessibleRole = AccessibleRole.StaticText;
            Font = Look.Make(10f, FontStyle.Bold);
        }

        public Color Now { get { return color; } }

        public void Show(string text, Color now) { Text = AccessibleName = text; color = now; Invalidate(); }

        protected override void OnPaint(PaintEventArgs e)
        {
            float d = Height * 0.42f;
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            using (SolidBrush b = new SolidBrush(color)) e.Graphics.FillEllipse(b, 1, (Height - d) / 2 + 1, d, d);
            Look.Words(e.Graphics, Text, Font, new Rectangle((int)(d + Height * 0.3f), 0, Width - (int)(d + Height * 0.3f), Height), color, TextFormatFlags.Left | TextFormatFlags.NoPadding);
        }
    }

    /// <summary>A dark box to put words on.</summary>
    class Card : Control
    {
        public Card()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.SupportsTransparentBackColor | ControlStyles.ContainerControl, true);
            SetStyle(ControlStyles.Selectable, false);
            BackColor = Color.Transparent;
        }

        protected override void OnPaint(PaintEventArgs e) { Look.Box(e.Graphics, ClientRectangle, Color.FromArgb(205, 14, 17, 25), Color.FromArgb(110, Look.Line), 1f); }
    }

    class Item
    {
        public string Value, Text, Note;
        public Item(string value, string text, string note) { Value = value; Text = text; Note = note; }
    }

    class DarkMenu : ProfessionalColorTable
    {
        public override Color ToolStripDropDownBackground { get { return Look.Box1; } }
        public override Color MenuBorder { get { return Look.Gold; } }
        public override Color MenuItemBorder { get { return Look.BoxOver; } }
        public override Color MenuItemSelected { get { return Look.BoxOver; } }
        public override Color MenuItemSelectedGradientBegin { get { return Look.BoxOver; } }
        public override Color MenuItemSelectedGradientEnd { get { return Look.BoxOver; } }
        public override Color ImageMarginGradientBegin { get { return Look.Box1; } }
        public override Color ImageMarginGradientMiddle { get { return Look.Box1; } }
        public override Color ImageMarginGradientEnd { get { return Look.Box1; } }
    }

    /// <summary>A list to choose one thing from.</summary>
    class Choice : Drawn
    {
        Item[] items;
        /// <summary>When the player chooses, not when a program does.</summary>
        public Action Chosen2 = delegate { };
        readonly Font small = Look.Make(8.5f, FontStyle.Regular);
        int at;

        public Choice(string name, Item[] items)
        {
            this.items = items;
            AccessibleName = name;
            AccessibleRole = AccessibleRole.ComboBox;
            Font = Look.Make(11.5f, FontStyle.Bold);
        }

        public void Fill(Item[] list, int index) { items = list; Index = index; }

        public int Index { get { return at; } set { at = Math.Max(0, Math.Min(items.Length - 1, value)); AccessibleDescription = items[at].Text; Invalidate(); } }
        public string Value { get { return items[at].Value; } set { for (int i = 0; i < items.Length; i++) if (items[i].Value == value) Index = i; } }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            Look.Box(g, ClientRectangle, Chosen ? Look.BoxOver : Look.Box1, Look.Gold, Thick);
            int pad = Font.Height / 2, arrow = Font.Height;
            Rectangle r = new Rectangle(pad, 0, Width - pad * 2 - arrow, Height);
            Look.Words(g, items[at].Text, Font, r, Look.Text, TextFormatFlags.Left);
            Look.Words(g, items[at].Note, small, r, Look.Dim, TextFormatFlags.Right);
            float x = Width - pad - arrow * 0.32f, y = Height / 2f, s = arrow * 0.2f;
            using (Pen p = new Pen(Look.Gold, Math.Max(1.6f, arrow / 11f))) g.DrawLines(p, new[] { new PointF(x - s, y - s / 2), new PointF(x, y + s / 2), new PointF(x + s, y - s / 2) });
        }

        protected override void OnClick(EventArgs e)
        {
            base.OnClick(e);
            ContextMenuStrip m = new ContextMenuStrip();
            m.Renderer = new ToolStripProfessionalRenderer(new DarkMenu());
            m.ShowImageMargin = false;
            m.Font = Look.Make(10.5f, FontStyle.Regular);
            m.BackColor = Look.Box1;
            m.MinimumSize = new Size(Width, 0);
            for (int i = 0; i < items.Length; i++)
            {
                int me = i;
                ToolStripMenuItem t = new ToolStripMenuItem(items[i].Text + (items[i].Note == "" ? "" : "     " + items[i].Note));
                t.ForeColor = i == at ? Look.Gold : Look.Text;
                t.AutoSize = false;
                t.Size = new Size(Width - 3, m.Font.Height + 15);
                t.TextAlign = ContentAlignment.MiddleLeft;
                t.Click += delegate { RogueOneVr.Click.Press(); Index = me; Chosen2(); };
                t.MouseEnter += delegate { RogueOneVr.Click.Play(); };
                m.Items.Add(t);
            }
            m.Closed += delegate { if (IsHandleCreated) BeginInvoke((Action)delegate { m.Dispose(); }); };
            // Exactly as wide as the box: Windows adds edges of its own.
            int over = m.GetPreferredSize(Size.Empty).Width - Width;
            if (over > 0) foreach (ToolStripItem t in m.Items) t.Width -= over;
            m.Show(this, new Point(0, Height + 2));
            m.Items[at].Select();
        }

        protected override bool IsInputKey(Keys k) { return k == Keys.Up || k == Keys.Down || base.IsInputKey(k); }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            int old = at;
            if (e.KeyCode == Keys.Up) Index--;
            if (e.KeyCode == Keys.Down) Index++;
            if (at != old) { RogueOneVr.Click.Play(); Chosen2(); }
            base.OnKeyDown(e);
        }

        protected override void OnMouseWheel(MouseEventArgs e)
        {
            int old = at;
            if (Focused) Index -= Math.Sign(e.Delta);
            if (at != old) Chosen2();
            base.OnMouseWheel(e);
        }
    }

    /// <summary>Two things of which one is on.</summary>
    class Either : Drawn
    {
        readonly string[] names;
        int at, under = -1;
        public Action Changed = delegate { };

        public Either(string name, params string[] names)
        {
            this.names = names;
            AccessibleName = name;
            Font = Look.Make(10.5f, FontStyle.Bold);
        }

        public int Index { get { return at; } set { at = Math.Max(0, Math.Min(names.Length - 1, value)); AccessibleDescription = names[at]; Invalidate(); Changed(); } }

        protected override void OnPaint(PaintEventArgs e)
        {
            int gap = Math.Max(4, Height / 7), one = (Width - gap * (names.Length - 1)) / names.Length;
            for (int i = 0; i < names.Length; i++)
            {
                Rectangle r = new Rectangle(i * (one + gap), 0, one, Height);
                bool on = i == at;
                bool lit = i == under || (on && Focused && ShowFocusCues);
                // The one that is on is white. What is pointed at has the gold line, as everywhere.
                Look.Box(e.Graphics, r, on ? Look.White : lit ? Look.BoxOver : Look.Box1, lit ? Look.Gold : on ? Color.Transparent : Look.Line, lit ? Thick : Thick / 2);
                Look.Words(e.Graphics, names[i], Font, r, on ? Look.Black : Look.Text, TextFormatFlags.HorizontalCenter);
            }
        }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            int now = e.X * names.Length / Math.Max(1, Width);
            if (now != under)
            {
                if (under >= 0) RogueOneVr.Click.Play();   // coming in has played it already
                under = now;
                Invalidate();
            }
            base.OnMouseMove(e);
        }

        protected override void OnMouseLeave(EventArgs e) { under = -1; base.OnMouseLeave(e); }
        protected override void OnMouseClick(MouseEventArgs e) { Index = e.X * names.Length / Math.Max(1, Width); base.OnMouseClick(e); }
        protected override bool IsInputKey(Keys k) { return k == Keys.Left || k == Keys.Right || base.IsInputKey(k); }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            int old = at;
            if (e.KeyCode == Keys.Left) Index--;
            if (e.KeyCode == Keys.Right) Index++;
            if (at != old) RogueOneVr.Click.Play();
            base.OnKeyDown(e);
        }
    }

    /// <summary>From nothing more to the most, in steps.</summary>
    class Slide : Drawn
    {
        readonly int steps;
        readonly Func<int, string> words;
        int at;
        public Action Changed = delegate { };

        public Slide(string name, int steps, Func<int, string> words)
        {
            this.steps = steps;
            this.words = words;
            AccessibleName = name;
            AccessibleRole = AccessibleRole.Slider;
            Font = Look.Make(9.5f, FontStyle.Bold);
        }

        public int At
        {
            get { return at; }
            set
            {
                int now = Math.Max(0, Math.Min(steps, value));
                AccessibleDescription = words(now);
                if (now == at) return;
                at = now;
                Invalidate();
                Changed();
            }
        }

        int Knob { get { return Height * 5 / 9; } }
        /// <summary>The words stand to the right of the line.</summary>
        int Line { get { return Width * 7 / 10; } }

        protected override void OnPaint(PaintEventArgs e)
        {
            int thin = Math.Max(4, Height / 6), top = (Height - thin) / 2, x = (Line - Knob) * at / steps;
            Look.Box(e.Graphics, new Rectangle(0, top, Line, thin), Look.Box1, Enabled ? Look.GoldDim : Look.Line, 1f);
            if (at > 0 && Enabled) Look.Box(e.Graphics, new Rectangle(0, top, x + Knob / 2, thin), Look.Gold, Color.Transparent, 0);
            Look.Box(e.Graphics, new Rectangle(x, (Height - Knob) / 2, Knob, Knob), Enabled ? Look.White : Look.Line, Chosen ? Look.Gold : Color.Transparent, Chosen ? Thick : 0);
            Look.Words(e.Graphics, words(at), Font, new Rectangle(Line, 0, Width - Line, Height), Enabled ? Look.Text : Look.Dim, TextFormatFlags.Right);
        }

        void Follow(MouseEventArgs e)
        {
            int room = Math.Max(1, Line - Knob), old = at;
            At = (Math.Max(0, Math.Min(room, e.X - Knob / 2)) * steps * 2 + room) / (room * 2);
            if (at != old) RogueOneVr.Click.Play();
        }

        protected override void OnMouseDown(MouseEventArgs e) { base.OnMouseDown(e); if (Down) Follow(e); }
        protected override void OnMouseMove(MouseEventArgs e) { if (Down) Follow(e); base.OnMouseMove(e); }
        protected override bool IsInputKey(Keys k) { return k == Keys.Left || k == Keys.Right || base.IsInputKey(k); }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            int old = at;
            if (e.KeyCode == Keys.Left) At--;
            if (e.KeyCode == Keys.Right) At++;
            if (at != old) RogueOneVr.Click.Play();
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
            Box.BackColor = Look.Box1;
            Box.ForeColor = Look.Text;
            Box.Font = Font;
            Box.AccessibleName = name;
            Box.GotFocus += delegate { Invalidate(); };
            Box.LostFocus += delegate { Invalidate(); };
            // Windows makes it taller with the window than its letters are: then they would be at its top.
            Box.AutoSize = false;
            Box.Resize += delegate { Middle(); };
            Box.Move += delegate { Middle(); };
            Controls.Add(Box);
        }

        protected override void OnLayout(LayoutEventArgs e)
        {
            Middle();
            base.OnLayout(e);
        }

        /// <summary>One line high, in the middle, and never over the line around it.</summary>
        void Middle()
        {
            int pad = Font.Height / 2, tall = Math.Max(1, Math.Min(Font.Height, Height - 6));
            Rectangle r = new Rectangle(pad, (Height - tall) / 2, Math.Max(10, Width - pad * 2), tall);
            if (Box.Bounds != r) Box.Bounds = r;
        }

        protected override void OnMouseDown(MouseEventArgs e) { Box.Focus(); base.OnMouseDown(e); }

        protected override void OnPaint(PaintEventArgs e)
        {
            Look.Box(e.Graphics, ClientRectangle, Look.Box1, Look.Gold, Math.Max(Box.Focused ? 2f : 1.4f, Height / (Box.Focused ? 17f : 21f)));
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
            Look.Box(e.Graphics, ClientRectangle, Look.Box1, Look.GoldDim, 1f);
            int w = (int)(Width * at);
            if (w > 3) Look.Box(e.Graphics, new Rectangle(0, 0, w, Height), Look.Gold, Color.Transparent, 0);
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
        readonly Push browse = new Push("BROWSE", Kind.Normal);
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
            Look.Box(g, ClientRectangle, Color.FromArgb(205, 14, 17, 25), Color.FromArgb(110, Look.Line), 1f);
            int pad = (int)(16 * unit), line = (int)(22 * unit);
            string state = Found != null ? "Found" : Folder != "" ? missing : optional ? "Optional" : "";
            Color color = Found != null ? Look.Good : Folder != "" ? Look.Bad : Look.Dim;
            Look.Words(g, title, head, new Rectangle(pad, (int)(6 * unit), Width * 6 / 10, line), Look.Text, TextFormatFlags.Left);
            Look.Words(g, state, small, new Rectangle(Width / 2, (int)(6 * unit), Width / 2 - pad, line), color, TextFormatFlags.Right);
            Look.Words(g, Text, small, new Rectangle(pad, (int)(26 * unit), Width - pad * 2, (int)(18 * unit)), Look.Dim, TextFormatFlags.Left);
        }

        void Browse()
        {
            string chosen = Picker.Folder(FindForm(), "Choose the folder: " + title, Folder);
            if (chosen != null) Folder = chosen;
        }
    }
}
