using System;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("OpenSK 3DS — конвертер данных Skyrim")]
[assembly: AssemblyDescription("Графическая оболочка для engine/app/ctr/convert93.py (OpenSK 3DS)")]
[assembly: AssemblyProduct("OpenSK 3DS Converter")]
[assembly: AssemblyCompany("OpenSK")]
[assembly: AssemblyVersion("1.0.0.0")]
[assembly: AssemblyFileVersion("1.0.0.0")]

namespace OpenSkCtrConverter
{
    internal static class Program
    {
        [DllImport("kernel32.dll")]
        private static extern bool AttachConsole(int processId);

        [STAThread]
        private static int Main(string[] args)
        {
            bool selftest = false;
            string reportPath = null;
            string screenshotPath = null;
            for (int i = 0; i < args.Length; i++)
            {
                string a = args[i];
                if (a == "--selftest") selftest = true;
                else if (a == "--report" && i + 1 < args.Length) { reportPath = args[++i]; }
                else if (a == "--screenshot" && i + 1 < args.Length) { screenshotPath = args[++i]; }
            }

            if (selftest || screenshotPath != null)
            {
                if (AttachConsole(-1))
                {
                    try
                    {
                        StreamWriter tw = new StreamWriter(Console.OpenStandardOutput(), new UTF8Encoding(false));
                        tw.AutoFlush = true;
                        Console.SetOut(tw);
                        Console.SetError(tw);
                    }
                    catch (Exception) { }
                }
                string exeDir = Path.GetDirectoryName(Path.GetFullPath(Application.ExecutablePath));
                string root = Backend.DiscoverRoot(Application.ExecutablePath, null, Environment.CurrentDirectory);
                if (reportPath == null) reportPath = Path.Combine(exeDir, "selftest.log");
                if (!Path.IsPathRooted(reportPath)) reportPath = Path.GetFullPath(reportPath);
                if (screenshotPath != null && !Path.IsPathRooted(screenshotPath)) screenshotPath = Path.GetFullPath(screenshotPath);

                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                if (selftest)
                {
                    int rc = SelfTest.Run(exeDir, root, reportPath, screenshotPath);
                    return rc;
                }
                int demoRc = SelfTest.RunScreenshotOnly(exeDir, root, reportPath, screenshotPath);
                return demoRc;
            }

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
            Application.ThreadException += delegate(object sender, ThreadExceptionEventArgs e)
            {
                try
                {
                    MessageBox.Show("Непредвиденная ошибка программы:\n" + e.Exception.Message,
                        "OpenSK 3DS — конвертер", MessageBoxButtons.OK, MessageBoxIcon.Error);
                }
                catch (Exception) { }
            };
            try
            {
                AppSettings settings = AppSettings.Load();
                using (MainForm form = new MainForm(settings, true, false))
                {
                    Application.Run(form);
                }
            }
            catch (Exception ex)
            {
                try
                {
                    MessageBox.Show("Не удалось запустить программу:\n" + ex.Message,
                        "OpenSK 3DS — конвертер", MessageBoxButtons.OK, MessageBoxIcon.Error);
                }
                catch (Exception) { }
                return 1;
            }
            return 0;
        }
    }
}
