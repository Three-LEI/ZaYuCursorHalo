# Windows 7 兼容性说明

> 适用版本：ZaYuCursorHalo 1.0.0（重写版）

## 目标与硬约束

| 项目 | 要求 |
|---|---|
| 首要目标系统 | Windows 7 SP1 x86（Aero 与经典/基本主题都要能启动） |
| 当前开发验证系统 | Windows 11 x64 |
| 架构 | x86（32 位） |
| 工具链 | MSVC v141，Windows SDK 10，`/MT` 静态运行库 |
| PE 子系统 | `WINDOWS,6.01` |
| 运行依赖 | 不含 .NET、Electron、WebView2、Qt、VC++ Redistributable |
| 权限 | 普通用户；不安装服务或驱动 |
| 网络 | 完全离线可用（只有用户主动点击“关于”页链接时才会打开浏览器） |

## 当前静态导入

`scripts\build-win7-x86.cmd` 内的门禁会运行 `scripts\check-win7-compat.ps1`。1.0.0 构建的实际导入为：

```text
ADVAPI32.dll, COMDLG32.dll, GDI32.dll, gdiplus.dll, KERNEL32.dll,
ole32.dll, SHELL32.dll, USER32.dll, WINMM.dll
```

重写后已不再静态导入 `d2d1.dll`、`DWrite.dll`、`windowscodecs.dll`、`dwmapi.dll`，也没有 `MAGNIFICATION.dll`、`SHCORE.dll`、`DCOMP.dll`、API set、UCRT 或 VC 运行库。

## 用到的 Win7 可用系统 API

- `gdiplus.dll`：GDI+ 绘图、分层窗口 32bpp 预乘 alpha 表面、PNG 编码。Windows 7 自带。
- `Shell_NotifyIconW`、`NOTIFYICON_VERSION_4`、`Shell_NotifyIconGetRect`：通知区域图标与位置。Win7 支持。
- `RegisterHotKey(..., MOD_NOREPEAT)`、全局 `WH_KEYBOARD_LL` / `WH_MOUSE_LL` 钩子。
- `waveOut*` / `PlaySoundW`：点击音效播放。PCM WAV 由程序内缩放音量。
- `RegCreateKeyExW` / `RegSetValueExW` / `RegDeleteValueW` / `RegGetValueW`：开机启动（HKCU Run）与系统主题检测。
- `SHGetFolderPathW`：读取 `%APPDATA%`。
- `QueryPerformanceCounter` / `QueryPerformanceFrequency`：鼠标活动消息的高精度限流（光圈和拖尾的跟手性依赖它；Win7 支持）。
- `GetForegroundWindow` / `EnumWindows` / `GetWindowThreadProcessId` / `GetWindowLongPtrW` / `SetWindowPos`：叠加层置顶守护与 Z 序比较；均为 Win7 可用的普通 user32 接口。
- `timeBeginPeriod` / `timeEndPeriod`：低级鼠标钩子被 UIPI 阻断时临时提高定时器精度的自适应轮询；Win7 支持（并已随 `WINMM.dll` 链接）。
- Manifest 仅使用 `dpiAware=true`，不使用 Win10 的 `dpiAwareness` 或 PerMonitorV2 API。

所有代码通过 MSVC v141 和门禁脚本重新编译、检查。没有通过 `app.manifest` 引入 Win8+ 兼容性声明以外的运行时要求。

## 实际验证状态（必须如实阅读）

本次 1.0.0 重写完成后，实际执行的验证是在 **Windows 11 x64** 开发环境中：

- 构建与 Win7 门禁通过（x86、`SUBSYSTEM 6.01`、无禁止静态导入）。
- 119 项单元检查通过，包括按键状态机回归（Ctrl 残留、释放顺序、修饰键重按、新修饰键手势、活跃组合键保护）和拖尾自交栅格器检查。
- 交互冒烟测试（29 项）通过：单实例、全局快捷键、按键显示长按 Ctrl + 轻点 C 的回归路径、修饰键重按/替换与活跃组合键保护、前台置顶窗口 Z 序回归、拖尾出现/淡出。
- 置顶守护实测：本机 Windows 11 上 WPS 12.1 的“新建”弹层（置顶的前台窗口）不再盖住光圈；该功能仍建议在 Win7 真机复测。
- 性能和内存回归通过（仅 Windows 11 上测量）：光圈跟随偏差、空闲/移动 CPU、设置窗口懒分配与隐藏释放；具体数值见 [verification.md](verification.md)。
- 钩子失效降级在 Windows 11 上以 `SetCursorPos` 模拟（不经过低级鼠标钩子）：光圈的 p95 跟随偏差从 79.3 px 降到 26.0 px，停止后空闲 CPU 回到 0 ms；该模拟对应 Win7 上 Task Manager 等提权窗口聚焦时的 UIPI 行为。
- 安装包静默安装与卸载测试通过。
- 所有设置页截图、实时按键/计时器/拖尾/波纹/托盘面板截图已人工核对。

**2026-12-15：用户反馈已在 Windows 7 真机测试，应用成功运行。** 本轮自动化、真实输入走查与安装包验证在 Windows 11 上完成；Win7 真机目前确认的是启动与运行成功，上述逐项功能的结果尚未全部归档。当前文档因此确认“Win7 真机可运行”，但仍建议按下方清单继续补充，不把每一项功能都写成已在 Win7 验证。

## Win7 真机逐项回归清单（建议继续补充）

- [ ] 干净 Win7 SP1 x86（或 x64 上的 32 位进程）启动，无“无法定位程序输入点”/缺少 DLL 弹窗。
- [ ] 初次启动不会弹出错误框，通知区域图标可见；左键切换高亮，右键打开托盘面板。
- [ ] 托盘面板各开关生效；从面板打开设置、退出正常。
- [ ] 设置窗口在 96/120/144 DPI 下完整可见并可拖动；最小化、任务栏切回、关闭正常。
- [ ] 7 个设置页可切换；滑块、开关、颜色、快捷键录制、统一重置正常。
- [ ] 按键显示：Ctrl 单击、Ctrl+C 长按并松开、释放顺序、IME 输入、堆叠、自定义位置、跟随光标；松开后重新按修饰键不会空白等待，旧组合键触发键仍按住时不会被新修饰键抹掉。
- [ ] 鼠标连续快速移动时光圈跟随平滑；空闲时不持续高 CPU。
- [ ] 连续打开/关闭设置窗口后内存不持续增长，空闲专用内存处于预期范围。
- [ ] 计时器浮窗重置按钮显示为 SVG 圆弧箭头图标，而不是普通圆圈。
- [ ] 在 Win7 上用 WPS/其它会弹出置顶面板的应用覆盖光标，确认光圈、按键显示、计时器等叠加层会重新回到其上方；普通右键菜单、tooltip、IME 候选窗仍正常显示在叠加层之上。
- [ ] 在 Win7 上打开任务管理器（若会提权），保持它在前台并快速滑动鼠标；光圈应保持平滑跟随而不是降到约 30 fps。
- [ ] 鼠标拖尾：开启、关闭、与高亮互不影响；反复左右滑动不出现透明挖空；停止后按时间淡出。
- [ ] 点击反馈：波纹颜色、WAV/MP3 导入、音量和试听。
- [ ] 计时器：显示/隐藏、开始/暂停、归零、分段、右键菜单、拖动后重启位置保存。
- [ ] 高亮、拖尾分别独立开关，空闲 CPU 正常。
- [ ] Aero 和基本/经典主题各运行一次；125%/150% DPI 各一次。
- [ ] 安装包在 Win7 SP1 上安装、卸载；卸载后 HKCU Run 中的自启动项被清理。
- [ ] 配置文件从 v0.3.x 升级读取：至少确认 `[highlight]`、`[keys]`、`[effects]`、`[timer]`、`[trail]` 的值被正确读取。

## 已知限制

- 界面与托盘为简体中文，依赖系统安装中文字体。设置窗口按 `Microsoft YaHei UI → Microsoft YaHei → SimSun → Segoe UI → Tahoma` 选择字体；中文版 Win7 默认带有微软雅黑。英文版 Win7 若未安装东亚语言包，中文字形可能缺失。
- 点击音效导入的长文件名不会显示路径，只显示文件名；自定义音效实际保存在 `%APPDATA%\ZaYuCursorHalo\click-custom.wav`。
- 设置页布局固定，不会滚动；窗口会按屏幕工作区自动适配缩放，保证整窗可见。
- 叠加层无法覆盖独占全屏程序、UAC/锁屏等安全桌面以及部分系统 UIAccess 窗口。置顶守护仅在“前台窗口本身是置顶窗口”时重新置顶；非前台的其它一直置顶窗口仍可能按 Windows 置顶带顺序排在叠加层上方。
- Windows 7 同样存在 UIPI 对提权前台窗口的低级钩子阻断。光圈跟随已通过非管理员的自适应轮询降级处理；按键显示、点击波纹/点击音效仍依赖低级钩子，在这些窗口上需要以管理员身份运行（未默认要求）才能工作。
