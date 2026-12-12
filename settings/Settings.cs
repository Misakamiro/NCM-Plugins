using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Text;
using System.Windows.Forms;

namespace NCMThemeFollowerSettings
{
    internal static class Program
    {
        [STAThread]
        private static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new SettingsForm());
        }
    }

    internal sealed class SettingsForm : Form
    {
        private const string Marker = "NCMThemeFollower/1";

        private readonly CheckBox _enabledBox;
        private readonly CheckBox _respectBox;
        private readonly ComboBox _sourceBox;
        private readonly Label _statusLabel;
        private readonly Button _saveButton;
        private readonly Button _cancelButton;
        private readonly Button _logButton;

        private string _programDataPath;
        private string _localDataPath;
        private Dictionary<string, string> _values;

        public SettingsForm()
        {
            Text = "网易云主题跟随设置";
            ClientSize = new Size(500, 300);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            MinimizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            Font = new Font("Microsoft YaHei UI", 9F, FontStyle.Regular, GraphicsUnit.Point);
            BackColor = Color.FromArgb(246, 247, 250);

            Label title = new Label();
            title.Text = "主题跟随设置";
            title.Font = new Font("Microsoft YaHei UI", 14F, FontStyle.Bold, GraphicsUnit.Point);
            title.AutoSize = true;
            title.Location = new Point(18, 16);
            Controls.Add(title);

            Label hint = new Label();
            hint.Text = "修改会写入当前用户配置，网易云将在约 1 秒内自动应用。";
            hint.ForeColor = Color.FromArgb(90, 96, 108);
            hint.AutoSize = true;
            hint.Location = new Point(20, 50);
            Controls.Add(hint);

            _enabledBox = new CheckBox();
            _enabledBox.Text = "启用跟随系统";
            _enabledBox.AutoSize = true;
            _enabledBox.Location = new Point(22, 88);
            Controls.Add(_enabledBox);

            _respectBox = new CheckBox();
            _respectBox.Text = "尊重客户端自定义主题（红色/自定义/透明玻璃）";
            _respectBox.AutoSize = true;
            _respectBox.Location = new Point(22, 118);
            Controls.Add(_respectBox);

            Label sourceLabel = new Label();
            sourceLabel.Text = "跟随模式";
            sourceLabel.AutoSize = true;
            sourceLabel.Location = new Point(22, 156);
            Controls.Add(sourceLabel);

            _sourceBox = new ComboBox();
            _sourceBox.DropDownStyle = ComboBoxStyle.DropDownList;
            _sourceBox.Location = new Point(120, 152);
            _sourceBox.Size = new Size(220, 24);
            _sourceBox.Items.Add("应用模式（推荐）");
            _sourceBox.Items.Add("系统模式");
            Controls.Add(_sourceBox);

            _statusLabel = new Label();
            _statusLabel.AutoSize = true;
            _statusLabel.Location = new Point(22, 195);
            _statusLabel.ForeColor = Color.FromArgb(70, 110, 90);
            Controls.Add(_statusLabel);

            _saveButton = new Button();
            _saveButton.Text = "保存并应用";
            _saveButton.Location = new Point(250, 240);
            _saveButton.Size = new Size(110, 32);
            _saveButton.Click += SaveClicked;
            Controls.Add(_saveButton);

            _cancelButton = new Button();
            _cancelButton.Text = "取消";
            _cancelButton.Location = new Point(370, 240);
            _cancelButton.Size = new Size(90, 32);
            _cancelButton.Click += delegate { Close(); };
            Controls.Add(_cancelButton);

            _logButton = new Button();
            _logButton.Text = "打开日志";
            _logButton.Location = new Point(22, 240);
            _logButton.Size = new Size(100, 32);
            _logButton.Click += OpenLogClicked;
            Controls.Add(_logButton);

            _programDataPath = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData),
                "NCMThemeFollower", "config.ini");
            _localDataPath = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "NCMThemeFollower", "config.ini");

            Load += delegate { LoadValues(); };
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

        private static string Value(Dictionary<string, string> values,
                                   string key, string fallback)
        {
            string value;
            if (values.TryGetValue(key, out value) && value.Length > 0) return value;
            return fallback;
        }

        private void LoadValues()
        {
            _values = ReadIni(_programDataPath);
            foreach (KeyValuePair<string, string> pair in ReadIni(_localDataPath))
            {
                _values[pair.Key] = pair.Value;
            }
            _enabledBox.Checked = Value(_values, "enabled", "1") != "0";
            _respectBox.Checked = Value(_values, "respect_custom_themes", "1") != "0";
            _sourceBox.SelectedIndex =
                Value(_values, "theme_source", "apps") == "system" ? 1 : 0;
            _statusLabel.Text = "当前配置已加载。";
        }

        private void SaveClicked(object sender, EventArgs e)
        {
            try
            {
                Dictionary<string, string> values = ReadIni(_localDataPath);
                values["enabled"] = _enabledBox.Checked ? "1" : "0";
                values["respect_custom_themes"] = _respectBox.Checked ? "1" : "0";
                values["theme_source"] = _sourceBox.SelectedIndex == 1 ? "system" : "apps";

                string dir = Path.GetDirectoryName(_localDataPath);
                if (!Directory.Exists(dir)) Directory.CreateDirectory(dir);

                List<string> lines = new List<string>();
                lines.Add("; NCM Theme Follower user settings");
                lines.Add("; " + Marker);
                foreach (KeyValuePair<string, string> pair in values)
                {
                    lines.Add(pair.Key + "=" + pair.Value);
                }
                string temporary = Path.Combine(dir, Path.GetRandomFileName());
                try
                {
                    File.WriteAllLines(temporary, lines.ToArray(), new UTF8Encoding(false));
                    if (File.Exists(_localDataPath)) File.Replace(temporary, _localDataPath, null);
                    else File.Move(temporary, _localDataPath);
                }
                finally { File.Delete(temporary); }
                _statusLabel.Text = "已保存，网易云会在约 1 秒内应用。";
                _statusLabel.ForeColor = Color.FromArgb(40, 140, 90);
            }
            catch (Exception ex)
            {
                _statusLabel.Text = "保存失败：" + ex.Message;
                _statusLabel.ForeColor = Color.FromArgb(190, 60, 60);
            }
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
            Process.Start("notepad.exe", "\"" + logPath + "\"");
        }
    }
}
