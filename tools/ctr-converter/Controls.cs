using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.Globalization;
using System.Windows.Forms;

namespace OpenSkCtrConverter
{
    internal enum BannerKind
    {
        WorkOnly,
        NoWorld,
        Patch
    }

    internal enum StageState
    {
        Pending,
        Running,
        Done,
        Skipped,
        Failed,
        Cancelled
    }

    internal enum ProgressState
    {
        Idle,
        Running,
        Success,
        Error,
        Cancelled
    }

    internal sealed class StageRow
    {
        public string Key = "";
        public string Title = "";
        public StageState State = StageState.Pending;
        public double Fraction = 0.0;
        public DateTime StartedAt = DateTime.MinValue;
        public double Seconds = -1.0;
        public string Detail = "";

        public double ElapsedSeconds(DateTime now)
        {
            if (Seconds >= 0.0) return Seconds;
            if (StartedAt == DateTime.MinValue) return 0.0;
            double s = (now - StartedAt).TotalSeconds;
            return s < 0.0 ? 0.0 : s;
        }
    }

    internal static class UiFonts
    {
        public static Font Semibold(float size, FontStyle style)
        {
            try
            {
                using (Font test = new Font("Segoe UI Semibold", size, style))
                {
                    if (string.Equals(test.FontFamily.Name, "Segoe UI Semibold", StringComparison.OrdinalIgnoreCase))
                        return new Font(test.FontFamily, size, style);
                }
            }
            catch (Exception) { }
            try
            {
                using (Font test = new Font("Segoe UI", size, style))
                {
                    if (string.Equals(test.FontFamily.Name, "Segoe UI", StringComparison.OrdinalIgnoreCase))
                        return new Font(test.FontFamily, size, style);
                }
            }
            catch (Exception) { }
            return new Font(SystemFonts.MessageBoxFont.FontFamily, size, style);
        }

        public static Color Blend(Color a, Color b, double amount)
        {
            amount = Math.Max(0.0, Math.Min(1.0, amount));
            return Color.FromArgb(
                (int)Math.Round(a.R + (b.R - a.R) * amount),
                (int)Math.Round(a.G + (b.G - a.G) * amount),
                (int)Math.Round(a.B + (b.B - a.B) * amount));
        }

        public static GraphicsPath RoundedRect(RectangleF r, float radius)
        {
            GraphicsPath path = new GraphicsPath();
            float d = radius * 2f;
            if (d <= 0.0f || r.Width <= 0f || r.Height <= 0f)
            {
                path.AddRectangle(r);
                return path;
            }
            if (d > r.Width) d = r.Width;
            if (d > r.Height) d = r.Height;
            path.AddArc(r.X, r.Y, d, d, 180f, 90f);
            path.AddArc(r.Right - d, r.Y, d, d, 270f, 90f);
            path.AddArc(r.Right - d, r.Bottom - d, d, d, 0f, 90f);
            path.AddArc(r.X, r.Bottom - d, d, d, 90f, 90f);
            path.CloseFigure();
            return path;
        }
    }

    internal sealed class HeaderPanel : Panel
    {
        private readonly Font _titleFont;
        private readonly Font _subtitleFont;
        private readonly Font _badgeFont;

        public HeaderPanel()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            Dock = DockStyle.Top;
            Height = 54;
            BackColor = Color.FromArgb(18, 33, 61);
            TabStop = false;
            _titleFont = UiFonts.Semibold(15.5f, FontStyle.Regular);
            _subtitleFont = new Font("Segoe UI", 8.5f, FontStyle.Regular);
            _badgeFont = UiFonts.Semibold(8.75f, FontStyle.Regular);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            Rectangle b = ClientRectangle;
            using (LinearGradientBrush brush = new LinearGradientBrush(new Rectangle(0, 0, Math.Max(1, b.Width), Math.Max(1, b.Height)),
                Color.FromArgb(17, 32, 60), Color.FromArgb(31, 58, 96), LinearGradientMode.Horizontal))
            {
                g.FillRectangle(brush, b);
            }
            // Soft decorative circles on the right, original artwork made in code.
            using (SolidBrush soft = new SolidBrush(Color.FromArgb(18, 125, 211, 252)))
            {
                g.SmoothingMode = SmoothingMode.AntiAlias;
                g.FillEllipse(soft, b.Width - 170, -90, 230, 230);
                g.FillEllipse(soft, b.Width - 280, 30, 150, 150);
                g.SmoothingMode = SmoothingMode.Default;
            }
            using (SolidBrush accent = new SolidBrush(Color.FromArgb(56, 189, 248)))
                g.FillRectangle(accent, 0, 0, 5, b.Height);

            TextRenderer.DrawText(g, "OpenSK 3DS — конвертер данных Skyrim", _titleFont,
                new Rectangle(22, 4, b.Width - 180, 27), Color.White,
                TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
            TextRenderer.DrawText(g, "New 3DS · собирает файлы OpenSK58 из вашей копии Skyrim (2011); папка игры не изменяется",
                _subtitleFont, new Rectangle(23, 30, b.Width - 180, 19), Color.FromArgb(190, 213, 236),
                TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);

            Rectangle badge = new Rectangle(b.Width - 138, 13, 116, 28);
            using (GraphicsPath pill = UiFonts.RoundedRect(badge, 14f))
            {
                using (SolidBrush fill = new SolidBrush(Color.FromArgb(24, 255, 255, 255)))
                    g.FillPath(fill, pill);
                using (Pen pen = new Pen(Color.FromArgb(110, 224, 242, 254), 1f))
                    g.DrawPath(pen, pill);
            }
            TextRenderer.DrawText(g, "OpenSK · 3DS", _badgeFont, badge, Color.FromArgb(224, 242, 254),
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                _titleFont.Dispose();
                _subtitleFont.Dispose();
                _badgeFont.Dispose();
            }
            base.Dispose(disposing);
        }
    }

    internal sealed class CardPanel : Panel
    {
        private string _title = "";
        private Font _titleFont = UiFonts.Semibold(9.5f, FontStyle.Regular);
        private static readonly Color PageColor = Color.FromArgb(241, 245, 249);

        public CardPanel()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            BackColor = PageColor;
            Padding = new Padding(12, 23, 12, 5);
            Dock = DockStyle.Fill;
            Margin = new Padding(0);
        }

        public string Title
        {
            get { return _title; }
            set { _title = value ?? ""; Invalidate(); }
        }

        public void FitToContent()
        {
            int width = ClientSize.Width - Padding.Horizontal;
            if (width < 100) width = 800;
            int content = 0;
            foreach (Control c in Controls)
            {
                if (!c.Visible) continue;
                Size pref = c.GetPreferredSize(new Size(width, 0));
                if (pref.Height > content) content = pref.Height;
            }
            int h = Padding.Top + content + Padding.Bottom;
            if (h < Padding.Top + Padding.Bottom) h = Padding.Top + Padding.Bottom;
            if (Height != h) Height = h;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            RectangleF card = new RectangleF(0.5f, 0.5f, ClientRectangle.Width - 1.5f, ClientRectangle.Height - 1.5f);
            using (GraphicsPath path = UiFonts.RoundedRect(card, 8f))
            {
                using (SolidBrush fill = new SolidBrush(Color.White))
                    g.FillPath(fill, path);
                using (Pen pen = new Pen(Color.FromArgb(216, 224, 234), 1f))
                    g.DrawPath(pen, path);
            }
            g.SmoothingMode = SmoothingMode.Default;
            if (_title.Length > 0)
            {
                TextRenderer.DrawText(g, _title, _titleFont, new Rectangle(12, 6, ClientRectangle.Width - 24, 20),
                    Color.FromArgb(30, 41, 59), TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
            }
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing) _titleFont.Dispose();
            base.Dispose(disposing);
        }
    }

    internal sealed class InfoBanner : Control
    {
        private BannerKind _kind = BannerKind.WorkOnly;
        private string _title = "";
        private string _detail = "";
        private Font _titleFont = UiFonts.Semibold(9.0f, FontStyle.Regular);
        private Font _detailFont = new Font("Segoe UI", 8.5f, FontStyle.Regular);
        private Font _glyphFont = UiFonts.Semibold(9.5f, FontStyle.Regular);

        public InfoBanner()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            AutoSize = false;
            Dock = DockStyle.Fill;
            Margin = new Padding(0);
            TabStop = false;
        }

        public BannerKind Kind { get { return _kind; } }
        public string BannerTitle { get { return _title; } }
        public string Detail { get { return _detail; } }

        public void SetContent(BannerKind kind, string title, string detail)
        {
            _kind = kind;
            _title = title ?? "";
            _detail = detail ?? "";
            Height = PreferredHeight();
            Invalidate();
        }

        private int PreferredHeight()
        {
            return 5 + _titleFont.Height + 1 + _detailFont.Height + 5;
        }

        public override Size GetPreferredSize(Size proposedSize)
        {
            int w = proposedSize.Width > 50 ? proposedSize.Width : 400;
            return new Size(w, PreferredHeight());
        }

        protected override void OnFontChanged(EventArgs e)
        {
            base.OnFontChanged(e);
            Height = PreferredHeight();
            Invalidate();
        }

        private void GetColors(out Color bg, out Color stripe, out Color titleColor, out Color detailColor, out string glyph)
        {
            if (_kind == BannerKind.Patch)
            {
                bg = Color.FromArgb(238, 242, 255);
                stripe = Color.FromArgb(79, 70, 229);
                titleColor = Color.FromArgb(49, 46, 129);
                detailColor = Color.FromArgb(55, 48, 163);
                glyph = "+";
            }
            else if (_kind == BannerKind.NoWorld)
            {
                bg = Color.FromArgb(255, 247, 237);
                stripe = Color.FromArgb(234, 88, 12);
                titleColor = Color.FromArgb(154, 52, 18);
                detailColor = Color.FromArgb(124, 45, 18);
                glyph = "!";
            }
            else
            {
                bg = Color.FromArgb(241, 245, 249);
                stripe = Color.FromArgb(100, 116, 139);
                titleColor = Color.FromArgb(51, 65, 85);
                detailColor = Color.FromArgb(71, 85, 105);
                glyph = "i";
            }
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            Color bg, stripe, titleColor, detailColor; string glyph;
            GetColors(out bg, out stripe, out titleColor, out detailColor, out glyph);
            RectangleF r = new RectangleF(0.5f, 0.5f, ClientRectangle.Width - 1.5f, ClientRectangle.Height - 1.5f);
            if (r.Width <= 2f || r.Height <= 2f) return;
            using (GraphicsPath path = UiFonts.RoundedRect(r, 8f))
            {
                using (SolidBrush fill = new SolidBrush(bg))
                    g.FillPath(fill, path);
                using (Pen pen = new Pen(Color.FromArgb(60, stripe), 1f))
                    g.DrawPath(pen, path);
            }
            using (GraphicsPath bar = UiFonts.RoundedRect(new RectangleF(0.5f, 0.5f, 6f, r.Height), 3f))
            {
                using (SolidBrush fill = new SolidBrush(stripe))
                    g.FillPath(fill, bar);
            }
            int cy = ClientRectangle.Height / 2;
            using (SolidBrush circle = new SolidBrush(stripe))
                g.FillEllipse(circle, 16, cy - 9, 18, 18);
            g.SmoothingMode = SmoothingMode.Default;
            Rectangle glyphRect = new Rectangle(16, cy - 9, 18, 18);
            TextRenderer.DrawText(g, glyph, _glyphFont, glyphRect, Color.White,
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);

            int textX = 42;
            int textW = Math.Max(20, ClientRectangle.Width - textX - 10);
            TextRenderer.DrawText(g, _title, _titleFont, new Rectangle(textX, 4, textW, _titleFont.Height + 2), titleColor,
                TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
            TextRenderer.DrawText(g, _detail, _detailFont, new Rectangle(textX, 4 + _titleFont.Height + 1, textW, _detailFont.Height + 2),
                detailColor, TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                _titleFont.Dispose();
                _detailFont.Dispose();
                _glyphFont.Dispose();
            }
            base.Dispose(disposing);
        }
    }

    internal sealed class SlimProgressBar : Control
    {
        private double _value = 0.0;
        private ProgressState _state = ProgressState.Idle;

        public SlimProgressBar()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            Height = 12;
            Dock = DockStyle.Fill;
            TabStop = false;
            BackColor = Color.White;
        }

        public double Value
        {
            get { return _value; }
            set
            {
                double v = Math.Max(0.0, Math.Min(100.0, value));
                if (Math.Abs(v - _value) > 0.001) { _value = v; Invalidate(); }
            }
        }

        public ProgressState State
        {
            get { return _state; }
            set { if (_state != value) { _state = value; Invalidate(); } }
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            int h = Math.Min(ClientRectangle.Height, Math.Max(8, Font.Height > 0 ? 12 : 12));
            RectangleF track = new RectangleF(0.5f, (ClientRectangle.Height - h) / 2f + 0.5f, ClientRectangle.Width - 1.5f, h - 1f);
            if (track.Width <= 2f) return;
            using (GraphicsPath trackPath = UiFonts.RoundedRect(track, track.Height / 2f))
            {
                using (SolidBrush trackBrush = new SolidBrush(Color.FromArgb(226, 232, 240)))
                    g.FillPath(trackBrush, trackPath);
                Color fillColor;
                switch (_state)
                {
                    case ProgressState.Success: fillColor = Color.FromArgb(22, 163, 74); break;
                    case ProgressState.Error: fillColor = Color.FromArgb(220, 38, 38); break;
                    case ProgressState.Cancelled: fillColor = Color.FromArgb(217, 119, 6); break;
                    case ProgressState.Running: fillColor = Color.FromArgb(37, 99, 235); break;
                    default: fillColor = Color.FromArgb(59, 130, 246); break;
                }
                double pct = _value / 100.0;
                if (pct > 0.0)
                {
                    float w = (float)(track.Width * pct);
                    if (w < track.Height && _value > 0.0) w = track.Height;
                    RectangleF fill = new RectangleF(track.X, track.Y, Math.Min(track.Width, w), track.Height);
                    g.SetClip(trackPath, CombineMode.Intersect);
                    using (SolidBrush fillBrush = new SolidBrush(fillColor))
                        g.FillRectangle(fillBrush, fill);
                    if (_state == ProgressState.Running && pct < 0.999)
                    {
                        double t = (Environment.TickCount % 1400) / 1400.0;
                        float sw = Math.Max(36f, track.Width * 0.18f);
                        float sx = (float)(track.X - sw + (track.Width + sw) * t);
                        using (LinearGradientBrush shine = new LinearGradientBrush(
                            new RectangleF(sx, track.Y, sw, track.Height),
                            Color.FromArgb(0, 255, 255, 255), Color.FromArgb(90, 255, 255, 255), LinearGradientMode.Horizontal))
                        {
                            g.FillRectangle(shine, sx, track.Y, sw, track.Height);
                        }
                    }
                    g.ResetClip();
                }
                else if (_state == ProgressState.Running)
                {
                    // Indeterminate activity streak when no stage has finished yet.
                    double t = (Environment.TickCount % 1400) / 1400.0;
                    float sw = Math.Max(48f, track.Width * 0.22f);
                    float sx = (float)(track.X - sw + (track.Width + sw) * t);
                    g.SetClip(trackPath, CombineMode.Intersect);
                    using (LinearGradientBrush shine = new LinearGradientBrush(
                        new RectangleF(sx, track.Y, sw, track.Height),
                        Color.FromArgb(0, 37, 99, 235), Color.FromArgb(150, 37, 99, 235), LinearGradientMode.Horizontal))
                    {
                        g.FillRectangle(shine, sx, track.Y, sw, track.Height);
                    }
                    g.ResetClip();
                }
            }
            g.SmoothingMode = SmoothingMode.Default;
        }
    }

    internal sealed class StageListView : Control
    {
        private List<StageRow> _rows = new List<StageRow>();
        private Font _boldFont;
        private Font _smallFont;
        private string _placeholder = "Этапы не выбраны";
        private bool _checkMode = false;

        public StageListView()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            AutoSize = false;
            Dock = DockStyle.Fill;
            Margin = new Padding(0);
            BackColor = Color.White;
            TabStop = false;
            RebuildFonts();
            Height = PreferredHeight();
        }

        public bool CheckMode
        {
            get { return _checkMode; }
            set { if (_checkMode != value) { _checkMode = value; Invalidate(); } }
        }

        public string PlaceholderText
        {
            get { return _placeholder; }
            set { _placeholder = value ?? ""; Invalidate(); }
        }

        private void RebuildFonts()
        {
            if (_boldFont != null) _boldFont.Dispose();
            if (_smallFont != null) _smallFont.Dispose();
            _boldFont = new Font(Font, FontStyle.Bold);
            float small = Font.SizeInPoints - 1.25f;
            if (small < 7.0f) small = 7.0f;
            _smallFont = new Font(Font.FontFamily, small, FontStyle.Regular);
        }

        protected override void OnFontChanged(EventArgs e)
        {
            base.OnFontChanged(e);
            RebuildFonts();
            AdjustHeight();
        }

        private int HeaderHeight { get { return Math.Max(19, Font.Height + 5); } }
        private int RowHeight { get { return Math.Max(22, Font.Height + 6); } }

        private int PreferredHeight()
        {
            int count = _rows.Count > 0 ? _rows.Count : 1;
            return HeaderHeight + count * RowHeight + 6;
        }

        public void SetRows(List<StageRow> rows)
        {
            _rows = rows ?? new List<StageRow>();
            AdjustHeight();
            Invalidate();
        }

        public void AdjustHeight()
        {
            int h = PreferredHeight();
            if (Height != h) Height = h;
            Invalidate();
        }

        public override Size GetPreferredSize(Size proposedSize)
        {
            int w = proposedSize.Width > 50 ? proposedSize.Width : 600;
            return new Size(w, PreferredHeight());
        }

        public static string FormatElapsed(double seconds, bool shortForm)
        {
            if (seconds < 0.0) return "—";
            if (shortForm)
            {
                if (seconds >= 3600.0)
                {
                    int total = (int)Math.Round(seconds);
                    return string.Format("{0}:{1:00}:{2:00}", total / 3600, (total / 60) % 60, total % 60);
                }
                if (seconds >= 60.0)
                {
                    int total = (int)Math.Round(seconds);
                    return string.Format("{0}:{1:00}", total / 60, total % 60);
                }
                return seconds.ToString("0.0", CultureInfo.GetCultureInfo("ru-RU")) + " с";
            }
            int t = (int)Math.Floor(seconds);
            if (t >= 3600) return string.Format("{0}:{1:00}:{2:00}", t / 3600, (t / 60) % 60, t % 60);
            return string.Format("{0}:{1:00}", t / 60, t % 60);
        }

        private void GetStateStyle(StageState state, out Color color, out string text)
        {
            switch (state)
            {
                case StageState.Running: color = Color.FromArgb(37, 99, 235); text = "выполняется"; break;
                case StageState.Done: color = Color.FromArgb(21, 128, 61); text = _checkMode ? "проверено" : "готово"; break;
                case StageState.Skipped: color = Color.FromArgb(100, 116, 139); text = "пропущено"; break;
                case StageState.Failed: color = Color.FromArgb(185, 28, 28); text = "ошибка"; break;
                case StageState.Cancelled: color = Color.FromArgb(194, 65, 12); text = "отменено"; break;
                default: color = Color.FromArgb(100, 116, 139); text = "ожидает"; break;
            }
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.Clear(Color.White);
            int w = ClientRectangle.Width;
            int headerH = HeaderHeight;
            int rowH = RowHeight;
            int xTitle = 8;
            int xStatus = 12 + (int)(w * 0.34);
            int xProgress = 12 + (int)(w * 0.56);
            int timeW = 58;
            int xTimeRight = w - 8;

            TextRenderer.DrawText(g, "Этап", _smallFont, new Rectangle(xTitle, 0, xStatus - xTitle - 6, headerH),
                Color.FromArgb(100, 116, 139), TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
            TextRenderer.DrawText(g, "Состояние", _smallFont, new Rectangle(xStatus, 0, xProgress - xStatus - 6, headerH),
                Color.FromArgb(100, 116, 139), TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
            TextRenderer.DrawText(g, "Ход", _smallFont, new Rectangle(xProgress, 0, xTimeRight - timeW - xProgress, headerH),
                Color.FromArgb(100, 116, 139), TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
            TextRenderer.DrawText(g, "Время", _smallFont, new Rectangle(xTimeRight - timeW, 0, timeW, headerH),
                Color.FromArgb(100, 116, 139), TextFormatFlags.Right | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
            using (Pen sep = new Pen(Color.FromArgb(226, 232, 240)))
                g.DrawLine(sep, 4, headerH - 1, w - 4, headerH - 1);

            if (_rows.Count == 0)
            {
                TextRenderer.DrawText(g, _placeholder, Font, new Rectangle(8, headerH, w - 16, rowH),
                    Color.FromArgb(100, 116, 139), TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
                return;
            }

            DateTime now = DateTime.Now;
            for (int i = 0; i < _rows.Count; i++)
            {
                StageRow row = _rows[i];
                int y = headerH + i * rowH;
                if (i > 0)
                {
                    using (Pen sep = new Pen(Color.FromArgb(238, 242, 246)))
                        g.DrawLine(sep, 8, y, w - 8, y);
                }
                // Stage name: keyboard key in parentheses in muted colour after a short title.
                string title = row.Title;
                string keyText = "(" + row.Key + ")";
                int avail = xStatus - xTitle - 8;
                bool boldRow = row.State == StageState.Running || row.State == StageState.Failed;
                Font titleFont = boldRow ? _boldFont : Font;
                Size measured = TextRenderer.MeasureText(g, title, titleFont, new Size(4096, 4096),
                    TextFormatFlags.NoPadding | TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix);
                int titleW = measured.Width + 2;
                int titleRectW = Math.Min(avail, titleW);
                Rectangle titleRect = new Rectangle(xTitle, y, titleRectW, rowH);
                TextRenderer.DrawText(g, title, titleFont, titleRect,
                    Color.FromArgb(15, 23, 42), TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding | TextFormatFlags.EndEllipsis);
                int keyX = xTitle + titleW + 8;
                if (keyX + 12 < xStatus - 4 && titleW <= avail)
                {
                    TextRenderer.DrawText(g, keyText, _smallFont, new Rectangle(keyX, y, xStatus - keyX - 4, rowH),
                        Color.FromArgb(148, 163, 184), TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding);
                }

                Color stateColor; string stateText;
                GetStateStyle(row.State, out stateColor, out stateText);
                g.SmoothingMode = SmoothingMode.AntiAlias;
                using (SolidBrush dot = new SolidBrush(stateColor))
                    g.FillEllipse(dot, xStatus, y + rowH / 2 - 4, 8, 8);
                g.SmoothingMode = SmoothingMode.Default;
                TextRenderer.DrawText(g, stateText, boldRow ? _boldFont : Font,
                    new Rectangle(xStatus + 13, y, xProgress - xStatus - 16, rowH), stateColor,
                    TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);

                // Progress track, fill and optional moving streak.
                int barW = Math.Max(30, xTimeRight - timeW - xProgress - 40);
                float barH = 8f;
                RectangleF track = new RectangleF(xProgress, y + (rowH - barH) / 2f, barW, barH);
                g.SmoothingMode = SmoothingMode.AntiAlias;
                using (GraphicsPath trackPath = UiFonts.RoundedRect(track, barH / 2f))
                {
                    using (SolidBrush tb = new SolidBrush(Color.FromArgb(237, 242, 247)))
                        g.FillPath(tb, trackPath);
                    double pct = 0.0;
                    Color fillColor = Color.FromArgb(37, 99, 235);
                    bool drawFill = true;
                    switch (row.State)
                    {
                        case StageState.Done: pct = 1.0; fillColor = Color.FromArgb(34, 197, 94); break;
                        case StageState.Skipped: pct = 1.0; fillColor = Color.FromArgb(148, 163, 184); break;
                        case StageState.Failed:
                            pct = row.Fraction > 0.0 ? row.Fraction : 1.0;
                            fillColor = Color.FromArgb(239, 68, 68);
                            break;
                        case StageState.Cancelled:
                            pct = row.Fraction > 0.0 ? row.Fraction : 0.5;
                            fillColor = Color.FromArgb(245, 158, 11);
                            break;
                        case StageState.Running:
                            pct = row.Fraction > 0.0 ? Math.Max(0.0, Math.Min(1.0, row.Fraction)) : 0.0;
                            fillColor = Color.FromArgb(59, 130, 246);
                            break;
                        default:
                            drawFill = false;
                            break;
                    }
                    g.SetClip(trackPath, CombineMode.Intersect);
                    if (drawFill && pct > 0.0)
                    {
                        float fw = (float)(barW * pct);
                        if (fw < barH) fw = barH;
                        using (SolidBrush fb = new SolidBrush(fillColor))
                            g.FillRectangle(fb, track.X, track.Y, Math.Min(barW, fw), barH);
                    }
                    if (row.State == StageState.Running)
                    {
                        double t = (Environment.TickCount % 1300) / 1300.0;
                        float sw = Math.Max(28f, barW * 0.24f);
                        float sx = (float)(track.X - sw + (barW + sw) * t);
                        using (LinearGradientBrush shine = new LinearGradientBrush(
                            new RectangleF(sx, track.Y, sw, barH),
                            Color.FromArgb(0, 147, 197, 253), Color.FromArgb(190, 191, 219, 254), LinearGradientMode.Horizontal))
                        {
                            g.FillRectangle(shine, sx, track.Y, sw, barH);
                        }
                    }
                    g.ResetClip();
                }
                g.SmoothingMode = SmoothingMode.Default;

                string pctText = "";
                if (row.State == StageState.Done || row.State == StageState.Skipped) pctText = "100%";
                else if (row.State == StageState.Failed) pctText = row.Fraction > 0.0 ? ((int)Math.Round(row.Fraction * 100)) + "%" : "";
                else if (row.State == StageState.Running && row.Fraction > 0.0) pctText = ((int)Math.Round(row.Fraction * 100)) + "%";
                else if (row.State == StageState.Cancelled) pctText = "";
                if (pctText.Length > 0)
                {
                    TextRenderer.DrawText(g, pctText, _smallFont, new Rectangle(xProgress + barW + 5, y, 36, rowH),
                        row.State == StageState.Failed ? Color.FromArgb(185, 28, 28) : Color.FromArgb(100, 116, 139),
                        TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
                }

                string timeText = "";
                if (row.State == StageState.Running) timeText = FormatElapsed(row.ElapsedSeconds(now), true);
                else if (row.State == StageState.Done || row.State == StageState.Failed || row.State == StageState.Cancelled)
                {
                    if (row.State == StageState.Done && _checkMode) timeText = "—";
                    else if (row.Seconds >= 0.0) timeText = FormatElapsed(row.Seconds, true);
                }
                if (timeText.Length == 0) timeText = "—";
                TextRenderer.DrawText(g, timeText, _smallFont, new Rectangle(xTimeRight - timeW, y, timeW, rowH),
                    Color.FromArgb(100, 116, 139), TextFormatFlags.Right | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
            }
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                if (_boldFont != null) _boldFont.Dispose();
                if (_smallFont != null) _smallFont.Dispose();
            }
            base.Dispose(disposing);
        }
    }

    internal sealed class FlatButton : Button
    {
        private Color _normalBack, _normalFore, _normalBorder;
        private Color _hoverBack, _pressedBack;
        private Color _disabledBack, _disabledFore, _disabledBorder;

        private FlatButton()
        {
            FlatStyle = FlatStyle.Flat;
            UseVisualStyleBackColor = false;
            FlatAppearance.BorderSize = 1;
            Height = 34;
            Cursor = Cursors.Hand;
            TabStop = true;
        }

        public static FlatButton Primary(string text)
        {
            FlatButton b = new FlatButton();
            b.Text = text;
            b.Font = UiFonts.Semibold(9.5f, FontStyle.Regular);
            b._normalBack = Color.FromArgb(29, 78, 216);
            b._normalFore = Color.White;
            b._normalBorder = Color.FromArgb(29, 78, 216);
            b._hoverBack = Color.FromArgb(30, 64, 175);
            b._pressedBack = Color.FromArgb(30, 58, 138);
            b._disabledBack = Color.FromArgb(226, 232, 240);
            b._disabledFore = Color.FromArgb(148, 163, 184);
            b._disabledBorder = Color.FromArgb(226, 232, 240);
            b.ApplyColors();
            return b;
        }

        public static FlatButton Secondary(string text)
        {
            FlatButton b = new FlatButton();
            b.Text = text;
            b.Font = new Font("Segoe UI", 9.5f, FontStyle.Regular);
            b._normalBack = Color.White;
            b._normalFore = Color.FromArgb(15, 23, 42);
            b._normalBorder = Color.FromArgb(203, 213, 225);
            b._hoverBack = Color.FromArgb(241, 245, 249);
            b._pressedBack = Color.FromArgb(226, 232, 240);
            b._disabledBack = Color.FromArgb(248, 250, 252);
            b._disabledFore = Color.FromArgb(148, 163, 184);
            b._disabledBorder = Color.FromArgb(226, 232, 240);
            b.ApplyColors();
            return b;
        }

        public static FlatButton Cancel(string text)
        {
            FlatButton b = new FlatButton();
            b.Text = text;
            b.Font = new Font("Segoe UI", 9.5f, FontStyle.Regular);
            b._normalBack = Color.White;
            b._normalFore = Color.FromArgb(185, 28, 28);
            b._normalBorder = Color.FromArgb(252, 165, 165);
            b._hoverBack = Color.FromArgb(254, 242, 242);
            b._pressedBack = Color.FromArgb(254, 226, 226);
            b._disabledBack = Color.FromArgb(248, 250, 252);
            b._disabledFore = Color.FromArgb(148, 163, 184);
            b._disabledBorder = Color.FromArgb(226, 232, 240);
            b.ApplyColors();
            return b;
        }

        private void ApplyColors()
        {
            if (Enabled)
            {
                BackColor = _normalBack;
                ForeColor = _normalFore;
                FlatAppearance.BorderColor = _normalBorder;
                FlatAppearance.MouseOverBackColor = _hoverBack;
                FlatAppearance.MouseDownBackColor = _pressedBack;
            }
            else
            {
                BackColor = _disabledBack;
                ForeColor = _disabledFore;
                FlatAppearance.BorderColor = _disabledBorder;
                FlatAppearance.MouseOverBackColor = _disabledBack;
                FlatAppearance.MouseDownBackColor = _disabledBack;
            }
            Invalidate();
        }

        protected override void OnEnabledChanged(EventArgs e)
        {
            base.OnEnabledChanged(e);
            ApplyColors();
        }
    }
}
