using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace OpenSkCtrConverter
{
    internal sealed class AppSettings
    {
        public string DataDir = "";
        public string OutputDir = "";
        public string ProjectRoot = "";
        public string PythonPath = "";
        public string Stages = "";

        public static string ConfigPath
        {
            get
            {
                string appData = Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData);
                return Path.Combine(appData, "OpenSK3DS", "ctr-converter.ini");
            }
        }

        public static AppSettings Load()
        {
            AppSettings s = new AppSettings();
            try
            {
                string path = ConfigPath;
                if (!File.Exists(path)) return s;
                foreach (string raw in File.ReadAllLines(path, Encoding.UTF8))
                {
                    string line = raw.Trim();
                    if (line.Length == 0 || line.StartsWith("#") || line.StartsWith(";")) continue;
                    int eq = line.IndexOf('=');
                    if (eq <= 0) continue;
                    string key = line.Substring(0, eq).Trim();
                    string value = line.Substring(eq + 1).Trim();
                    if (key == "data") s.DataDir = value;
                    else if (key == "output") s.OutputDir = value;
                    else if (key == "root") s.ProjectRoot = value;
                    else if (key == "python") s.PythonPath = value;
                    else if (key == "stages") s.Stages = value;
                }
            }
            catch (Exception) { }
            return s;
        }

        public void Save()
        {
            try
            {
                string path = ConfigPath;
                string dir = Path.GetDirectoryName(path);
                if (!Directory.Exists(dir)) Directory.CreateDirectory(dir);
                StringBuilder sb = new StringBuilder();
                sb.AppendLine("# OpenSK 3DS — конвертер (настройки окна)");
                sb.AppendLine("data=" + DataDir);
                sb.AppendLine("output=" + OutputDir);
                sb.AppendLine("root=" + ProjectRoot);
                sb.AppendLine("python=" + PythonPath);
                sb.AppendLine("stages=" + Stages);
                string tmp = path + ".tmp";
                File.WriteAllText(tmp, sb.ToString(), new UTF8Encoding(false));
                if (File.Exists(path)) File.Delete(path);
                File.Move(tmp, path);
            }
            catch (Exception) { }
        }
    }
}
