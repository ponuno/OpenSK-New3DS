using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace OpenSkCtrConverter
{
    internal enum RunOutcome
    {
        None,
        Success,
        Failed,
        Cancelled
    }

    internal sealed class MainForm : Form
    {
        private const string AppTitle = "OpenSK 3DS — конвертер";
        private const int EM_SETCUEBANNER = 0x1501;

        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern IntPtr SendMessage(IntPtr hWnd, int msg, IntPtr wParam, string lParam);

        private static readonly Color PageColor = Color.FromArgb(241, 245, 249);
        private static readonly Color InkColor = Color.FromArgb(15, 23, 42);
        private static readonly Color MutedColor = Color.FromArgb(100, 116, 139);
        private static readonly Color BlueColor = Color.FromArgb(37, 99, 235);
        private static readonly Color GreenColor = Color.FromArgb(21, 128, 61);
        private static readonly Color RedColor = Color.FromArgb(185, 28, 28);
        private static readonly Color OrangeColor = Color.FromArgb(194, 65, 12);

        private static readonly Color LogBg = Color.FromArgb(15, 23, 42);
        private static readonly Color LogText = Color.FromArgb(226, 232, 240);
        private static readonly Color LogMuted = Color.FromArgb(148, 163, 184);
        private static readonly Color LogBlue = Color.FromArgb(147, 197, 253);
        private static readonly Color LogGreen = Color.FromArgb(134, 239, 172);
        private static readonly Color LogRed = Color.FromArgb(252, 165, 165);
        private static readonly Color LogOrange = Color.FromArgb(253, 186, 116);
        private static readonly Color LogExport = Color.FromArgb(167, 243, 208);

        private static readonly Regex RxStageHeader = new Regex(@"^\[(\d+)/(\d+)\]\s+([A-Za-z0-9_]+)\s*$", RegexOptions.Compiled);
        private static readonly Regex RxShaLine = new Regex(@"^([0-9a-fA-F]{64})\s+(\S.*)$", RegexOptions.Compiled);
        private static readonly Regex RxAtAtStage = new Regex(@"^@@\s+STAGE\s+(\d+)\s+(\d+)\s+([A-Za-z0-9_]+)(?:\s+(.*))?$", RegexOptions.Compiled);
        private static readonly Regex RxAtAtDone = new Regex(@"^@@\s+(DONE|SKIP)\s+([A-Za-z0-9_]+)(?:\s+(\S+))?", RegexOptions.Compiled);
        private static readonly Regex RxAtAtFail = new Regex(@"^@@\s+FAIL\s+([A-Za-z0-9_]+)(.*)$", RegexOptions.Compiled);
        private static readonly Regex RxAtAtProgress = new Regex(@"^@@\s+PROGRESS\s+([A-Za-z0-9_]+)\s+(\d+(?:\.\d+)?)\s*$", RegexOptions.Compiled);
        private static readonly Regex RxAtAtProgressPctFirst = new Regex(@"^@@\s+(?:PROGRESS|PERCENT|OVERALL)\s+(\d+(?:\.\d+)?)\s*$", RegexOptions.Compiled);
        private static readonly Regex RxAtAtCheck = new Regex(@"^@@\s+CHECK\s+(ok|fail)\s*(.*)$", RegexOptions.Compiled);

        private readonly bool _persist;
        private AppSettings _settings;

        private HeaderPanel _header;
        private Panel _mainPanel;
        private TableLayoutPanel _root;
        private CardPanel _foldersCard, _stagesCard, _progressCard;
        private TableLayoutPanel _foldersGrid, _stagesGrid, _progressGrid;
        private InfoBanner _banner;
        private Panel _buttonPanel, _logLabelPanel, _logHost, _statusPanel, _barHost;
        private SlimProgressBar _bar;
        private StageListView _stageList;
        private RichTextBox _log;
        private Label _logTitle, _logHint, _statusLabel, _elapsedLabel, _errorLabel, _rootValueLabel, _dataLabel, _outputLabel, _projectLabel;
        private TextBox _dataBox, _outputBox;
        private CheckBox _chkCore, _chkEffects, _chkMaps, _chkUi, _chkTitle, _chkPackage;
        private LinkLabel _linkAll, _linkNone;
        private FlatButton _btnStart, _btnCheck, _btnCancel, _btnOpen, _btnBrowseData, _btnBrowseOutput, _btnPickRoot;
        private StatusStrip _statusStrip;
        private ToolStripStatusLabel _statusPython, _statusProject;
        private ToolTip _tips;
        private Timer _timer;
        private ContextMenuStrip _logMenu;
        private Font _logFont, _logBoldFont;
        private Font _fontUi, _fontSmall, _fontBold, _fontStatus;

        private string _projectRoot = "";
        private string _pythonPath = "";
        private string _pythonVersion = "";
        private string _autoFoundData = "";

        private bool _testMode;
        private bool _uiReady;
        private bool _suppressEvents;
        private bool _inLayoutRoot;
        private bool _isBusy;
        private bool _isCheckRun;
        private bool _closingAfterCancel;
        private bool _existingAtStart;
        private bool _parserFail;
        private bool _hasPackage;
        private ProcessRunner _runner;
        private RunOutcome _outcome = RunOutcome.None;
        private DateTime _runStart = DateTime.MinValue;
        private List<StageRow> _rows = new List<StageRow>();
        private StageRow _runningRow;
        private int _statusStageIndex;
        private int _statusStageTotal;
        private int _exportedFiles;
        private int _progressPercent;
        private string _lastStderrLine = "";
        private string _lastStderrPrimary = "";
        private string _lastStdoutError = "";
        private string _lastStdoutLine = "";
        private bool _lastLogWasBlank;
        private BannerKind _bannerKind = BannerKind.WorkOnly;
        private string _bannerTitle = "";
        private string _bannerDetail = "";

        private sealed class LogItem
        {
            public string Text;
            public Color Color;
            public bool Bold;
        }
        private readonly Queue<LogItem> _logQueue = new Queue<LogItem>();

        public MainForm(AppSettings settings, bool persist, bool testMode)
        {
            _settings = settings ?? new AppSettings();
            _persist = persist;
            _testMode = testMode;

            AutoScaleMode = AutoScaleMode.Dpi;
            AutoScaleDimensions = new SizeF(96f, 96f);
            Text = AppTitle;
            Font = new Font("Segoe UI", 9.25f, FontStyle.Regular);
            BackColor = PageColor;
            StartPosition = FormStartPosition.CenterScreen;
            // Fonts are point based, so on a 125% / 150% display the custom-painted rows grow in pixels.
            // Give the window the extra height and width it needs at that scale so the log stays visible.
            float scale = Math.Max(1.0f, Font.Height / 17.0f);
            int winW = 980 + (int)Math.Round((scale - 1.0f) * 230.0f);
            int winH = 760 + (int)Math.Round((scale - 1.0f) * 460.0f);
            ClientSize = new Size(winW, winH);
            MinimumSize = new Size(860 + (int)Math.Round((scale - 1.0f) * 180.0f), 660 + (int)Math.Round((scale - 1.0f) * 280.0f));
            DoubleBuffered = true;
            KeyPreview = true;

            _fontUi = Font;
            _fontSmall = new Font("Segoe UI", 8.25f, FontStyle.Regular);
            _fontBold = UiFonts.Semibold(9.25f, FontStyle.Regular);
            _fontStatus = UiFonts.Semibold(10.0f, FontStyle.Regular);

            _tips = new ToolTip();
            _tips.AutoPopDelay = 20000;
            _tips.InitialDelay = 300;
            _tips.ReshowDelay = 100;
            _tips.ShowAlways = true;

            BuildUi();
            InitializeState();
            _timer = new Timer();
            _timer.Interval = 100;
            _timer.Tick += OnTimerTick;
            _timer.Start();
        }

        private void BuildUi()
        {
            _header = new HeaderPanel();

            // ---- main scrollable body ----
            _mainPanel = new Panel();
            _mainPanel.Dock = DockStyle.Fill;
            _mainPanel.BackColor = PageColor;
            _mainPanel.AutoScroll = true;
            _mainPanel.Padding = new Padding(12, 4, 12, 3);
            _mainPanel.Layout += delegate { LayoutRoot(); };
            _mainPanel.Resize += delegate { LayoutRoot(); };

            _root = new TableLayoutPanel();
            _root.ColumnCount = 1;
            _root.RowCount = 6;
            _root.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100f));
            for (int i = 0; i < 6; i++)
                _root.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            _root.BackColor = PageColor;
            _root.Margin = new Padding(0);
            _root.Padding = new Padding(0);
            _root.AutoSize = false;
            _root.Location = new Point(12, 4);

            BuildFoldersCard();
            BuildStagesCard();

            _banner = new InfoBanner();
            _banner.Margin = new Padding(0, 0, 0, 6);

            BuildProgressCard();
            BuildLogArea();

            _root.Controls.Add(_foldersCard, 0, 0);
            _root.Controls.Add(_stagesCard, 0, 1);
            _root.Controls.Add(_banner, 0, 2);
            _root.Controls.Add(_progressCard, 0, 3);
            _root.Controls.Add(_logLabelPanel, 0, 4);
            _root.Controls.Add(_logHost, 0, 5);
            _mainPanel.Controls.Add(_root);

            // ---- bottom action buttons ----
            _buttonPanel = new Panel();
            _buttonPanel.Dock = DockStyle.Bottom;
            _buttonPanel.Height = 48;
            _buttonPanel.BackColor = PageColor;
            _buttonPanel.Padding = new Padding(12, 7, 12, 7);

            _btnOpen = FlatButton.Secondary("Открыть папку");
            _btnOpen.Width = 148;
            _btnOpen.Height = 34;
            _btnOpen.Margin = new Padding(0, 0, 0, 0);
            _btnOpen.Click += delegate { OpenOutputFolder(); };
            _tips.SetToolTip(_btnOpen, "Открыть папку вывода в Проводнике");

            _btnStart = FlatButton.Primary("Начать конвертацию");
            _btnStart.Width = 198;
            _btnStart.Height = 34;
            _btnStart.Margin = new Padding(8, 0, 0, 0);
            _btnStart.Click += delegate { OnStartClicked(); };
            _tips.SetToolTip(_btnStart, "Запустить выбранные этапы. Ход выполнения и журнал обновляются в реальном времени.");

            _btnCheck = FlatButton.Secondary("Проверить данные");
            _btnCheck.Width = 170;
            _btnCheck.Height = 34;
            _btnCheck.Margin = new Padding(8, 0, 0, 0);
            _btnCheck.Click += delegate { OnCheckClicked(); };
            _tips.SetToolTip(_btnCheck, "Только проверить папки и нужные файлы (--check), без конвертации.");

            _btnCancel = FlatButton.Cancel("Отменить");
            _btnCancel.Width = 110;
            _btnCancel.Height = 34;
            _btnCancel.Margin = new Padding(0, 0, 0, 0);
            _btnCancel.Click += delegate { RequestCancel(); };
            _tips.SetToolTip(_btnCancel, "Остановить конвертер и дочерние процессы. Уже завершённые этапы останутся в .ctr93-work.");

            FlowLayoutPanel leftFlow = new FlowLayoutPanel();
            leftFlow.Dock = DockStyle.Left;
            leftFlow.AutoSize = true;
            leftFlow.WrapContents = false;
            leftFlow.BackColor = PageColor;
            leftFlow.Margin = new Padding(0);
            leftFlow.Padding = new Padding(0);
            leftFlow.Controls.Add(_btnOpen);

            FlowLayoutPanel rightFlow = new FlowLayoutPanel();
            rightFlow.Dock = DockStyle.Right;
            rightFlow.AutoSize = true;
            rightFlow.WrapContents = false;
            rightFlow.FlowDirection = FlowDirection.RightToLeft;
            rightFlow.BackColor = PageColor;
            rightFlow.Margin = new Padding(0);
            rightFlow.Padding = new Padding(0);
            rightFlow.Controls.Add(_btnStart);
            rightFlow.Controls.Add(_btnCheck);
            rightFlow.Controls.Add(_btnCancel);

            _buttonPanel.Controls.Add(leftFlow);
            _buttonPanel.Controls.Add(rightFlow);

            // ---- status strip ----
            _statusStrip = new StatusStrip();
            _statusStrip.Dock = DockStyle.Bottom;
            _statusStrip.SizingGrip = false;
            _statusStrip.BackColor = Color.FromArgb(226, 232, 240);
            _statusStrip.ForeColor = Color.FromArgb(71, 85, 105);
            _statusStrip.Padding = new Padding(8, 0, 8, 0);
            _statusStrip.Font = _fontSmall;
            _statusPython = new ToolStripStatusLabel();
            _statusPython.Text = "Python: проверка…";
            _statusPython.AutoSize = true;
            _statusProject = new ToolStripStatusLabel();
            _statusProject.Text = "Проект: не найден";
            _statusProject.Spring = true;
            _statusProject.TextAlign = ContentAlignment.MiddleRight;
            _statusProject.AutoSize = true;
            _statusStrip.Items.Add(_statusPython);
            _statusStrip.Items.Add(_statusProject);

            Controls.Add(_mainPanel);
            Controls.Add(_buttonPanel);
            Controls.Add(_statusStrip);
            Controls.Add(_header);
        }

        private Label MakeFieldLabel(string text)
        {
            Label l = new Label();
            l.Text = text;
            l.AutoSize = true;
            l.Anchor = AnchorStyles.Left;
            l.ForeColor = Color.FromArgb(51, 65, 85);
            l.BackColor = Color.White;
            l.Margin = new Padding(0, 0, 10, 0);
            l.TextAlign = ContentAlignment.MiddleLeft;
            return l;
        }

        private void SetupInnerGrid(TableLayoutPanel grid, int columns, int rows)
        {
            grid.Dock = DockStyle.Top;
            grid.AutoSize = true;
            grid.AutoSizeMode = System.Windows.Forms.AutoSizeMode.GrowAndShrink;
            grid.ColumnCount = columns;
            grid.RowCount = rows;
            grid.BackColor = Color.White;
            grid.Margin = new Padding(0);
            grid.Padding = new Padding(0);
        }

        private static void StyleTextBox(TextBox box, string cue)
        {
            box.BorderStyle = BorderStyle.FixedSingle;
            box.Font = new Font("Segoe UI", 9.25f, FontStyle.Regular);
            box.BackColor = Color.White;
            box.ForeColor = Color.FromArgb(15, 23, 42);
            box.AutoSize = false;
            box.Height = Math.Max(24, box.Font.Height + 7);
            box.Dock = DockStyle.Fill;
            box.Margin = new Padding(0, 1, 0, 1);
            if (cue != null)
            {
                string text = cue;
                EventHandler apply = delegate(object sender, EventArgs e) { ApplyCue(box, text); };
                box.HandleCreated += apply;
            }
        }

        private static void ApplyCue(TextBox box, string text)
        {
            try { SendMessage(box.Handle, EM_SETCUEBANNER, new IntPtr(1), text); }
            catch (Exception) { }
        }

        private FlatButton MakeBrowseButton(string text)
        {
            FlatButton b = FlatButton.Secondary(text);
            b.Font = new Font("Segoe UI", 9.0f, FontStyle.Regular);
            b.Height = Math.Max(24, b.Font.Height + 7);
            b.Dock = DockStyle.Fill;
            b.Margin = new Padding(6, 1, 0, 1);
            b.TabStop = true;
            return b;
        }

        private void BuildFoldersCard()
        {
            _foldersCard = new CardPanel();
            _foldersCard.Title = "Папки";
            _foldersCard.Margin = new Padding(0, 0, 0, 6);

            _foldersGrid = new TableLayoutPanel();
            SetupInnerGrid(_foldersGrid, 3, 3);
            _foldersGrid.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            _foldersGrid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100f));
            _foldersGrid.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 88f));
            for (int i = 0; i < 3; i++)
                _foldersGrid.RowStyles.Add(new RowStyle(SizeType.AutoSize));

            _dataLabel = MakeFieldLabel("Данные Skyrim (Data):");
            _dataBox = new TextBox();
            StyleTextBox(_dataBox, @"Путь к папке Data (где лежит Skyrim.esm)");
            _dataBox.TextChanged += delegate { OnInputsChanged(); };
            _btnBrowseData = MakeBrowseButton("Обзор…");
            _btnBrowseData.Click += delegate { BrowseData(); };
            _tips.SetToolTip(_btnBrowseData, "Выбрать папку Data игры Skyrim (2011) или папку Skyrim, внутри которой лежит Data");
            _tips.SetToolTip(_dataBox, "Папка Data вашей копии Skyrim (2011). Файлы в ней только читаются.");

            _outputLabel = MakeFieldLabel("Папка вывода:");
            _outputBox = new TextBox();
            StyleTextBox(_outputBox, @"Рабочая папка для .ctr93-work и OpenSK58");
            _outputBox.TextChanged += delegate { OnInputsChanged(); };
            _btnBrowseOutput = MakeBrowseButton("Обзор…");
            _btnBrowseOutput.Click += delegate { BrowseOutput(); };
            _tips.SetToolTip(_btnBrowseOutput, "Выбрать отдельную рабочую папку вне папки Skyrim. Внутри появятся .ctr93-work и OpenSK58");
            _tips.SetToolTip(_outputBox, "Рабочая папка: внутри создаются .ctr93-work (промежуточные файлы) и OpenSK58 (экспорт).");

            _projectLabel = MakeFieldLabel("Папка проекта:");
            _rootValueLabel = new Label();
            _rootValueLabel.AutoSize = false;
            _rootValueLabel.Dock = DockStyle.Fill;
            _rootValueLabel.Height = Math.Max(24, _rootValueLabel.Font.Height + 7);
            _rootValueLabel.Margin = new Padding(0, 1, 0, 1);
            _rootValueLabel.TextAlign = ContentAlignment.MiddleLeft;
            _rootValueLabel.AutoEllipsis = true;
            _rootValueLabel.BackColor = Color.White;
            _rootValueLabel.ForeColor = MutedColor;
            _rootValueLabel.Font = new Font("Segoe UI", 9.25f, FontStyle.Regular);
            _btnPickRoot = MakeBrowseButton("Указать…");
            _btnPickRoot.Click += delegate { PickRootInteractive(); };
            _tips.SetToolTip(_btnPickRoot, "Указать корень репозитория OpenSK3DS (папка, где лежит engine\\app\\ctr\\convert93.py)");

            _foldersGrid.Controls.Add(_dataLabel, 0, 0);
            _foldersGrid.Controls.Add(_dataBox, 1, 0);
            _foldersGrid.Controls.Add(_btnBrowseData, 2, 0);
            _foldersGrid.Controls.Add(_outputLabel, 0, 1);
            _foldersGrid.Controls.Add(_outputBox, 1, 1);
            _foldersGrid.Controls.Add(_btnBrowseOutput, 2, 1);
            _foldersGrid.Controls.Add(_projectLabel, 0, 2);
            _foldersGrid.Controls.Add(_rootValueLabel, 1, 2);
            _foldersGrid.Controls.Add(_btnPickRoot, 2, 2);
            _foldersCard.Controls.Add(_foldersGrid);
        }

        private CheckBox MakeStageCheck(string key, string text, string tip)
        {
            CheckBox c = new CheckBox();
            c.Text = text;
            c.AutoSize = false;
            c.Height = Math.Max(22, Font.Height + 3);
            c.Dock = DockStyle.Fill;
            c.Margin = new Padding(0, 0, 8, 0);
            c.BackColor = Color.White;
            c.ForeColor = InkColor;
            c.Font = _fontUi;
            c.TextAlign = ContentAlignment.MiddleLeft;
            c.CheckAlign = ContentAlignment.MiddleLeft;
            c.CheckedChanged += delegate { OnStageSelectionChanged(); };
            _tips.SetToolTip(c, tip);
            return c;
        }

        private void BuildStagesCard()
        {
            _stagesCard = new CardPanel();
            _stagesCard.Title = "Этапы конвертации";
            _stagesCard.Margin = new Padding(0, 0, 0, 6);

            _stagesGrid = new TableLayoutPanel();
            SetupInnerGrid(_stagesGrid, 2, 4);
            _stagesGrid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50f));
            _stagesGrid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50f));
            for (int i = 0; i < 4; i++)
                _stagesGrid.RowStyles.Add(new RowStyle(SizeType.AutoSize));

            _chkCore = MakeStageCheck("core", "Ядро (core) — записи, скрипты, окружение, навмеш",
                "Ядро (core): records, ui_records, quest_ai, env, roomenv, doors, physics, navmesh, navroute.\nДолгий этап; нужен для effects и maps.");
            _chkEffects = MakeStageCheck("effects", "Эффекты (effects) — анимации, существа, магия, звук",
                "Эффекты (effects): паки анимаций, существ, игрока, эффектов, снега, частиц, магии и боевых звуков.\nТребует завершённый core.");
            _chkMaps = MakeStageCheck("maps", "Карты (maps) — текстуры и дальние объекты",
                "Карты (maps): maps58.bin, maps58.idx и региональные атласы oct94.bin.\nТребует завершённые core и effects.");
            _chkUi = MakeStageCheck("ui", "Видеоролики (ui) — 24 ролика интерфейса Skyrim",
                "Видеоролики (ui): 24 ролика интерфейса Skyrim преобразуются в .oswz для New 3DS.\nМожно запускать отдельно (например, для патча).");
            _chkTitle = MakeStageCheck("title", "Титульный экран (title) — title93.bin",
                "Титульный экран и меню: title93.bin из ваших файлов Skyrim.\nМожно запускать отдельно; package выгрузит только готовые этапы.");
            _chkPackage = MakeStageCheck("package", "Экспорт (package) — выгрузка выполненных этапов",
                "Экспортирует в OpenSK58 все ранее завершённые этапы, а также этапы, выбранные в этом запуске.\nМожно выбрать один package — например, после title. Файлы мира (world_tamriel.osk) конвертер не создаёт.");

            _stagesGrid.Controls.Add(_chkCore, 0, 0);
            _stagesGrid.Controls.Add(_chkUi, 1, 0);
            _stagesGrid.Controls.Add(_chkEffects, 0, 1);
            _stagesGrid.Controls.Add(_chkTitle, 1, 1);
            _stagesGrid.Controls.Add(_chkMaps, 0, 2);
            _stagesGrid.Controls.Add(_chkPackage, 1, 2);

            FlowLayoutPanel links = new FlowLayoutPanel();
            links.Dock = DockStyle.Fill;
            links.AutoSize = true;
            links.WrapContents = false;
            links.FlowDirection = FlowDirection.RightToLeft;
            links.BackColor = Color.White;
            links.Margin = new Padding(0, 1, 0, 0);
            links.Padding = new Padding(0);
            _linkNone = new LinkLabel();
            _linkNone.Text = "Снять все";
            _linkNone.AutoSize = true;
            _linkNone.LinkColor = BlueColor;
            _linkNone.ActiveLinkColor = Color.FromArgb(30, 64, 175);
            _linkNone.VisitedLinkColor = BlueColor;
            _linkNone.LinkBehavior = LinkBehavior.HoverUnderline;
            _linkNone.BackColor = Color.White;
            _linkNone.Font = _fontSmall;
            _linkNone.Margin = new Padding(12, 0, 0, 0);
            _linkNone.Click += delegate { SetAllStages(false); };
            _linkAll = new LinkLabel();
            _linkAll.Text = "Выбрать все";
            _linkAll.AutoSize = true;
            _linkAll.LinkColor = BlueColor;
            _linkAll.ActiveLinkColor = Color.FromArgb(30, 64, 175);
            _linkAll.VisitedLinkColor = BlueColor;
            _linkAll.LinkBehavior = LinkBehavior.HoverUnderline;
            _linkAll.BackColor = Color.White;
            _linkAll.Font = _fontSmall;
            _linkAll.Margin = new Padding(0);
            _linkAll.Click += delegate { SetAllStages(true); };
            links.Controls.Add(_linkNone);
            links.Controls.Add(_linkAll);
            _stagesGrid.Controls.Add(links, 0, 3);
            _stagesGrid.SetColumnSpan(links, 2);
            _stagesCard.Controls.Add(_stagesGrid);
        }

        private void BuildProgressCard()
        {
            _progressCard = new CardPanel();
            _progressCard.Title = "Ход выполнения";
            _progressCard.Margin = new Padding(0, 0, 0, 6);

            _progressGrid = new TableLayoutPanel();
            SetupInnerGrid(_progressGrid, 1, 4);
            _progressGrid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100f));
            for (int i = 0; i < 4; i++)
                _progressGrid.RowStyles.Add(new RowStyle(SizeType.AutoSize));

            _statusPanel = new Panel();
            _statusPanel.Dock = DockStyle.Fill;
            _statusPanel.Height = Math.Max(22, _fontStatus.Height + 2);
            _statusPanel.BackColor = Color.White;
            _statusPanel.Margin = new Padding(0, 0, 0, 1);
            _elapsedLabel = new Label();
            _elapsedLabel.AutoSize = false;
            _elapsedLabel.Dock = DockStyle.Right;
            _elapsedLabel.Width = 66;
            _elapsedLabel.TextAlign = ContentAlignment.MiddleRight;
            _elapsedLabel.ForeColor = MutedColor;
            _elapsedLabel.BackColor = Color.White;
            _elapsedLabel.Font = _fontSmall;
            _elapsedLabel.Text = "";
            _statusLabel = new Label();
            _statusLabel.AutoSize = false;
            _statusLabel.Dock = DockStyle.Fill;
            _statusLabel.TextAlign = ContentAlignment.MiddleLeft;
            _statusLabel.AutoEllipsis = true;
            _statusLabel.ForeColor = InkColor;
            _statusLabel.BackColor = Color.White;
            _statusLabel.Font = _fontStatus;
            _statusLabel.Text = "Готов к запуску";
            _statusPanel.Controls.Add(_statusLabel);
            _statusPanel.Controls.Add(_elapsedLabel);

            _barHost = new Panel();
            _barHost.Dock = DockStyle.Fill;
            _barHost.Height = 14;
            _barHost.BackColor = Color.White;
            _barHost.Margin = new Padding(0, 1, 0, 3);
            _bar = new SlimProgressBar();
            _bar.Dock = DockStyle.Fill;
            _barHost.Controls.Add(_bar);

            _stageList = new StageListView();
            _stageList.Font = _fontUi;
            _stageList.Margin = new Padding(0, 0, 0, 0);

            _errorLabel = new Label();
            _errorLabel.AutoSize = false;
            _errorLabel.Dock = DockStyle.Fill;
            _errorLabel.Height = Math.Max(38, Font.Height * 2 + 8);
            _errorLabel.Margin = new Padding(0, 4, 0, 0);
            _errorLabel.Padding = new Padding(10, 4, 10, 4);
            _errorLabel.BackColor = Color.FromArgb(254, 242, 242);
            _errorLabel.ForeColor = RedColor;
            _errorLabel.Font = _fontUi;
            _errorLabel.TextAlign = ContentAlignment.MiddleLeft;
            _errorLabel.UseMnemonic = false;
            _errorLabel.Visible = false;

            _progressGrid.Controls.Add(_statusPanel, 0, 0);
            _progressGrid.Controls.Add(_barHost, 0, 1);
            _progressGrid.Controls.Add(_stageList, 0, 2);
            _progressGrid.Controls.Add(_errorLabel, 0, 3);
            _progressCard.Controls.Add(_progressGrid);
        }

        private void BuildLogArea()
        {
            _logLabelPanel = new Panel();
            _logLabelPanel.Dock = DockStyle.Fill;
            _logLabelPanel.Height = Math.Max(19, _fontBold.Height + 2);
            _logLabelPanel.BackColor = PageColor;
            _logLabelPanel.Margin = new Padding(0, 0, 0, 1);
            _logTitle = new Label();
            _logTitle.Text = "Журнал конвертера";
            _logTitle.AutoSize = true;
            _logTitle.ForeColor = Color.FromArgb(51, 65, 85);
            _logTitle.BackColor = PageColor;
            _logTitle.Font = _fontBold;
            _logTitle.Location = new Point(2, 0);
            _logHint = new Label();
            _logHint.Text = "вывод Python и инструментов в реальном времени";
            _logHint.AutoSize = true;
            _logHint.ForeColor = MutedColor;
            _logHint.BackColor = PageColor;
            _logHint.Font = _fontSmall;
            _logHint.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            _logLabelPanel.Controls.Add(_logTitle);
            _logLabelPanel.Controls.Add(_logHint);
            _logLabelPanel.Layout += delegate
            {
                _logHint.Location = new Point(Math.Max(2, _logLabelPanel.ClientSize.Width - _logHint.Width - 2),
                    _logTitle.Top + Math.Max(0, (_logTitle.Height - _logHint.Height) / 2));
            };

            _logHost = new Panel();
            _logHost.BackColor = Color.FromArgb(51, 65, 85);
            _logHost.Padding = new Padding(1);
            _logHost.Margin = new Padding(0);
            _logHost.Dock = DockStyle.Fill;
            _logHost.Height = 140;

            _log = new RichTextBox();
            _log.Dock = DockStyle.Fill;
            _log.BorderStyle = BorderStyle.None;
            _log.BackColor = LogBg;
            _log.ForeColor = LogText;
            _log.Font = new Font("Consolas", 9.0f, FontStyle.Regular);
            _log.ReadOnly = true;
            _log.DetectUrls = false;
            _log.WordWrap = false;
            _log.ScrollBars = RichTextBoxScrollBars.Both;
            _log.HideSelection = false;
            _log.ShortcutsEnabled = true;
            _log.Margin = new Padding(0);
            _logFont = _log.Font;
            _logBoldFont = new Font(_log.Font, FontStyle.Bold);
            _logHost.Controls.Add(_log);

            _logMenu = new ContextMenuStrip();
            _logMenu.Items.Add("Копировать выделенное", null, delegate { _log.Copy(); });
            _logMenu.Items.Add("Выделить всё", null, delegate { _log.SelectAll(); });
            _logMenu.Items.Add("Скопировать весь журнал", null, delegate
            {
                try { Clipboard.SetText(_log.Text); } catch (Exception) { }
            });
            _logMenu.Items.Add(new ToolStripSeparator());
            _logMenu.Items.Add("Очистить журнал", null, delegate { _log.Clear(); _lastLogWasBlank = true; });
            _log.ContextMenuStrip = _logMenu;
        }

        private void InitializeState()
        {
            _suppressEvents = true;

            // stages
            string stages = _settings.Stages;
            bool useDefault = string.IsNullOrWhiteSpace(stages);
            HashSet<string> chosen = new HashSet<string>();
            if (!useDefault)
            {
                foreach (string s in stages.Split(','))
                {
                    string k = s.Trim();
                    if (Backend.StageIndex(k) >= 0) chosen.Add(k);
                }
            }
            _chkCore.Checked = useDefault || chosen.Contains("core");
            _chkEffects.Checked = useDefault || chosen.Contains("effects");
            _chkMaps.Checked = useDefault || chosen.Contains("maps");
            _chkUi.Checked = useDefault || chosen.Contains("ui");
            _chkTitle.Checked = useDefault || chosen.Contains("title");
            _chkPackage.Checked = useDefault || chosen.Contains("package");

            // project root
            _projectRoot = Backend.DiscoverRoot(Application.ExecutablePath, _settings.ProjectRoot, Environment.CurrentDirectory);
            if (_projectRoot == null) _projectRoot = "";

            // data folder
            string data = _settings.DataDir ?? "";
            if (data.Length > 0)
            {
                string raw; string err;
                string resolved = ResolveDataDirOnly(data, out raw, out err);
                if (resolved == null) data = "";
            }
            if (data.Length == 0 && !_testMode)
            {
                string found = Backend.FindSkyrimData();
                if (found != null)
                {
                    data = found;
                    _autoFoundData = found;
                }
            }
            _dataBox.Text = data;

            string output = _settings.OutputDir ?? "";
            if (output.Length == 0)
                output = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "OpenSK3DS-install");
            _outputBox.Text = output;

            _suppressEvents = false;
            _uiReady = true;

            // python discovery can take a moment; do it before showing the window
            PythonInfo py = Backend.DiscoverPython(_settings.PythonPath);
            if (py != null)
            {
                _pythonPath = py.Path;
                _pythonVersion = py.Version;
            }
            UpdateRootUi();
            UpdatePythonUi();
            UpdateStatusProject();
            RebuildPreviewRows(false);
            UpdateControls();
            UpdateBanner();
            LayoutRoot();

            AppendLog("OpenSK 3DS — конвертер данных Skyrim", LogBlue, true);
            AppendLog("Исходные файлы Skyrim только читаются; результаты идут в отдельную рабочую папку.", LogText, false);
            if (_autoFoundData.Length > 0)
                AppendLog("Папка Skyrim найдена автоматически: " + _autoFoundData, LogMuted, false);
            AppendLog("Готов к работе. Проверьте папки и этапы, затем нажмите «Начать конвертацию».", LogText, false);
        }

        // ------------------------------------------------------------------ state / UI helpers

        private void UpdateRootUi()
        {
            bool has = _projectRoot.Length > 0 && File.Exists(Path.Combine(_projectRoot, Backend.MarkerRelative));
            if (has)
            {
                _rootValueLabel.Text = _projectRoot;
                _rootValueLabel.ForeColor = Color.FromArgb(21, 128, 61);
                _tips.SetToolTip(_rootValueLabel, _projectRoot);
            }
            else
            {
                _rootValueLabel.Text = "не найден — укажите корень репозитория OpenSK3DS";
                _rootValueLabel.ForeColor = RedColor;
                _tips.SetToolTip(_rootValueLabel, "Нужна папка, где лежит engine\\app\\ctr\\convert93.py");
            }
            UpdateStatusProject();
        }

        private void UpdateStatusProject()
        {
            if (_statusProject == null) return;
            if (_projectRoot.Length > 0)
            {
                _statusProject.Text = "Проект: " + _projectRoot;
                _statusProject.ToolTipText = _projectRoot;
            }
            else
            {
                _statusProject.Text = "Проект: не найден";
                _statusProject.ToolTipText = "";
            }
        }

        private void UpdatePythonUi()
        {
            if (_pythonPath.Length > 0 && File.Exists(_pythonPath))
            {
                _statusPython.Text = "Python " + (_pythonVersion.Length > 0 ? _pythonVersion : "3");
                _statusPython.ToolTipText = _pythonPath;
            }
            else
            {
                _statusPython.Text = "Python не найден";
                _statusPython.ToolTipText = "Установите Python 3 или укажите python.exe";
            }
        }

        private void UpdateControls()
        {
            bool idle = !_isBusy;
            _chkCore.Enabled = idle;
            _chkEffects.Enabled = idle;
            _chkMaps.Enabled = idle;
            _chkUi.Enabled = idle;
            _chkTitle.Enabled = idle;
            _chkPackage.Enabled = idle;
            _linkAll.Enabled = idle;
            _linkNone.Enabled = idle;
            _dataBox.ReadOnly = !idle;
            _outputBox.ReadOnly = !idle;
            _btnBrowseData.Enabled = idle;
            _btnBrowseOutput.Enabled = idle;
            _btnPickRoot.Enabled = idle;
            _btnStart.Enabled = idle;
            _btnCheck.Enabled = idle;
            _btnCancel.Enabled = !idle;
            bool hasOut = false;
            try
            {
                string o = TrimInputPath(_outputBox.Text);
                if (o.Length > 0) hasOut = Directory.Exists(Path.GetFullPath(o));
            }
            catch (Exception) { }
            _btnOpen.Enabled = idle && hasOut;
            _btnCancel.BackColor = !idle ? Color.FromArgb(254, 242, 242) : Color.White;
        }

        private string TrimInputPath(string text)
        {
            if (text == null) return "";
            string s = text.Trim();
            if (s.Length >= 2 && s[0] == '"' && s[s.Length - 1] == '"')
                s = s.Substring(1, s.Length - 2).Trim();
            return s;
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
            string c = Path.GetFullPath(childFull).TrimEnd('\\', '/');
            string p = Path.GetFullPath(parentFull).TrimEnd('\\', '/');
            if (string.Equals(c, p, StringComparison.OrdinalIgnoreCase)) return true;
            return c.StartsWith(p + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase);
        }

        /// <summary>Returns the normalised Data folder, or null with a Russian error message.</summary>
        private string ResolveDataDirOnly(string rawInput, out string gameRoot, out string error)
        {
            gameRoot = null;
            error = null;
            string raw = TrimInputPath(rawInput);
            if (raw.Length == 0)
            {
                error = "Укажите папку с данными Skyrim (Data).";
                return null;
            }
            string full;
            try { full = Path.GetFullPath(raw); }
            catch (Exception)
            {
                error = "Некорректный путь к папке данных Skyrim: " + raw;
                return null;
            }
            if (!Directory.Exists(full))
            {
                error = "Папка данных не найдена: " + full;
                return null;
            }
            if (File.Exists(Path.Combine(full, "Skyrim.esm")))
            {
                gameRoot = full;
                return full;
            }
            string dataSub = Path.Combine(full, "Data");
            if (File.Exists(Path.Combine(dataSub, "Skyrim.esm")))
            {
                gameRoot = full;
                return Path.GetFullPath(dataSub);
            }
            error = "В выбранной папке нет Skyrim.esm. Выберите папку Data игры Skyrim (2011).";
            return null;
        }

        private bool ValidateInputs(out string dataDir, out string outputDir, out List<string> stages, out string error)
        {
            dataDir = null;
            outputDir = null;
            stages = SelectedStages();
            error = null;

            string gameRoot;
            dataDir = ResolveDataDirOnly(_dataBox.Text, out gameRoot, out error);
            if (dataDir == null) return false;

            string rawOut = TrimInputPath(_outputBox.Text);
            if (rawOut.Length == 0)
            {
                error = "Укажите папку вывода.";
                return false;
            }
            string fullOut;
            try { fullOut = Path.GetFullPath(rawOut); }
            catch (Exception)
            {
                error = "Некорректный путь к папке вывода: " + rawOut;
                return false;
            }
            outputDir = fullOut.TrimEnd('\\', '/');
            if (IsDriveRoot(fullOut))
                outputDir = fullOut;

            if (IsSameOrInside(fullOut, dataDir) || (gameRoot != null && !string.Equals(gameRoot, dataDir, StringComparison.OrdinalIgnoreCase) && IsSameOrInside(fullOut, gameRoot)))
            {
                error = "Папка вывода не должна находиться внутри папки игры Skyrim.";
                return false;
            }
            if (File.Exists(fullOut))
            {
                error = "По пути папки вывода находится файл. Укажите папку.";
                return false;
            }
            string name = Path.GetFileName(outputDir);
            if (IsDriveRoot(fullOut) || string.Equals(name, "OpenSK58", StringComparison.OrdinalIgnoreCase) ||
                string.Equals(name, "OpenSK", StringComparison.OrdinalIgnoreCase))
            {
                error = "Выберите отдельную рабочую папку: внутри неё создаются .ctr93-work и OpenSK58. Имя OpenSK58/OpenSK и корень диска не подходят.";
                return false;
            }
            if (_projectRoot.Length == 0 || !File.Exists(Path.Combine(_projectRoot, Backend.MarkerRelative)))
            {
                error = "Не найден скрипт конвертера: engine\\app\\ctr\\convert93.py. Укажите папку проекта (корень репозитория OpenSK3DS).";
                return false;
            }
            if (_pythonPath.Length == 0 || !File.Exists(_pythonPath))
            {
                error = "Python не найден. Установите Python 3 (python.org) или укажите python.exe.";
                return false;
            }
            if (stages.Count == 0)
            {
                error = "Выберите хотя бы один этап.";
                return false;
            }
            return true;
        }

        private List<string> SelectedStages()
        {
            List<string> list = new List<string>();
            if (_chkCore.Checked) list.Add("core");
            if (_chkEffects.Checked) list.Add("effects");
            if (_chkMaps.Checked) list.Add("maps");
            if (_chkUi.Checked) list.Add("ui");
            if (_chkTitle.Checked) list.Add("title");
            if (_chkPackage.Checked) list.Add("package");
            return list;
        }

        private static bool HasStage(List<string> list, string key)
        {
            foreach (string s in list) if (s == key) return true;
            return false;
        }

        private static string NormalizeFullPathSilent(string raw)
        {
            string s = raw.Trim();
            if (s.Length >= 2 && s[0] == '"' && s[s.Length - 1] == '"')
                s = s.Substring(1, s.Length - 2).Trim();
            if (s.Length == 0) return null;
            try { return Path.GetFullPath(s).TrimEnd('\\', '/'); }
            catch (Exception) { return null; }
        }

        private static bool IsExistingInstall(string outputDir)
        {
            if (string.IsNullOrEmpty(outputDir)) return false;
            try { return File.Exists(Path.Combine(outputDir, "OpenSK58", "world_tamriel.osk")); }
            catch (Exception) { return false; }
        }

        private static List<string> CompletedStages(string outputDir)
        {
            List<string> list = new List<string>();
            if (string.IsNullOrEmpty(outputDir)) return list;
            try
            {
                string work = Path.Combine(outputDir, ".ctr93-work");
                foreach (string key in Backend.DataStages)
                {
                    if (File.Exists(Path.Combine(work, key + ".sha256"))) list.Add(key);
                }
            }
            catch (Exception) { }
            return list;
        }

        private static bool SourceMismatch(string outputDir, string dataDir)
        {
            if (string.IsNullOrEmpty(outputDir) || string.IsNullOrEmpty(dataDir)) return false;
            try
            {
                string source = Path.Combine(outputDir, ".ctr93-work", "source.txt");
                if (!File.Exists(source)) return false;
                string saved = File.ReadAllText(source, Encoding.UTF8).Trim().TrimEnd('\\', '/');
                if (saved.Length == 0) return false;
                return !string.Equals(saved, dataDir.TrimEnd('\\', '/'), StringComparison.OrdinalIgnoreCase);
            }
            catch (Exception) { return false; }
        }

        private void UpdateBanner()
        {
            if (_banner == null) return;
            List<string> selected = SelectedStages();
            bool hasPackage = HasStage(selected, "package");
            string outputDir = NormalizeFullPathSilent(_outputBox.Text ?? "");
            string dataDir = null;
            string gameRoot; string ignored;
            if (!string.IsNullOrWhiteSpace(_dataBox.Text))
                dataDir = ResolveDataDirOnly(_dataBox.Text, out gameRoot, out ignored);
            bool existing = IsExistingInstall(outputDir);
            List<string> completed = CompletedStages(outputDir);
            bool mismatch = SourceMismatch(outputDir, dataDir);

            BannerKind kind;
            string title;
            string detail;
            if (selected.Count == 0)
            {
                kind = BannerKind.WorkOnly;
                title = "Этапы не выбраны";
                detail = "Отметьте хотя бы один этап конвертации.";
            }
            else if (!hasPackage)
            {
                kind = BannerKind.WorkOnly;
                title = "Только рабочая папка — экспорт в OpenSK58 отключён";
                detail = "Результаты сохранятся в .ctr93-work. Чтобы выгрузить файлы в OpenSK58, отметьте «Экспорт (package)».";
            }
            else
            {
                List<string> exportTitles = new List<string>();
                foreach (string key in Backend.StageOrder)
                {
                    if (key == "package") continue;
                    bool fromNow = HasStage(selected, key);
                    bool fromBefore = HasStage(completed, key) && !mismatch;
                    if (fromNow || fromBefore) exportTitles.Add(Backend.StageTitle(key));
                }
                string listText = exportTitles.Count > 0 ? string.Join(", ", exportTitles.ToArray()) : "пока ничего";
                bool onlyPackage = selected.Count == 1;
                if (existing)
                {
                    kind = BannerKind.Patch;
                    title = "Патч-экспорт в существующую установку OpenSK58 — без мира";
                    if (onlyPackage)
                    {
                        if (completed.Count > 0)
                            detail = "Ранее завершены: " + listText + " → войдут в экспорт. Мир (world_tamriel.osk) не затрагивается.";
                        else
                            detail = "В .ctr93-work нет завершённых этапов: сначала выполните core, effects, maps, ui или title.";
                    }
                    else
                    {
                        detail = "В экспорт войдут: " + listText + ". Мир (world_tamriel.osk) не затрагивается.";
                    }
                }
                else
                {
                    kind = BannerKind.NoWorld;
                    title = "Экспорт без мира — установленная OpenSK58 не найдена";
                    if (exportTitles.Count == 0)
                        detail = "В .ctr93-work нет завершённых этапов: сначала выполните core, effects, maps, ui или title.";
                    else if (onlyPackage)
                        detail = "Ранее завершены: " + listText + " → экспорт без мира (world_tamriel.osk не создаётся).";
                    else
                        detail = "В OpenSK58 попадут: " + listText + ". world_tamriel.osk не создаётся — это патч, не полная установка.";
                }
                if (mismatch)
                    detail += " · Внимание: .ctr93-work создана для другой папки Data.";
            }
            _bannerKind = kind;
            _bannerTitle = title;
            _bannerDetail = detail;
            _banner.SetContent(kind, title, detail);
            _tips.SetToolTip(_banner, title + "\n" + detail);
            LayoutRoot();
        }

        private void OnInputsChanged()
        {
            if (!_uiReady || _suppressEvents) return;
            UpdateBanner();
            UpdateControls();
        }

        private void OnStageSelectionChanged()
        {
            if (!_uiReady || _suppressEvents) return;
            if (!_isBusy)
            {
                ClearRunResultForPreview();
                RebuildPreviewRows(true);
            }
            UpdateBanner();
        }

        private void ClearRunResultForPreview()
        {
            _outcome = RunOutcome.None;
            _runningRow = null;
            _isCheckRun = false;
            _statusLabel.Text = "Готов к запуску";
            _statusLabel.ForeColor = InkColor;
            _elapsedLabel.Text = "";
            _bar.Value = 0;
            _bar.State = ProgressState.Idle;
            _progressPercent = 0;
            _errorLabel.Visible = false;
            _errorLabel.Text = "";
        }

        private void RebuildPreviewRows(bool resetResult)
        {
            List<string> selected = SelectedStages();
            List<StageRow> rows = new List<StageRow>();
            foreach (string key in selected)
            {
                StageRow row = new StageRow();
                row.Key = key;
                row.Title = Backend.StageTitle(key);
                rows.Add(row);
            }
            _rows = rows;
            _stageList.CheckMode = false;
            _stageList.SetRows(_rows);
            _stageList.PlaceholderText = "Этапы не выбраны";
            LayoutRoot();
        }

        private void SetAllStages(bool on)
        {
            if (_isBusy) return;
            _suppressEvents = true;
            _chkCore.Checked = on;
            _chkEffects.Checked = on;
            _chkMaps.Checked = on;
            _chkUi.Checked = on;
            _chkTitle.Checked = on;
            _chkPackage.Checked = on;
            _suppressEvents = false;
            OnStageSelectionChanged();
        }

        private void FitCard(CardPanel card)
        {
            if (card != null) card.FitToContent();
        }

        private void LayoutRoot()
        {
            if (_root == null || _inLayoutRoot || !IsHandleCreated) return;
            _inLayoutRoot = true;
            try
            {
                _mainPanel.SuspendLayout();
                int scrollW = _mainPanel.VerticalScroll.Visible ? SystemInformation.VerticalScrollBarWidth : 0;
                int w = _mainPanel.ClientSize.Width - _mainPanel.Padding.Horizontal - scrollW;
                if (w < 420) w = 420;
                if (_root.Width != w) _root.Width = w;
                _root.PerformLayout();
                FitCard(_foldersCard);
                FitCard(_stagesCard);
                FitCard(_progressCard);
                int nonLog = 0;
                for (int r = 0; r < 5; r++)
                {
                    Control c = _root.GetControlFromPosition(0, r);
                    if (c != null && c.Visible) nonLog += c.Height + c.Margin.Vertical;
                }
                int avail = _mainPanel.ClientSize.Height - _mainPanel.Padding.Vertical;
                int logH = avail - nonLog - _logHost.Margin.Vertical;
                if (logH < 90) logH = 90;
                if (_logHost.Height != logH) _logHost.Height = logH;
                int total = nonLog + (_logHost.Visible ? _logHost.Height + _logHost.Margin.Vertical : 0);
                if (_root.Height != total) _root.Height = total;
                _root.PerformLayout();
                Size min = new Size(0, total + _mainPanel.Padding.Bottom + 2);
                if (_mainPanel.AutoScrollMinSize != min) _mainPanel.AutoScrollMinSize = min;
            }
            finally
            {
                _mainPanel.ResumeLayout(true);
                _inLayoutRoot = false;
            }
        }

        protected override void OnShown(EventArgs e)
        {
            base.OnShown(e);
            LayoutRoot();
            FlushLog();
        }

        protected override void OnResize(EventArgs e)
        {
            base.OnResize(e);
            LayoutRoot();
        }

        // ------------------------------------------------------------------ browsing / pickers

        private void BrowseData()
        {
            if (_isBusy) return;
            using (FolderBrowserDialog dlg = new FolderBrowserDialog())
            {
                dlg.Description = "Выберите папку Data игры Skyrim (2011) — ту, где лежит Skyrim.esm";
                dlg.ShowNewFolderButton = false;
                string current = NormalizeFullPathSilent(_dataBox.Text ?? "");
                if (!string.IsNullOrEmpty(current) && Directory.Exists(current)) dlg.SelectedPath = current;
                if (dlg.ShowDialog(this) != DialogResult.OK) return;
                _dataBox.Text = dlg.SelectedPath;
                if (!_isBusy) { _errorLabel.Visible = false; LayoutRoot(); }
            }
        }

        private void BrowseOutput()
        {
            if (_isBusy) return;
            using (FolderBrowserDialog dlg = new FolderBrowserDialog())
            {
                dlg.Description = "Выберите отдельную рабочую папку вне папки Skyrim (внутри будут .ctr93-work и OpenSK58)";
                dlg.ShowNewFolderButton = true;
                string current = NormalizeFullPathSilent(_outputBox.Text ?? "");
                if (!string.IsNullOrEmpty(current))
                {
                    if (Directory.Exists(current)) dlg.SelectedPath = current;
                    else
                    {
                        try
                        {
                            string parent = Path.GetDirectoryName(current);
                            if (!string.IsNullOrEmpty(parent) && Directory.Exists(parent)) dlg.SelectedPath = parent;
                        }
                        catch (Exception) { }
                    }
                }
                if (dlg.ShowDialog(this) != DialogResult.OK) return;
                _outputBox.Text = dlg.SelectedPath;
                _errorLabel.Visible = false;
                UpdateControls();
                LayoutRoot();
            }
        }

        private bool PickRootInteractive()
        {
            if (_isBusy) return false;
            using (FolderBrowserDialog dlg = new FolderBrowserDialog())
            {
                dlg.Description = "Выберите корень репозитория OpenSK3DS (папка с engine\\app\\ctr\\convert93.py)";
                dlg.ShowNewFolderButton = false;
                if (_projectRoot.Length > 0 && Directory.Exists(_projectRoot)) dlg.SelectedPath = _projectRoot;
                else if (Directory.Exists(Environment.CurrentDirectory)) dlg.SelectedPath = Environment.CurrentDirectory;
                if (dlg.ShowDialog(this) != DialogResult.OK) return false;
                string root = Backend.FindRootFrom(dlg.SelectedPath);
                if (root == null)
                {
                    ShowValidationError("В выбранной папке нет engine\\app\\ctr\\convert93.py. Укажите корень репозитория OpenSK3DS.");
                    return false;
                }
                _projectRoot = root;
                UpdateRootUi();
                _errorLabel.Visible = false;
                UpdateBanner();
                if (_persist) SaveSettings();
                return true;
            }
        }

        private bool EnsureRootInteractive()
        {
            if (_projectRoot.Length > 0 && File.Exists(Path.Combine(_projectRoot, Backend.MarkerRelative))) return true;
            string found = Backend.FindRootFrom(Application.StartupPath);
            if (found != null) { _projectRoot = found; UpdateRootUi(); return true; }
            return PickRootInteractive();
        }

        private bool PickPythonInteractive()
        {
            using (OpenFileDialog dlg = new OpenFileDialog())
            {
                dlg.Title = "Выберите python.exe (Python 3)";
                dlg.Filter = "python.exe|python.exe|Программы (*.exe)|*.exe";
                dlg.CheckFileExists = true;
                string dir = "";
                try { dir = Path.GetDirectoryName(_pythonPath); } catch (Exception) { }
                if (!string.IsNullOrEmpty(dir) && Directory.Exists(dir)) dlg.InitialDirectory = dir;
                if (dlg.ShowDialog(this) != DialogResult.OK) return false;
                PythonInfo info;
                if (!Backend.ValidatePython(dlg.FileName, out info))
                {
                    ShowValidationError("Выбранный файл не является Python 3. Укажите python.exe версии 3.8 или новее.");
                    return false;
                }
                _pythonPath = info.Path;
                _pythonVersion = info.Version;
                UpdatePythonUi();
                _errorLabel.Visible = false;
                if (_persist) SaveSettings();
                return true;
            }
        }

        private bool EnsurePythonInteractive()
        {
            PythonInfo info;
            if (_pythonPath.Length > 0 && Backend.ValidatePython(_pythonPath, out info))
            {
                _pythonVersion = info.Version;
                UpdatePythonUi();
                return true;
            }
            info = Backend.DiscoverPython("");
            if (info != null)
            {
                _pythonPath = info.Path;
                _pythonVersion = info.Version;
                UpdatePythonUi();
                return true;
            }
            return PickPythonInteractive();
        }

        private void OpenOutputFolder()
        {
            string output = NormalizeFullPathSilent(_outputBox.Text ?? "");
            if (string.IsNullOrEmpty(output) || !Directory.Exists(output))
            {
                ShowValidationError("Папка вывода ещё не создана.");
                return;
            }
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo();
                psi.FileName = output;
                psi.UseShellExecute = true;
                Process.Start(psi);
            }
            catch (Exception ex)
            {
                ShowValidationError("Не удалось открыть папку: " + ex.Message);
            }
        }

        // ------------------------------------------------------------------ running

        private void OnStartClicked()
        {
            if (_isBusy) return;
            if (!EnsureRootInteractive()) return;
            if (!EnsurePythonInteractive()) return;
            string error;
            TryStart(false, out error);
        }

        private void OnCheckClicked()
        {
            if (_isBusy) return;
            if (!EnsureRootInteractive()) return;
            if (!EnsurePythonInteractive()) return;
            string error;
            TryStart(true, out error);
        }

        private void ShowValidationError(string message)
        {
            _statusLabel.Text = "Проверьте параметры запуска";
            _statusLabel.ForeColor = RedColor;
            _errorLabel.Text = message;
            _tips.SetToolTip(_errorLabel, message);
            _errorLabel.Visible = true;
            AppendLog("Параметры запуска: " + message, LogRed, false);
            LayoutRoot();
        }

        internal bool TryStart(bool checkMode, out string error)
        {
            error = null;
            if (_isBusy)
            {
                error = "Конвертер уже выполняется.";
                return false;
            }
            string dataDir, outputDir, validationError;
            List<string> stages;
            if (!ValidateInputs(out dataDir, out outputDir, out stages, out validationError))
            {
                error = validationError;
                ShowValidationError(validationError);
                return false;
            }
            string args = Backend.BuildArguments(_pythonPath, Backend.BackendArgumentPath, dataDir, outputDir, stages, checkMode);
            ProcessRunner runner = new ProcessRunner();
            string startError;
            if (!runner.Start(_pythonPath, args, _projectRoot, Backend.ChildEnvironment(), out startError))
            {
                error = "Не удалось запустить Python: " + startError;
                ShowValidationError(error);
                return false;
            }

            _isBusy = true;
            _runner = runner;
            _isCheckRun = checkMode;
            _outcome = RunOutcome.None;
            _runStart = DateTime.Now;
            _existingAtStart = IsExistingInstall(outputDir);
            _exportedFiles = 0;
            _lastStderrLine = "";
            _lastStderrPrimary = "";
            _lastStdoutError = "";
            _lastStdoutLine = "";
            _parserFail = false;
            _hasPackage = HasStage(stages, "package");
            _runningRow = null;
            _statusStageIndex = 0;
            _statusStageTotal = stages.Count;
            _progressPercent = 0;
            _lastLogWasBlank = false;

            List<StageRow> rows = new List<StageRow>();
            foreach (string key in stages)
            {
                StageRow row = new StageRow();
                row.Key = key;
                row.Title = Backend.StageTitle(key);
                rows.Add(row);
            }
            _rows = rows;
            _stageList.CheckMode = checkMode;
            _stageList.SetRows(_rows);

            _bar.Value = 0;
            _bar.State = ProgressState.Running;
            _elapsedLabel.Text = "0:00";
            _errorLabel.Visible = false;
            _errorLabel.Text = "";
            _statusLabel.ForeColor = InkColor;
            UpdateRunningStatus();

            AppendLogRule((checkMode ? "Проверка данных" : "Запуск конвертации") + " · этапы: " + string.Join(", ", stages.ToArray()));
            AppendLog("Команда: python -u -X utf8 " + args, LogMuted, false);
            UpdateControls();
            UpdateBanner();
            if (_persist) SaveSettings();
            LayoutRoot();
            return true;
        }

        private void RequestCancel()
        {
            if (!_isBusy || _runner == null) return;
            _runner.Cancel();
            _statusLabel.Text = "Отмена…";
            _statusLabel.ForeColor = OrangeColor;
            _btnCancel.Enabled = false;
            AppendLog("Запрошена отмена — останавливаю конвертер и дочерние процессы…", LogOrange, false);
        }

        private StageRow FindRow(string key)
        {
            foreach (StageRow row in _rows) if (row.Key == key) return row;
            return null;
        }

        private void OnStageStarted(int index, int total, string key)
        {
            DateTime now = DateTime.Now;
            if (_runningRow != null && _runningRow.State == StageState.Running)
            {
                _runningRow.State = StageState.Done;
                _runningRow.Fraction = 1.0;
                _runningRow.Seconds = Math.Max(0.0, (now - _runningRow.StartedAt).TotalSeconds);
            }
            StageRow row = FindRow(key);
            if (row == null)
            {
                row = new StageRow();
                row.Key = key;
                row.Title = Backend.StageTitle(key);
                _rows.Add(row);
            }
            row.State = StageState.Running;
            row.StartedAt = now;
            row.Seconds = -1.0;
            row.Fraction = 0.0;
            row.Detail = "";
            _runningRow = row;
            if (total > 0)
            {
                _statusStageIndex = index;
                _statusStageTotal = total;
            }
            _stageList.CheckMode = false;
            _stageList.SetRows(_rows);
            UpdateProgressFromRows();
            UpdateRunningStatus();
            AppendLog(">> Этап " + index + " из " + total + ": " + row.Title + " (" + key + ")", LogBlue, true);
            LayoutRoot();
        }

        private void OnStageFinished(string key, StageState state, double explicitSeconds)
        {
            StageRow row = FindRow(key);
            if (row == null) return;
            if (row.State == StageState.Running && row.Seconds < 0.0)
                row.Seconds = Math.Max(0.0, (DateTime.Now - row.StartedAt).TotalSeconds);
            if (explicitSeconds >= 0.0) row.Seconds = explicitSeconds;
            row.State = state;
            if (state == StageState.Done || state == StageState.Skipped) row.Fraction = 1.0;
            if (_runningRow == row && state != StageState.Running) _runningRow = null;
            UpdateProgressFromRows();
            _stageList.Invalidate();
        }

        private void UpdateProgressFromRows()
        {
            if (_rows.Count == 0)
            {
                _progressPercent = 0;
                _bar.Value = 0;
                return;
            }
            double sum = 0.0;
            foreach (StageRow row in _rows)
            {
                switch (row.State)
                {
                    case StageState.Done:
                    case StageState.Skipped:
                        sum += 1.0;
                        break;
                    case StageState.Running:
                        sum += Math.Max(0.0, Math.Min(0.99, row.Fraction));
                        break;
                    case StageState.Failed:
                        sum += Math.Max(0.0, Math.Min(1.0, row.Fraction));
                        break;
                }
            }
            double pct = 100.0 * sum / _rows.Count;
            _progressPercent = (int)Math.Round(pct);
            _bar.Value = pct;
        }

        private void UpdateRunningStatus()
        {
            if (_isCheckRun)
            {
                _statusLabel.Text = "Проверка данных…";
                _statusLabel.ForeColor = BlueColor;
            }
            else if (_runningRow != null)
            {
                string extra = "";
                if (_runningRow.Key == "package" && _exportedFiles > 0)
                    extra = " · экспортировано файлов: " + _exportedFiles;
                _statusLabel.Text = "Этап " + _statusStageIndex + " из " + _statusStageTotal + ": " + _runningRow.Title + extra;
                _statusLabel.ForeColor = BlueColor;
            }
            else
            {
                _statusLabel.Text = _isCheckRun ? "Проверка данных…" : "Запуск конвертера…";
                _statusLabel.ForeColor = BlueColor;
            }
        }

        private static bool IsKnownStage(string key)
        {
            return Backend.StageIndex(key) >= 0;
        }

        private void HandleStdout(string rawLine)
        {
            string line = rawLine ?? "";
            if (line.Length == 0)
            {
                if (!_lastLogWasBlank) { AppendLog("", LogText, false); _lastLogWasBlank = true; }
                return;
            }
            _lastLogWasBlank = false;
            _lastStdoutLine = line;

            // @@ protocol (optional, for a backend that reports finer progress).
            if (line.StartsWith("@@"))
            {
                if (HandleAtAt(line)) return;
            }

            Match m = RxStageHeader.Match(line);
            if (m.Success)
            {
                string key = m.Groups[3].Value;
                if (IsKnownStage(key))
                {
                    int index = 0, total = 0;
                    int.TryParse(m.Groups[1].Value, out index);
                    int.TryParse(m.Groups[2].Value, out total);
                    OnStageStarted(index, total, key);
                    return;
                }
            }
            if (line == "Готово" || line.StartsWith("Готово "))
            {
                AppendLog(line, LogGreen, true);
                return;
            }
            if (line.StartsWith("Проверка пройдена"))
            {
                AppendLog(line, LogGreen, true);
                return;
            }
            Match sha = RxShaLine.Match(line);
            if (sha.Success)
            {
                string digest = sha.Groups[1].Value;
                string name = sha.Groups[2].Value.Trim();
                _exportedFiles++;
                if (_runningRow != null && _runningRow.Key == "package")
                {
                    _runningRow.Detail = name;
                    UpdateRunningStatus();
                }
                AppendLog("  → " + name + "  ·  sha256 " + digest.Substring(0, 12) + "…", LogExport, false);
                return;
            }
            if (line.StartsWith("Skyrim LE:"))
            {
                AppendLog(line, LogMuted, false);
                return;
            }
            if (line.StartsWith("Ошибка"))
            {
                _lastStdoutError = line.Trim();
                AppendLog(line, LogRed, false);
                return;
            }
            AppendLog(line, LogText, false);
        }

        private bool HandleAtAt(string line)
        {
            Match m = RxAtAtStage.Match(line);
            if (m.Success)
            {
                int index = 0, total = 0;
                int.TryParse(m.Groups[1].Value, out index);
                int.TryParse(m.Groups[2].Value, out total);
                OnStageStarted(index, total, m.Groups[3].Value);
                return true;
            }
            m = RxAtAtDone.Match(line);
            if (m.Success)
            {
                bool skip = m.Groups[1].Value == "SKIP";
                double secs = -1.0;
                if (m.Groups.Count > 3) double.TryParse(m.Groups[3].Value, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out secs);
                StageRow row = FindRow(m.Groups[2].Value);
                if (row != null)
                {
                    row.State = skip ? StageState.Skipped : StageState.Done;
                    row.Fraction = 1.0;
                    if (secs >= 0.0) row.Seconds = secs;
                    else if (row.State == StageState.Running) row.Seconds = 0.0;
                    if (_runningRow == row) _runningRow = null;
                    UpdateProgressFromRows();
                    _stageList.Invalidate();
                    AppendLog((skip ? "Пропущен этап: " : "Завершён этап: ") + row.Title, skip ? LogMuted : LogGreen, false);
                    return true;
                }
                return true;
            }
            m = RxAtAtFail.Match(line);
            if (m.Success)
            {
                _parserFail = true;
                StageRow row = FindRow(m.Groups[1].Value);
                if (row != null)
                {
                    row.State = StageState.Failed;
                    if (_runningRow == row) _runningRow = null;
                }
                string msg = m.Groups[2].Value.Trim();
                if (msg.Length > 0) _lastStdoutError = msg;
                AppendLog("Этап не выполнен: " + (row != null ? row.Title : m.Groups[1].Value) + (msg.Length > 0 ? " — " + msg : ""), LogRed, true);
                return true;
            }
            m = RxAtAtProgress.Match(line);
            if (m.Success)
            {
                StageRow row = FindRow(m.Groups[1].Value);
                double pct;
                if (row != null && double.TryParse(m.Groups[2].Value, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out pct))
                {
                    row.Fraction = Math.Max(0.0, Math.Min(1.0, pct / 100.0));
                    UpdateProgressFromRows();
                    _stageList.Invalidate();
                }
                return true;
            }
            m = RxAtAtProgressPctFirst.Match(line);
            if (m.Success)
            {
                double pct;
                if (double.TryParse(m.Groups[1].Value, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out pct))
                {
                    _progressPercent = (int)Math.Round(Math.Max(0.0, Math.Min(100.0, pct)));
                    _bar.Value = _progressPercent;
                }
                return true;
            }
            m = RxAtAtCheck.Match(line);
            if (m.Success)
            {
                if (m.Groups[1].Value == "ok") { AppendLog("Проверка пройдена.", LogGreen, true); }
                else { _parserFail = true; if (m.Groups[2].Value.Trim().Length > 0) _lastStdoutError = m.Groups[2].Value.Trim(); }
                return true;
            }
            if (line.StartsWith("@@ END"))
            {
                if (line.IndexOf("fail", StringComparison.OrdinalIgnoreCase) >= 0) _parserFail = true;
                return true;
            }
            if (line.StartsWith("@@ BEGIN") || line.StartsWith("@@ TOTAL"))
                return true;
            AppendLog(line, LogMuted, false);
            return true;
        }

        private void HandleStderr(string rawLine)
        {
            string line = rawLine ?? "";
            if (line.Length == 0) return;
            string trimmed = line.Trim();
            if (trimmed.Length == 0) return;
            _lastStderrLine = trimmed;
            if (trimmed.StartsWith("Ошибка", StringComparison.OrdinalIgnoreCase) ||
                trimmed.StartsWith("Error", StringComparison.OrdinalIgnoreCase) ||
                trimmed.StartsWith("Traceback", StringComparison.OrdinalIgnoreCase) ||
                trimmed.IndexOf("Exception", StringComparison.OrdinalIgnoreCase) >= 0)
            {
                if (!trimmed.StartsWith("Traceback", StringComparison.OrdinalIgnoreCase))
                    _lastStderrPrimary = trimmed;
            }
            AppendLog("! " + line, LogRed, false);
        }

        private string BuildErrorSummary(int exitCode)
        {
            if (!string.IsNullOrWhiteSpace(_lastStderrPrimary)) return CleanErrorText(_lastStderrPrimary);
            if (!string.IsNullOrWhiteSpace(_lastStdoutError)) return CleanErrorText(_lastStdoutError);
            if (!string.IsNullOrWhiteSpace(_lastStderrLine)) return CleanErrorText(_lastStderrLine);
            return "Конвертер завершился с кодом " + exitCode + ". Подробности в журнале.";
        }

        private static string CleanErrorText(string s)
        {
            if (s == null) return "";
            s = s.Trim();
            if (s.Length > 500) s = s.Substring(0, 500) + "…";
            return s;
        }

        private void OnTimerTick(object sender, EventArgs e)
        {
            ProcessRunner runner = _runner;
            if (runner != null)
            {
                bool exited = false;
                int exitCode = -1;
                OutputEvent ev;
                while (runner.Events.TryDequeue(out ev))
                {
                    if (ev.Kind == OutputEventKind.StdoutLine) HandleStdout(ev.Line);
                    else if (ev.Kind == OutputEventKind.StderrLine) HandleStderr(ev.Line);
                    else if (ev.Kind == OutputEventKind.Exited) { exited = true; exitCode = ev.ExitCode; }
                }
                if (exited && runner.Events.IsEmpty)
                {
                    _runner = null;
                    FinalizeRun(runner.CancelRequested, exitCode);
                }
            }
            if (_isBusy)
            {
                double elapsed = (DateTime.Now - _runStart).TotalSeconds;
                _elapsedLabel.Text = StageListView.FormatElapsed(elapsed, false);
                _stageList.Invalidate();
            }
            FlushLog();
        }

        private bool AllRowsPending()
        {
            foreach (StageRow row in _rows)
                if (row.State != StageState.Pending) return false;
            return true;
        }

        private void FinalizeRun(bool cancelled, int exitCode)
        {
            _isBusy = false;
            DateTime now = DateTime.Now;
            double totalSec = Math.Max(0.0, (now - _runStart).TotalSeconds);
            _elapsedLabel.Text = StageListView.FormatElapsed(totalSec, false);

            if (cancelled)
            {
                _outcome = RunOutcome.Cancelled;
                if (_runningRow != null)
                {
                    _runningRow.State = StageState.Cancelled;
                    _runningRow.Seconds = _runningRow.ElapsedSeconds(now);
                    _runningRow.Fraction = 0.0;
                    _runningRow = null;
                }
                _bar.State = ProgressState.Cancelled;
                _statusLabel.Text = "Отменено пользователем";
                _statusLabel.ForeColor = OrangeColor;
                AppendLog("Отменено пользователем. Завершённые этапы сохранены в .ctr93-work.", LogOrange, true);
            }
            else if (exitCode == 0 && !_parserFail)
            {
                _outcome = RunOutcome.Success;
                foreach (StageRow row in _rows)
                {
                    if (row.State == StageState.Running)
                    {
                        row.State = StageState.Done;
                        row.Seconds = row.ElapsedSeconds(now);
                        row.Fraction = 1.0;
                    }
                    else if (row.State == StageState.Pending)
                    {
                        row.State = StageState.Done;
                        row.Fraction = 1.0;
                        if (!_isCheckRun) row.Seconds = 0.0;
                    }
                }
                _runningRow = null;
                _bar.Value = 100.0;
                _progressPercent = 100;
                _bar.State = ProgressState.Success;
                _errorLabel.Visible = false;
                _errorLabel.Text = "";
                if (_isCheckRun)
                {
                    _statusLabel.Text = "Проверка пройдена";
                    _statusLabel.ForeColor = GreenColor;
                    AppendLog("Проверка пройдена.", LogGreen, true);
                }
                else
                {
                    string doneText;
                    if (_hasPackage)
                    {
                        if (_existingAtStart) doneText = "Готово — патч-экспорт в OpenSK58 (без мира)";
                        else doneText = "Готово — экспорт без мира в OpenSK58";
                        if (_exportedFiles > 0) doneText += " · файлов: " + _exportedFiles;
                    }
                    else
                    {
                        doneText = "Готово — результаты в .ctr93-work";
                    }
                    _statusLabel.Text = doneText;
                    _statusLabel.ForeColor = GreenColor;
                    AppendLog(doneText + " · время " + StageListView.FormatElapsed(totalSec, false), LogGreen, true);
                }
            }
            else
            {
                _outcome = RunOutcome.Failed;
                if (_runningRow != null)
                {
                    _runningRow.State = StageState.Failed;
                    _runningRow.Seconds = _runningRow.ElapsedSeconds(now);
                    _runningRow = null;
                }
                else if (!_isCheckRun && _rows.Count > 0 && AllRowsPending())
                {
                    // The backend stopped during preflight, before printing any [i/n] line.
                    _rows[0].State = StageState.Failed;
                    _rows[0].Seconds = totalSec;
                }
                _bar.State = ProgressState.Error;
                _statusLabel.ForeColor = RedColor;
                string summary = BuildErrorSummary(exitCode);
                if (_isCheckRun)
                {
                    _statusLabel.Text = "Проверка не пройдена";
                    _errorLabel.Text = summary;
                    AppendLog("Проверка не пройдена: " + summary + " · код " + exitCode, LogRed, true);
                }
                else
                {
                    _statusLabel.Text = "Ошибка конвертации";
                    _errorLabel.Text = summary;
                    AppendLog("Ошибка: " + summary + " · код " + exitCode, LogRed, true);
                }
                _tips.SetToolTip(_errorLabel, summary);
                _errorLabel.Visible = true;
            }

            _stageList.SetRows(_rows);
            UpdateControls();
            UpdateBanner();
            if (_persist) SaveSettings();
            LayoutRoot();
            FlushLog();

            if (_closingAfterCancel)
            {
                _closingAfterCancel = false;
                BeginInvoke(new Action(delegate { Close(); }));
            }
        }

        // ------------------------------------------------------------------ log

        private void AppendLog(string text, Color color, bool bold)
        {
            LogItem item = new LogItem();
            if (text != null && text.Length > 0)
            {
                // Timestamp is added when the line is shown, not when a rule is used.
                item.Text = DateTime.Now.ToString("HH:mm:ss") + "  " + text + "\n";
            }
            else
            {
                item.Text = "\n";
            }
            item.Color = color;
            item.Bold = bold;
            _logQueue.Enqueue(item);
        }

        private void AppendLogRule(string text)
        {
            LogItem item = new LogItem();
            item.Text = "────────  " + text + "  ────────\n";
            item.Color = Color.FromArgb(125, 211, 252);
            item.Bold = true;
            _logQueue.Enqueue(item);
        }

        private void AppendStyled(LogItem style, string text)
        {
            if (text.Length == 0) return;
            int start = _log.TextLength;
            _log.SelectionStart = start;
            _log.SelectionLength = 0;
            _log.SelectionColor = style.Color;
            _log.SelectionFont = style.Bold ? _logBoldFont : _logFont;
            _log.AppendText(text);
        }

        private void FlushLog()
        {
            if (_logQueue.Count == 0) return;
            _log.SuspendLayout();
            try
            {
                int budget = 500;
                LogItem current = null;
                StringBuilder batch = new StringBuilder();
                while (_logQueue.Count > 0 && budget > 0)
                {
                    LogItem item = _logQueue.Dequeue();
                    budget--;
                    if (current == null)
                    {
                        current = item;
                        batch.Append(item.Text);
                    }
                    else if (item.Color == current.Color && item.Bold == current.Bold)
                    {
                        batch.Append(item.Text);
                    }
                    else
                    {
                        AppendStyled(current, batch.ToString());
                        batch.Length = 0;
                        current = item;
                        batch.Append(item.Text);
                    }
                }
                if (current != null && batch.Length > 0)
                    AppendStyled(current, batch.ToString());

                if (_log.TextLength > 320000)
                {
                    int cut = _log.TextLength - 220000;
                    _log.Select(0, cut);
                    _log.SelectedText = "";
                }
                _log.SelectionStart = _log.TextLength;
                _log.SelectionLength = 0;
                _log.SelectionColor = LogText;
                _log.SelectionFont = _logFont;
                _log.ScrollToCaret();
            }
            finally
            {
                _log.ResumeLayout(true);
            }
        }

        // ------------------------------------------------------------------ settings / lifecycle

        private void SaveSettings()
        {
            if (_settings == null) return;
            try
            {
                _settings.DataDir = _dataBox.Text.Trim();
                _settings.OutputDir = _outputBox.Text.Trim();
                _settings.ProjectRoot = _projectRoot;
                _settings.PythonPath = _pythonPath;
                _settings.Stages = string.Join(",", SelectedStages().ToArray());
                _settings.Save();
            }
            catch (Exception) { }
        }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            if (_isBusy)
            {
                if (!_closingAfterCancel)
                {
                    DialogResult r = MessageBox.Show(this,
                        "Конвертация ещё выполняется. Отменить её и выйти?",
                        AppTitle, MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2);
                    if (r != DialogResult.Yes) { e.Cancel = true; return; }
                    _closingAfterCancel = true;
                    RequestCancel();
                }
                e.Cancel = true;
                base.OnFormClosing(e);
                return;
            }
            if (_persist) SaveSettings();
            base.OnFormClosing(e);
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            if (_timer != null) { _timer.Stop(); _timer.Dispose(); }
            base.OnFormClosed(e);
        }

        // ------------------------------------------------------------------ hooks for the selftest

        internal bool IsBusy { get { return _isBusy; } }
        internal RunOutcome Outcome { get { return _outcome; } }
        internal string StatusText { get { return _statusLabel.Text; } }
        internal string ErrorText { get { return _errorLabel.Visible ? _errorLabel.Text : ""; } }
        internal string BannerTitle { get { return _bannerTitle; } }
        internal string BannerDetail { get { return _bannerDetail; } }
        internal BannerKind BannerKind { get { return _bannerKind; } }
        internal int ProgressPercent { get { return _progressPercent; } }
        internal int ExportedFiles { get { return _exportedFiles; } }
        internal string LogContent { get { return _log.Text; } }
        internal string ProjectRoot { get { return _projectRoot; } }
        internal string PythonPath { get { return _pythonPath; } }
        internal string PythonVersion { get { return _pythonVersion; } }
        internal StageRow RunningRow { get { return _runningRow; } }
        internal bool ExistingAtStart { get { return _existingAtStart; } }
        internal double TotalElapsed { get { return _runStart == DateTime.MinValue ? 0.0 : (DateTime.Now - _runStart).TotalSeconds; } }
        internal List<string> SelectedStagesCopy() { return SelectedStages(); }
        internal List<StageRow> RowsCopy()
        {
            List<StageRow> list = new List<StageRow>();
            foreach (StageRow r in _rows)
            {
                StageRow c = new StageRow();
                c.Key = r.Key; c.Title = r.Title; c.State = r.State; c.Fraction = r.Fraction;
                c.Seconds = r.Seconds; c.StartedAt = r.StartedAt; c.Detail = r.Detail;
                list.Add(c);
            }
            return list;
        }

        internal void SetTestEnvironment(string root, string pythonPath, string pythonVersion, string dataDir, string outputDir)
        {
            _projectRoot = root ?? "";
            _pythonPath = pythonPath ?? "";
            _pythonVersion = pythonVersion ?? "";
            _suppressEvents = true;
            _dataBox.Text = dataDir ?? "";
            _outputBox.Text = outputDir ?? "";
            _suppressEvents = false;
            UpdateRootUi();
            UpdatePythonUi();
            ClearRunResultForPreview();
            RebuildPreviewRows(true);
            UpdateControls();
            UpdateBanner();
        }

        internal void SetStagesForTest(params string[] keys)
        {
            HashSet<string> set = new HashSet<string>();
            if (keys != null) foreach (string k in keys) set.Add(k);
            _suppressEvents = true;
            _chkCore.Checked = set.Contains("core");
            _chkEffects.Checked = set.Contains("effects");
            _chkMaps.Checked = set.Contains("maps");
            _chkUi.Checked = set.Contains("ui");
            _chkTitle.Checked = set.Contains("title");
            _chkPackage.Checked = set.Contains("package");
            _suppressEvents = false;
            OnStageSelectionChanged();
        }

        internal void CancelForTest()
        {
            RequestCancel();
        }

        internal int StageListHeight { get { return _stageList.Height; } }
        internal int LogHeight { get { return _logHost.Height; } }
        internal bool OpenButtonEnabled { get { return _btnOpen.Enabled; } }
        internal bool CancelButtonEnabled { get { return _btnCancel.Enabled; } }


    }
}
