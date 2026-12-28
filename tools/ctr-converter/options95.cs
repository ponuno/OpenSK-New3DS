using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Threading;
using System.Windows.Forms;

namespace OpenSkPortable
{
    internal sealed partial class PortableForm
    {
        private readonly string[] _profiles = { "Performance", "Balanced", "Quality" };
        private readonly string[] _stages = { "core", "motion", "actors", "effects", "world", "textures", "light95", "maps", "fx95", "ui", "skin95", "etc1", "audio", "voices" };
        private readonly long[,] _estimate = new long[3, 2];
        private readonly Label[] _captions = new Label[4];
        private readonly ComboBox[] _choices = new ComboBox[4];
        private ComboBox _profile, _text, _voice, _mode;
        private CheckBox _pvs, _spatial;
        private Label _space, _voiceHint;
        private UiButton _verify, _sd;
        private bool _verifying, _probing;
        private int _generation;
        private DateTime _probeTime;

        private void CreateOptions()
        {
            string[] captions = { "3DS profile", "Game text", "Dialogue audio", "Build stages" };
            for (int i = 0; i < captions.Length; ++i)
            {
                _captions[i] = MakeLabel(captions[i], _fontLabel, Ui.LabelInk, ContentAlignment.MiddleLeft);
                _choices[i] = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, TabIndex = i+4,
                    AccessibleName = captions[i], Font = _fontField };
                _card.Controls.Add(_captions[i]);
                _card.Controls.Add(_choices[i]);
            }
            _profile = _choices[0]; _text = _choices[1]; _voice = _choices[2]; _mode = _choices[3];
            _profile.Items.AddRange(_profiles);
            _profile.SelectedIndex = 1;
            _text.Items.Add("Auto"); _text.SelectedIndex = 0;
            _voice.Items.Add("Off"); _voice.SelectedIndex = 0;
            _mode.Items.AddRange(new string[] { "Changed only", "Rebuild all" });
            foreach (string stage in _stages) if (stage != "voices") _mode.Items.Add("Redo " + stage);
            _mode.SelectedIndex = 0;
            _space = MakeLabel("", _fontSmall, Ui.Muted, ContentAlignment.MiddleLeft);
            _voiceHint = MakeLabel("Select Data to detect text and voice archives.", _fontSmall, Ui.Muted, ContentAlignment.MiddleLeft);
            _sd = new UiButton(ButtonKind.Secondary, "Find 3DS SD") { TabIndex = 8, Font = _fontBtnSmall };
            _verify = new UiButton(ButtonKind.Secondary, "Verify SHA-256") { SurfaceColor = Ui.Page };
            _pvs = new CheckBox { Text = "City visibility", ForeColor = Ui.LabelInk, Font = _fontSmall };
            _tips.SetToolTip(_pvs, "Precompute visibility for five walled cities. May take hours on CPU.");
            _spatial = new CheckBox { Text = "Spatial (beta)", ForeColor = Ui.LabelInk, Font = _fontSmall };
            _tips.SetToolTip(_spatial, "Group nearby triangles and combine compatible static textures. Experimental.");
            _card.Controls.AddRange(new Control[] { _space, _voiceHint, _sd, _pvs, _spatial });
            Controls.Add(_verify);
            _tips.SetToolTip(_profile, "Controls character detail, baked shading and textures.\nShading rays per vertex: 4 / 10 / 24. Effect sprites: 32 / 64 / 128.\nWorld texture limits (base / hero / normal):\nPerformance 128 / 256 / 64\nBalanced 256 / 512 / 128\nQuality 512 / 1024 / 256\n3DS atlas: 64 / 128 (64 for distant terrain) / 128. Interface: 128.");
            _tips.SetToolTip(_mode, "All profiles include adaptive ETC1/ETC1A4. Redo etc1 rebuilds the compressed textures.");
            _tips.SetToolTip(_sd, "Look for 3DS folders on local drives and check free space. Read only.");
            _tips.SetToolTip(_verify, "Verify the output against OpenSK.sha256 without Skyrim.");
            _profile.SelectedIndexChanged += delegate { UpdateSpace(); };
            _voice.SelectedIndexChanged += delegate {
                if (_voice.SelectedIndex > 0 && !_mode.Items.Contains("Redo voices")) _mode.Items.Add("Redo voices");
                if (_voice.SelectedIndex <= 0)
                {
                    if (_mode.Text == "Redo voices") _mode.SelectedIndex = 0;
                    _mode.Items.Remove("Redo voices");
                }
                UpdateSpace();
            };
            _sd.Click += delegate { FindCards(); };
            _verify.Click += delegate {
                string path = NormalizeInput(_outputInput.Value);
                if (path.Length == 0 || !File.Exists(Path.Combine(path, "OpenSK.sha256")))
                {
                    ShowValidationError("Select the folder containing OpenSK.sha256.", _outputInput);
                    return;
                }
                StartRun("", Path.GetFullPath(path), Path.Combine(_exeDir, "python", "python.exe"), true);
            };
            Shown += delegate { if (!_demoMode) ScheduleDiscovery(); };
        }

        private int LayoutOptions(int x, int y, int width, int gap)
        {
            int step = (width + gap)/4;
            for (int i = 0; i < 4; ++i)
            {
                _captions[i].SetBounds(x+i*step, y, step-gap, Ui.S(20));
                _choices[i].SetBounds(x+i*step, y+Ui.S(22), step-gap, Ui.S(28));
            }
            y += Ui.S(52);
            _space.SetBounds(x, y, width-Ui.S(260), Ui.S(19));
            _spatial.SetBounds(x+width-Ui.S(252), y, Ui.S(132), Ui.S(19));
            _voiceHint.SetBounds(x, y+Ui.S(19), width-Ui.S(260), Ui.S(19));
            _pvs.SetBounds(x+width-Ui.S(252), y+Ui.S(19), Ui.S(132), Ui.S(21));
            _sd.SetBounds(x+width-Ui.S(112), y+Ui.S(3), Ui.S(112), Ui.S(32));
            return y+Ui.S(46);
        }

        private string OptionArguments()
        {
            return " --profile " + _profile.Text + " --text " + _text.Text + " --voice " + _voice.Text +
                (_pvs.Checked ? " --pvs" : "") +
                (_spatial.Checked ? " --spatial" : "") +
                (_mode.SelectedIndex == 1 ? " --rebuild" : _mode.SelectedIndex >= 2 ? " --redo " + _stages[_mode.SelectedIndex-2] : "");
        }

        private void EnableOptions(bool busy)
        {
            _spatial.Enabled = _pvs.Enabled = _verify.Enabled = _sd.Enabled = _profile.Enabled = _mode.Enabled = !busy;
            _voice.Enabled = !busy && !_probing && _voice.Items.Count > 1;
            _text.Enabled = !busy && !_probing && _text.Items.Count > 1;
            _btnConvert.Enabled = !busy && !_probing;
        }

        private void ScheduleDiscovery()
        {
            if (_demoMode) return;
            ++_generation;
            _probing = true;
            _probeTime = DateTime.UtcNow.AddMilliseconds(350);
            Array.Clear(_estimate, 0, _estimate.Length);
            _voiceHint.Text = "Looking for language files…";
            EnableOptions(false);
        }

        private void Discover()
        {
            if (!_probing || _demoMode || DateTime.UtcNow < _probeTime) return;
            _probeTime = DateTime.MaxValue;
            int id = _generation;
            string root, error;
            string data = ResolveData(_dataInput.Value, out root, out error);
            if (data == null) { ApplyLanguages("", "Select Skyrim LE Data to detect languages."); return; }
            ThreadPool.QueueUserWorkItem(delegate {
                string result = "", hint = "Could not read language files. Check the portable package.";
                try
                {
                    ProcessStartInfo psi = new ProcessStartInfo(Path.Combine(_exeDir, "python", "python.exe"),
                        "-B scripts/options95.py --data " + QuoteArgument(data));
                    psi.WorkingDirectory = _exeDir;
                    psi.UseShellExecute = false;
                    psi.CreateNoWindow = psi.RedirectStandardOutput = true;
                    using (Process p = Process.Start(psi))
                    {
                        if (!p.WaitForExit(15000)) p.Kill();
                        else if (p.ExitCode == 0) result = p.StandardOutput.ReadToEnd();
                    }
                }
                catch (Exception ex) { hint = ex.Message; }
                try { BeginInvoke((Action)delegate { if (id == _generation) ApplyLanguages(result, hint); }); }
                catch (InvalidOperationException) { }
            });
        }

        private void ApplyLanguages(string result, string hint)
        {
            string text = _text.Text, voice = _voice.Text;
            _text.Items.Clear(); _text.Items.Add("Auto");
            _voice.Items.Clear(); _voice.Items.Add("Off");
            foreach (string line in result.Split(new char[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries))
            {
                string[] fields = line.Split(' ');
                int index = Array.IndexOf(_profiles, fields[0]);
                if (line.StartsWith("Hint ")) hint = line.Substring(5);
                else if (fields[0] == "Text" || fields[0] == "Voice")
                    for (int i = 1; i < fields.Length; ++i) (fields[0] == "Text" ? _text : _voice).Items.Add(fields[i]);
                else if (index >= 0 && fields.Length == 3)
                    for (int j = 0; j < 2; ++j) long.TryParse(fields[j+1], out _estimate[index,j]);
            }
            _text.SelectedIndex = Math.Max(0, _text.Items.IndexOf(text));
            _voice.SelectedIndex = Math.Max(0, _voice.Items.IndexOf(voice));
            _voiceHint.Text = "Audio: " + hint;
            _tips.SetToolTip(_voiceHint, _voiceHint.Text);
            _probing = false;
            EnableOptions(IsBusy);
            UpdateSpace();
        }

        private long Estimate { get { return _estimate[_profile.SelectedIndex, _voice.SelectedIndex > 0 ? 1 : 0]; } }
        private static string SizeText(long bytes) { return (bytes / 1073741824.0).ToString("0.0") + " GiB"; }

        private void UpdateSpace()
        {
            if (_demoMode) return;
            long bytes = Estimate;
            _space.ForeColor = Ui.Muted;
            _space.Text = bytes == 0 ? "Space estimate available after selecting Data" :
                "Est. SD " + SizeText(bytes) + "  ·  PC incl. cache ~" + SizeText(bytes*4);
            try
            {
                string output = NormalizeInput(_outputInput.Value);
                if (output.Length == 0) return;
                long free = new DriveInfo(Path.GetPathRoot(Path.GetFullPath(output))).AvailableFreeSpace;
                if (free < bytes*4) _space.ForeColor = Ui.Red;
                _space.Text += "  ·  Free " + SizeText(free);
            }
            catch (Exception) { _space.Text += "  ·  Free space unknown"; }
        }

        private void FindCards()
        {
            List<string> cards = new List<string>();
            foreach (DriveInfo drive in DriveInfo.GetDrives())
            {
                try
                {
                    if ((drive.DriveType != DriveType.Removable && drive.DriveType != DriveType.Fixed) || !drive.IsReady) continue;
                    if (!Directory.Exists(Path.Combine(drive.Name, "Nintendo 3DS")) &&
                        !Directory.Exists(Path.Combine(drive.Name, "3ds")) && !File.Exists(Path.Combine(drive.Name, "boot.firm"))) continue;
                    long free = drive.AvailableFreeSpace;
                    cards.Add(drive.Name + "  " + drive.DriveFormat + "  " + SizeText(free) + " free" +
                        (free < Estimate ? " (below estimate)" : ""));
                }
                catch (IOException) { }
                catch (UnauthorizedAccessException) { }
            }
            MessageBox.Show(this, cards.Count == 0 ? "No drives with Nintendo 3DS, 3ds or boot.firm found." :
                string.Join("\n", cards) + "\n\nCopy OpenSK to 3ds\\OpenSK after verification.", "3DS SD candidates");
        }
    }
}
