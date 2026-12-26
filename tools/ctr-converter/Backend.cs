using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using Microsoft.Win32;

namespace OpenSkCtrConverter
{
    internal enum OutputEventKind
    {
        StdoutLine,
        StderrLine,
        Exited
    }

    internal sealed class OutputEvent
    {
        public OutputEventKind Kind;
        public string Line;
        public int ExitCode;
    }

    internal sealed class ProcessRunner
    {
        private readonly ConcurrentQueue<OutputEvent> _events = new ConcurrentQueue<OutputEvent>();
        private Process _proc;
        private Thread _outThread;
        private Thread _errThread;
        private Thread _waitThread;
        private volatile bool _cancelRequested;
        private int _exitCode = -1;
        private volatile bool _running;

        public ConcurrentQueue<OutputEvent> Events { get { return _events; } }
        public bool IsRunning { get { return _running; } }
        public bool CancelRequested { get { return _cancelRequested; } }
        public int ProcessId { get { return _proc == null ? -1 : _proc.Id; } }

        public bool Start(string fileName, string arguments, string workingDirectory,
                          IDictionary<string, string> environment, out string error)
        {
            error = null;
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo();
                psi.FileName = fileName;
                psi.Arguments = arguments;
                psi.WorkingDirectory = workingDirectory;
                psi.UseShellExecute = false;
                psi.CreateNoWindow = true;
                psi.WindowStyle = ProcessWindowStyle.Hidden;
                psi.RedirectStandardOutput = true;
                psi.RedirectStandardError = true;
                psi.RedirectStandardInput = false;
                psi.StandardOutputEncoding = new UTF8Encoding(false, false);
                psi.StandardErrorEncoding = new UTF8Encoding(false, false);
                if (environment != null)
                {
                    foreach (KeyValuePair<string, string> kv in environment)
                        psi.EnvironmentVariables[kv.Key] = kv.Value;
                }
                Process p = new Process();
                p.StartInfo = psi;
                if (!p.Start())
                {
                    error = "Не удалось запустить процесс.";
                    return false;
                }
                _proc = p;
                _running = true;
                _outThread = new Thread(delegate() { ReadStream(p.StandardOutput, OutputEventKind.StdoutLine); });
                _outThread.IsBackground = true;
                _outThread.Name = "ctr-stdout";
                _errThread = new Thread(delegate() { ReadStream(p.StandardError, OutputEventKind.StderrLine); });
                _errThread.IsBackground = true;
                _errThread.Name = "ctr-stderr";
                _outThread.Start();
                _errThread.Start();
                _waitThread = new Thread(WaitForExit);
                _waitThread.IsBackground = true;
                _waitThread.Name = "ctr-wait";
                _waitThread.Start();
                return true;
            }
            catch (Exception ex)
            {
                error = ex.Message;
                _running = false;
                return false;
            }
        }

        private void ReadStream(StreamReader reader, OutputEventKind kind)
        {
            try
            {
                string line;
                while ((line = reader.ReadLine()) != null)
                {
                    OutputEvent e = new OutputEvent();
                    e.Kind = kind;
                    e.Line = line;
                    _events.Enqueue(e);
                }
            }
            catch (Exception)
            {
                // The pipe closes when the process or a child is stopped.
            }
        }

        private void WaitForExit()
        {
            int code = -1;
            try
            {
                _proc.WaitForExit();
                code = _proc.ExitCode;
            }
            catch (Exception)
            {
                code = -1;
            }
            try { if (_outThread != null) _outThread.Join(1500); } catch (Exception) { }
            try { if (_errThread != null) _errThread.Join(1500); } catch (Exception) { }
            _exitCode = code;
            _running = false;
            OutputEvent e = new OutputEvent();
            e.Kind = OutputEventKind.Exited;
            e.ExitCode = code;
            _events.Enqueue(e);
        }

        public void Cancel()
        {
            _cancelRequested = true;
            if (_proc == null || !_running)
                return;
            int pid = -1;
            try { pid = _proc.Id; } catch (Exception) { }
            if (pid <= 0)
                return;
            ThreadPool.QueueUserWorkItem(delegate(object state)
            {
                int processId = (int)state;
                try
                {
                    ProcessStartInfo psi = new ProcessStartInfo();
                    psi.FileName = "taskkill.exe";
                    psi.Arguments = "/PID " + processId.ToString() + " /T /F";
                    psi.UseShellExecute = false;
                    psi.CreateNoWindow = true;
                    psi.WindowStyle = ProcessWindowStyle.Hidden;
                    psi.RedirectStandardOutput = true;
                    psi.RedirectStandardError = true;
                    using (Process killer = Process.Start(psi))
                    {
                        if (killer != null)
                        {
                            try { killer.StandardOutput.ReadToEnd(); } catch (Exception) { }
                            try { killer.StandardError.ReadToEnd(); } catch (Exception) { }
                            killer.WaitForExit(4000);
                        }
                    }
                }
                catch (Exception)
                {
                    try
                    {
                        if (_proc != null && !_proc.HasExited)
                            _proc.Kill();
                    }
                    catch (Exception) { }
                }
            }, pid);
        }
    }

    internal sealed class PythonInfo
    {
        public string Path;
        public string Version;
    }

    internal static class Backend
    {
        public const string BackendRelative = @"engine\app\ctr\convert93.py";
        public const string BackendArgumentPath = "engine/app/ctr/convert93.py";
        public const string MarkerRelative = @"engine\app\ctr\convert93.py";

        // Same order as STAGES in engine/app/ctr/convert93.py, so [i/n] lines match the rows.
        public static readonly string[] StageOrder = new string[] { "core", "effects", "maps", "ui", "title", "package" };
        public static readonly string[] DataStages = new string[] { "core", "effects", "maps", "ui", "title" };

        public static string StageTitle(string key)
        {
            switch (key)
            {
                case "core": return "Ядро";
                case "effects": return "Эффекты";
                case "maps": return "Карты";
                case "ui": return "Видеоролики (UI)";
                case "title": return "Титульный экран";
                case "package": return "Экспорт в OpenSK58";
                default: return key;
            }
        }

        public static int StageIndex(string key)
        {
            for (int i = 0; i < StageOrder.Length; i++)
                if (StageOrder[i] == key) return i;
            return -1;
        }

        public static string QuoteArg(string arg)
        {
            if (arg == null) return "\"\"";
            if (arg.Length > 0 && arg.IndexOfAny(new char[] { ' ', '\t', '\n', '\v', '"' }) < 0)
                return arg;
            StringBuilder sb = new StringBuilder();
            sb.Append('"');
            int backslashes = 0;
            for (int i = 0; i < arg.Length; i++)
            {
                char c = arg[i];
                if (c == '\\')
                {
                    backslashes++;
                }
                else if (c == '"')
                {
                    sb.Append('\\', backslashes * 2 + 1);
                    sb.Append('"');
                    backslashes = 0;
                }
                else
                {
                    if (backslashes > 0) { sb.Append('\\', backslashes); backslashes = 0; }
                    sb.Append(c);
                }
            }
            if (backslashes > 0) sb.Append('\\', backslashes * 2);
            sb.Append('"');
            return sb.ToString();
        }

        public static string BuildArguments(string pythonPath, string scriptRelative, string dataDir,
                                            string outputDir, IEnumerable<string> stages, bool check)
        {
            List<string> args = new List<string>();
            args.Add("-u");
            args.Add("-X");
            args.Add("utf8");
            args.Add(scriptRelative);
            args.Add("--data");
            args.Add(dataDir);
            args.Add("--output");
            args.Add(outputDir);
            args.Add("--stages");
            args.Add(string.Join(",", new List<string>(stages).ToArray()));
            if (check) args.Add("--check");
            StringBuilder sb = new StringBuilder();
            for (int i = 0; i < args.Count; i++)
            {
                if (i > 0) sb.Append(' ');
                sb.Append(QuoteArg(args[i]));
            }
            return sb.ToString();
        }

        public static Dictionary<string, string> ChildEnvironment()
        {
            Dictionary<string, string> env = new Dictionary<string, string>();
            env["PYTHONUTF8"] = "1";
            env["PYTHONIOENCODING"] = "utf-8";
            env["PYTHONUNBUFFERED"] = "1";
            return env;
        }

        public static string FindRootFrom(string startDir)
        {
            if (string.IsNullOrWhiteSpace(startDir)) return null;
            try
            {
                if (!Directory.Exists(startDir)) return null;
                DirectoryInfo dir = new DirectoryInfo(startDir);
                for (int depth = 0; depth < 12 && dir != null; depth++)
                {
                    string marker = Path.Combine(dir.FullName, MarkerRelative);
                    if (File.Exists(marker))
                        return dir.FullName;
                    dir = dir.Parent;
                }
            }
            catch (Exception) { }
            return null;
        }

        public static string DiscoverRoot(string exePath, string savedRoot, string currentDir)
        {
            string root = null;
            try
            {
                string exeDir = Path.GetDirectoryName(Path.GetFullPath(exePath));
                if (!string.IsNullOrEmpty(exeDir) && Directory.Exists(exeDir))
                    root = FindRootFrom(exeDir);
            }
            catch (Exception) { }
            if (root != null) return root;
            if (!string.IsNullOrWhiteSpace(savedRoot) && File.Exists(Path.Combine(savedRoot, MarkerRelative)))
                return Path.GetFullPath(savedRoot);
            root = FindRootFrom(currentDir);
            if (root != null) return root;
            return null;
        }

        private static string RunCapture(string fileName, string arguments, int timeoutMs, out int exitCode)
        {
            exitCode = -1;
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo();
                psi.FileName = fileName;
                psi.Arguments = arguments;
                psi.UseShellExecute = false;
                psi.CreateNoWindow = true;
                psi.WindowStyle = ProcessWindowStyle.Hidden;
                psi.RedirectStandardOutput = true;
                psi.RedirectStandardError = true;
                psi.RedirectStandardInput = false;
                psi.StandardOutputEncoding = Encoding.UTF8;
                psi.StandardErrorEncoding = Encoding.UTF8;
                using (Process p = Process.Start(psi))
                {
                    if (p == null) return null;
                    string stdout = p.StandardOutput.ReadToEnd();
                    string stderr = p.StandardError.ReadToEnd();
                    if (!p.WaitForExit(timeoutMs))
                    {
                        try { p.Kill(); } catch (Exception) { }
                        return null;
                    }
                    exitCode = p.ExitCode;
                    return stdout + stderr;
                }
            }
            catch (Exception)
            {
                return null;
            }
        }

        private static readonly Regex VersionRegex = new Regex(@"^\s*(\d+)\.(\d+)\.(\d+)", RegexOptions.Compiled);

        public static bool ValidatePython(string path, out PythonInfo info)
        {
            info = null;
            if (string.IsNullOrWhiteSpace(path) || !File.Exists(path))
                return false;
            int code;
            string output = RunCapture(path, "-c \"import sys; print('%d.%d.%d' % sys.version_info[:3])\"", 4000, out code);
            if (code != 0 || output == null) return false;
            Match m = VersionRegex.Match(output);
            if (!m.Success) return false;
            int major = int.Parse(m.Groups[1].Value);
            if (major != 3) return false;
            info = new PythonInfo();
            info.Path = Path.GetFullPath(path);
            info.Version = m.Groups[0].Value.Trim();
            return true;
        }

        public static PythonInfo DiscoverPython(string savedPath)
        {
            PythonInfo info;
            if (!string.IsNullOrWhiteSpace(savedPath) && ValidatePython(savedPath, out info))
                return info;

            // The py launcher tells us which python.exe it would run.
            string[] launchers = new string[] {
                Path.Combine(Environment.SystemDirectory, "py.exe"),
                Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows), "py.exe")
            };
            foreach (string launcher in launchers)
            {
                if (!File.Exists(launcher)) continue;
                int code;
                string output = RunCapture(launcher,
                    "-3 -c \"import sys; print(sys.executable); print('%d.%d.%d' % sys.version_info[:3])\"", 5000, out code);
                if (code == 0 && !string.IsNullOrEmpty(output))
                {
                    string[] lines = output.Replace("\r", "").Split(new char[] { '\n' }, StringSplitOptions.RemoveEmptyEntries);
                    if (lines.Length >= 2)
                    {
                        string exe = lines[0].Trim();
                        if (File.Exists(exe) && ValidatePython(exe, out info))
                            return info;
                    }
                }
            }

            List<string> candidates = new List<string>();
            // python.exe on PATH, skipping the Microsoft Store alias stub.
            int whereCode;
            string whereOut = RunCapture("where.exe", "python.exe", 3000, out whereCode);
            if (whereOut != null)
            {
                foreach (string raw in whereOut.Replace("\r", "").Split(new char[] { '\n' }, StringSplitOptions.RemoveEmptyEntries))
                {
                    string p = raw.Trim();
                    if (p.Length == 0) continue;
                    if (p.IndexOf("\\WindowsApps\\", StringComparison.OrdinalIgnoreCase) >= 0) continue;
                    candidates.Add(p);
                }
            }
            string local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            string programFiles = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
            string programFilesX86 = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86);
            string systemRoot = Path.GetPathRoot(Environment.SystemDirectory);
            AddGlob(candidates, Path.Combine(local, @"Programs\Python"), "Python3*");
            AddGlob(candidates, programFiles, "Python3*");
            AddGlob(candidates, programFilesX86, "Python3*");
            if (!string.IsNullOrEmpty(systemRoot)) AddGlob(candidates, systemRoot, "Python3*");

            PythonInfo best = null;
            Version bestVersion = null;
            List<string> seen = new List<string>();
            foreach (string candidate in candidates)
            {
                string full;
                try { full = Path.GetFullPath(candidate); } catch (Exception) { continue; }
                if (!File.Exists(full)) continue;
                bool dup = false;
                foreach (string s in seen) if (string.Equals(s, full, StringComparison.OrdinalIgnoreCase)) { dup = true; break; }
                if (dup) continue;
                seen.Add(full);
                PythonInfo found;
                if (!ValidatePython(full, out found)) continue;
                Version v;
                if (!Version.TryParse(found.Version, out v)) v = new Version(0, 0);
                if (best == null || v > bestVersion)
                {
                    best = found;
                    bestVersion = v;
                }
            }
            return best;
        }

        private static void AddGlob(List<string> candidates, string parent, string pattern)
        {
            try
            {
                if (string.IsNullOrEmpty(parent) || !Directory.Exists(parent)) return;
                string[] dirs = Directory.GetDirectories(parent, pattern);
                Array.Sort(dirs, StringComparer.OrdinalIgnoreCase);
                Array.Reverse(dirs);
                foreach (string dir in dirs)
                {
                    string exe = Path.Combine(dir, "python.exe");
                    if (File.Exists(exe)) candidates.Add(exe);
                }
            }
            catch (Exception) { }
        }

        public static string FindSkyrimData()
        {
            List<string> steamPaths = new List<string>();
            try
            {
                using (RegistryKey k = Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam"))
                {
                    if (k != null)
                    {
                        object v = k.GetValue("SteamPath");
                        if (v != null) steamPaths.Add(v.ToString());
                    }
                }
            }
            catch (Exception) { }
            try
            {
                using (RegistryKey k = Registry.LocalMachine.OpenSubKey(@"SOFTWARE\WOW6432Node\Valve\Steam"))
                {
                    if (k != null)
                    {
                        object v = k.GetValue("InstallPath");
                        if (v != null) steamPaths.Add(v.ToString());
                    }
                }
            }
            catch (Exception) { }
            try
            {
                using (RegistryKey k = Registry.LocalMachine.OpenSubKey(@"SOFTWARE\Valve\Steam"))
                {
                    if (k != null)
                    {
                        object v = k.GetValue("InstallPath");
                        if (v != null) steamPaths.Add(v.ToString());
                    }
                }
            }
            catch (Exception) { }

            List<string> libraries = new List<string>();
            foreach (string raw in steamPaths)
            {
                string steam = raw.Replace('/', '\\').Trim();
                if (steam.Length == 0) continue;
                libraries.Add(steam);
                ReadLibraryFolders(Path.Combine(steam, @"steamapps\libraryfolders.vdf"), libraries);
            }
            libraries.Add(@"C:\Program Files (x86)\Steam");
            libraries.Add(@"C:\Program Files\Steam");

            List<string> seen = new List<string>();
            foreach (string lib in libraries)
            {
                string data;
                try { data = Path.GetFullPath(Path.Combine(lib, @"steamapps\common\Skyrim\Data")); }
                catch (Exception) { continue; }
                bool dup = false;
                foreach (string s in seen) if (string.Equals(s, data, StringComparison.OrdinalIgnoreCase)) { dup = true; break; }
                if (dup) continue;
                seen.Add(data);
                if (File.Exists(Path.Combine(data, "Skyrim.esm")))
                    return data;
            }
            return null;
        }

        private static void ReadLibraryFolders(string vdf, List<string> libraries)
        {
            try
            {
                if (!File.Exists(vdf)) return;
                string text = File.ReadAllText(vdf);
                MatchCollection paths = Regex.Matches(text, "\"path\"\\s+\"([^\"]+)\"", RegexOptions.IgnoreCase);
                foreach (Match m in paths)
                {
                    string p = m.Groups[1].Value.Replace(@"\\", @"\");
                    if (p.Length > 0) libraries.Add(p);
                }
                foreach (string line in text.Replace("\r", "").Split('\n'))
                {
                    Match m = Regex.Match(line, "^\\s*\"\\d+\"\\s+\"([A-Za-z]:[^\"]+)\"");
                    if (m.Success)
                    {
                        string p = m.Groups[1].Value.Replace(@"\\", @"\");
                        libraries.Add(p);
                    }
                }
            }
            catch (Exception) { }
        }
    }
}
