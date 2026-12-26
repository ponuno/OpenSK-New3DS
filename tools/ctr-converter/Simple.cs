// OpenSK 3DS — compact portable shell for scripts/portable93.py.
// Compiled by csc.exe from .NET Framework 4.x together with build-simple.ps1.
// Settings are not saved: the program writes nothing to the registry or user profile.
//
// Screenshot mode (the window does not launch the converter):
//   OpenSK.exe --screenshot <file.png> [--demo running|done|error|cancelled|idle]

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("OpenSK 3DS — Portable Converter")]
[assembly: AssemblyDescription("Portable shell for scripts/portable93.py (OpenSK 3DS)")]
[assembly: AssemblyProduct("OpenSK 3DS Portable Converter")]
[assembly: AssemblyCompany("OpenSK")]
[assembly: AssemblyVersion("1.0.0.0")]
[assembly: AssemblyFileVersion("1.0.0.0")]

namespace OpenSkPortable
{
    internal static class Program
    {
        [StructLayout(LayoutKind.Sequential)]
        private struct RECT
        {
            public int Left;
            public int Top;
            public int Right;
            public int Bottom;
        }

        [DllImport("user32.dll")]
        private static extern bool GetWindowRect(IntPtr hWnd, out RECT rect);

        [DllImport("user32.dll")]
        private static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint flags);

        [STAThread]
        private static int Main(string[] args)
        {
            bool screenshot = false;
            string screenshotPath = null;
            string demo = "running";
            for (int i = 0; i < args.Length; i++)
            {
                string a = args[i];
                if (a == "--screenshot" && i + 1 < args.Length) { screenshot = true; screenshotPath = args[++i]; }
                else if (a == "--demo" && i + 1 < args.Length) { demo = args[++i]; }
            }

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);

            if (screenshot && !string.IsNullOrEmpty(screenshotPath))
            {
                string full = null;
                try
                {
                    full = Path.GetFullPath(screenshotPath);
                    string dir = Path.GetDirectoryName(full);
                    if (!string.IsNullOrEmpty(dir) && !Directory.Exists(dir)) Directory.CreateDirectory(dir);
                    using (PortableForm form = new PortableForm())
                    {
                        form.ApplyDemo(demo);
                        form.TopMost = true;
                        form.Show();
                        form.Activate();
                        Pump(350);
                        form.Refresh();
                        Pump(250);
                        using (Bitmap bmp = CaptureWindow(form))
                        {
                            bmp.Save(full, ImageFormat.Png);
                        }
                        form.TopMost = false;
                    }
                    return 0;
                }
                catch (Exception ex)
                {
                    try
                    {
                        if (full == null) full = Path.GetFullPath(screenshotPath);
                        File.WriteAllText(full + ".error.txt", ex.ToString(), Encoding.UTF8);
                    }
                    catch (Exception) { }
                    return 1;
                }
            }

            Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
            Application.ThreadException += delegate(object sender, ThreadExceptionEventArgs e)
            {
                try
                {
                    MessageBox.Show("Unexpected program error:\n" + e.Exception.Message,
                        "OpenSK 3DS — Portable Converter", MessageBoxButtons.OK, MessageBoxIcon.Error);
                }
                catch (Exception) { }
            };
            try
            {
                Application.Run(new PortableForm());
                return 0;
            }
            catch (Exception ex)
            {
                try
                {
                    MessageBox.Show("Could not start the program:\n" + ex.Message,
                        "OpenSK 3DS — Portable Converter", MessageBoxButtons.OK, MessageBoxIcon.Error);
                }
                catch (Exception) { }
                return 1;
            }
        }

        private static void Pump(int milliseconds)
        {
            int start = Environment.TickCount;
            while (unchecked(Environment.TickCount - start) < milliseconds)
            {
                Application.DoEvents();
                Thread.Sleep(15);
            }
            Application.DoEvents();
        }

        private static bool LooksBlank(Bitmap bmp)
        {
            int stepX = Math.Max(1, bmp.Width / 24);
            int stepY = Math.Max(1, bmp.Height / 24);
            for (int y = stepY / 2; y < bmp.Height; y += stepY)
            {
                for (int x = stepX / 2; x < bmp.Width; x += stepX)
                {
                    Color c = bmp.GetPixel(x, y);
                    if (c.A > 16 && (c.R > 12 || c.G > 12 || c.B > 12)) return false;
                }
            }
            return true;
        }

        private static Bitmap CaptureWindow(PortableForm form)
        {
            IntPtr hwnd = form.Handle;
            RECT r;
            if (!GetWindowRect(hwnd, out r)) throw new InvalidOperationException("GetWindowRect failed");
            int w = Math.Max(1, r.Right - r.Left);
            int h = Math.Max(1, r.Bottom - r.Top);
            Bitmap bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb);
            bool ok = false;
            using (Graphics g = Graphics.FromImage(bmp))
            {
                IntPtr hdc = g.GetHdc();
                try { ok = PrintWindow(hwnd, hdc, 2); }
                finally { g.ReleaseHdc(hdc); }
            }
            if (!ok || LooksBlank(bmp))
            {
                using (Graphics g = Graphics.FromImage(bmp))
                    g.CopyFromScreen(r.Left, r.Top, 0, 0, new Size(w, h));
            }
            return bmp;
        }
    }

    /// <summary>Shared interface sizes, colors and fonts (scale is derived from system DPI).</summary>
    internal static class Ui
    {
        public static readonly float Scale;
        public static readonly Color Page = Color.FromArgb(241, 245, 249);
        public static readonly Color Ink = Color.FromArgb(15, 23, 42);
        public static readonly Color LabelInk = Color.FromArgb(51, 65, 85);
        public static readonly Color Muted = Color.FromArgb(100, 116, 139);
        public static readonly Color Faint = Color.FromArgb(148, 163, 184);
        public static readonly Color Border = Color.FromArgb(203, 213, 225);
        public static readonly Color Blue = Color.FromArgb(37, 99, 235);
        public static readonly Color BlueDark = Color.FromArgb(29, 78, 216);
        public static readonly Color Green = Color.FromArgb(22, 163, 74);
        public static readonly Color GreenText = Color.FromArgb(21, 128, 61);
        public static readonly Color Red = Color.FromArgb(185, 28, 28);
        public static readonly Color RedBright = Color.FromArgb(220, 38, 38);
        public static readonly Color Orange = Color.FromArgb(194, 65, 12);
        public static readonly Color Amber = Color.FromArgb(180, 83, 9);

        static Ui()
        {
            float s = 1f;
            try
            {
                using (Graphics g = Graphics.FromHwnd(IntPtr.Zero)) s = g.DpiX / 96f;
            }
            catch (Exception) { }
            if (s < 1f) s = 1f;
            if (s > 3f) s = 3f;
            Scale = s;
        }

        public static int S(float px)
        {
            return (int)Math.Round(px * Scale);
        }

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

        public static GraphicsPath RoundedRect(RectangleF rect, float radius)
        {
            GraphicsPath path = new GraphicsPath();
            float d = radius * 2f;
            if (d <= 0f || rect.Width <= 0f || rect.Height <= 0f)
            {
                path.AddRectangle(rect);
                return path;
            }
            if (d > rect.Width) d = rect.Width;
            if (d > rect.Height) d = rect.Height;
            path.AddArc(rect.X, rect.Y, d, d, 180f, 90f);
            path.AddArc(rect.Right - d, rect.Y, d, d, 270f, 90f);
            path.AddArc(rect.Right - d, rect.Bottom - d, d, d, 0f, 90f);
            path.AddArc(rect.X, rect.Bottom - d, d, d, 90f, 90f);
            path.CloseFigure();
            return path;
        }

        public static int Tick
        {
            get { return unchecked(Environment.TickCount & 0x7FFFFFFF); }
        }
    }

    /// <summary>Finds Skyrim LE (2011) in Steam libraries. Special Edition is deliberately not searched.</summary>
    internal static class SkyrimLocator
    {
        private static readonly Regex RxVdfPath = new Regex("\"path\"[ \\t]+\"((?:[^\"\\\\]|\\\\.)*)\"", RegexOptions.IgnoreCase | RegexOptions.Compiled);
        private static readonly Regex RxVdfLegacy = new Regex("\"\\d+\"[ \\t]+\"((?:[^\"\\\\]|\\\\.)*)\"", RegexOptions.Compiled);

        public static string FindDataFolder()
        {
            List<string> roots = new List<string>();
            AddRoot(roots, ReadRegistry(Registry.CurrentUser, @"Software\Valve\Steam", "SteamPath"));
            AddRoot(roots, ReadRegistry(Registry.CurrentUser, @"Software\WOW6432Node\Valve\Steam", "SteamPath"));
            AddRoot(roots, ReadRegistry(Registry.LocalMachine, @"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath"));
            AddRoot(roots, ReadRegistry(Registry.LocalMachine, @"SOFTWARE\Valve\Steam", "InstallPath"));
            string steamExe = ReadRegistry(Registry.CurrentUser, @"Software\Valve\Steam", "SteamExe");
            if (!string.IsNullOrEmpty(steamExe))
            {
                try { AddRoot(roots, Path.GetDirectoryName(NormalizeDir(steamExe))); }
                catch (Exception) { }
            }
            AddRoot(roots, @"C:\Program Files (x86)\Steam");
            AddRoot(roots, @"C:\Program Files\Steam");

            for (int i = 0; i < roots.Count; i++)
            {
                List<string> libraries = new List<string>();
                libraries.Add(roots[i]);
                foreach (string lib in ReadLibraryFolders(roots[i]))
                {
                    if (!ContainsPath(libraries, lib)) libraries.Add(lib);
                }
                for (int j = 0; j < libraries.Count; j++)
                {
                    string found = ProbeSteamLibrary(libraries[j]);
                    if (found != null) return found;
                }
            }

            string bethesda = ReadRegistry(Registry.LocalMachine, @"SOFTWARE\WOW6432Node\Bethesda Softworks\Skyrim", "Installed Path");
            if (string.IsNullOrEmpty(bethesda))
                bethesda = ReadRegistry(Registry.LocalMachine, @"SOFTWARE\Bethesda Softworks\Skyrim", "Installed Path");
            return ProbeInstallFolder(bethesda);
        }

        /// <summary>Checks a Steam library root and common nested Skyrim LE paths.</summary>
        internal static string ProbeSteamLibrary(string libraryRoot)
        {
            string root = NormalizeDir(libraryRoot);
            if (root.Length == 0 || !Directory.Exists(root)) return null;
            string[] candidates = new string[]
            {
                Path.Combine(root, "steamapps", "common", "Skyrim", "Data"),
                Path.Combine(root, "common", "Skyrim", "Data"),
                Path.Combine(root, "Skyrim", "Data"),
                Path.Combine(root, "Data"),
                root
            };
            for (int i = 0; i < candidates.Length; i++)
            {
                if (File.Exists(Path.Combine(candidates[i], "Skyrim.esm"))) return candidates[i];
            }
            string skyrimRoot = Path.Combine(root, "steamapps", "common", "Skyrim");
            if (File.Exists(Path.Combine(skyrimRoot, "Skyrim.esm"))) return skyrimRoot;
            return null;
        }

        internal static string ProbeInstallFolder(string installPath)
        {
            string root = NormalizeDir(installPath);
            if (root.Length == 0 || !Directory.Exists(root)) return null;
            string data = Path.Combine(root, "Data");
            if (File.Exists(Path.Combine(data, "Skyrim.esm"))) return data;
            if (File.Exists(Path.Combine(root, "Skyrim.esm"))) return root;
            return null;
        }

        internal static List<string> ReadLibraryFolders(string steamRoot)
        {
            List<string> result = new List<string>();
            try
            {
                string vdf = Path.Combine(steamRoot, "steamapps", "libraryfolders.vdf");
                if (!File.Exists(vdf)) return result;
                string text = File.ReadAllText(vdf, Encoding.UTF8);
                foreach (Match m in RxVdfPath.Matches(text)) AddLibrary(result, m.Groups[1].Value);
                foreach (Match m in RxVdfLegacy.Matches(text)) AddLibrary(result, m.Groups[1].Value);
            }
            catch (Exception) { }
            return result;
        }

        private static void AddLibrary(List<string> list, string raw)
        {
            string lib = NormalizeDir(raw.Replace("\\\\", "\\").Replace("\\\"", "\""));
            if (lib.Length == 0 || !Directory.Exists(lib)) return;
            if (!ContainsPath(list, lib)) list.Add(lib);
        }

        private static bool ContainsPath(List<string> list, string path)
        {
            for (int i = 0; i < list.Count; i++)
            {
                if (string.Equals(list[i].TrimEnd('\\', '/'), path.TrimEnd('\\', '/'), StringComparison.OrdinalIgnoreCase))
                    return true;
            }
            return false;
        }

        private static void AddRoot(List<string> roots, string raw)
        {
            string root = NormalizeDir(raw);
            if (root.Length == 0) return;
            if (root.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
            {
                try { root = NormalizeDir(Path.GetDirectoryName(root)); }
                catch (Exception) { return; }
            }
            if (root.Length == 0 || !Directory.Exists(root)) return;
            if (!ContainsPath(roots, root)) roots.Add(root);
        }

        internal static string NormalizeDir(string raw)
        {
            if (string.IsNullOrEmpty(raw)) return "";
            string s = raw.Trim().Trim('"').Trim();
            if (s.Length == 0) return "";
            try { s = Environment.ExpandEnvironmentVariables(s); }
            catch (Exception) { }
            s = s.Replace('/', '\\');
            try
            {
                string full = Path.GetFullPath(s);
                string pathRoot = Path.GetPathRoot(full);
                if (!string.Equals(full, pathRoot, StringComparison.OrdinalIgnoreCase))
                    full = full.TrimEnd('\\', '/');
                return full;
            }
            catch (Exception) { return ""; }
        }

        private static string ReadRegistry(RegistryKey root, string subKey, string name)
        {
            try
            {
                using (RegistryKey key = root.OpenSubKey(subKey))
                {
                    if (key == null) return null;
                    object value = key.GetValue(name);
                    if (value == null) return null;
                    string s = Convert.ToString(value, CultureInfo.InvariantCulture);
                    return string.IsNullOrEmpty(s) ? null : s.Trim();
                }
            }
            catch (Exception) { return null; }
        }
    }

    internal enum NoticeKind
    {
        Info,
        Success,
        Warning,
        Error
    }

    internal enum BarState
    {
        Idle,
        Running,
        Success,
        Error,
        Cancelled
    }

    internal enum ButtonKind
    {
        Primary,
        Secondary,
        Cancel,
        Ghost
    }

    internal sealed class HeaderPanel : Control
    {
        private readonly Font _titleFont;
        private readonly Font _subtitleFont;
        private readonly Font _badgeFont;
        private readonly string _subtitle;

        public HeaderPanel(string subtitle)
        {
            _subtitle = subtitle ?? "";
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer |
                     ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            TabStop = false;
            _titleFont = Ui.Semibold(14f, FontStyle.Regular);
            _subtitleFont = new Font("Segoe UI", 8.25f, FontStyle.Regular);
            _badgeFont = Ui.Semibold(8.25f, FontStyle.Regular);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            int w = ClientSize.Width;
            int h = ClientSize.Height;
            if (w <= 0 || h <= 0) return;

            using (LinearGradientBrush bg = new LinearGradientBrush(
                new Rectangle(0, 0, w, h), Color.FromArgb(17, 32, 60), Color.FromArgb(31, 58, 96), LinearGradientMode.Horizontal))
            {
                g.FillRectangle(bg, 0, 0, w, h);
            }
            g.SmoothingMode = SmoothingMode.AntiAlias;
            using (SolidBrush soft1 = new SolidBrush(Color.FromArgb(18, 56, 189, 248)))
                g.FillEllipse(soft1, w - Ui.S(112), -Ui.S(82), Ui.S(224), Ui.S(224));
            using (SolidBrush soft2 = new SolidBrush(Color.FromArgb(12, 125, 211, 252)))
                g.FillEllipse(soft2, w - Ui.S(248), Ui.S(20), Ui.S(124), Ui.S(124));
            using (SolidBrush accent = new SolidBrush(Color.FromArgb(56, 189, 248)))
                g.FillRectangle(accent, 0, 0, Ui.S(5), h);

            // Original mark: a small handheld with two screens.
            RectangleF logo = new RectangleF(Ui.S(19.5f), Ui.S(12.5f), Ui.S(33f), Ui.S(33f));
            using (GraphicsPath logoPath = Ui.RoundedRect(logo, Ui.S(9f)))
            {
                using (SolidBrush fill = new SolidBrush(Color.FromArgb(28, 255, 255, 255)))
                    g.FillPath(fill, logoPath);
                using (Pen pen = new Pen(Color.FromArgb(78, 125, 211, 252), 1f))
                    g.DrawPath(pen, logoPath);
            }
            float lx = Ui.S(25f), ly = Ui.S(18f), sw = Ui.S(22f), sh = Ui.S(6.2f), sr = Ui.S(2.4f);
            using (GraphicsPath s1 = Ui.RoundedRect(new RectangleF(lx, ly, sw, sh), sr))
            using (SolidBrush fill = new SolidBrush(Color.FromArgb(245, 255, 255, 255)))
                g.FillPath(fill, s1);
            using (GraphicsPath s2 = Ui.RoundedRect(new RectangleF(lx, ly + Ui.S(8.4f), sw, sh), sr))
            using (SolidBrush fill = new SolidBrush(Color.FromArgb(56, 189, 248)))
                g.FillPath(fill, s2);
            using (SolidBrush dots = new SolidBrush(Color.FromArgb(215, 255, 255, 255)))
            {
                g.FillEllipse(dots, lx + Ui.S(1f), ly + Ui.S(18.2f), Ui.S(4.2f), Ui.S(4.2f));
                g.FillEllipse(dots, lx + Ui.S(8f), ly + Ui.S(18.2f), Ui.S(4.2f), Ui.S(4.2f));
            }

            Rectangle badge = new Rectangle(w - Ui.S(18f) - Ui.S(88f), (h - Ui.S(25f)) / 2, Ui.S(88f), Ui.S(25f));
            using (GraphicsPath pill = Ui.RoundedRect(new RectangleF(badge.X + 0.5f, badge.Y + 0.5f, badge.Width - 1f, badge.Height - 1f), badge.Height / 2f))
            {
                using (SolidBrush fill = new SolidBrush(Color.FromArgb(30, 56, 189, 248)))
                    g.FillPath(fill, pill);
                using (Pen pen = new Pen(Color.FromArgb(96, 125, 211, 252), 1f))
                    g.DrawPath(pen, pill);
            }

            g.SmoothingMode = SmoothingMode.Default;
            int textX = Ui.S(64f);
            int textW = Math.Max(Ui.S(120f), badge.Left - textX - Ui.S(10f));
            TextRenderer.DrawText(g, "OpenSK 3DS — Skyrim Converter", _titleFont,
                new Rectangle(textX, Ui.S(6f), textW, Ui.S(27f)), Color.White,
                TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis |
                TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine);
            TextRenderer.DrawText(g, _subtitle, _subtitleFont,
                new Rectangle(textX + 1, Ui.S(31f), textW, Ui.S(19f)), Color.FromArgb(190, 216, 240),
                TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis |
                TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine);
            TextRenderer.DrawText(g, "New 3DS", _badgeFont, badge, Color.FromArgb(224, 242, 254),
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine);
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
        public CardPanel()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer |
                     ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            BackColor = Color.White;
            TabStop = false;
        }

        protected override void OnPaintBackground(PaintEventArgs e)
        {
            e.Graphics.Clear(Ui.Page);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            int w = ClientSize.Width;
            int h = ClientSize.Height;
            if (w < 4 || h < 4) return;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            RectangleF r = new RectangleF(0.5f, 0.5f, w - 1f, h - 1f);
            using (GraphicsPath path = Ui.RoundedRect(r, Ui.S(10f)))
            {
                using (SolidBrush fill = new SolidBrush(Color.White))
                    g.FillPath(fill, path);
                using (Pen pen = new Pen(Color.FromArgb(219, 226, 236), 1f))
                    g.DrawPath(pen, path);
            }
            g.SmoothingMode = SmoothingMode.Default;
        }
    }

    internal sealed class InputBox : Control
    {
        private const int EM_SETCUEBANNER = 0x1501;

        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern IntPtr SendMessage(IntPtr hWnd, int msg, IntPtr wParam, string lParam);

        private readonly TextBox _box;
        private readonly string _cue;
        private bool _hover;
        private bool _focused;

        public event EventHandler ValueChanged;

        public InputBox(string cue, Font font)
        {
            _cue = cue ?? "";
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer |
                     ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            BackColor = Color.White;
            TabStop = false;
            Cursor = Cursors.IBeam;

            _box = new TextBox();
            _box.BorderStyle = BorderStyle.None;
            _box.BackColor = Color.White;
            _box.ForeColor = Ui.Ink;
            _box.Font = font;
            _box.AutoSize = false;
            _box.TabStop = true;
            _box.HandleCreated += delegate
            {
                try { SendMessage(_box.Handle, EM_SETCUEBANNER, new IntPtr(1), _cue); }
                catch (Exception) { }
            };
            _box.TextChanged += delegate
            {
                EventHandler handler = ValueChanged;
                if (handler != null) handler(this, EventArgs.Empty);
            };
            _box.Enter += delegate { _focused = true; Invalidate(); };
            _box.Leave += delegate { _focused = false; _hover = false; Invalidate(); };
            _box.MouseEnter += delegate { _hover = true; Invalidate(); };
            _box.MouseLeave += delegate { _hover = false; Invalidate(); };
            Controls.Add(_box);
        }

        public string Value
        {
            get { return _box.Text; }
            set { _box.Text = value ?? ""; }
        }

        public bool ReadOnly
        {
            get { return _box.ReadOnly; }
            set
            {
                _box.ReadOnly = value;
                _box.BackColor = Color.White;
                Invalidate();
            }
        }

        public int InputTabIndex
        {
            get { return _box.TabIndex; }
            set { _box.TabIndex = value; }
        }

        public void FocusInput(bool selectAll)
        {
            _box.Focus();
            if (selectAll) _box.SelectAll();
            else
            {
                _box.SelectionStart = _box.TextLength;
                _box.SelectionLength = 0;
            }
        }

        protected override void OnLayout(LayoutEventArgs e)
        {
            base.OnLayout(e);
            int h = _box.PreferredHeight;
            int top = Math.Max(0, (ClientSize.Height - h) / 2);
            _box.SetBounds(Ui.S(10f), top, Math.Max(Ui.S(20f), ClientSize.Width - Ui.S(20f)), h);
        }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e);
            _box.Focus();
        }

        protected override void OnPaintBackground(PaintEventArgs e)
        {
            e.Graphics.Clear(Color.White);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            int w = ClientSize.Width;
            int h = ClientSize.Height;
            if (w < 6 || h < 6) return;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            if (_focused)
            {
                RectangleF r = new RectangleF(0.8f, 0.8f, w - 1.6f, h - 1.6f);
                using (GraphicsPath path = Ui.RoundedRect(r, Ui.S(7f)))
                using (Pen pen = new Pen(Ui.Blue, 1.6f))
                    g.DrawPath(pen, path);
            }
            else
            {
                RectangleF r = new RectangleF(0.5f, 0.5f, w - 1f, h - 1f);
                Color border = _hover ? Color.FromArgb(148, 163, 184) : Ui.Border;
                using (GraphicsPath path = Ui.RoundedRect(r, Ui.S(7f)))
                using (Pen pen = new Pen(border, 1f))
                    g.DrawPath(pen, path);
            }
            g.SmoothingMode = SmoothingMode.Default;
        }
    }

    internal sealed class UiButton : Button
    {
        private readonly ButtonKind _kind;
        private Color _surface = Color.White;
        private bool _hover;
        private bool _pressed;

        public UiButton(ButtonKind kind, string text)
        {
            _kind = kind;
            Text = text ?? "";
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint |
                     ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
            FlatStyle = FlatStyle.Flat;
            FlatAppearance.BorderSize = 0;
            UseVisualStyleBackColor = false;
            TabStop = true;
            Cursor = Cursors.Hand;
            Font = Ui.Semibold(9.5f, FontStyle.Regular);
            BackColor = _surface;
        }

        public Color SurfaceColor
        {
            get { return _surface; }
            set
            {
                _surface = value;
                BackColor = value;
                Invalidate();
            }
        }

        private void GetColors(out Color back, out Color border, out Color fore)
        {
            Color transparent = Color.FromArgb(0, 0, 0, 0);
            if (_kind == ButtonKind.Primary)
            {
                if (!Enabled) { back = Color.FromArgb(226, 232, 240); border = Color.FromArgb(226, 232, 240); fore = Color.FromArgb(148, 163, 184); }
                else if (_pressed) { back = Color.FromArgb(30, 64, 175); border = Color.FromArgb(30, 64, 175); fore = Color.White; }
                else if (_hover) { back = Color.FromArgb(29, 78, 216); border = Color.FromArgb(29, 78, 216); fore = Color.White; }
                else { back = Color.FromArgb(37, 99, 235); border = Color.FromArgb(29, 78, 216); fore = Color.White; }
            }
            else if (_kind == ButtonKind.Secondary)
            {
                if (!Enabled) { back = Color.FromArgb(248, 250, 252); border = Color.FromArgb(226, 232, 240); fore = Color.FromArgb(148, 163, 184); }
                else if (_pressed) { back = Color.FromArgb(226, 232, 240); border = Color.FromArgb(148, 163, 184); fore = Ui.Ink; }
                else if (_hover) { back = Color.FromArgb(248, 250, 252); border = Color.FromArgb(148, 163, 184); fore = Ui.Ink; }
                else { back = Color.White; border = Ui.Border; fore = Color.FromArgb(30, 41, 59); }
            }
            else if (_kind == ButtonKind.Cancel)
            {
                if (!Enabled) { back = Color.FromArgb(248, 250, 252); border = Color.FromArgb(226, 232, 240); fore = Color.FromArgb(148, 163, 184); }
                else if (_pressed) { back = Color.FromArgb(254, 226, 226); border = Color.FromArgb(248, 113, 113); fore = Color.FromArgb(153, 27, 27); }
                else if (_hover) { back = Color.FromArgb(254, 242, 242); border = Color.FromArgb(248, 113, 113); fore = Ui.Red; }
                else { back = Color.White; border = Color.FromArgb(252, 165, 165); fore = Ui.Red; }
            }
            else
            {
                if (!Enabled) { back = _surface; border = transparent; fore = Color.FromArgb(148, 163, 184); }
                else if (_pressed) { back = Color.FromArgb(226, 232, 240); border = transparent; fore = Ui.Ink; }
                else if (_hover) { back = Color.FromArgb(226, 232, 240); border = transparent; fore = Ui.Ink; }
                else { back = _surface; border = transparent; fore = Color.FromArgb(71, 85, 105); }
            }
        }

        protected override void OnPaintBackground(PaintEventArgs e)
        {
            e.Graphics.Clear(_surface);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            // ButtonBase may mark the control opaque and skip OnPaintBackground, so always
            // clear the surface here to keep the rounded corners free of stale black pixels.
            g.Clear(_surface);
            int w = ClientSize.Width;
            int h = ClientSize.Height;
            Color back, border, fore;
            GetColors(out back, out border, out fore);
            g.SmoothingMode = SmoothingMode.AntiAlias;
            RectangleF r = new RectangleF(0.5f, 0.5f, Math.Max(1f, w - 1f), Math.Max(1f, h - 1f));
            using (GraphicsPath path = Ui.RoundedRect(r, Ui.S(8f)))
            {
                using (SolidBrush fill = new SolidBrush(back))
                    g.FillPath(fill, path);
                if (border.A > 0)
                {
                    using (Pen pen = new Pen(border, 1f))
                        g.DrawPath(pen, path);
                }
            }
            g.SmoothingMode = SmoothingMode.Default;
            TextRenderer.DrawText(g, Text, Font, new Rectangle(0, 0, w, h), fore,
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter |
                TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
            if (Focused && ShowFocusCues)
            {
                Color dot = (_kind == ButtonKind.Primary && Enabled) ? Color.FromArgb(210, 255, 255, 255) : Color.FromArgb(130, 71, 85, 105);
                using (Pen focus = new Pen(dot, 1f))
                {
                    focus.DashStyle = DashStyle.Dot;
                    g.DrawRectangle(focus, Ui.S(5f), Ui.S(5f), Math.Max(1, w - Ui.S(10f) - 1), Math.Max(1, h - Ui.S(10f) - 1));
                }
            }
        }

        protected override void OnEnabledChanged(EventArgs e)
        {
            base.OnEnabledChanged(e);
            if (!Enabled) { _hover = false; _pressed = false; }
            Cursor = Enabled ? Cursors.Hand : Cursors.Default;
            Invalidate();
        }

        protected override void OnMouseEnter(EventArgs e)
        {
            base.OnMouseEnter(e);
            _hover = true;
            Invalidate();
        }

        protected override void OnMouseLeave(EventArgs e)
        {
            base.OnMouseLeave(e);
            _hover = false;
            _pressed = false;
            Invalidate();
        }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e);
            if (e.Button == MouseButtons.Left) { _pressed = true; Invalidate(); }
        }

        protected override void OnMouseUp(MouseEventArgs e)
        {
            base.OnMouseUp(e);
            if (_pressed) { _pressed = false; Invalidate(); }
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            base.OnKeyDown(e);
            if (e.KeyCode == Keys.Space || e.KeyCode == Keys.Enter)
            {
                if (!_pressed) { _pressed = true; Invalidate(); }
            }
        }

        protected override void OnKeyUp(KeyEventArgs e)
        {
            base.OnKeyUp(e);
            if (e.KeyCode == Keys.Space || e.KeyCode == Keys.Enter)
            {
                if (_pressed) { _pressed = false; Invalidate(); }
            }
        }
    }

    internal sealed class NoticePanel : Control
    {
        private NoticeKind _kind = NoticeKind.Info;
        private string _text = "";

        public NoticePanel()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer |
                     ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            BackColor = Color.White;
            TabStop = false;
        }

        public void SetNotice(NoticeKind kind, string text)
        {
            _kind = kind;
            _text = text ?? "";
            Invalidate();
        }

        private void GetColors(out Color back, out Color border, out Color accent, out Color fore)
        {
            if (_kind == NoticeKind.Success)
            {
                back = Color.FromArgb(240, 253, 244); border = Color.FromArgb(187, 247, 208);
                accent = Ui.Green; fore = Color.FromArgb(22, 101, 52);
            }
            else if (_kind == NoticeKind.Warning)
            {
                back = Color.FromArgb(255, 251, 235); border = Color.FromArgb(253, 230, 138);
                accent = Color.FromArgb(217, 119, 6); fore = Color.FromArgb(146, 64, 14);
            }
            else if (_kind == NoticeKind.Error)
            {
                back = Color.FromArgb(254, 242, 242); border = Color.FromArgb(254, 202, 202);
                accent = Ui.RedBright; fore = Ui.Red;
            }
            else
            {
                back = Color.FromArgb(248, 250, 252); border = Color.FromArgb(226, 232, 240);
                accent = Color.FromArgb(100, 116, 139); fore = Color.FromArgb(71, 85, 105);
            }
        }

        protected override void OnPaintBackground(PaintEventArgs e)
        {
            e.Graphics.Clear(BackColor);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            int w = ClientSize.Width;
            int h = ClientSize.Height;
            if (w < 8 || h < 8) return;
            Color back, border, accent, fore;
            GetColors(out back, out border, out accent, out fore);
            g.SmoothingMode = SmoothingMode.AntiAlias;
            RectangleF r = new RectangleF(0.5f, 0.5f, w - 1f, h - 1f);
            using (GraphicsPath path = Ui.RoundedRect(r, Ui.S(7f)))
            {
                using (SolidBrush fill = new SolidBrush(back))
                    g.FillPath(fill, path);
                using (Pen pen = new Pen(border, 1f))
                    g.DrawPath(pen, path);
            }

            float d = Ui.S(16f);
            float cx = Ui.S(10f) + d / 2f;
            float cy = h / 2f;
            using (SolidBrush circle = new SolidBrush(accent))
                g.FillEllipse(circle, cx - d / 2f, cy - d / 2f, d, d);
            using (Pen glyph = new Pen(Color.White, Ui.S(1.6f)))
            {
                glyph.StartCap = LineCap.Round;
                glyph.EndCap = LineCap.Round;
                if (_kind == NoticeKind.Success)
                {
                    g.DrawLines(glyph, new PointF[]
                    {
                        new PointF(cx - Ui.S(3.4f), cy + Ui.S(0.2f)),
                        new PointF(cx - Ui.S(0.9f), cy + Ui.S(2.7f)),
                        new PointF(cx + Ui.S(3.8f), cy - Ui.S(2.5f))
                    });
                }
                else if (_kind == NoticeKind.Info)
                {
                    float dot = Ui.S(1.3f);
                    using (SolidBrush white = new SolidBrush(Color.White))
                        g.FillEllipse(white, cx - dot / 2f, cy - Ui.S(3.8f) - dot / 2f, dot, dot);
                    g.DrawLine(glyph, cx, cy - Ui.S(0.6f), cx, cy + Ui.S(3.5f));
                }
                else
                {
                    float dot = Ui.S(1.4f);
                    g.DrawLine(glyph, cx, cy - Ui.S(3.6f), cx, cy + Ui.S(0.2f));
                    using (SolidBrush white = new SolidBrush(Color.White))
                        g.FillEllipse(white, cx - dot / 2f, cy + Ui.S(2.4f) - dot / 2f, dot, dot);
                }
            }
            g.SmoothingMode = SmoothingMode.Default;

            int textX = Ui.S(33f);
            Rectangle textRect = new Rectangle(textX, 0, Math.Max(10, w - textX - Ui.S(10f)), h);
            TextRenderer.DrawText(g, _text, Font, textRect, fore,
                TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis |
                TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine);
        }
    }

    internal sealed class SlimBar : Control
    {
        private double _value;
        private BarState _state = BarState.Idle;

        public SlimBar()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer |
                     ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            BackColor = Color.White;
            TabStop = false;
        }

        public double Value
        {
            get { return _value; }
            set
            {
                double v = Math.Max(0.0, Math.Min(1.0, value));
                if (Math.Abs(v - _value) > 0.0005) { _value = v; Invalidate(); }
            }
        }

        public BarState State
        {
            get { return _state; }
            set { if (_state != value) { _state = value; Invalidate(); } }
        }

        public void Tick()
        {
            if (_state == BarState.Running) Invalidate();
        }

        protected override void OnPaintBackground(PaintEventArgs e)
        {
            e.Graphics.Clear(BackColor);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            int w = ClientSize.Width;
            int h = ClientSize.Height;
            if (w < 8 || h < 4) return;
            float barH = Math.Min(h - 1f, Ui.S(10f));
            float top = (h - barH) / 2f;
            RectangleF track = new RectangleF(0.5f, top + 0.5f, w - 1.5f, barH - 1f);
            if (track.Width < 4f || track.Height < 2f) return;

            Color trackColor, fillColor;
            switch (_state)
            {
                case BarState.Success: trackColor = Color.FromArgb(187, 247, 208); fillColor = Color.FromArgb(22, 163, 74); break;
                case BarState.Error: trackColor = Color.FromArgb(254, 226, 226); fillColor = Color.FromArgb(220, 38, 38); break;
                case BarState.Cancelled: trackColor = Color.FromArgb(253, 230, 138); fillColor = Color.FromArgb(217, 119, 6); break;
                default: trackColor = Color.FromArgb(226, 232, 240); fillColor = Color.FromArgb(37, 99, 235); break;
            }

            g.SmoothingMode = SmoothingMode.AntiAlias;
            using (GraphicsPath trackPath = Ui.RoundedRect(track, track.Height / 2f))
            {
                using (SolidBrush tb = new SolidBrush(trackColor))
                    g.FillPath(tb, trackPath);

                double phase = (Ui.Tick % 1500) / 1500.0;
                if (_value > 0.0)
                {
                    double pct = _value;
                    float fillW = (float)(track.Width * pct);
                    if (fillW < track.Height && pct > 0.0) fillW = track.Height;
                    if (pct >= 0.999) fillW = track.Width;
                    RectangleF fillRect = new RectangleF(track.X, track.Y, Math.Min(track.Width, fillW), track.Height);
                    g.SetClip(trackPath, CombineMode.Intersect);
                    using (SolidBrush fb = new SolidBrush(fillColor))
                        g.FillRectangle(fb, fillRect);
                    if (_state == BarState.Running && pct < 0.999)
                    {
                        float sw = Math.Max(Ui.S(46f), track.Width * 0.22f);
                        float sx = (float)(track.X - sw + (fillRect.Width + sw) * phase);
                        g.SetClip(fillRect, CombineMode.Intersect);
                        using (LinearGradientBrush sheen = new LinearGradientBrush(
                            new RectangleF(sx, track.Y, sw, track.Height),
                            Color.FromArgb(0, 255, 255, 255), Color.FromArgb(110, 255, 255, 255), LinearGradientMode.Horizontal))
                        {
                            g.FillRectangle(sheen, sx, track.Y, sw, track.Height);
                        }
                    }
                    g.ResetClip();
                }
                else if (_state == BarState.Running)
                {
                    float sw = Math.Max(Ui.S(76f), track.Width * 0.30f);
                    float sx = (float)(track.X - sw + (track.Width + sw) * phase);
                    g.SetClip(trackPath, CombineMode.Intersect);
                    using (LinearGradientBrush streak = new LinearGradientBrush(
                        new RectangleF(sx, track.Y, sw, track.Height),
                        Color.FromArgb(0, 37, 99, 235), Color.FromArgb(178, 37, 99, 235), LinearGradientMode.Horizontal))
                    {
                        g.FillRectangle(streak, sx, track.Y, sw, track.Height);
                    }
                    g.ResetClip();
                }
            }
            g.SmoothingMode = SmoothingMode.Default;
        }
    }

    internal sealed class LogPanel : Panel
    {
        public LogPanel()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer |
                     ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            BackColor = Ui.Page;
            Padding = new Padding(Ui.S(1f));
        }

        protected override void OnPaintBackground(PaintEventArgs e)
        {
            e.Graphics.Clear(Ui.Page);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            int w = ClientSize.Width;
            int h = ClientSize.Height;
            if (w < 4 || h < 4) return;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            RectangleF r = new RectangleF(0.5f, 0.5f, w - 1f, h - 1f);
            using (GraphicsPath path = Ui.RoundedRect(r, Ui.S(8f)))
            {
                using (SolidBrush fill = new SolidBrush(Color.FromArgb(15, 23, 42)))
                    g.FillPath(fill, path);
                using (Pen pen = new Pen(Color.FromArgb(51, 65, 85), 1f))
                    g.DrawPath(pen, path);
            }
            g.SmoothingMode = SmoothingMode.Default;
        }
    }

    internal sealed partial class PortableForm : Form
    {
        private const string AppTitle = "OpenSK 3DS — Skyrim Converter";
        private const string InfoDefault = "Choose Changed only to reuse verified stages or resume after cancellation.";

        private static readonly Regex RxStage = new Regex(@"^\s*\[(\d+)/(\d+)\]\s*(.*?)\s*$", RegexOptions.Compiled);
        private static readonly Regex RxShaLine = new Regex(@"^[0-9a-fA-F]{64}\s+\S", RegexOptions.Compiled);

        private static readonly Dictionary<string, string> StageNames = CreateStageNames();

        private static readonly Color LogBg = Color.FromArgb(15, 23, 42);
        private static readonly Color LogTextColor = Color.FromArgb(226, 232, 240);
        private static readonly Color LogMuted = Color.FromArgb(148, 163, 184);
        private static readonly Color LogBlue = Color.FromArgb(147, 197, 253);
        private static readonly Color LogGreen = Color.FromArgb(134, 239, 172);
        private static readonly Color LogRed = Color.FromArgb(252, 165, 165);
        private static readonly Color LogOrange = Color.FromArgb(253, 186, 116);
        private static readonly Color LogExport = Color.FromArgb(167, 243, 208);

        private enum UiState
        {
            Idle,
            Running,
            Cancelling,
            Success,
            Failed,
            Cancelled
        }

        private sealed class OutputLine
        {
            public string Text;
            public bool IsError;
            public OutputLine(string text, bool isError) { Text = text; IsError = isError; }
        }

        private readonly string _exeDir;
        private bool _demoMode;
        private bool _ready;
        private bool _inLayout;
        private bool _logVisible;
        private string _autoData = "";

        private UiState _state = UiState.Idle;
        private Process _process;
        private volatile bool _collect;
        private readonly object _queueLock = new object();
        private readonly Queue<OutputLine> _lines = new Queue<OutputLine>();
        private bool _cancelRequested;
        private DateTime _runStart = DateTime.MinValue;
        private string _runOutputDir = "";
        private int _stageIndex;
        private int _stageTotal;
        private double _fraction;
        private string _lastStderr = "";
        private string _lastStdoutError = "";
        private string _lastStageName = "";

        private Font _fontLabel, _fontField, _fontStatus, _fontSmall, _fontNotice, _fontBtn, _fontBtnSmall, _fontGhost, _fontLog, _fontLogBold;

        private HeaderPanel _header;
        private CardPanel _card;
        private Label _lblData, _lblDataNote, _lblOutput, _lblOutputNote, _lblAuto, _statusLabel, _elapsedLabel;
        private Panel _sep;
        private InputBox _dataInput, _outputInput;
        private UiButton _btnBrowseData, _btnBrowseOutput, _btnConvert, _btnCancel, _btnLog;
        private SlimBar _bar;
        private NoticePanel _notice;
        private LogPanel _logHost;
        private RichTextBox _log;
        private ContextMenuStrip _logMenu;
        private ToolTip _tips;
        private System.Windows.Forms.Timer _timer;

        public PortableForm()
        {
            _exeDir = Path.GetDirectoryName(Path.GetFullPath(Application.ExecutablePath));
            if (_exeDir == null) _exeDir = "";

            AutoScaleMode = AutoScaleMode.None;
            DoubleBuffered = true;
            Text = AppTitle;
            Font = new Font("Segoe UI", 9f, FontStyle.Regular);
            BackColor = Ui.Page;
            ForeColor = Ui.Ink;
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            MinimizeBox = true;
            ShowInTaskbar = true;
            KeyPreview = true;
            try
            {
                Icon icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
                if (icon != null) Icon = icon;
            }
            catch (Exception) { }

            _tips = new ToolTip();
            _tips.AutoPopDelay = 20000;
            _tips.InitialDelay = 350;
            _tips.ReshowDelay = 100;
            _tips.ShowAlways = true;

            CreateFonts();
            CreateControls();
            CreateOptions();

            try { _autoData = SkyrimLocator.FindDataFolder(); }
            catch (Exception) { _autoData = ""; }
            if (_autoData == null) _autoData = "";
            _dataInput.Value = _autoData;
            _outputInput.Value = Path.Combine(_exeDir, "output");

            HookEvents();
            BuildLogMenu();

            _timer = new System.Windows.Forms.Timer();
            _timer.Interval = 100;
            _timer.Tick += OnTimerTick;
            _timer.Start();

            _ready = true;
            ResetUiIdle();
            UpdateDataHint();
            UpdateControls();
            LayoutAll();

            AppendLog("OpenSK 3DS — portable converter", LogBlue, true);
            AppendLog(InfoDefault, LogMuted, false);
            AppendLog("Skyrim files are only read. Click \"Convert\" to start.", LogTextColor, false);
        }

        private static Dictionary<string, string> CreateStageNames()
        {
            Dictionary<string, string> d = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            d["core"] = "Core";
            d["motion"] = "Motion and animations";
            d["actors"] = "Characters";
            d["effects"] = "Effects";
            d["world"] = "World and interiors";
            d["light95"] = "Baking world shading";
            d["skin95"] = "Character detail levels";
            d["fx95"] = "Particle texture atlas";
            d["audio"] = "Sounds, music and soundscape";
            d["voices"] = "Dialogue audio";
            d["maps"] = "Maps";
            d["ui"] = "Interface, menus, HUD and bottom-screen art";
            d["package"] = "Export";
            // Fallback names from the older converter.
            d["title"] = "Title screen";
            d["textures"] = "Textures";
            d["meshes"] = "Models";
            d["sounds"] = "Sound";
            d["music"] = "Music";
            d["scripts"] = "Scripts";
            d["strings"] = "Strings";
            d["fonts"] = "Fonts";
            d["videos"] = "Video";
            d["records"] = "Records";
            d["animations"] = "Animations";
            d["export"] = "Export";
            return d;
        }

        private void CreateFonts()
        {
            _fontLabel = Ui.Semibold(9.25f, FontStyle.Regular);
            _fontField = new Font("Segoe UI", 9.5f, FontStyle.Regular);
            _fontStatus = Ui.Semibold(10f, FontStyle.Regular);
            _fontSmall = new Font("Segoe UI", 8.25f, FontStyle.Regular);
            _fontNotice = new Font("Segoe UI", 8.5f, FontStyle.Regular);
            _fontBtn = Ui.Semibold(9.5f, FontStyle.Regular);
            _fontBtnSmall = new Font("Segoe UI", 9f, FontStyle.Regular);
            _fontGhost = Ui.Semibold(9.25f, FontStyle.Regular);
            _fontLog = new Font("Consolas", 8.75f, FontStyle.Regular);
            _fontLogBold = new Font(_fontLog, FontStyle.Bold);
        }

        private static Label MakeLabel(string text, Font font, Color color, ContentAlignment align)
        {
            Label l = new Label();
            l.Text = text;
            l.AutoSize = false;
            l.BackColor = Color.White;
            l.ForeColor = color;
            l.Font = font;
            l.TextAlign = align;
            l.UseMnemonic = false;
            l.TabStop = false;
            return l;
        }

        private void CreateControls()
        {
            _header = new HeaderPanel("Portable Windows converter  ·  Skyrim LE (2011)");
            _card = new CardPanel();

            _lblData = MakeLabel("Skyrim LE Data folder", _fontLabel, Ui.LabelInk, ContentAlignment.MiddleLeft);
            _lblDataNote = MakeLabel("contains Skyrim.esm", _fontSmall, Ui.Muted, ContentAlignment.MiddleRight);
            _lblOutput = MakeLabel("Output folder", _fontLabel, Ui.LabelInk, ContentAlignment.MiddleLeft);
            _lblOutputNote = MakeLabel("OpenSK58 is created inside", _fontSmall, Ui.Muted, ContentAlignment.MiddleRight);
            _lblAuto = MakeLabel("", _fontSmall, Ui.Muted, ContentAlignment.MiddleLeft);
            _lblAuto.AutoEllipsis = true;
            _statusLabel = MakeLabel("Ready to convert", _fontStatus, Ui.Ink, ContentAlignment.MiddleLeft);
            _statusLabel.AutoEllipsis = true;
            _elapsedLabel = MakeLabel("", _fontSmall, Ui.Muted, ContentAlignment.MiddleRight);
            _elapsedLabel.AutoEllipsis = true;
            _sep = new Panel();
            _sep.BackColor = Color.FromArgb(226, 232, 240);
            _sep.TabStop = false;

            _dataInput = new InputBox("Select the Skyrim (2011) Data folder", _fontField);
            _outputInput = new InputBox("Separate folder for OpenSK58", _fontField);
            _dataInput.InputTabIndex = 0;
            _outputInput.InputTabIndex = 2;

            _btnBrowseData = new UiButton(ButtonKind.Secondary, "Browse…");
            _btnBrowseData.Font = _fontBtnSmall;
            _btnBrowseData.SurfaceColor = Color.White;
            _btnBrowseData.TabIndex = 1;
            _btnBrowseOutput = new UiButton(ButtonKind.Secondary, "Browse…");
            _btnBrowseOutput.Font = _fontBtnSmall;
            _btnBrowseOutput.SurfaceColor = Color.White;
            _btnBrowseOutput.TabIndex = 3;

            _bar = new SlimBar();
            _notice = new NoticePanel();
            _notice.Font = _fontNotice;
            _notice.BackColor = Color.White;

            _card.Controls.Add(_lblData);
            _card.Controls.Add(_lblDataNote);
            _card.Controls.Add(_dataInput);
            _card.Controls.Add(_btnBrowseData);
            _card.Controls.Add(_lblAuto);
            _card.Controls.Add(_lblOutput);
            _card.Controls.Add(_lblOutputNote);
            _card.Controls.Add(_outputInput);
            _card.Controls.Add(_btnBrowseOutput);
            _card.Controls.Add(_sep);
            _card.Controls.Add(_statusLabel);
            _card.Controls.Add(_elapsedLabel);
            _card.Controls.Add(_bar);
            _card.Controls.Add(_notice);

            _logHost = new LogPanel();
            _logHost.Visible = false;
            _log = new RichTextBox();
            _log.Dock = DockStyle.Fill;
            _log.BorderStyle = BorderStyle.None;
            _log.BackColor = LogBg;
            _log.ForeColor = LogTextColor;
            _log.Font = _fontLog;
            _log.ReadOnly = true;
            _log.DetectUrls = false;
            _log.WordWrap = true;
            _log.ScrollBars = RichTextBoxScrollBars.Vertical;
            _log.HideSelection = false;
            _log.ShortcutsEnabled = true;
            _log.TabStop = false;
            _logHost.Controls.Add(_log);

            _btnLog = new UiButton(ButtonKind.Ghost, "Log ▾");
            _btnLog.Font = _fontGhost;
            _btnLog.SurfaceColor = Ui.Page;

            _btnCancel = new UiButton(ButtonKind.Cancel, "Cancel");
            _btnCancel.Font = _fontBtn;
            _btnCancel.SurfaceColor = Ui.Page;

            _btnConvert = new UiButton(ButtonKind.Primary, "Convert");
            _btnConvert.Font = _fontBtn;
            _btnConvert.SurfaceColor = Ui.Page;

            _card.TabIndex = 0;
            _logHost.TabIndex = 1;
            _btnLog.TabIndex = 2;
            _btnConvert.TabIndex = 3;
            _btnCancel.TabIndex = 4;

            Controls.Add(_card);
            Controls.Add(_header);
            Controls.Add(_logHost);
            Controls.Add(_btnLog);
            Controls.Add(_btnCancel);
            Controls.Add(_btnConvert);

            AcceptButton = _btnConvert;
            CancelButton = _btnCancel;

            _tips.SetToolTip(_dataInput, "Skyrim LE (2011) Data folder containing Skyrim.esm.\nYou can also select the Skyrim root folder — the Data subfolder will be detected automatically.");
            _tips.SetToolTip(_btnBrowseData, "Select the Skyrim LE Data folder");
            _tips.SetToolTip(_outputInput, "Separate output folder. OpenSK58, conversion.log and OpenSK58.sha256 will be created inside.");
            _tips.SetToolTip(_btnBrowseOutput, "Select a separate output folder");
            _tips.SetToolTip(_btnConvert, "Start conversion (Enter)");
            _tips.SetToolTip(_btnCancel, "Stop conversion (Esc)");
            _tips.SetToolTip(_btnLog, "Show or hide the detailed log");
            _tips.SetToolTip(_statusLabel, "Progress");
        }

        private void HookEvents()
        {
            _dataInput.ValueChanged += OnFieldChanged;
            _outputInput.ValueChanged += OnFieldChanged;
            _btnBrowseData.Click += delegate { BrowseData(); };
            _btnBrowseOutput.Click += delegate { BrowseOutput(); };
            _btnConvert.Click += delegate { OnConvertClicked(); };
            _btnCancel.Click += delegate { OnCancelClicked(); };
            _btnLog.Click += delegate { SetLogVisible(!_logVisible); };
            _log.Resize += delegate { UpdateLogRegion(); };
        }

        private void BuildLogMenu()
        {
            _logMenu = new ContextMenuStrip();
            _logMenu.Items.Add("Copy", null, delegate
            {
                try { if (_log.SelectionLength > 0) _log.Copy(); }
                catch (Exception) { }
            });
            _logMenu.Items.Add("Select All", null, delegate { _log.SelectAll(); });
            _logMenu.Items.Add("Copy Entire Log", null, delegate
            {
                try { Clipboard.SetText(_log.Text); }
                catch (Exception) { }
            });
            _logMenu.Items.Add(new ToolStripSeparator());
            _logMenu.Items.Add("Clear Log", null, delegate { _log.Clear(); });
            _log.ContextMenuStrip = _logMenu;
        }

        protected override void OnShown(EventArgs e)
        {
            base.OnShown(e);
            if (_demoMode)
            {
                ActiveControl = null;
                Invalidate(true);
            }
            else
            {
                _dataInput.FocusInput(false);
            }
        }

        protected override void OnResize(EventArgs e)
        {
            base.OnResize(e);
            if (_ready) LayoutAll();
        }

        private void LayoutAll()
        {
            if (_inLayout || !_ready) return;
            _inLayout = true;
            try
            {
                int W = Ui.S(660f);
                int padX = Ui.S(16f);
                _header.SetBounds(0, 0, W, Ui.S(58f));

                int cardX = padX;
                int cardW = W - padX * 2;
                int cardY = Ui.S(58f) + Ui.S(12f);
                // Children of the card use card-local coordinates.
                int x = Ui.S(18f);
                int innerW = cardW - Ui.S(36f);
                int y = Ui.S(14f);
                int labelH = Ui.S(20f);
                int rowH = Ui.S(32f);
                int browseW = Ui.S(96f);
                int gap = Ui.S(8f);
                int labelSplit = innerW * 55 / 100;

                _lblData.SetBounds(x, y, labelSplit, labelH);
                _lblDataNote.SetBounds(x + labelSplit, y, innerW - labelSplit, labelH);
                y += labelH + Ui.S(3f);
                _dataInput.SetBounds(x, y, innerW - browseW - gap, rowH);
                _btnBrowseData.SetBounds(x + innerW - browseW, y, browseW, rowH);
                y += rowH + Ui.S(3f);
                _lblAuto.SetBounds(x + Ui.S(2f), y, innerW - Ui.S(4f), Ui.S(17f));
                y += Ui.S(17f) + Ui.S(11f);

                _lblOutput.SetBounds(x, y, labelSplit, labelH);
                _lblOutputNote.SetBounds(x + labelSplit, y, innerW - labelSplit, labelH);
                y += labelH + Ui.S(3f);
                _outputInput.SetBounds(x, y, innerW - browseW - gap, rowH);
                _btnBrowseOutput.SetBounds(x + innerW - browseW, y, browseW, rowH);
                y += rowH + Ui.S(11f);

                y = LayoutOptions(x, y, innerW, gap);
                _sep.SetBounds(x, y, innerW, 1);
                y += 1 + Ui.S(12f);

                int statusH = Ui.S(22f);
                int elapsedW = Ui.S(104f);
                _statusLabel.SetBounds(x, y, innerW - elapsedW - Ui.S(4f), statusH);
                _elapsedLabel.SetBounds(x + innerW - elapsedW, y, elapsedW, statusH);
                y += statusH + Ui.S(6f);

                _bar.SetBounds(x, y, innerW, Ui.S(10f));
                y += Ui.S(10f) + Ui.S(10f);

                int noticeH = Ui.S(34f);
                _notice.SetBounds(x, y, innerW, noticeH);
                y += noticeH + Ui.S(14f);

                int cardH = y;
                _card.SetBounds(cardX, cardY, cardW, cardH);

                int blockTop = cardY + cardH + Ui.S(12f);
                int btnH = Ui.S(36f);
                if (_logVisible)
                {
                    int logH = Math.Max(Ui.S(65), Math.Min(Ui.S(160), Screen.FromControl(this).WorkingArea.Height - blockTop - Ui.S(115)));
                    _logHost.SetBounds(cardX, blockTop, cardW, logH);
                    blockTop += logH + Ui.S(12f);
                    _logHost.Visible = true;
                }

                _btnLog.SetBounds(cardX, blockTop, Ui.S(118f), btnH);
                _verify.SetBounds(cardX + Ui.S(123), blockTop, Ui.S(161), btnH);
                int cancelW = Ui.S(116f);
                int convertW = Ui.S(172f);
                _btnCancel.SetBounds(W - padX - cancelW, blockTop, cancelW, btnH);
                _btnConvert.SetBounds(W - padX - cancelW - Ui.S(8f) - convertW, blockTop, convertW, btnH);

                int clientH = blockTop + btnH + Ui.S(12f);
                if (ClientSize.Height != clientH || ClientSize.Width != Ui.S(660f))
                    ClientSize = new Size(Ui.S(660f), clientH);
                UpdateLogRegion();
            }
            finally { _inLayout = false; }
        }

        private void UpdateLogRegion()
        {
            if (_log == null || _log.Width <= 0 || _log.Height <= 0) return;
            Region old = _log.Region;
            using (GraphicsPath path = Ui.RoundedRect(new RectangleF(0f, 0f, _log.Width, _log.Height), Ui.S(7f)))
                _log.Region = new Region(path);
            if (old != null) old.Dispose();
        }

        private void SetLogVisible(bool visible)
        {
            if (_logVisible == visible)
            {
                if (visible && _log != null && _log.Visible)
                {
                    _log.SelectionStart = _log.TextLength;
                    _log.ScrollToCaret();
                }
                return;
            }
            _logVisible = visible;
            _logHost.Visible = visible;
            _btnLog.Text = visible ? "Log ▴" : "Log ▾";
            LayoutAll();
            if (visible)
            {
                _log.SelectionStart = _log.TextLength;
                _log.ScrollToCaret();
            }
        }

        private void AppendLog(string line, Color color, bool bold)
        {
            if (line == null) line = "";
            if (_log.TextLength > 240000)
            {
                _log.SelectionStart = 0;
                _log.SelectionLength = 60000;
                _log.SelectedText = "";
            }
            _log.SelectionStart = _log.TextLength;
            _log.SelectionLength = 0;
            _log.SelectionColor = color;
            _log.SelectionFont = bold ? _fontLogBold : _fontLog;
            _log.AppendText((_log.TextLength > 0 ? "\n" : "") + line);
            _log.SelectionColor = LogTextColor;
            _log.SelectionFont = _fontLog;
        }

        // ------------------------------------------------------------------ helpers / state

        private static string NormalizeInput(string text)
        {
            if (text == null) return "";
            string s = text.Trim();
            if (s.Length >= 2 && s[0] == '"' && s[s.Length - 1] == '"')
                s = s.Substring(1, s.Length - 2).Trim();
            return s;
        }

        private static string TrimFullPath(string fullPath)
        {
            try
            {
                string root = Path.GetPathRoot(fullPath);
                if (!string.Equals(fullPath, root, StringComparison.OrdinalIgnoreCase))
                    return fullPath.TrimEnd('\\', '/');
                return fullPath;
            }
            catch (Exception) { return fullPath; }
        }

        private static bool SamePath(string a, string b)
        {
            if (string.IsNullOrEmpty(a) || string.IsNullOrEmpty(b)) return false;
            return string.Equals(a.TrimEnd('\\', '/'), b.TrimEnd('\\', '/'), StringComparison.OrdinalIgnoreCase);
        }

        private static bool IsDriveRoot(string fullPath)
        {
            try
            {
                string root = Path.GetPathRoot(fullPath);
                if (string.IsNullOrEmpty(root)) return false;
                return string.Equals(fullPath.TrimEnd('\\', '/'), root.TrimEnd('\\', '/'), StringComparison.OrdinalIgnoreCase);
            }
            catch (Exception) { return false; }
        }

        private static bool IsSameOrInside(string childFull, string parentFull)
        {
            try
            {
                string c = Path.GetFullPath(childFull).TrimEnd('\\', '/');
                string p = Path.GetFullPath(parentFull).TrimEnd('\\', '/');
                if (string.Equals(c, p, StringComparison.OrdinalIgnoreCase)) return true;
                return c.StartsWith(p + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase);
            }
            catch (Exception) { return false; }
        }

        /// <summary>Returns the Data folder (containing Skyrim.esm) or null with an error message.</summary>
        private static string ResolveData(string rawInput, out string gameRoot, out string error)
        {
            gameRoot = null;
            error = null;
            string raw = NormalizeInput(rawInput);
            if (raw.Length == 0) { error = "Specify the Skyrim LE (2011) Data folder."; return null; }
            string full;
            try { full = Path.GetFullPath(raw); }
            catch (Exception) { error = "Invalid Data folder path."; return null; }
            if (!Directory.Exists(full)) { error = "Data folder not found."; return null; }

            string fullTrim = TrimFullPath(full);
            string nested = Path.Combine(fullTrim, "Data");
            if (File.Exists(Path.Combine(nested, "Skyrim.esm")))
            {
                gameRoot = fullTrim;
                return TrimFullPath(nested);
            }
            if (File.Exists(Path.Combine(fullTrim, "Skyrim.esm")))
            {
                gameRoot = fullTrim;
                if (string.Equals(Path.GetFileName(fullTrim), "Data", StringComparison.OrdinalIgnoreCase))
                {
                    string parent = Path.GetDirectoryName(fullTrim);
                    if (!string.IsNullOrEmpty(parent) && !IsDriveRoot(parent)) gameRoot = parent;
                }
                return fullTrim;
            }
            error = "No Skyrim.esm in this folder. Select the Skyrim LE (2011) Data folder.";
            return null;
        }

        private static void ValidateOutput(string rawInput, string dataDir, string gameRoot, out string outputDir, out string error)
        {
            outputDir = null;
            error = null;
            string raw = NormalizeInput(rawInput);
            if (raw.Length == 0) { error = "Specify a separate output folder."; return; }
            string full;
            try { full = Path.GetFullPath(raw); }
            catch (Exception) { error = "Invalid output folder path."; return; }
            string dir = TrimFullPath(full);
            if (File.Exists(dir)) { error = "There is a file at this path. Choose a folder for the output."; return; }
            if (IsDriveRoot(full)) { error = "The drive root cannot be used — choose a separate output folder."; return; }
            string name = Path.GetFileName(dir);
            if (string.Equals(name, "OpenSK", StringComparison.OrdinalIgnoreCase) ||
                string.Equals(name, "OpenSK58", StringComparison.OrdinalIgnoreCase))
            {
                error = "The folder name OpenSK or OpenSK58 is not allowed — choose another folder.";
                return;
            }
            if (IsSameOrInside(dir, dataDir))
            {
                error = "The output folder must not be inside the Skyrim Data folder.";
                return;
            }
            if (!string.IsNullOrEmpty(gameRoot) && IsSameOrInside(dir, gameRoot))
            {
                error = "The output folder must not be inside the Skyrim folder.";
                return;
            }
            outputDir = dir;
        }

        private bool IsBusy
        {
            get { return _state == UiState.Running || _state == UiState.Cancelling; }
        }

        private void ShowNotice(NoticeKind kind, string text)
        {
            _notice.SetNotice(kind, text ?? "");
            _tips.SetToolTip(_notice, text ?? "");
        }

        private void ResetUiIdle()
        {
            _state = UiState.Idle;
            _cancelRequested = false;
            _runStart = DateTime.MinValue;
            _runOutputDir = "";
            _stageIndex = 0;
            _stageTotal = 0;
            _fraction = 0.0;
            _lastStderr = "";
            _lastStdoutError = "";
            _lastStageName = "";
            _statusLabel.Text = "Ready to convert";
            _statusLabel.ForeColor = Ui.Ink;
            _elapsedLabel.Text = "";
            _bar.State = BarState.Idle;
            _bar.Value = 0.0;
            ShowNotice(NoticeKind.Info, InfoDefault);
        }

        private string DisplayStage(string name)
        {
            if (string.IsNullOrEmpty(name)) return "";
            string trimmed = name.Trim();
            string ru;
            if (StageNames.TryGetValue(trimmed, out ru)) return ru;
            int cut = trimmed.IndexOfAny(new char[] { ' ', ':', '-', '(', ',' });
            if (cut > 0)
            {
                string key = trimmed.Substring(0, cut);
                if (StageNames.TryGetValue(key, out ru)) return ru + trimmed.Substring(key.Length);
            }
            return trimmed;
        }

        private string FormatStageStatus(int index, int total, string name)
        {
            string label = DisplayStage(name);
            if (label.Length == 0) return string.Format("Stage {0} of {1}", index, total);
            return string.Format("Stage {0} of {1}: {2}", index, total, label);
        }

        private static string FormatElapsed(TimeSpan t)
        {
            if (t < TimeSpan.Zero) t = TimeSpan.Zero;
            int totalMinutes = (int)t.TotalMinutes;
            if (totalMinutes >= 60)
                return string.Format(CultureInfo.InvariantCulture, "{0}:{1:00}:{2:00}", totalMinutes / 60, totalMinutes % 60, t.Seconds);
            return string.Format(CultureInfo.InvariantCulture, "{0}:{1:00}", totalMinutes, t.Seconds);
        }

        private void UpdateDataHint()
        {
            string current = NormalizeInput(_dataInput.Value);
            if (_autoData.Length > 0)
            {
                bool same = false;
                if (current.Length > 0)
                {
                    string root, err;
                    string resolved = ResolveData(current, out root, out err);
                    same = resolved != null ? SamePath(resolved, _autoData) : SamePath(current, _autoData);
                }
                if (current.Length == 0)
                {
                    _lblAuto.Text = "Skyrim LE found in Steam: " + _autoData;
                    _lblAuto.ForeColor = Ui.GreenText;
                    _tips.SetToolTip(_lblAuto, "Path found automatically: " + _autoData);
                }
                else if (same)
                {
                    _lblAuto.Text = "Skyrim LE found in Steam: " + _autoData;
                    _lblAuto.ForeColor = Ui.GreenText;
                    _tips.SetToolTip(_lblAuto, "Path found automatically: " + _autoData);
                }
                else
                {
                    _lblAuto.Text = "Data folder set manually";
                    _lblAuto.ForeColor = Ui.Muted;
                    _tips.SetToolTip(_lblAuto, "Found automatically in Steam: " + _autoData);
                }
            }
            else
            {
                string root, err;
                string resolved = current.Length > 0 ? ResolveData(current, out root, out err) : null;
                if (resolved != null)
                {
                    _lblAuto.Text = "Data folder selected manually";
                    _lblAuto.ForeColor = Ui.Muted;
                    _tips.SetToolTip(_lblAuto, resolved);
                }
                else
                {
                    _lblAuto.Text = "Skyrim LE not found in Steam — select the Data folder manually";
                    _lblAuto.ForeColor = Ui.Amber;
                    _tips.SetToolTip(_lblAuto, "Requires the Skyrim (2011) Data folder containing Skyrim.esm. Special Edition is not supported.");
                }
            }
        }

        private void UpdateControls()
        {
            bool busy = IsBusy;
            _dataInput.ReadOnly = busy;
            _outputInput.ReadOnly = busy;
            _btnBrowseData.Enabled = !busy;
            _btnBrowseOutput.Enabled = !busy;
            _btnConvert.Enabled = !busy;
            _btnConvert.Text = busy ? (_verifying ? "Verifying…" : "Converting…") : "Convert";
            EnableOptions(busy);
            _btnCancel.Enabled = _state == UiState.Running;
            _btnLog.Enabled = true;
        }

        private void OnFieldChanged(object sender, EventArgs e)
        {
            if (!_ready) return;
            UpdateDataHint();
            if (IsBusy) return;
            if (sender == _dataInput) ScheduleDiscovery();
            UpdateSpace();
            if (_state != UiState.Idle) ResetUiIdle();
        }

        // ------------------------------------------------------------------ dialogs / actions

        private void BrowseData()
        {
            if (IsBusy) return;
            using (FolderBrowserDialog dlg = new FolderBrowserDialog())
            {
                dlg.Description = "Select the Skyrim LE (2011) Data folder containing Skyrim.esm";
                dlg.ShowNewFolderButton = false;
                string current = NormalizeInput(_dataInput.Value);
                string start = "";
                if (current.Length > 0 && Directory.Exists(current)) start = current;
                else if (_autoData.Length > 0 && Directory.Exists(_autoData)) start = _autoData;
                if (start.Length > 0)
                {
                    try
                    {
                        if (File.Exists(Path.Combine(start, "Skyrim.esm")) &&
                            string.Equals(Path.GetFileName(start.TrimEnd('\\', '/')), "Data", StringComparison.OrdinalIgnoreCase))
                        {
                            string parent = Path.GetDirectoryName(start.TrimEnd('\\', '/'));
                            if (!string.IsNullOrEmpty(parent) && Directory.Exists(parent)) start = parent;
                        }
                    }
                    catch (Exception) { }
                    dlg.SelectedPath = start;
                }
                if (dlg.ShowDialog(this) != DialogResult.OK) return;
                string chosen = dlg.SelectedPath;
                string root, err;
                string resolved = ResolveData(chosen, out root, out err);
                if (resolved != null) chosen = resolved;
                _dataInput.Value = chosen;
                UpdateDataHint();
            }
        }

        private void BrowseOutput()
        {
            if (IsBusy) return;
            using (FolderBrowserDialog dlg = new FolderBrowserDialog())
            {
                dlg.Description = "Select a separate output folder (OpenSK58 will be created inside)";
                dlg.ShowNewFolderButton = true;
                string start = "";
                string current = NormalizeInput(_outputInput.Value);
                if (current.Length > 0)
                {
                    try
                    {
                        start = Path.GetFullPath(current);
                        while (start.Length > 0 && !Directory.Exists(start))
                        {
                            string parent = Path.GetDirectoryName(start);
                            if (string.IsNullOrEmpty(parent) || string.Equals(parent, start, StringComparison.OrdinalIgnoreCase))
                            {
                                start = "";
                                break;
                            }
                            start = parent;
                        }
                    }
                    catch (Exception) { start = ""; }
                }
                if (start.Length > 0) dlg.SelectedPath = start;
                if (dlg.ShowDialog(this) != DialogResult.OK) return;
                _outputInput.Value = dlg.SelectedPath;
            }
        }

        private static string QuoteArgument(string value)
        {
            if (value == null) return "\"\"";
            if (value.Length == 0) return "\"\"";
            bool need = false;
            for (int i = 0; i < value.Length; i++)
            {
                char c = value[i];
                if (c == ' ' || c == '\t' || c == '"' || c == '\n' || c == '\v') { need = true; break; }
            }
            if (!need) return value;
            StringBuilder sb = new StringBuilder();
            sb.Append('"');
            int backslashes = 0;
            for (int i = 0; i < value.Length; i++)
            {
                char c = value[i];
                if (c == '\\') { backslashes++; continue; }
                if (c == '"')
                {
                    sb.Append('\\', backslashes * 2 + 1);
                    sb.Append('"');
                    backslashes = 0;
                    continue;
                }
                if (backslashes > 0) { sb.Append('\\', backslashes); backslashes = 0; }
                sb.Append(c);
            }
            if (backslashes > 0) sb.Append('\\', backslashes * 2);
            sb.Append('"');
            return sb.ToString();
        }

        private void ShowValidationError(string message, Control focusTarget)
        {
            _state = UiState.Failed;
            _statusLabel.Text = "Check the settings";
            _statusLabel.ForeColor = Ui.Red;
            _bar.State = BarState.Idle;
            _bar.Value = 0.0;
            _elapsedLabel.Text = "";
            ShowNotice(NoticeKind.Error, message);
            AppendLog("Error: " + message, LogRed, true);
            if (_logVisible) _log.ScrollToCaret();
            UpdateControls();
            if (focusTarget == _dataInput) _dataInput.FocusInput(true);
            else if (focusTarget == _outputInput) _outputInput.FocusInput(true);
            else if (focusTarget != null) focusTarget.Focus();
        }

        private void OnConvertClicked()
        {
            if (IsBusy) return;

            string gameRoot, error;
            string dataDir = ResolveData(_dataInput.Value, out gameRoot, out error);
            if (dataDir == null) { ShowValidationError(error, _dataInput); return; }
            if (!string.Equals(_dataInput.Value, dataDir, StringComparison.Ordinal))
            {
                _state = UiState.Idle;
                _dataInput.Value = dataDir;
            }

            string outputDir, outputError;
            ValidateOutput(_outputInput.Value, dataDir, gameRoot, out outputDir, out outputError);
            if (outputDir == null) { ShowValidationError(outputError, _outputInput); return; }
            if (!string.Equals(_outputInput.Value, outputDir, StringComparison.Ordinal))
            {
                _state = UiState.Idle;
                _outputInput.Value = outputDir;
            }

            string pythonPath = Path.Combine(_exeDir, "python", "python.exe");
            if (!File.Exists(pythonPath))
            {
                ShowValidationError("python\\python.exe is missing from the program folder. Extract the full portable package.", _btnConvert);
                return;
            }
            string scriptPath = Path.Combine(_exeDir, "scripts", "portable93.py");
            if (!File.Exists(scriptPath))
            {
                ShowValidationError("scripts\\portable93.py is missing from the program folder. Extract the full portable package.", _btnConvert);
                return;
            }
            StartRun(dataDir, outputDir, pythonPath, false);
        }

        private void StartRun(string dataDir, string outputDir, string pythonPath, bool verify)
        {
            _verifying = verify;
            _state = UiState.Running;
            _cancelRequested = false;
            _runStart = DateTime.Now;
            _runOutputDir = outputDir;
            _stageIndex = 0;
            _stageTotal = 0;
            _fraction = 0.0;
            _lastStderr = "";
            _lastStdoutError = "";
            _lastStageName = "";
            lock (_queueLock) { _lines.Clear(); }
            _collect = true;

            _statusLabel.Text = "Starting…";
            _statusLabel.ForeColor = Ui.Ink;
            _elapsedLabel.Text = "Time: 0:00";
            _bar.State = BarState.Running;
            _bar.Value = 0.0;
            ShowNotice(NoticeKind.Info, verify ? "Comparing exported files with OpenSK58.sha256." : "Checking sources and cached stages. See the log for details.");

            _log.Clear();
            AppendLog("OpenSK 3DS — portable converter", LogBlue, true);
            string arguments = verify ? "-u scripts/verify95.py --output " + QuoteArgument(outputDir)
                : "-u scripts/portable93.py --data " + QuoteArgument(dataDir) + " --output " + QuoteArgument(outputDir) + OptionArguments();
            AppendLog("Command: python\\python.exe " + arguments, LogMuted, false);
            UpdateControls();

            ProcessStartInfo psi = new ProcessStartInfo();
            psi.FileName = pythonPath;
            psi.Arguments = arguments;
            psi.WorkingDirectory = _exeDir;
            psi.UseShellExecute = false;
            psi.CreateNoWindow = true;
            psi.RedirectStandardOutput = true;
            psi.RedirectStandardError = true;
            psi.StandardOutputEncoding = new UTF8Encoding(false);
            psi.StandardErrorEncoding = new UTF8Encoding(false);
            psi.EnvironmentVariables["PYTHONUTF8"] = "1";
            psi.EnvironmentVariables["PYTHONIOENCODING"] = "utf-8";
            psi.EnvironmentVariables["PYTHONUNBUFFERED"] = "1";

            Process process = new Process();
            process.StartInfo = psi;
            process.OutputDataReceived += delegate(object sender, DataReceivedEventArgs e)
            {
                if (e.Data == null || !_collect) return;
                lock (_queueLock) { _lines.Enqueue(new OutputLine(e.Data, false)); }
            };
            process.ErrorDataReceived += delegate(object sender, DataReceivedEventArgs e)
            {
                if (e.Data == null || !_collect) return;
                lock (_queueLock) { _lines.Enqueue(new OutputLine(e.Data, true)); }
            };

            try
            {
                if (!process.Start()) throw new InvalidOperationException("The process did not start.");
                _process = process;
                process.BeginOutputReadLine();
                process.BeginErrorReadLine();
            }
            catch (Exception ex)
            {
                _collect = false;
                try { process.Dispose(); } catch (Exception) { }
                _process = null;
                _state = UiState.Failed;
                _statusLabel.Text = "Could not start";
                _statusLabel.ForeColor = Ui.Red;
                _elapsedLabel.Text = "";
                _bar.State = BarState.Error;
                _bar.Value = 0.0;
                string message = "Could not start Python: " + ex.Message;
                ShowNotice(NoticeKind.Error, message);
                AppendLog("Error: " + message, LogRed, true);
                if (_logVisible) _log.ScrollToCaret();
                UpdateControls();
            }
        }

        private void OnCancelClicked()
        {
            if (_state != UiState.Running) return;
            _cancelRequested = true;
            _state = UiState.Cancelling;
            _statusLabel.Text = "Cancelling…";
            _statusLabel.ForeColor = Ui.Orange;
            ShowNotice(NoticeKind.Warning, "Stopping the converter…");
            AppendLog("Cancelled by user request…", LogOrange, false);
            if (_logVisible) _log.ScrollToCaret();
            UpdateControls();
            if (_process != null) KillProcessTree(_process.Id);
        }

        private void KillProcessTree(int pid)
        {
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo("taskkill.exe",
                    "/PID " + pid.ToString(CultureInfo.InvariantCulture) + " /T /F");
                psi.UseShellExecute = false;
                psi.CreateNoWindow = true;
                psi.WindowStyle = ProcessWindowStyle.Hidden;
                using (Process killer = Process.Start(psi))
                {
                    if (killer != null) killer.WaitForExit(5000);
                }
            }
            catch (Exception) { }
            try
            {
                if (_process != null && !_process.HasExited) _process.Kill();
            }
            catch (Exception) { }
        }

        // ------------------------------------------------------------------ process output / timer

        private void OnTimerTick(object sender, EventArgs e)
        {
            Discover();
            if (IsBusy)
            {
                if (_runStart != DateTime.MinValue)
                {
                    TimeSpan t = DateTime.Now - _runStart;
                    if (t < TimeSpan.Zero) t = TimeSpan.Zero;
                    _elapsedLabel.Text = "Time: " + FormatElapsed(t);
                }
                _bar.Tick();
            }
            bool added = DrainOutput();
            if (added && _logVisible) _log.ScrollToCaret();

            if (_process != null)
            {
                bool exited = false;
                try { exited = _process.HasExited; }
                catch (Exception) { exited = true; }
                if (exited) CompleteRun();
            }
        }

        private bool DrainOutput()
        {
            bool any = false;
            while (true)
            {
                OutputLine item = null;
                lock (_queueLock)
                {
                    if (_lines.Count > 0) item = _lines.Dequeue();
                }
                if (item == null) break;
                HandleLine(item.Text ?? "", item.IsError);
                any = true;
            }
            return any;
        }

        private static bool StartsWithNoCase(string text, string prefix)
        {
            return text.StartsWith(prefix, StringComparison.OrdinalIgnoreCase);
        }

        private void HandleLine(string line, bool isError)
        {
            if (isError)
            {
                string trimmedErr = line.Trim();
                if (trimmedErr.Length == 0) return;
                _lastStderr = trimmedErr;
                AppendLog(line, LogRed, false);
                return;
            }

            string trimmed = line.Trim();
            if (trimmed.Length == 0)
            {
                AppendLog("", LogTextColor, false);
                return;
            }

            Match m = RxStage.Match(line);
            if (m.Success)
            {
                int index, total;
                if (int.TryParse(m.Groups[1].Value, NumberStyles.Integer, CultureInfo.InvariantCulture, out index) &&
                    int.TryParse(m.Groups[2].Value, NumberStyles.Integer, CultureInfo.InvariantCulture, out total) &&
                    total > 0 && index >= 1 && index <= total)
                {
                    string name = m.Groups[3].Value.Trim();
                    _stageIndex = index;
                    _stageTotal = total;
                    _lastStageName = name;
                    _fraction = (double)(index - 1) / total;
                    if (_state == UiState.Running)
                    {
                        _statusLabel.Text = FormatStageStatus(index, total, name);
                        _bar.Value = _fraction;
                        _tips.SetToolTip(_statusLabel, _statusLabel.Text);
                    }
                    AppendLog(line.TrimEnd(), LogBlue, true);
                    return;
                }
            }

            if (trimmed == "Done")
            {
                AppendLog(line, LogGreen, true);
                return;
            }
            if (StartsWithNoCase(trimmed, "Error") || StartsWithNoCase(trimmed, "Traceback"))
            {
                _lastStdoutError = trimmed;
                AppendLog(line, LogRed, false);
                return;
            }
            if (RxShaLine.IsMatch(trimmed))
            {
                AppendLog(trimmed, LogExport, false);
                return;
            }
            AppendLog(line, LogTextColor, false);
        }

        private void CompleteRun()
        {
            Process p = _process;
            _process = null;
            int code = -1;
            if (p != null)
            {
                try { p.WaitForExit(); }
                catch (Exception) { }
                DrainOutput();
                _collect = false;
                try { code = p.ExitCode; }
                catch (Exception) { code = -1; }
                try { p.Dispose(); }
                catch (Exception) { }
            }
            else
            {
                _collect = false;
            }

            TimeSpan elapsed = TimeSpan.Zero;
            if (_runStart != DateTime.MinValue)
            {
                elapsed = DateTime.Now - _runStart;
                if (elapsed < TimeSpan.Zero) elapsed = TimeSpan.Zero;
            }
            _elapsedLabel.Text = "Time: " + FormatElapsed(elapsed);

            if (_cancelRequested)
            {
                _state = UiState.Cancelled;
                _statusLabel.Text = "Cancelled";
                _statusLabel.ForeColor = Ui.Orange;
                _bar.State = BarState.Cancelled;
                _bar.Value = _fraction;
                if (!_verifying) _mode.SelectedIndex = 0;
                ShowNotice(NoticeKind.Warning, _verifying ? "Verification cancelled." : "Cancelled. Click Convert to resume from verified checkpoints.");
                AppendLog("Cancelled by the user.", LogOrange, true);
            }
            else if (code == 0)
            {
                _state = UiState.Success;
                _statusLabel.Text = "Done";
                _statusLabel.ForeColor = Ui.GreenText;
                _bar.State = BarState.Success;
                _bar.Value = 1.0;
                if (_verifying)
                {
                    ShowNotice(NoticeKind.Success, "All listed files passed SHA-256 verification.");
                    AppendLog("SHA-256 verification complete.", LogGreen, true);
                    UpdateControls();
                    return;
                }
                ShowNotice(NoticeKind.Success, "SHA-256 verified. Copy OpenSK58 to 3ds\\OpenSK58. See missing-assets.txt.");
                _tips.SetToolTip(_notice, "Conversion finished in " + FormatElapsed(elapsed) + ".\nResult: " + Path.Combine(_runOutputDir, "OpenSK58") +
                    "\nCopy the contents of OpenSK58 to 3ds\\OpenSK58 on the memory card, keeping a backup.");
                AppendLog("Conversion completed successfully in " + FormatElapsed(elapsed) + ".", LogGreen, true);
            }
            else
            {
                _state = UiState.Failed;
                _statusLabel.Text = _verifying ? "Verification failed" : "Conversion failed";
                _statusLabel.ForeColor = Ui.Red;
                _bar.State = BarState.Error;
                if (_stageTotal > 0 && _stageIndex > 0) _bar.Value = Math.Min(1.0, (double)_stageIndex / _stageTotal);
                else _bar.Value = 1.0;
                string summary = _lastStderr.Length > 0 ? _lastStderr : (_lastStdoutError.Length > 0 ? _lastStdoutError : "The converter exited with code " + code + ".");
                ShowNotice(NoticeKind.Error, summary);
                _tips.SetToolTip(_notice, "Exit code: " + code + "\n" + summary + "\nSee the log for details.");
                AppendLog("The process exited with code " + code + ".", LogRed, true);
                if (_lastStderr.Length == 0 && _lastStdoutError.Length == 0)
                    AppendLog("Error: the converter exited with code " + code + ".", LogRed, true);
                SetLogVisible(true);
            }
            UpdateControls();
            if (_logVisible)
            {
                _log.SelectionStart = _log.TextLength;
                _log.ScrollToCaret();
            }
        }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            if (IsBusy && _process != null)
            {
                if (e.CloseReason != CloseReason.WindowsShutDown && e.CloseReason != CloseReason.TaskManagerClosing)
                {
                    DialogResult r = MessageBox.Show(this,
                        "A task is still running.\nCancel it and close the program?",
                        AppTitle, MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2);
                    if (r != DialogResult.Yes)
                    {
                        e.Cancel = true;
                        return;
                    }
                }
                _cancelRequested = true;
                _collect = false;
                int pid = -1;
                try { pid = _process.Id; }
                catch (Exception) { }
                if (pid > 0) KillProcessTree(pid);
                else
                {
                    try { if (!_process.HasExited) _process.Kill(); }
                    catch (Exception) { }
                }
                _process = null;
            }
            base.OnFormClosing(e);
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                if (_timer != null) { _timer.Stop(); _timer.Dispose(); _timer = null; }
                if (_process != null)
                {
                    try { if (!_process.HasExited) _process.Kill(); }
                    catch (Exception) { }
                    try { _process.Dispose(); }
                    catch (Exception) { }
                    _process = null;
                }
                if (_logMenu != null) { _logMenu.Dispose(); _logMenu = null; }
                if (_tips != null) { _tips.Dispose(); _tips = null; }
            }
            base.Dispose(disposing);
            if (disposing)
            {
                Font[] fonts = new Font[] { _fontLabel, _fontField, _fontStatus, _fontSmall, _fontNotice, _fontBtn, _fontBtnSmall, _fontGhost, _fontLog, _fontLogBold };
                for (int i = 0; i < fonts.Length; i++)
                {
                    if (fonts[i] != null) { try { fonts[i].Dispose(); } catch (Exception) { } }
                }
            }
        }

        // ------------------------------------------------------------------ preview state for --screenshot

        internal void ApplyDemo(string demo)
        {
            _demoMode = true;
            string d = (demo ?? "").Trim().ToLowerInvariant();
            string demoData = @"D:\SteamLibrary\steamapps\common\Skyrim\Data";
            string demoOut = @"D:\OpenSK\output";
            _autoData = demoData;
            _state = UiState.Idle;
            _dataInput.Value = demoData;
            _outputInput.Value = demoOut;
            UpdateDataHint();
            ResetUiIdle();
            _log.Clear();

            if (d == "idle" || d == "collapsed")
            {
                SetLogVisible(false);
                AppendLog("OpenSK 3DS — portable converter", LogBlue, true);
                AppendLog(InfoDefault, LogMuted, false);
                AppendLog("Skyrim files are only read. Click \"Convert\" to start.", LogTextColor, false);
                UpdateControls();
                return;
            }

            SetLogVisible(true);
            if (d != "done")
            {
                AppendLog("OpenSK 3DS — portable converter", LogBlue, true);
                AppendLog("Command: python\\python.exe -u scripts\\portable93.py --data \"" + demoData + "\" --output \"" + demoOut + "\"", LogMuted, false);
            }

            if (d == "done")
            {
                for (int i = 0; i < _stages.Length; i++)
                    AppendLog("[" + (i+1) + "/" + _stages.Length + "] " +
                        (i == _stages.Length-1 ? "package" : _stages[i]), LogBlue, true);
                AppendLog(new string('3', 64) + "  records.osk", LogExport, false);
                AppendLog("Done", LogGreen, true);
                AppendLog("Conversion completed successfully in 2:14.", LogGreen, true);
                _state = UiState.Success;
                _runStart = DateTime.MinValue;
                _stageIndex = _stageTotal = _stages.Length;
                _fraction = 1.0;
                _statusLabel.Text = "Done";
                _statusLabel.ForeColor = Ui.GreenText;
                _elapsedLabel.Text = "Time: 2:14";
                _bar.State = BarState.Success;
                _bar.Value = 1.0;
                ShowNotice(NoticeKind.Success, "Done: the result is in the OpenSK58 folder — copy it to 3ds\\OpenSK58.");
                _tips.SetToolTip(_notice, "Conversion finished in 2:14.\nResult: " + demoOut + "\\OpenSK58\nCopy the contents of OpenSK58 to 3ds\\OpenSK58 on the memory card, keeping a backup.");
            }
            else if (d == "error")
            {
                AppendLog("[1/12] core", LogBlue, true);
                AppendLog("[2/12] motion", LogBlue, true);
                AppendLog("[3/12] actors", LogBlue, true);
                string err = "Error: actors: conversion failed. Details: conversion.log";
                AppendLog(err, LogRed, false);
                AppendLog("The process exited with code 1.", LogRed, true);
                _state = UiState.Failed;
                _runStart = DateTime.MinValue;
                _stageIndex = 3;
                _stageTotal = _stages.Length;
                _fraction = 2.0 / _stageTotal;
                _statusLabel.Text = "Conversion failed";
                _statusLabel.ForeColor = Ui.Red;
                _elapsedLabel.Text = "Time: 1:52";
                _bar.State = BarState.Error;
                _bar.Value = 3.0 / _stageTotal;
                ShowNotice(NoticeKind.Error, err);
                _tips.SetToolTip(_notice, "Exit code: 1\n" + err + "\nSee the log for details.");
            }
            else if (d == "cancelled")
            {
                AppendLog("[1/12] core", LogBlue, true);
                AppendLog("[2/12] motion", LogBlue, true);
                AppendLog("Cancelled by user request…", LogOrange, false);
                AppendLog("Conversion cancelled by the user.", LogOrange, true);
                _state = UiState.Cancelled;
                _runStart = DateTime.MinValue;
                _stageIndex = 2;
                _stageTotal = _stages.Length;
                _fraction = 1.0 / _stageTotal;
                _statusLabel.Text = "Cancelled";
                _statusLabel.ForeColor = Ui.Orange;
                _elapsedLabel.Text = "Time: 1:18";
                _bar.State = BarState.Cancelled;
                _bar.Value = 1.0 / _stageTotal;
                ShowNotice(NoticeKind.Warning, "Cancelled. Click Convert to resume from verified checkpoints.");
            }
            else
            {
                AppendLog("[1/12] core", LogBlue, true);
                AppendLog("[2/12] motion", LogBlue, true);
                AppendLog("[3/12] actors", LogBlue, true);
                _state = UiState.Running;
                _stageIndex = 3;
                _stageTotal = _stages.Length;
                _fraction = 2.0 / _stageTotal;
                _runStart = DateTime.Now.AddSeconds(-161);
                _statusLabel.Text = FormatStageStatus(3, _stageTotal, "actors");
                _statusLabel.ForeColor = Ui.Ink;
                _tips.SetToolTip(_statusLabel, _statusLabel.Text);
                _elapsedLabel.Text = "Time: 2:41";
                _bar.State = BarState.Running;
                _bar.Value = _fraction;
                ShowNotice(NoticeKind.Info, "Converting. Skyrim files are only read — this may take a few minutes.");
            }

            UpdateControls();
            _log.SelectionStart = _log.TextLength;
            _log.ScrollToCaret();
        }
    }
}
