using System;
using System.IO;
using System.Collections.Generic;
using System.Text;
using System.Text.RegularExpressions;
using System.Globalization;

namespace NCMThemeFollowerInstaller
{
    internal sealed class Deployment
    {
        private readonly string[] targets;
        private readonly string history;
        private readonly string systemDll;
        private static readonly string[] names = { "WINMM.dll", "winmm_orig.dll", "NCMThemeFollowerSettings.exe", "machine.ini", "user.ini" };

        internal Deployment(string directory, string machine, string user)
        {
            targets = new[] { Path.Combine(directory, names[0]), Path.Combine(directory, names[1]), Path.Combine(directory, names[2]), machine, user };
            history = Path.Combine(directory, ".ncm-theme-follower-backup", "versions");
            systemDll = Path.Combine(Environment.SystemDirectory, "winmm.dll");
        }

        private static void CheckPath(string path)
        {
            if (Directory.Exists(path) || (File.Exists(path) && (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0))
                throw new IOException("不是常规文件：" + path);
        }

        private void ValidateTargets()
        {
            foreach (string target in targets) CheckPath(target);
            if ((File.Exists(targets[0]) && !InstallerForm.HasMarker(targets[0])) ||
                (File.Exists(targets[2]) && !InstallerForm.HasMarker(targets[2])) ||
                (File.Exists(targets[1]) && Program.Sha256(targets[1]) != Program.Sha256(systemDll)))
                throw new IOException("存在无法确认来源的同名文件，已保留。请先检查目标目录。");
            for (DirectoryInfo parent = new DirectoryInfo(history); parent != null; parent = parent.Parent)
                if (parent.Exists && (parent.Attributes & FileAttributes.ReparsePoint) != 0)
                    throw new IOException("备份目录不可使用链接：" + parent.FullName);
        }

        internal static void Replace(string target, Action<string> write)
        {
            CheckPath(target);
            string parent = Path.GetDirectoryName(target);
            Directory.CreateDirectory(parent);
            string temp = Path.Combine(parent, Path.GetRandomFileName());
            try
            {
                write(temp);
                if (File.Exists(target))
                {
                    if (Program.Sha256(temp) == Program.Sha256(target)) return;
                    File.Replace(temp, target, null);
                }
                else File.Move(temp, target);
            }
            finally { File.Delete(temp); }
        }

        private static void Copy(string source, string target)
        {
            if (File.Exists(target) && Program.Sha256(target) == Program.Sha256(source)) return;
            Replace(target, temp => {
                File.Copy(source, temp);
                if (Program.Sha256(source) != Program.Sha256(temp)) throw new IOException("复制校验失败：" + target);
            });
        }

        private string Snapshot()
        {
            string directory = Path.Combine(history, DateTime.UtcNow.ToString("yyyyMMddHHmmssfffffff", CultureInfo.InvariantCulture) + "-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(directory);
            string[] hashes = new string[targets.Length];
            for (int index = 0; index < targets.Length; index++)
            {
                hashes[index] = "-";
                if (!File.Exists(targets[index])) continue;
                string backup = Path.Combine(directory, names[index]);
                Copy(targets[index], backup);
                hashes[index] = Program.Sha256(backup);
            }
            File.WriteAllLines(Path.Combine(directory, "sha256.txt"), hashes, Encoding.ASCII);
            return directory;
        }

        private void Restore(string directory)
        {
            if ((File.GetAttributes(directory) & FileAttributes.ReparsePoint) != 0) throw new IOException("快照路径无效");
            string[] hashes = File.ReadAllLines(Path.Combine(directory, "sha256.txt"));
            if (hashes.Length != names.Length) throw new IOException("快照清单无效");
            for (int index = 0; index < targets.Length; index++)
            {
                if (hashes[index] == "-") continue;
                string source = Path.Combine(directory, names[index]);
                CheckPath(source);
                if (Program.Sha256(source) != hashes[index] ||
                    ((index == 0 || index == 2) && !InstallerForm.HasMarker(source)) ||
                    (index == 1 && hashes[index] != Program.Sha256(systemDll)))
                    throw new IOException("备份校验失败：" + names[index]);
            }
            for (int index = targets.Length - 1; index >= 0; index--)
            {
                if (hashes[index] == "-") File.Delete(targets[index]);
                else Copy(Path.Combine(directory, names[index]), targets[index]);
            }
        }

        internal string Change(Action operation)
        {
            ValidateTargets();
            string snapshot = Snapshot();
            try
            {
                operation();
                File.WriteAllText(Path.Combine(snapshot, "complete"), "1");
                return snapshot;
            }
            catch (Exception error)
            {
                try { Restore(snapshot); }
                catch (Exception failure) { throw new AggregateException("自动恢复未完成，快照：" + snapshot, error, failure); }
                throw new IOException("已恢复变更前的文件。" + error.Message, error);
            }
        }

        internal string Rollback()
        {
            ValidateTargets();
            if (!Directory.Exists(history)) throw new IOException("没有可用快照");
            string[] versions = Directory.GetDirectories(history);
            Array.Sort(versions, StringComparer.Ordinal);
            for (int index = versions.Length - 1; index >= 0; index--)
            {
                string version = versions[index];
                if (!Regex.IsMatch(Path.GetFileName(version), @"^\d{21}-[0-9a-f]{32}$") || !File.Exists(Path.Combine(version, "complete"))) continue;
                if (File.Exists(Path.Combine(version, "do-not-restore"))) continue;
                return Change(() => Restore(version));
            }
            throw new IOException("没有完整的快照");
        }

        internal void Install(Action configure)
        {
            Copy(systemDll, targets[1]);
            Replace(targets[2], temp => Program.ExtractResource(Program.SettingsResource, temp));
            configure();
            Replace(targets[0], temp => Program.ExtractResource(Program.WinmmResource, temp));
            if (!InstallerForm.HasMarker(targets[0]) || !InstallerForm.HasMarker(targets[2])) throw new IOException("内嵌文件标记缺失");
        }

        internal void Uninstall()
        {
            if (!InstallerForm.HasMarker(targets[0])) throw new IOException("未安装本项目");
            for (int index = 0; index < 3; index++) File.Delete(targets[index]);
        }

        internal static string PageStatus(IEnumerable<string> log, Dictionary<int, DateTime> processes, DateTime now, bool lyrics)
        {
            var pages = new Dictionary<string, string>();
            var epochs = new Dictionary<string, ulong>();
            var pattern = new Regex(@"^(.{19}) \[\w+\] page pid=(\d+) browser=(\d+) epoch=(\d+) ([a-z-]+)$");
            foreach (string line in log)
            {
                Match match = pattern.Match(line);
                DateTime stamp, start;
                int pid;
                if (!match.Success || !int.TryParse(match.Groups[2].Value, out pid) || !processes.TryGetValue(pid, out start) ||
                    !DateTime.TryParseExact(match.Groups[1].Value, "yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture, DateTimeStyles.None, out stamp) ||
                    stamp.AddSeconds(1) < start || stamp > now || (now - stamp).TotalSeconds > 90) continue;
                string key = pid + ":" + match.Groups[3].Value;
                ulong epoch, previous;
                if (!ulong.TryParse(match.Groups[4].Value, out epoch)) continue;
                if (epochs.TryGetValue(key, out previous) && (epoch < previous || (epoch == previous && pages[key] == "closed"))) continue;
                epochs[key] = epoch;
                pages[key] = match.Groups[5].Value;
            }
            if (pages.ContainsValue("amll-ready") || (!lyrics && pages.ContainsValue("ready"))) return "已安装 · 运行正常";
            if (pages.ContainsValue("amll-error")) return "已安装 · 主页面已加载，AMLL 初始化失败";
            if (pages.ContainsValue("ready")) return "已安装 · 主页面已加载，等待 AMLL";
            if (pages.ContainsValue("autorun")) return "已安装 · 自启动页已加载，等待主页面";
            if (pages.ContainsValue("mounting")) return "已安装 · 主页面正在加载插件";
            if (pages.ContainsValue("waiting-cef")) return "已安装 · 等待客户端加载 CEF";
            if (pages.ContainsValue("startup")) return "已安装 · 启动页已加载，等待主页面";
            if (pages.ContainsValue("failed") || pages.ContainsValue("timeout")) return "已安装 · 主页面未响应，正在重试";
            return "已安装 · 未收到当前主页面回执";
        }
    }
}
