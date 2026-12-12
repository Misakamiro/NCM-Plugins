using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Windows.Forms;
using Microsoft.Win32;

namespace NCMThemeFollowerInstaller
{
    internal static class Program
    {
        internal const string WinmmResource = "NCM.WINMM.dll";
        internal const string SettingsResource = "NCM.Settings.exe";
        internal const string Marker = "NCMThemeFollower/1";

        [STAThread]
        private static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new InstallerForm());
        }

        internal static void ExtractResource(string name, string destination)
        {
            using (Stream stream = Assembly.GetExecutingAssembly()
                       .GetManifestResourceStream(name))
            {
                if (stream == null)
                {
                    throw new InvalidOperationException(
                        "安装器缺少内嵌资源：" + name);
                }
                using (FileStream file = new FileStream(destination, FileMode.Create,
                           FileAccess.Write, FileShare.None))
                {
                    stream.CopyTo(file);
                }
            }
        }

        internal static string Sha256(string path)
        {
            using (SHA256 sha = SHA256.Create())
            using (FileStream file = File.OpenRead(path))
            {
                byte[] hash = sha.ComputeHash(file);
                StringBuilder text = new StringBuilder();
                for (int i = 0; i < hash.Length; i++)
                {
                    text.Append(hash[i].ToString("X2"));
                }
                return text.ToString();
            }
        }
    }

    internal sealed class InstallerForm : Form
    {
        private readonly Label _titleLabel;
        private readonly Label _subtitleLabel;
        private readonly Label _pathLabel;
        private readonly Label _versionLabel;
        private readonly Label _statusLabel;
        private readonly CheckBox _enabledBox;
        private readonly CheckBox _respectBox;
        private readonly ComboBox _sourceBox;
        private readonly Button _installButton;
        private readonly Button _uninstallButton;
        private readonly Button _logButton;
        private readonly Button _refreshButton;
        private readonly Button _startButton;
        private readonly TextBox _logBox;
        private readonly Label _footerLabel;

        private string _installDir;
        private bool _busy;

        public InstallerForm()
        {
            Text = "网易云插件安装器（单文件版）";
            ClientSize = new Size(680, 540);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            MinimizeBox = true;
            StartPosition = FormStartPosition.CenterScreen;
            Font = new Font("Microsoft YaHei UI", 9F, FontStyle.Regular, GraphicsUnit.Point);
            BackColor = Color.FromArgb(30, 30, 34);
            ForeColor = Color.WhiteSmoke;

            _titleLabel = new Label();
            _titleLabel.Text = "网易云插件安装器";
            _titleLabel.Font = new Font("Microsoft YaHei UI", 15F, FontStyle.Bold, GraphicsUnit.Point);
            _titleLabel.ForeColor = Color.White;
            _titleLabel.AutoSize = true;
            _titleLabel.Location = new Point(18, 14);
            Controls.Add(_titleLabel);

            _subtitleLabel = new Label();
            _subtitleLabel.Text = "跟随系统 · Apple Music-like Lyrics · 实时毛玻璃     社区歌词按歌曲 ID 在线查询";
            _subtitleLabel.ForeColor = Color.FromArgb(180, 184, 194);
            _subtitleLabel.AutoSize = true;
            _subtitleLabel.Location = new Point(20, 52);
            Controls.Add(_subtitleLabel);

            _pathLabel = new Label();
            _pathLabel.AutoSize = true;
            _pathLabel.Location = new Point(20, 88);
            _pathLabel.ForeColor = Color.FromArgb(220, 224, 232);
            Controls.Add(_pathLabel);

            _versionLabel = new Label();
            _versionLabel.AutoSize = true;
            _versionLabel.Location = new Point(20, 110);
            _versionLabel.ForeColor = Color.FromArgb(180, 184, 194);
            Controls.Add(_versionLabel);

            _statusLabel = new Label();
            _statusLabel.AutoSize = true;
            _statusLabel.Location = new Point(20, 132);
            _statusLabel.ForeColor = Color.FromArgb(120, 220, 160);
            Controls.Add(_statusLabel);

            GroupBox options = new GroupBox();
            options.Text = "选项";
            options.ForeColor = Color.WhiteSmoke;
            options.Location = new Point(18, 160);
            options.Size = new Size(644, 104);
            Controls.Add(options);

            _enabledBox = new CheckBox();
            _enabledBox.Text = "启用跟随系统";
            _enabledBox.AutoSize = true;
            _enabledBox.Location = new Point(16, 28);
            _enabledBox.ForeColor = Color.WhiteSmoke;
            options.Controls.Add(_enabledBox);

            _respectBox = new CheckBox();
            _respectBox.Text = "尊重客户端自定义主题（红色/自定义/透明玻璃）";
            _respectBox.AutoSize = true;
            _respectBox.Location = new Point(16, 58);
            _respectBox.ForeColor = Color.WhiteSmoke;
            options.Controls.Add(_respectBox);

            Label sourceLabel = new Label();
            sourceLabel.Text = "跟随模式";
            sourceLabel.AutoSize = true;
            sourceLabel.Location = new Point(390, 30);
            sourceLabel.ForeColor = Color.WhiteSmoke;
            options.Controls.Add(sourceLabel);

            _sourceBox = new ComboBox();
            _sourceBox.DropDownStyle = ComboBoxStyle.DropDownList;
            _sourceBox.Location = new Point(470, 27);
            _sourceBox.Size = new Size(150, 24);
            _sourceBox.Items.Add("应用模式（推荐）");
            _sourceBox.Items.Add("系统模式");
            options.Controls.Add(_sourceBox);

            _installButton = MakeButton("安装 / 修复", 18, 282, 150);
            _installButton.Click += InstallClicked;
            Controls.Add(_installButton);

            _uninstallButton = MakeButton("卸载", 176, 282, 96);
            _uninstallButton.Click += UninstallClicked;
            Controls.Add(_uninstallButton);

            _logButton = MakeButton("打开日志", 280, 282, 96);
            _logButton.Click += OpenLogClicked;
            Controls.Add(_logButton);

            _refreshButton = MakeButton("刷新", 384, 282, 76);
            _refreshButton.Click += RefreshClicked;
            Controls.Add(_refreshButton);

            _startButton = MakeButton("启动网易云", 468, 282, 110);
            _startButton.Click += StartClicked;
            Controls.Add(_startButton);
            Button rollback = MakeButton("恢复", 586, 282, 76);
            rollback.Click += delegate { Recover(false); };
            Controls.Add(rollback);
            Button safe = MakeButton("关闭玻璃", 538, 318, 124);
            safe.Click += delegate { Recover(true); };
            Controls.Add(safe);

            Label logLabel = new Label();
            logLabel.Text = "日志";
            logLabel.AutoSize = true;
            logLabel.Location = new Point(20, 328);
            logLabel.ForeColor = Color.WhiteSmoke;
            Controls.Add(logLabel);

            _logBox = new TextBox();
            _logBox.Multiline = true;
            _logBox.ReadOnly = true;
            _logBox.ScrollBars = ScrollBars.Vertical;
            _logBox.Location = new Point(20, 350);
            _logBox.Size = new Size(642, 150);
            _logBox.BackColor = Color.FromArgb(20, 20, 24);
            _logBox.ForeColor = Color.FromArgb(210, 214, 220);
            _logBox.Font = new Font("Consolas", 9F, FontStyle.Regular, GraphicsUnit.Point);
            Controls.Add(_logBox);

            _footerLabel = new Label();
            _footerLabel.AutoSize = true;
            _footerLabel.Location = new Point(20, 510);
            _footerLabel.ForeColor = Color.FromArgb(150, 154, 164);
            _footerLabel.Text = "单文件安装器；写入 Program Files 需要一次管理员权限。";
            Controls.Add(_footerLabel);

            Load += delegate { RefreshState(); };
        }

        private Button MakeButton(string text, int x, int y, int width)
        {
            Button button = new Button();
            button.Text = text;
            button.Location = new Point(x, y);
            button.Size = new Size(width, 32);
            button.FlatStyle = FlatStyle.Flat;
            button.FlatAppearance.BorderColor = Color.FromArgb(80, 84, 94);
            button.BackColor = Color.FromArgb(48, 48, 56);
            button.ForeColor = Color.WhiteSmoke;
            return button;
        }

        private void AppendLog(string text)
        {
            if (string.IsNullOrEmpty(text)) return;
            if (InvokeRequired)
            {
                BeginInvoke(new Action<string>(AppendLog), text);
                return;
            }
            _logBox.AppendText(text);
            if (!text.EndsWith("\n")) _logBox.AppendText(Environment.NewLine);
            _logBox.SelectionStart = _logBox.TextLength;
            _logBox.ScrollToCaret();
        }

        private static string FindInstallDir()
        {
            try
            {
                using (RegistryKey key = Registry.LocalMachine.OpenSubKey(
                           @"SOFTWARE\WOW6432Node\Netease\CloudMusic"))
                {
                    if (key != null)
                    {
                        object value = key.GetValue("install_dir");
                        if (value != null && Directory.Exists(value.ToString()))
                        {
                            return value.ToString();
                        }
                    }
                }
            }
            catch
            {
            }
            return @"C:\Program Files\Netease\CloudMusic";
        }

        private static Dictionary<string, string> ReadIni(string path)
        {
            Dictionary<string, string> values = new Dictionary<string, string>(
                StringComparer.OrdinalIgnoreCase);
            try
            {
                if (!File.Exists(path)) return values;
                foreach (string raw in File.ReadAllLines(path))
                {
                    string line = raw.Trim();
                    if (line.Length == 0 || line[0] == ';' || line[0] == '#') continue;
                    int eq = line.IndexOf('=');
                    if (eq <= 0) continue;
                    values[line.Substring(0, eq).Trim()] = line.Substring(eq + 1).Trim();
                }
            }
            catch
            {
            }
            return values;
        }

        private static string ConfigValue(Dictionary<string, string> values,
                                          string key, string fallback)
        {
            string value;
            if (values.TryGetValue(key, out value) && value.Length > 0) return value;
            return fallback;
        }

        internal static bool HasMarker(string path)
        {
            try
            {
                if (!File.Exists(path)) return false;
                byte[] bytes = File.ReadAllBytes(path);
                string text = Encoding.ASCII.GetString(bytes) + "\n" +
                              Encoding.Unicode.GetString(bytes);
                return text.Contains(Program.Marker) || (bytes.Length > 1 && Encoding.Unicode.GetString(bytes, 1, bytes.Length - 1).Contains(Program.Marker));
            }
            catch
            {
                return false;
            }
        }

        private static bool IsInstalled(string installDir)
        {
            return HasMarker(Path.Combine(installDir, "WINMM.dll"));
        }

        private static string ProgramDataConfigPath()
        {
            return Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData),
                "NCMThemeFollower", "config.ini");
        }

        private static string LocalConfigPath()
        {
            return Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "NCMThemeFollower", "config.ini");
        }

        private static string LogPath()
        {
            return Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "NCMThemeFollower", "follower.log");
        }

        private string RuntimeStatus(bool lyrics)
        {
            try
            {
                var processes = new Dictionary<int, DateTime>();
                foreach (Process process in Process.GetProcessesByName("cloudmusic"))
                using (process)
                {
                    try
                    {
                        if (String.Equals(process.MainModule.FileName, Path.Combine(_installDir, "cloudmusic.exe"), StringComparison.OrdinalIgnoreCase))
                            processes[process.Id] = process.StartTime;
                    }
                    catch (InvalidOperationException) { }
                }
                if (processes.Count == 0) return "已安装（客户端未运行）";
                if (!File.Exists(LogPath())) return "已安装（无日志）";
                using (var stream = new FileStream(LogPath(), FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                using (var reader = new StreamReader(stream))
                {
                    if (stream.Length > 262144) stream.Seek(-262144, SeekOrigin.End);
                    return Deployment.PageStatus(reader.ReadToEnd().Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries), processes, DateTime.Now, lyrics);
                }
            }
            catch { return "已安装（无法核实运行状态）"; }
        }

        private void RefreshState()
        {
            _installDir = FindInstallDir();
            string exe = Path.Combine(_installDir, "cloudmusic.exe");
            string version = "-";
            try
            {
                if (File.Exists(exe)) version = FileVersionInfo.GetVersionInfo(exe).FileVersion;
            }
            catch
            {
            }

            Dictionary<string, string> values = ReadIni(ProgramDataConfigPath());
            foreach (KeyValuePair<string, string> pair in ReadIni(LocalConfigPath()))
            {
                values[pair.Key] = pair.Value;
            }

            _pathLabel.Text = "网易云路径：" + _installDir;
            _versionLabel.Text = "客户端版本：" + version;
            bool installed = IsInstalled(_installDir);
            string runtime = installed ? RuntimeStatus(ConfigValue(values, "amll_enabled", "1") != "0") : "未安装";
            _statusLabel.Text = "状态：" + runtime;
            _statusLabel.ForeColor = installed
                ? (!runtime.Contains("运行正常")
                       ? Color.FromArgb(240, 180, 90)
                       : Color.FromArgb(120, 220, 160))
                : Color.FromArgb(240, 180, 90);

            _enabledBox.Checked = ConfigValue(values, "enabled", "1") != "0";
            _respectBox.Checked = ConfigValue(values, "respect_custom_themes", "1") != "0";
            _sourceBox.SelectedIndex =
                ConfigValue(values, "theme_source", "apps") == "system" ? 1 : 0;

            _uninstallButton.Enabled = installed && !_busy;
            _startButton.Enabled = File.Exists(exe) && !_busy;
            _installButton.Enabled = !_busy;
            _logButton.Enabled = !_busy;
            _refreshButton.Enabled = !_busy;

            AppendLog("安装目录：" + _installDir + "，状态：" + runtime);
        }

        private void RefreshClicked(object sender, EventArgs e)
        {
            RefreshState();
        }

        private void SetBusy(bool busy)
        {
            _busy = busy;
            _installButton.Enabled = !busy;
            _uninstallButton.Enabled = !busy && IsInstalled(_installDir);
            _logButton.Enabled = !busy;
            _refreshButton.Enabled = !busy;
            _startButton.Enabled = !busy;
            _enabledBox.Enabled = !busy;
            _respectBox.Enabled = !busy;
            _sourceBox.Enabled = !busy;
            Cursor = busy ? Cursors.WaitCursor : Cursors.Default;
            Application.DoEvents();
        }

        private static bool IsCloudMusicRunning()
        {
            try
            {
                return Process.GetProcessesByName("cloudmusic").Length > 0;
            }
            catch
            {
                return false;
            }
        }

        private void InstallClicked(object sender, EventArgs e)
        {
            if (_busy) return;
            if (IsCloudMusicRunning())
            {
                MessageBox.Show(this,
                    "请先完全退出网易云（托盘图标 → 退出），然后再安装/修复。",
                    "网易云正在运行", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            SetBusy(true);
            AppendLog("开始安装/修复（单文件内嵌资源）...");
            try
            {
                DoInstall();
                AppendLog("安装完成。");
            }
            catch (Exception ex)
            {
                AppendLog("安装失败：" + ex.Message);
                MessageBox.Show(this, ex.ToString(), "安装失败",
                                MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
            finally
            {
                SetBusy(false);
                RefreshState();
            }
        }

        private Deployment Files()
        {
            return new Deployment(_installDir, ProgramDataConfigPath(), LocalConfigPath());
        }

        private void DoInstall()
        {
            if (!File.Exists(Path.Combine(_installDir, "cloudmusic.exe"))) throw new FileNotFoundException("找不到网易云客户端");
            Deployment files = Files();
            AppendLog("安装前快照：" + files.Change(() => files.Install(WriteConfig)));
            AppendLog("WINMM.dll sha256=" + Program.Sha256(Path.Combine(_installDir, "WINMM.dll")));
        }

        private void Recover(bool safe)
        {
            if (_busy) return;
            if (IsCloudMusicRunning()) { MessageBox.Show(this, "请先从托盘退出网易云。"); return; }
            string prompt = safe ? "关闭实时毛玻璃，恢复原生窗口渲染？" : "恢复最近一份可用快照的程序及配置？已标记故障的版本会跳过，当前文件也会备份。";
            if (MessageBox.Show(this, prompt, "恢复", MessageBoxButtons.YesNo) != DialogResult.Yes) return;
            SetBusy(true);
            try
            {
                if (safe)
                {
                    var values = ReadIni(LocalConfigPath());
                    values["glass_enabled"] = "0";
                    WriteIni(LocalConfigPath(), values);
                    File.Delete(LocalConfigPath() + ".glass-pending");
                    AppendLog("已关闭玻璃，下次启动使用原生渲染。");
                }
                else AppendLog("已恢复。恢复前快照：" + Files().Rollback());
            }
            catch (Exception error) { MessageBox.Show(this, error.Message, "恢复失败"); }
            finally { SetBusy(false); RefreshState(); }
        }

        private void WriteConfig()
        {
            Dictionary<string, string> values = ReadIni(ProgramDataConfigPath());
            foreach (KeyValuePair<string, string> pair in ReadIni(LocalConfigPath()))
            {
                values[pair.Key] = pair.Value;
            }

            values["enabled"] = _enabledBox.Checked ? "1" : "0";
            values["respect_custom_themes"] = _respectBox.Checked ? "1" : "0";
            values["theme_source"] = _sourceBox.SelectedIndex == 1 ? "system" : "apps";
            values["poll_ms"] = ConfigValue(values, "poll_ms", "1000");
            values["startup_apply"] = ConfigValue(values, "startup_apply", "1");
            values["log_level"] = ConfigValue(values, "log_level", "info");
            values["probe_only"] = "0";
            values["resource_hijack"] = "0";

            WriteIni(ProgramDataConfigPath(), values);
            WriteIni(LocalConfigPath(), values);
        }

        private static void WriteIni(string path, Dictionary<string, string> values)
        {
            string dir = Path.GetDirectoryName(path);
            if (!Directory.Exists(dir)) Directory.CreateDirectory(dir);
            List<string> lines = new List<string>();
            lines.Add("; NCM Theme Follower configuration");
            lines.Add("; " + Program.Marker);
            foreach (KeyValuePair<string, string> pair in values)
            {
                lines.Add(pair.Key + "=" + pair.Value);
            }
            Deployment.Replace(path, temp => File.WriteAllLines(temp, lines.ToArray(), new UTF8Encoding(false)));
        }

        private void UninstallClicked(object sender, EventArgs e)
        {
            if (_busy) return;
            if (IsCloudMusicRunning())
            {
                MessageBox.Show(this,
                    "请先完全退出网易云，然后再卸载。",
                    "网易云正在运行", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            if (MessageBox.Show(this, "卸载全部三个插件并保留配置和备份？", "卸载",
                                MessageBoxButtons.YesNo, MessageBoxIcon.Question) !=
                DialogResult.Yes)
            {
                return;
            }
            SetBusy(true);
            AppendLog("开始卸载...");
            try
            {
                DoUninstall();
                AppendLog("卸载完成。");
            }
            catch (Exception ex)
            {
                AppendLog("卸载失败：" + ex.Message);
                MessageBox.Show(this, ex.ToString(), "卸载失败",
                                MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
            finally
            {
                SetBusy(false);
                RefreshState();
            }
        }

        private void DoUninstall()
        {
            Deployment files = Files();
            AppendLog("卸载前快照：" + files.Change(files.Uninstall));
        }

        private void OpenLogClicked(object sender, EventArgs e)
        {
            string logPath = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "NCMThemeFollower", "follower.log");
            if (!File.Exists(logPath))
            {
                MessageBox.Show(this, "日志文件还不存在：\r\n" + logPath, "日志",
                                MessageBoxButtons.OK, MessageBoxIcon.Information);
                return;
            }
            try
            {
                Process.Start("notepad.exe", "\"" + logPath + "\"");
            }
            catch (Exception ex)
            {
                MessageBox.Show(this, ex.Message, "无法打开日志",
                                MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
        }

        private void StartClicked(object sender, EventArgs e)
        {
            string exe = Path.Combine(_installDir, "cloudmusic.exe");
            if (!File.Exists(exe))
            {
                MessageBox.Show(this, "找不到 cloudmusic.exe", "启动失败",
                                MessageBoxButtons.OK, MessageBoxIcon.Error);
                return;
            }
            try
            {
                Process.Start(new ProcessStartInfo(exe) { WorkingDirectory = _installDir });
            }
            catch (Exception ex)
            {
                MessageBox.Show(this, ex.Message, "启动失败",
                                MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
        }
    }
}
