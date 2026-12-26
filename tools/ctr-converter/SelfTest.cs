using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace OpenSkCtrConverter
{
    internal sealed class SelfTest
    {
        [System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern bool PrintWindow(IntPtr hwnd, IntPtr hdcBlt, uint nFlags);

        [System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);

        [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)]
        private struct RECT { public int Left, Top, Right, Bottom; }

        private readonly StringBuilder _report = new StringBuilder();
        private int _passed;
        private int _failed;
        private string _exeDir;
        private string _repoRoot;
        private string _sandbox;
        private string _sandboxRepo;
        private string _dataDir;
        private string _fakeSource;
        private string _pythonPath;
        private string _pythonVersion;
        private string _argsFile;
        private string _childPidFile;
        private bool _reportWritten;

        private static void Say(string line)
        {
            try { Console.WriteLine(line); } catch (Exception) { }
        }

        private void Report(string line)
        {
            _report.AppendLine(line);
            Say(line);
        }

        private void Check(string name, bool ok, string detail = null)
        {
            if (ok)
            {
                _passed++;
                Report("PASS  " + name);
            }
            else
            {
                _failed++;
                Report("FAIL  " + name + (string.IsNullOrEmpty(detail) ? "" : "  [" + detail + "]"));
            }
        }

        private void Info(string text)
        {
            Report("      " + text);
        }

        private void WriteReport(string path)
        {
            if (_reportWritten) return;
            _reportWritten = true;
            try
            {
                string dir = Path.GetDirectoryName(path);
                if (!string.IsNullOrEmpty(dir) && !Directory.Exists(dir)) Directory.CreateDirectory(dir);
                string summary = string.Format("OpenSK 3DS converter selftest: {0} passed, {1} failed", _passed, _failed);
                string full = _report.ToString() + summary + Environment.NewLine;
                File.WriteAllText(path, full, new UTF8Encoding(false));
                Say(summary);
            }
            catch (Exception ex)
            {
                Say("selftest: cannot write report: " + ex.Message);
            }
        }

        private static void PumpFor(int ms)
        {
            Stopwatch sw = Stopwatch.StartNew();
            while (sw.ElapsedMilliseconds < ms)
            {
                Application.DoEvents();
                Thread.Sleep(10);
            }
            Application.DoEvents();
        }

        private static bool PumpUntil(Func<bool> condition, int timeoutMs)
        {
            Stopwatch sw = Stopwatch.StartNew();
            while (sw.ElapsedMilliseconds < timeoutMs)
            {
                Application.DoEvents();
                if (condition()) return true;
                Thread.Sleep(10);
            }
            Application.DoEvents();
            return condition();
        }

        private static void SetEnv(string key, string value)
        {
            Environment.SetEnvironmentVariable(key, value);
        }

        private void ResetFakeMode(string mode)
        {
            if (File.Exists(_argsFile)) File.Delete(_argsFile);
            if (File.Exists(_childPidFile)) File.Delete(_childPidFile);
            SetEnv("CTR_FAKE_MODE", mode ?? "success");
            SetEnv("CTR_FAKE_DELAY", "0.01");
            SetEnv("CTR_FAKE_ARGS_FILE", _argsFile);
            SetEnv("CTR_FAKE_CHECK_BAD", null);
            SetEnv("CTR_FAKE_CHILD_PID", null);
        }

        private static string TrimDir(string p)
        {
            if (string.IsNullOrEmpty(p)) return p;
            string full = Path.GetFullPath(p);
            if (full.Length > 3) full = full.TrimEnd('\\', '/');
            return full;
        }

        private static bool SamePath(string a, string b)
        {
            if (a == null || b == null) return false;
            return string.Equals(TrimDir(a), TrimDir(b), StringComparison.OrdinalIgnoreCase);
        }

        // ------------------------------------------------------------------ JSON helpers for fake backend args dump

        private static string JsonUnescape(string s)
        {
            StringBuilder sb = new StringBuilder();
            for (int i = 0; i < s.Length; i++)
            {
                char c = s[i];
                if (c == '\\' && i + 1 < s.Length)
                {
                    char n = s[++i];
                    switch (n)
                    {
                        case '\\': sb.Append('\\'); break;
                        case '"': sb.Append('"'); break;
                        case '/': sb.Append('/'); break;
                        case 'n': sb.Append('\n'); break;
                        case 'r': sb.Append('\r'); break;
                        case 't': sb.Append('\t'); break;
                        case 'b': sb.Append('\b'); break;
                        case 'f': sb.Append('\f'); break;
                        case 'u':
                            if (i + 4 < s.Length)
                            {
                                string hex = s.Substring(i + 1, 4);
                                try { sb.Append((char)Convert.ToInt32(hex, 16)); } catch (Exception) { }
                                i += 4;
                            }
                            break;
                        default: sb.Append(n); break;
                    }
                }
                else sb.Append(c);
            }
            return sb.ToString();
        }

        private static string JsonString(string json, string key)
        {
            Match m = Regex.Match(json, "\"" + Regex.Escape(key) + "\"\\s*:\\s*\"((?:[^\"\\\\]|\\\\.)*)\"", RegexOptions.Singleline);
            return m.Success ? JsonUnescape(m.Groups[1].Value) : null;
        }

        private static bool JsonBool(string json, string key)
        {
            Match m = Regex.Match(json, "\"" + Regex.Escape(key) + "\"\\s*:\\s*(true|false)");
            return m.Success && m.Groups[1].Value == "true";
        }

        private static string[] JsonStringArray(string json, string key)
        {
            Match m = Regex.Match(json, "\"" + Regex.Escape(key) + "\"\\s*:\\s*\\[(.*?)\\]", RegexOptions.Singleline);
            if (!m.Success) return new string[0];
            List<string> list = new List<string>();
            foreach (Match item in Regex.Matches(m.Groups[1].Value, "\"((?:[^\"\\\\]|\\\\.)*)\""))
                list.Add(JsonUnescape(item.Groups[1].Value));
            return list.ToArray();
        }

        private static string Join(string[] items)
        {
            return string.Join(",", items);
        }

        // ------------------------------------------------------------------ process helper

        private static bool IsProcessAlive(int pid)
        {
            try
            {
                using (Process p = Process.GetProcessById(pid))
                {
                    p.Refresh();
                    return !p.HasExited;
                }
            }
            catch (Exception)
            {
                return false;
            }
        }

        // ------------------------------------------------------------------ entry points

        public static int Run(string exeDir, string repoRoot, string reportPath, string screenshotPath)
        {
            SelfTest t = new SelfTest();
            t._exeDir = exeDir;
            t._repoRoot = repoRoot;
            return t.Execute(reportPath, screenshotPath);
        }

        public static int RunScreenshotOnly(string exeDir, string repoRoot, string reportPath, string screenshotPath)
        {
            SelfTest t = new SelfTest();
            t._exeDir = exeDir;
            t._repoRoot = repoRoot;
            int rc = 1;
            try
            {
                if (!t.PrepareEnvironment(reportPath, false)) return 1;
                t.ResetFakeEnvironment();
                rc = t.RunScreenshotDemo(screenshotPath) ? 0 : 1;
            }
            catch (Exception ex)
            {
                t.Report("FAIL  screenshot exception: " + ex);
                rc = 1;
            }
            finally
            {
                t.ClearFakeEnvironment();
                t.WriteReport(reportPath);
            }
            return rc;
        }

        private bool PrepareEnvironment(string reportPath, bool fullTests)
        {
            if (string.IsNullOrEmpty(_repoRoot) || !File.Exists(Path.Combine(_repoRoot, @"engine\app\ctr\convert93.py")))
            {
                Report("FAIL  repository root not found (run the exe from build\\ctr-converter inside the OpenSK3DS checkout)");
                WriteReport(reportPath);
                return false;
            }
            _fakeSource = Path.Combine(_repoRoot, @"tools\ctr-converter\selftest\fake_convert93.py");
            if (!File.Exists(_fakeSource))
            {
                Report("FAIL  fake backend missing: tools\\ctr-converter\\selftest\\fake_convert93.py");
                WriteReport(reportPath);
                return false;
            }
            PythonInfo py = Backend.DiscoverPython("");
            if (py == null)
            {
                Report("FAIL  Python 3 not found on this machine");
                WriteReport(reportPath);
                return false;
            }
            _pythonPath = py.Path;
            _pythonVersion = py.Version;
            Info("executable dir: " + _exeDir);
            Info("repository root: " + _repoRoot);
            Info("Python " + _pythonVersion + " found (path hidden from report)");
            return true;
        }

        private void ResetFakeEnvironment()
        {
            SetEnv("CTR_FAKE_MODE", null);
            SetEnv("CTR_FAKE_DELAY", null);
            SetEnv("CTR_FAKE_ARGS_FILE", null);
            SetEnv("CTR_FAKE_CHECK_BAD", null);
            SetEnv("CTR_FAKE_CHILD_PID", null);
        }

        private void ClearFakeEnvironment()
        {
            ResetFakeEnvironment();
        }

        private void CreateSandbox()
        {
            _sandbox = Path.Combine(_exeDir, "selftest");
            if (Directory.Exists(_sandbox)) Directory.Delete(_sandbox, true);
            _sandboxRepo = Path.Combine(_sandbox, "repo");
            string ctrDir = Path.Combine(_sandboxRepo, @"engine\app\ctr");
            Directory.CreateDirectory(ctrDir);
            File.Copy(_fakeSource, Path.Combine(ctrDir, "convert93.py"), true);
            _dataDir = Path.Combine(_sandbox, @"Skyrim\Data");
            Directory.CreateDirectory(_dataDir);
            File.WriteAllText(Path.Combine(_dataDir, "Skyrim.esm"), "", new UTF8Encoding(false));
            _argsFile = Path.Combine(_sandbox, "fake-args.json");
            _childPidFile = Path.Combine(_sandbox, "child.pid");
        }

        private int Execute(string reportPath, string screenshotPath)
        {
            MainForm form = null;
            try
            {
                if (!PrepareEnvironment(reportPath, true)) return 1;
                ResetFakeEnvironment();
                CreateSandbox();

                // ---------- pure helpers ----------
                Check("root: found from exe directory", Backend.FindRootFrom(_exeDir) != null &&
                    SamePath(Backend.FindRootFrom(_exeDir), _repoRoot), "repo=" + Backend.FindRootFrom(_exeDir));
                Check("root: saved picker fallback", SamePath(Backend.DiscoverRoot(Path.Combine(_sandbox, @"portable\fake.exe"), _sandboxRepo, _sandbox), _sandboxRepo));
                Check("root: current directory fallback", SamePath(Backend.DiscoverRoot(Path.Combine(_sandbox, @"portable\fake.exe"), "", Path.Combine(_sandboxRepo, @"engine\app")), _sandboxRepo));
                Check("root: missing everywhere returns null", Backend.DiscoverRoot(Path.Combine(_sandbox, @"portable\fake.exe"), "", _sandbox + "_nope") == null);

                Check("args: plain token unquoted", Backend.QuoteArg("core") == "core");
                string q1 = Backend.QuoteArg(@"C:\Program Files\Skyrim\Data");
                Check("args: spaces quoted", q1 == "\"C:\\Program Files\\Skyrim\\Data\"", q1);
                string q2 = Backend.QuoteArg("C:\\a b\\");
                Check("args: trailing backslash escaped when quoted", q2 == "\"C:\\a b\\\\\"", q2);
                string q3 = Backend.QuoteArg("a\"b");
                Check("args: embedded quote escaped", q3 == "\"a\\\"b\"", q3);
                string built = Backend.BuildArguments(_pythonPath, Backend.BackendArgumentPath, @"C:\Data Dir", @"C:\Out Dir",
                    new string[] { "ui", "title", "package" }, true);
                Check("args: build check command", built == "-u -X utf8 engine/app/ctr/convert93.py --data \"C:\\Data Dir\" --output \"C:\\Out Dir\" --stages ui,title,package --check", built);
                string built2 = Backend.BuildArguments(_pythonPath, Backend.BackendArgumentPath, @"C:\Data", @"C:\Out", new string[] { "package" }, false);
                Check("args: no --check for normal run", built2.IndexOf("--check", StringComparison.Ordinal) < 0 && built2.EndsWith("--stages package"), built2);
                PythonInfo pyCheck; Check("python: discovered Python 3 is valid", Backend.ValidatePython(_pythonPath, out pyCheck));
                string detectedSkyrim = Backend.FindSkyrimData();
                Info("Steam Skyrim auto-detect: " + (detectedSkyrim ?? "(not installed here)"));
                if (detectedSkyrim != null)
                    Check("skyrim: auto-detected Data folder contains Skyrim.esm", File.Exists(Path.Combine(detectedSkyrim, "Skyrim.esm")), detectedSkyrim);

                // ---------- form headless ----------
                form = new MainForm(new AppSettings(), false, true);
                form.StartPosition = FormStartPosition.Manual;
                form.ShowInTaskbar = false;
                form.Location = new Point(-30000, -30000);
                form.Show();
                Application.DoEvents();

                string outPreview = Path.Combine(_sandbox, "out-preview");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outPreview);
                Application.DoEvents();
                Check("ui: project root set", SamePath(form.ProjectRoot, _sandboxRepo), form.ProjectRoot);
                Check("ui: Python set", SamePath(form.PythonPath, _pythonPath) && form.PythonVersion == _pythonVersion);
                Check("ui: initial logs present", form.LogContent.IndexOf("OpenSK 3DS", StringComparison.Ordinal) >= 0);
                List<StageRow> initRows = form.RowsCopy();
                Check("ui: preview rows list all stages in backend order", initRows.Count == 6 && initRows[0].Key == "core" && initRows[1].Key == "effects" &&
                    initRows[2].Key == "maps" && initRows[3].Key == "ui" && initRows[4].Key == "title" && initRows[5].Key == "package",
                    RowsSummary(initRows));
                Check("ui: fresh output shows no-world warning", form.BannerKind == BannerKind.NoWorld && form.BannerTitle.Contains("без мира") && form.BannerTitle.Contains("не найдена"),
                    form.BannerKind + " / " + form.BannerTitle);
                PumpFor(150);

                // ---------- validation ----------
                ResetFakeMode("success");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, Path.Combine(_sandbox, "NoSuchData"), outPreview);
                form.SetStagesForTest("title", "package");
                string err;
                bool started = form.TryStart(false, out err);
                Check("validation: missing data folder blocked", !started && err != null && err.Contains("Папка данных не найдена") && !form.IsBusy && form.ErrorText.Length > 0, err);
                Check("validation: no process launched on error", !File.Exists(_argsFile));

                string notSkyrim = Path.Combine(_sandbox, "NotSkyrim");
                Directory.CreateDirectory(notSkyrim);
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, notSkyrim, outPreview);
                form.SetStagesForTest("title", "package");
                started = form.TryStart(false, out err);
                Check("validation: folder without Skyrim.esm blocked", !started && err != null && err.Contains("нет Skyrim.esm"), err);

                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, Path.Combine(_dataDir, "out"));
                form.SetStagesForTest("title", "package");
                started = form.TryStart(false, out err);
                Check("validation: output inside Data blocked", !started && err != null && err.Contains("внутри папки игры"), err);

                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, Path.Combine(_sandbox, "Skyrim"), Path.Combine(_sandbox, "Skyrim", "out"));
                form.SetStagesForTest("title", "package");
                started = form.TryStart(false, out err);
                Check("validation: output inside Skyrim folder blocked", !started && err != null && err.Contains("внутри папки игры"), err);

                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, Path.Combine(_sandbox, "x", "OpenSK58"));
                form.SetStagesForTest("title", "package");
                started = form.TryStart(false, out err);
                Check("validation: output named OpenSK58 blocked", !started && err != null && err.Contains("OpenSK58"), err);

                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, "C:\\");
                form.SetStagesForTest("title", "package");
                started = form.TryStart(false, out err);
                Check("validation: drive root blocked", !started && err != null && err.Contains("корень диска"), err);

                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outPreview);
                form.SetStagesForTest(new string[0]);
                started = form.TryStart(false, out err);
                Check("validation: no stages blocked", !started && err != null && err.Contains("хотя бы один этап"), err);
                Check("banner: no stages selected", form.BannerKind == BannerKind.WorkOnly && form.BannerTitle.Contains("не выбраны"), form.BannerTitle);

                form.SetTestEnvironment(Path.Combine(_sandbox, "NoRepo"), _pythonPath, _pythonVersion, _dataDir, outPreview);
                form.SetStagesForTest("title", "package");
                started = form.TryStart(false, out err);
                Check("validation: missing backend root blocked", !started && err != null && err.Contains("convert93.py"), err);

                form.SetTestEnvironment(_sandboxRepo, Path.Combine(_sandbox, "no_python.exe"), "3", _dataDir, outPreview);
                form.SetStagesForTest("title", "package");
                started = form.TryStart(false, out err);
                Check("validation: missing Python blocked", !started && err != null && err.Contains("Python не найден"), err);

                // ---------- banner: patch vs no-world vs work-only ----------
                string outExisting = Path.Combine(_sandbox, "out-existing");
                Directory.CreateDirectory(Path.Combine(outExisting, @"OpenSK58"));
                File.WriteAllText(Path.Combine(outExisting, @"OpenSK58\world_tamriel.osk"), "fake existing world marker", new UTF8Encoding(false));
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outExisting);
                form.SetStagesForTest("ui", "title", "package");
                Check("banner: existing install gives patch export", form.BannerKind == BannerKind.Patch && form.BannerTitle.Contains("Патч-экспорт") &&
                    form.BannerDetail.Contains("world_tamriel.osk") && form.BannerDetail.Contains("Видеоролики (UI), Титульный экран"),
                    form.BannerTitle + " | " + form.BannerDetail);
                Check("rows: selection preview sorted in backend order", Join(KeysOf(form.RowsCopy())) == "ui,title,package", Join(KeysOf(form.RowsCopy())));
                form.SetStagesForTest("core", "effects", "maps", "ui", "title", "package");
                Check("banner: existing install + world stages is still patch/no-world", form.BannerKind == BannerKind.Patch && form.BannerTitle.Contains("без мира"));
                form.SetStagesForTest("title");
                Check("banner: package off shows work-only state", form.BannerKind == BannerKind.WorkOnly && form.BannerTitle.Contains("экспорт в OpenSK58 отключён") && form.BannerDetail.Contains(".ctr93-work"), form.BannerTitle + " | " + form.BannerDetail);
                form.SetStagesForTest("title", "package");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outPreview);
                Check("banner: fresh output shows no-world state", form.BannerKind == BannerKind.NoWorld && form.BannerTitle.Contains("Экспорт без мира") &&
                    form.BannerDetail.Contains("world_tamriel.osk не создаётся"), form.BannerDetail);

                // ---------- check mode: success and failure ----------
                string outCheck = Path.Combine(_sandbox, "out-check");
                ResetFakeMode("check");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outCheck);
                form.SetStagesForTest("core", "effects", "maps", "ui", "title", "package");
                started = form.TryStart(true, out err);
                Check("check: process started", started, err);
                Check("check: busy state set", form.IsBusy);
                Check("check: cancel enabled while busy", form.CancelButtonEnabled);
                bool done = PumpUntil(delegate { return !form.IsBusy; }, 15000);
                PumpFor(150);
                Check("check: finished", done);
                Check("check: success outcome", form.Outcome == RunOutcome.Success && form.StatusText == "Проверка пройдена", form.Outcome + " / " + form.StatusText);
                Check("check: progress 100", form.ProgressPercent == 100);
                List<StageRow> checkRows = form.RowsCopy();
                Check("check: all stage rows marked done", checkRows.Count == 6 && AllState(checkRows, StageState.Done), RowsSummary(checkRows));
                Check("check: no error shown", form.ErrorText.Length == 0);
                Check("check: backend got --check and all stages", ArgsMatch(_argsFile, _dataDir, outCheck, "core,effects,maps,ui,title,package", true, _sandboxRepo));
                Check("check: backend wrote no work files", !Directory.Exists(outCheck));
                Check("check: log has Russian success line", form.LogContent.Contains("Проверка пройдена") && form.LogContent.Contains("Skyrim LE:"));

                string outCheckBad = Path.Combine(_sandbox, "out-check-bad");
                ResetFakeMode("check");
                SetEnv("CTR_FAKE_CHECK_BAD", "1");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outCheckBad);
                form.SetStagesForTest("core", "title", "package");
                started = form.TryStart(true, out err);
                done = started && PumpUntil(delegate { return !form.IsBusy; }, 15000);
                PumpFor(150);
                Check("check failure: outcome failed", done && form.Outcome == RunOutcome.Failed && form.StatusText == "Проверка не пройдена", form.StatusText);
                Check("check failure: error text from stderr shown", form.ErrorText.Contains("Skyrim - Interface.bsa"), form.ErrorText);
                Check("check failure: log keeps stderr", form.LogContent.Contains("Ошибка: Проверка не пройдена"));
                Check("check failure: args had --check", ArgsMatch(_argsFile, _dataDir, outCheckBad, "core,title,package", true, _sandboxRepo));
                SetEnv("CTR_FAKE_CHECK_BAD", null);

                // ---------- patch export: title + package into existing install ----------
                string outPatch = Path.Combine(_sandbox, "out-patch");
                Directory.CreateDirectory(Path.Combine(outPatch, @"OpenSK58"));
                string worldPath = Path.Combine(outPatch, @"OpenSK58\world_tamriel.osk");
                File.WriteAllText(worldPath, "existing world marker - must stay untouched", new UTF8Encoding(false));
                ResetFakeMode("success");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outPatch);
                form.SetStagesForTest("title", "package");
                Check("patch: banner is patch before run", form.BannerKind == BannerKind.Patch);
                started = form.TryStart(false, out err);
                Check("patch: run started", started, err);
                bool waitPatch = started && PumpUntil(delegate { return !form.IsBusy; }, 20000);
                PumpFor(200);
                Check("patch: finished success", waitPatch && form.Outcome == RunOutcome.Success, form.StatusText);
                Check("patch: status says patch export without world", form.StatusText.Contains("патч-экспорт") && form.StatusText.Contains("без мира"), form.StatusText);
                Check("patch: exported one file -> progress 100", form.ExportedFiles == 1 && form.ProgressPercent == 100, form.ExportedFiles + " / " + form.ProgressPercent);
                List<StageRow> patchRows = form.RowsCopy();
                Check("patch: title and package done with timing", patchRows.Count == 2 && patchRows[0].Key == "title" && patchRows[0].State == StageState.Done &&
                    patchRows[1].Key == "package" && patchRows[1].State == StageState.Done && patchRows[0].Seconds >= 0.0, RowsSummary(patchRows));
                Check("patch: args title,package", ArgsMatch(_argsFile, _dataDir, outPatch, "title,package", false, _sandboxRepo));
                Check("patch: title93.bin exported", File.Exists(Path.Combine(outPatch, @"OpenSK58\title93.bin")));
                Check("patch: world file untouched", File.Exists(worldPath) && File.ReadAllText(worldPath).Contains("must stay untouched"));
                Check("patch: work markers and manifest", File.Exists(Path.Combine(outPatch, @".ctr93-work\title.sha256")) &&
                    File.ReadAllText(Path.Combine(outPatch, "OpenSK58.sha256")).Contains("title93.bin"));
                Check("patch: log shows exported file and done", form.LogContent.Contains("title93.bin") && form.LogContent.Contains("Готово"));
                Check("patch: banner remains patch after run", form.BannerKind == BannerKind.Patch, form.BannerTitle + " | " + form.BannerDetail);

                // ---------- package alone: exports the previously completed title ----------
                ResetFakeMode("success");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outPatch);
                form.SetStagesForTest("package");
                Check("package alone: banner lists completed title", form.BannerKind == BannerKind.Patch && form.BannerDetail.Contains("Ранее завершены:") && form.BannerDetail.Contains("Титульный экран") && form.BannerDetail.Contains("не затрагивается"), form.BannerDetail);
                started = form.TryStart(false, out err);
                waitPatch = started && PumpUntil(delegate { return !form.IsBusy; }, 20000);
                PumpFor(200);
                Check("package alone: success exports title", waitPatch && form.Outcome == RunOutcome.Success && form.ExportedFiles == 1 &&
                    form.StatusText.Contains("патч-экспорт"), form.StatusText);
                Check("package alone: args package only", ArgsMatch(_argsFile, _dataDir, outPatch, "package", false, _sandboxRepo));
                Check("package alone: log contains title93.bin", form.LogContent.Contains("title93.bin"));

                // package alone with nothing completed -> backend error shown in GUI
                string outEmpty = Path.Combine(_sandbox, "out-empty-package");
                ResetFakeMode("success");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outEmpty);
                form.SetStagesForTest("package");
                Check("package alone fresh: banner no-world with no completed stages", form.BannerKind == BannerKind.NoWorld && form.BannerDetail.Contains("нет завершённых этапов"), form.BannerDetail);
                started = form.TryStart(false, out err);
                bool waitEmpty = started && PumpUntil(delegate { return !form.IsBusy; }, 15000);
                PumpFor(200);
                List<StageRow> emptyRows = form.RowsCopy();
                Check("package alone fresh: error from backend shown", waitEmpty && form.Outcome == RunOutcome.Failed && form.StatusText == "Ошибка конвертации" &&
                    form.ErrorText.Contains("Сначала выполните конвертацию"), form.StatusText + " / " + form.ErrorText);
                Check("package alone fresh: package row marked failed", emptyRows.Count == 1 && emptyRows[0].Key == "package" && emptyRows[0].State == StageState.Failed, RowsSummary(emptyRows));
                Check("package alone fresh: error row visible", form.ErrorText.Length > 0 && form.LogContent.Contains("Ошибка: Сначала выполните конвертацию"));

                // ---------- all stages including ui into a fresh output ----------
                string outFull = Path.Combine(_sandbox, "out-full");
                ResetFakeMode("success");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outFull);
                form.SetStagesForTest("core", "effects", "maps", "ui", "title", "package");
                Check("full: banner no-world before run", form.BannerKind == BannerKind.NoWorld);
                started = form.TryStart(false, out err);
                bool waitFull = started && PumpUntil(delegate { return !form.IsBusy; }, 30000);
                PumpFor(250);
                Check("full: success with all six stages", waitFull && form.Outcome == RunOutcome.Success, form.StatusText);
                Check("full: buttons restored after run (open enabled, cancel disabled)", form.OpenButtonEnabled && !form.CancelButtonEnabled,
                    "open=" + form.OpenButtonEnabled + " cancel=" + form.CancelButtonEnabled);
                Check("full: args include ui stage", ArgsMatch(_argsFile, _dataDir, outFull, "core,effects,maps,ui,title,package", false, _sandboxRepo));
                Check("full: exported 33 files", form.ExportedFiles == 33, form.ExportedFiles.ToString());
                Check("full: status says export without world", form.StatusText.Contains("экспорт без мира в OpenSK58") && form.StatusText.Contains("файлов: 33"), form.StatusText);
                List<StageRow> fullRows = form.RowsCopy();
                Check("full: all rows done, progress 100", fullRows.Count == 6 && AllState(fullRows, StageState.Done) && form.ProgressPercent == 100, RowsSummary(fullRows));
                Check("full: ui artifacts exported (24 movies)", File.Exists(Path.Combine(outFull, @"OpenSK58\movie01.oswz")) &&
                    File.Exists(Path.Combine(outFull, @"OpenSK58\movie24.oswz")) && File.Exists(Path.Combine(outFull, @"OpenSK58\title93.bin")) &&
                    File.Exists(Path.Combine(outFull, @"OpenSK58\records.osk")));
                Check("full: world file was not created", !File.Exists(Path.Combine(outFull, @"OpenSK58\world_tamriel.osk")));
                Check("full: manifest has 33 lines", File.Exists(Path.Combine(outFull, "OpenSK58.sha256")) &&
                    File.ReadAllLines(Path.Combine(outFull, "OpenSK58.sha256")).Length == 33);
                Check("full: log shows movie and completion", form.LogContent.Contains("movie24.oswz") && form.LogContent.Contains("Готово"));
                Check("full: banner after run still no-world (now with completed list)", form.BannerKind == BannerKind.NoWorld && form.BannerDetail.Contains("world_tamriel.osk"), form.BannerDetail);

                // source folder mismatch warning
                string altData = Path.Combine(_sandbox, @"Skyrim2\Data");
                Directory.CreateDirectory(altData);
                File.WriteAllText(Path.Combine(altData, "Skyrim.esm"), "", new UTF8Encoding(false));
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, altData, outPatch);
                form.SetStagesForTest("package");
                Check("banner: warns when work folder belongs to another Data", form.BannerDetail.Contains("другой папки Data"), form.BannerDetail);

                // ---------- error run ----------
                string outError = Path.Combine(_sandbox, "out-error");
                ResetFakeMode("error");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outError);
                form.SetStagesForTest("effects", "title", "package");
                started = form.TryStart(false, out err);
                bool waitError = started && PumpUntil(delegate { return !form.IsBusy; }, 15000);
                PumpFor(200);
                Check("error: run starts and finishes", started && waitError);
                Check("error: status and outcome failed", form.Outcome == RunOutcome.Failed && form.StatusText == "Ошибка конвертации" &&
                    form.StatusText.IndexOf("Ошибк", StringComparison.Ordinal) >= 0, form.StatusText);
                Check("error: error text from stderr shown in GUI", form.ErrorText.Contains("Нет файла: build/ctr58/meshes.osk"), form.ErrorText);
                List<StageRow> errRows = form.RowsCopy();
                Check("error: failed stage marked, later stages pending", errRows.Count == 3 && errRows[0].Key == "effects" && errRows[0].State == StageState.Failed &&
                    errRows[1].State == StageState.Pending && errRows[2].State == StageState.Pending, RowsSummary(errRows));
                Check("error: log keeps traceback/stderr text", form.LogContent.Contains("meshes.osk") && form.LogContent.Contains("Ошибка"));
                Check("error: args effects,title,package", ArgsMatch(_argsFile, _dataDir, outError, "effects,title,package", false, _sandboxRepo));

                // ---------- cancel run and child process cleanup ----------
                string outCancel = Path.Combine(_sandbox, "out-cancel");
                ResetFakeMode("hang");
                SetEnv("CTR_FAKE_CHILD_PID", _childPidFile);
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outCancel);
                form.SetStagesForTest("core", "package");
                started = form.TryStart(false, out err);
                bool hangReady = started && PumpUntil(delegate
                {
                    return form.RunningRow != null && form.RunningRow.Key == "core" && File.Exists(_childPidFile);
                }, 10000);
                Check("cancel: hanging stage running with child process", hangReady && form.IsBusy && form.RunningRow != null && form.RunningRow.Key == "core",
                    form.RunningRow == null ? "no running row" : form.RunningRow.Key);
                int childPid = -1;
                if (File.Exists(_childPidFile))
                {
                    try { childPid = int.Parse(File.ReadAllText(_childPidFile).Trim()); } catch (Exception) { }
                }
                Check("cancel: child pid recorded and alive", childPid > 0 && IsProcessAlive(childPid), childPid.ToString());
                Stopwatch cancelWatch = Stopwatch.StartNew();
                form.CancelForTest();
                bool waitCancel = PumpUntil(delegate { return !form.IsBusy; }, 6000);
                cancelWatch.Stop();
                PumpFor(250);
                Check("cancel: UI returned to idle quickly", waitCancel && cancelWatch.ElapsedMilliseconds < 5000, cancelWatch.ElapsedMilliseconds + " ms");
                Check("cancel: outcome cancelled", form.Outcome == RunOutcome.Cancelled && form.StatusText.Contains("Отменено"), form.StatusText);
                List<StageRow> cancelRows = form.RowsCopy();
                Check("cancel: running row cancelled, package still pending", cancelRows.Count == 2 && cancelRows[0].State == StageState.Cancelled && cancelRows[1].State == StageState.Pending, RowsSummary(cancelRows));
                bool childGone = PumpUntil(delegate { return !IsProcessAlive(childPid); }, 3000);
                Check("cancel: child process tree killed", childPid > 0 && childGone);
                Check("cancel: log records cancellation", form.LogContent.Contains("Отменено пользователем"));
                Check("cancel: no error box on cancel", form.ErrorText.Length == 0);
                SetEnv("CTR_FAKE_CHILD_PID", null);

                // a new run works after cancellation
                string outAfterCancel = Path.Combine(_sandbox, "out-after-cancel");
                ResetFakeMode("success");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outAfterCancel);
                form.SetStagesForTest("core", "package");
                started = form.TryStart(false, out err);
                bool waitAfter = started && PumpUntil(delegate { return !form.IsBusy; }, 15000);
                PumpFor(200);
                Check("cancel: next run works after cancel", waitAfter && form.Outcome == RunOutcome.Success && form.ExportedFiles == 3 && form.StatusText.Contains("экспорт без мира"), form.StatusText + " / " + form.ExportedFiles);

                // ---------- spaces and Cyrillic in paths, UTF-8 output ----------
                string cyrBase = Path.Combine(_sandbox, "Тест Папка");
                string cyrData = Path.Combine(cyrBase, @"Skyrim Data\Data");
                string cyrOut = Path.Combine(cyrBase, "Мой вывод");
                Directory.CreateDirectory(cyrData);
                File.WriteAllText(Path.Combine(cyrData, "Skyrim.esm"), "", new UTF8Encoding(false));
                ResetFakeMode("success");
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, cyrData, cyrOut);
                form.SetStagesForTest("title", "package");
                started = form.TryStart(false, out err);
                bool waitCyr = started && PumpUntil(delegate { return !form.IsBusy; }, 15000);
                PumpFor(250);
                Check("unicode: run with spaces and Cyrillic paths succeeds", waitCyr && form.Outcome == RunOutcome.Success, form.StatusText + " / " + err);
                Check("unicode: args preserved exactly", ArgsMatch(_argsFile, cyrData, cyrOut, "title,package", false, _sandboxRepo));
                Check("unicode: exported file exists on disk", File.Exists(Path.Combine(cyrOut, @"OpenSK58\title93.bin")));
                Check("unicode: UTF-8 output decoded in log", form.LogContent.Contains("тестовый вывод") && form.LogContent.Contains("Готово"));

                // ---------- window layout sanity ----------
                form.SetTestEnvironment(_sandboxRepo, _pythonPath, _pythonVersion, _dataDir, outPatch);
                form.SetStagesForTest("core", "effects", "maps", "ui", "title", "package");
                PumpFor(150);
                Check("layout: stage list shows six rows", form.StageListHeight >= 6 * 22, form.StageListHeight.ToString());
                Check("layout: log box has usable height", form.LogHeight >= 90, form.LogHeight.ToString());

                form.Close();
                Application.DoEvents();
                form = null;

                // ---------- screenshot demo ----------
                if (!string.IsNullOrEmpty(screenshotPath))
                {
                    ResetFakeEnvironment();
                    bool shotOk = RunScreenshotDemo(screenshotPath);
                    if (!shotOk) _failed++;
                    else _passed++;
                }
            }
            catch (Exception ex)
            {
                _failed++;
                Report("FAIL  selftest exception: " + ex);
            }
            finally
            {
                try { if (form != null) { if (form.IsBusy) form.CancelForTest(); form.Close(); form.Dispose(); } } catch (Exception) { }
                ResetFakeEnvironment();
                try
                {
                    if (!string.IsNullOrEmpty(_sandbox) && Directory.Exists(_sandbox) && _sandbox.StartsWith(_exeDir, StringComparison.OrdinalIgnoreCase))
                        Directory.Delete(_sandbox, true);
                }
                catch (Exception) { }
                WriteReport(reportPath);
            }
            return _failed == 0 ? 0 : 2;
        }

        private static string[] KeysOf(List<StageRow> rows)
        {
            string[] keys = new string[rows.Count];
            for (int i = 0; i < rows.Count; i++) keys[i] = rows[i].Key;
            return keys;
        }

        private static bool AllState(List<StageRow> rows, StageState state)
        {
            foreach (StageRow r in rows) if (r.State != state) return false;
            return true;
        }

        private static string RowsSummary(List<StageRow> rows)
        {
            StringBuilder sb = new StringBuilder();
            foreach (StageRow r in rows)
            {
                if (sb.Length > 0) sb.Append("; ");
                sb.Append(r.Key).Append("=").Append(r.State);
            }
            return sb.ToString();
        }

        private bool ArgsMatch(string argsFile, string dataDir, string outputDir, string stages, bool check, string expectedCwd)
        {
            try
            {
                if (!File.Exists(argsFile)) return false;
                string json = File.ReadAllText(argsFile, Encoding.UTF8);
                string data = JsonString(json, "data");
                string output = JsonString(json, "output");
                string raw = JsonString(json, "stages_raw");
                string cwd = JsonString(json, "cwd");
                string[] stageList = JsonStringArray(json, "stages");
                string[] argv = JsonStringArray(json, "argv");
                bool hasCheck = false;
                foreach (string a in argv) if (a == "--check") hasCheck = true;
                bool ok = SamePath(data, dataDir) && SamePath(output, outputDir) && raw == stages &&
                    SamePath(cwd, expectedCwd) && hasCheck == check && JsonBool(json, "check") == check;
                if (!ok)
                {
                    Info("args mismatch: data=" + data + " output=" + output + " raw=" + raw + " cwd=" + cwd +
                        " check=" + JsonBool(json, "check") + " argv=" + Join(argv));
                }
                return ok;
            }
            catch (Exception ex)
            {
                Info("args read exception: " + ex.Message);
                return false;
            }
        }

        // ------------------------------------------------------------------ screenshot demo

        private bool RunScreenshotDemo(string screenshotPath)
        {
            string demo = Path.Combine(_exeDir, "demo");
            MainForm form = null;
            try
            {
                if (Directory.Exists(demo)) Directory.Delete(demo, true);
                string demoRepo = Path.Combine(demo, "repo");
                string ctrDir = Path.Combine(demoRepo, @"engine\app\ctr");
                Directory.CreateDirectory(ctrDir);
                File.Copy(_fakeSource, Path.Combine(ctrDir, "convert93.py"), true);
                string demoData = Path.Combine(demo, @"Skyrim\Data");
                Directory.CreateDirectory(demoData);
                File.WriteAllText(Path.Combine(demoData, "Skyrim.esm"), "", new UTF8Encoding(false));
                string demoOut = Path.Combine(demo, "output");
                Directory.CreateDirectory(Path.Combine(demoOut, @"OpenSK58"));
                File.WriteAllText(Path.Combine(demoOut, @"OpenSK58\world_tamriel.osk"),
                    "placeholder: existing install marker (demo only)\n", new UTF8Encoding(false));

                ResetFakeMode("slow");
                SetEnv("CTR_FAKE_DELAY", "0.4");
                SetEnv("CTR_FAKE_ARGS_FILE", Path.Combine(demo, "args.json"));

                form = new MainForm(new AppSettings(), false, true);
                form.StartPosition = FormStartPosition.CenterScreen;
                form.Show();
                form.Activate();
                Application.DoEvents();
                form.SetTestEnvironment(demoRepo, _pythonPath, _pythonVersion, demoData, demoOut);
                form.SetStagesForTest("core", "ui", "title", "package");
                form.Activate();
                PumpFor(250);

                string err;
                if (!form.TryStart(false, out err))
                    throw new Exception("demo run did not start: " + err);
                bool mid = PumpUntil(delegate
                {
                    return form.RunningRow != null && form.RunningRow.Key == "title" && form.RunningRow.ElapsedSeconds(DateTime.Now) >= 0.55;
                }, 15000);
                PumpFor(120);
                string method;
                bool savedMid = CaptureForm(form, screenshotPath, out method);
                Check("screenshot: mid-run GUI image captured", mid && savedMid, "mid=" + mid + " method=" + method + " path=" + screenshotPath);
                Info("screenshot: " + screenshotPath + " (" + method + ")");

                bool finished = PumpUntil(delegate { return !form.IsBusy; }, 20000);
                PumpFor(400);
                Check("screenshot: demo conversion finished", finished && form.Outcome == RunOutcome.Success && form.ExportedFiles == 28, form.StatusText + " / " + form.ExportedFiles);
                string donePath = Path.Combine(Path.GetDirectoryName(screenshotPath), "screenshot-done.png");
                string method2;
                bool savedDone = CaptureForm(form, donePath, out method2);
                Check("screenshot: finished GUI image captured", savedDone, "method=" + method2);
                Info("screenshot: " + donePath + " (" + method2 + ")");
                form.Close();
                Application.DoEvents();
                form.Dispose();
                form = null;
                ResetFakeEnvironment();
                return mid && savedMid && finished && savedDone;
            }
            catch (Exception ex)
            {
                Report("FAIL  screenshot demo exception: " + ex.Message);
                return false;
            }
            finally
            {
                try { if (form != null) { if (form.IsBusy) form.CancelForTest(); form.Close(); form.Dispose(); } } catch (Exception) { }
                ResetFakeEnvironment();
            }
        }

        private static bool HasImageVariation(Bitmap bmp)
        {
            HashSet<int> colors = new HashSet<int>();
            int stepX = Math.Max(1, bmp.Width / 40);
            int stepY = Math.Max(1, bmp.Height / 40);
            for (int y = 0; y < bmp.Height; y += stepY)
            {
                for (int x = 0; x < bmp.Width; x += stepX)
                {
                    Color c = bmp.GetPixel(x, y);
                    colors.Add(c.ToArgb());
                    if (colors.Count > 12) return true;
                }
            }
            return colors.Count > 12;
        }

        /// <summary>Checks that an image really shows our dark header and dark log box, not some other window.</summary>
        private static bool LooksLikeOurWindow(Bitmap bmp)
        {
            if (bmp == null || bmp.Width < 400 || bmp.Height < 400) return false;
            if (!HasImageVariation(bmp)) return false;
            int headerDark = 0, logDark = 0;
            // Header band: dark navy pixels near the top (below a possible title bar).
            int top = Math.Min(70, bmp.Height / 8);
            int headerEnd = Math.Min(bmp.Height, top + 80);
            for (int y = top; y < headerEnd; y += 3)
            {
                for (int x = 30; x < Math.Min(bmp.Width - 160, 400); x += 5)
                {
                    Color c = bmp.GetPixel(x, y);
                    if (c.R < 60 && c.G < 85 && c.B < 130) headerDark++;
                }
            }
            // Log box: dark slate pixels in the lower half.
            int logTop = bmp.Height / 2;
            for (int y = logTop; y < bmp.Height; y += 4)
            {
                for (int x = 20; x < bmp.Width - 20; x += 8)
                {
                    Color c = bmp.GetPixel(x, y);
                    if (c.R < 35 && c.G < 45 && c.B < 70) logDark++;
                }
            }
            return headerDark > 40 && logDark > 120;
        }

        private static Bitmap CapturePrintWindow(IntPtr hwnd, int width, int height, uint flags)
        {
            try
            {
                Bitmap bmp = new Bitmap(width, height, PixelFormat.Format32bppArgb);
                using (Graphics g = Graphics.FromImage(bmp))
                {
                    IntPtr hdc = g.GetHdc();
                    bool ok;
                    try { ok = PrintWindow(hwnd, hdc, flags); }
                    finally { g.ReleaseHdc(hdc); }
                    if (!ok) { bmp.Dispose(); return null; }
                }
                return bmp;
            }
            catch (Exception)
            {
                return null;
            }
        }

        private static bool CaptureForm(MainForm form, string path, out string method)
        {
            method = "none";
            form.Refresh();
            PumpFor(160);
            Bitmap bmp = null;
            IntPtr hwnd = form.Handle;
            RECT wr;
            int w = form.Width, h = form.Height;
            if (GetWindowRect(hwnd, out wr))
            {
                int rw = wr.Right - wr.Left, rh = wr.Bottom - wr.Top;
                if (rw > 200 && rh > 200) { w = rw; h = rh; }
            }
            // PrintWindow draws our own window through DWM, even when other windows cover it on the desktop.
            uint[] flags = new uint[] { 2u, 0u };
            foreach (uint flag in flags)
            {
                Bitmap shot = CapturePrintWindow(hwnd, w, h, flag);
                if (shot != null && LooksLikeOurWindow(shot))
                {
                    bmp = shot;
                    method = flag == 2u ? "printwindow-full" : "printwindow";
                    break;
                }
                if (shot != null) shot.Dispose();
            }
            if (bmp == null)
            {
                try
                {
                    Bitmap draw = new Bitmap(form.Width, form.Height);
                    form.DrawToBitmap(draw, new Rectangle(0, 0, form.Width, form.Height));
                    if (LooksLikeOurWindow(draw))
                    {
                        bmp = draw;
                        method = "drawtobitmap";
                    }
                    else draw.Dispose();
                }
                catch (Exception) { }
            }
            if (bmp == null) return false;
            try
            {
                string dir = Path.GetDirectoryName(path);
                if (!string.IsNullOrEmpty(dir) && !Directory.Exists(dir)) Directory.CreateDirectory(dir);
                bmp.Save(path, ImageFormat.Png);
                return File.Exists(path) && new FileInfo(path).Length > 1000;
            }
            catch (Exception)
            {
                return false;
            }
            finally
            {
                bmp.Dispose();
            }
        }
    }
}
