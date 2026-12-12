# NCM Plugins · 网易云音乐增强插件

[![Windows 构建与测试](https://github.com/Misakamiro/NCM-Plugins/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/Misakamiro/NCM-Plugins/actions/workflows/build.yml)

为 Windows x64 版网易云音乐提供三个可独立开关的功能：跟随系统深浅色、Apple Music 风格歌词和实时桌面毛玻璃。安装后在网易云的 **设置 → 插件** 中管理。

**非官方测试版**。本项目使用 BetterNCM 的部分 CEF 接入代码，不包含插件商店，也不会自动下载或运行第三方插件。

## 下载 test10

[下载安装器（Windows x64）](https://github.com/Misakamiro/NCM-Plugins/releases/download/v2026.12.13-test10/NCMThemeFollowerInstaller.exe) · [发行包、源码与校验值](https://github.com/Misakamiro/NCM-Plugins/releases/tag/v2026.12.13-test10)

| 项目 | 说明 |
| --- | --- |
| 客户端 | 网易云音乐 3.1.44.205670 或 3.1.45.205680，x64，CEF 91 |
| 实时毛玻璃 | 需要支持该功能的 Windows 11、已开启的系统透明效果和可用的图形设备，默认关闭 |
| 首次使用 | 下载上面的安装器即可，无需另装 BetterNCM 或歌词插件依赖 |

本版将 AMLL 设置中的「显示顺序」和「背景类型」改为毛玻璃菜单。粉色对勾标记当前值，空间不足时向上展开。按 `Esc` 先关闭菜单，滚动列表也会收起菜单。

发布前已在 3.1.45.205680 上确认主页面和 AMLL 启动。菜单布局和交互通过隔离界面测试，真实客户端中的视觉效果仍待反馈。窄窗口叠加较高缩放时，设置页标题和分类栏可能拥挤。

## 安装与入口

1. 从系统托盘完全退出网易云音乐。关闭主面板通常只是最小化，不能替代退出。不要同时安装另一个使用 `WINMM.dll` 的插件加载器。
2. 运行 `NCMThemeFollowerInstaller.exe`，检查自动识别的客户端目录和版本，选择安装或修复。安装程序需要写入客户端目录的权限。它会保存安装前快照、检查同名文件、从本机系统目录复制系统库，失败时尝试恢复。
3. 正常启动网易云音乐，打开“设置 → 插件”。插件与“常规”“播放”同级，不再使用悬浮入口。安装器中点击刷新核对当前运行状态。安装器不修改 Windows 自启动注册项。使用网易云自身的开机自启动选项。

目标为 3.1.44.205670、3.1.45.205680 的 x64 客户端和 CEF 91。已有两个版本的主页面和副页面资源匹配记录；这不等于所有运行场景已经通过。更新后若按钮缺失，请先核对客户端版本和运行回执，不要强行替换客户端资源。

## 功能和边界

- **跟随系统**：默认跟随 Windows 应用模式，也可选择系统模式。默认保留非标准浅色或深色的用户主题。关闭跟随后另两个插件仍可使用。客户端未提供主题切换接口时，必要时会更新主题存储并重载一次页面。
- **Apple Music-like Lyrics**：默认开启。集成原版 3.1.0 的渲染和设置，不需要用户另装依赖。点击底部封面、歌名或文字区空白进入，歌手和独立功能按钮保留原操作，按住 Shift 点击保留原生歌词。三点菜单可调翻译、音译、字号与偏移，全部设置和评论在右栏打开。左上角或 Esc 返回。插件分区的“歌词设置”使用同一份配置；启停后按提示重载。评论写入依赖网易云登录状态和接口权限，失败时保留输入。逐词、翻译、音译依赖歌曲数据。无匹配或超时时回退到网易云歌词。原版中依赖完整 BetterNCM 平台、其他插件或外部服务的选项未逐项验收。
- **实时毛玻璃**：默认关闭。首次启用或完全退出离屏模式需要重启网易云。Windows 的 `CreateHostBackdropBrush` 提供窗口后方的实时模糊内容，DirectComposition 在其上绘制 CEF 离屏帧。浓度 40% 到 95%，默认 75%，数值越高底色越实，滑块表示相对浓度，非最终像素不透明度；模糊半径由系统管理。设置页、底部播放栏、专辑吸顶栏和原生评论页与主页共享桌面玻璃。搜索、收藏到歌单、队列、音量和菜单等浮层局部模糊其下方的页面。歌曲详情保留 AMLL 流体背景，不覆盖为桌面玻璃。需要受支持的 Windows 11、已开启的透明效果和可用的图形设备。不使用壁纸或定时截图。初始化失败时保留原生窗口。
- **详情交互**：按钮靠近时放大、按下时缩小、松开时回弹，进度与音量滑条随指针靠近和拖动增粗。启用系统减少动态效果时关闭弹性动画。键盘操作保留，焦点不再显示粉色矩形框。

## 诊断与恢复

升级、回退或卸载前，请先从系统托盘完全退出网易云音乐。重新打开安装器，按需要选择安装或修复、恢复备份或卸载。请勿手动删除客户端目录中的同名文件。

- 文件存在只代表已安装。安装器按进程创建时间、页面编号、导航代次和最近 90 秒内的主页面回执判断运行状态。仅有自启动页、后台进程或 CEF 加载日志不算成功。托盘启动时，主页面可能到第一次唤回才创建。可在唤回后再次刷新。
- 日志：`%LOCALAPPDATA%\NCMThemeFollower\follower.log`。`ready` 表示页面已挂载，`amll-ready` 表示歌词模块和设置已挂载。两者都不能证明某首歌的歌词已取得，也不能证明透明通道正确。日志可能包含本机路径，分享之前请脱敏。
- 配置：`%ProgramData%\NCMThemeFollower\config.ini` 和 `%LOCALAPPDATA%\NCMThemeFollower\config.ini`，用户设置优先。若存在客户端旁的便携配置，其优先级更高。原版歌词配置保存在客户端页面的本地存储中，并不包含在安装器的 INI 快照中。
- 黑屏、白边或输入异常时，从托盘退出，使用安装器“关闭玻璃”，下次启动走原生窗口。玻璃初始化未完成会留下 `.glass-pending` 标记，下次启动尝试关闭玻璃。不要用强制重启电脑来恢复。
- 安装器的恢复操作会备份当前状态，再恢复最近可用快照，跳过有 `do-not-restore` 标记的故障版本。目录为客户端下的 `.ncm-theme-follower-backup\versions`。文件哈希不符时中止，不覆盖陌生文件。卸载保留配置和历史快照。旧测试安装器没有相同的恢复策略，请勿混用。

## 联网和隐私

设置服务仅绑定本机回环地址，以每次启动生成的令牌校验保存和页面回执。社区歌词通过 HTTPS 按数字歌曲 ID 从 `raw.githubusercontent.com/amll-dev/amll-ttml-db/main/ncm-lyrics/` 查询，不附带 Cookie、账号或来源页面，不跟随重定向，超时 3.5 秒。访问方仍可看到歌曲 ID 和连接 IP。网易云自己的播放、封面和歌词接口保持独立。玻璃实现不采集桌面截图。

## 下载 Actions 测试包

登录 GitHub，打开 [Windows 构建与测试](https://github.com/Misakamiro/NCM-Plugins/actions/workflows/build.yml)，选择 `main` 上一次成功的运行，在页面底部的 **Artifacts** 下载 `NCM-Plugins-Windows-x64-提交短哈希`。解压后可用 `Get-FileHash .\NCMThemeFollowerInstaller.exe -Algorithm SHA256` 对照 `SHA256SUMS.txt`，在 `VERSION.txt` 查看对应源码和运行记录。测试包保留 30 天。

推送到 `main`、创建或更新面向 `main` 的 PR 会触发构建，有写权限的维护者也可以点击 **Run workflow** 手动运行。PR 产物来自待合并代码，请只运行可信提交的安装器。

云端检查内嵌资源、安装与回滚、任务调度、毛玻璃逻辑和离线界面。测试包不自动发布到 Releases，未在真实网易云上做版本、导出、客户端资源补丁和桌面合成验收。

## 构建和验证

需要 Windows x64、Visual Studio 2022 或其 Build Tools（MSVC x64 与 Windows SDK，由 `vswhere` 定位）、.NET Framework 4.x 编译器、PowerShell 7、Node.js。界面测试另需 Edge 和可被 Node 找到的 Playwright。云端使用 Node.js 22 和 Playwright 1.62.1。使用开发者 PowerShell，在源码根目录运行：

```powershell
.\build.ps1
.\tests\check-version.ps1
.\tests\check-exports.ps1
.\tests\check-bundle-patch.ps1
.\tests\check-installer.ps1
.\tests\check-scheduler.bat
.\tests\check-glass.bat
node tests/check-ui.cjs
```

在 Windows 11 上可运行 `tests\check-glass.bat --surface` 检查隐藏窗口合成。`tests\check-glass.bat --live` 会短暂显示两个独立置顶窗口，验证后窗红蓝切换、黑白细条纹的模糊效果和前窗实色对照；仅在测试窗口无遮挡时对自己的色块取样。`node tests/check-ui.cjs --online` 使用公开曲目 186016 核对 TTML 返回及渲染结果。默认界面测试只用隔离样本。`glass sampled view alpha: translucent` 仅表示离屏画面有半透明采样点，仍需在网易云背后移动真实窗口验收。

运行 `./build/package.ps1 -Version 2026.12.13-test10` 可在 `dist` 下创建独立版本目录，已存在同名目录时拒绝覆盖。打包包括单文件安装器、带说明的发行 ZIP、可重建源码 ZIP、版本记录和 SHA-256 清单。打包会读取当前安装的客户端做资源校验，不会安装插件。

`src` 是原生桥和合成，`web` 是设置与歌词适配层，`installer` 是安装和快照恢复，`settings` 是兼容旧版的主题设置工具。原包保留在 `third_party/amll-3.1.0`，构建时先校验哈希再应用 `build/pack-web.ps1`；不要直接改生成的 JS。授权和来源见 `LICENSE`、`THIRD_PARTY_NOTICES.md` 以及第三方组件自带许可。

## 许可证与致谢

项目采用 [GPL-3.0-or-later](LICENSE)。感谢 MicroBlock 和 BetterNCM 贡献者、Steve-xmh 和 Apple Music-like Lyrics 贡献者，以及 CEF、Microsoft Detours、Lucide 项目。具体版本、原始来源和授权见[第三方声明](THIRD_PARTY_NOTICES.md)。
