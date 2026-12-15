# ZaYuCursorHalo 1.0.0

**为 Windows 7 优先设计的原生桌面鼠标增强工具。**  
鼠标高亮、按键显示、鼠标拖尾、点击反馈与浮动计时器，全部用 Win32 + GDI+ 重写；无 Electron、无 .NET、无 WebView2、无 VC++ 运行库依赖。

> v1.0.0 · MIT License · 目标平台 Windows 7 SP1 x86 · Windows 7 真机已成功运行（2026-12-15，验证范围见下文）

## 本次重写解决的问题

- **按键显示状态机**：长按 `Ctrl` 后轻点 `C` 再松开 `C`，完整保留 `Ctrl + C` 的提示快照直到延迟结束再淡出，不再出现单个 `Ctrl`。这一轮继续补齐了“松开后重新按下修饰键”的手势语义：旧组合键只会在其触发键仍被按住时保持优先；新的修饰键手势会立即替换淡出的旧行（堆叠模式则新增一行），不会再出现几百毫秒“按了没反应”。实现独立，行为参考了 [Keyviz](https://github.com/mulaRahul/keyviz) 的按键分组/停留模型与 issue [#400](https://github.com/mulaRahul/keyviz/issues/400)、[#516](https://github.com/mulaRahul/keyviz/issues/516) 的教训（未引入其 GPL 代码）。
- **光圈跟随改为鼠标输入直驱**：不再依赖 16 ms UI 帧定时器，鼠标钩子把移动通知直接交给主线程更新分层窗口位置；节流改用高精度 `QueryPerformanceCounter`（`GetTickCount64` 的 10–16 ms 分辨率会把移动量化成台阶），并把每帧的 `HWND_TOPMOST` 重排降为只在首次显示时设置一次。合成高频移动测试中跟随偏差 p95 从 53 px 降到 18 px。
- **叠加层置顶守护（WPS 等前置弹层遮挡修复）**：`WS_EX_TOPMOST` 只表示进入置顶层，不保证位于置顶层最上方。新增 100 ms 的前台置顶窗口守护：只有前台窗口本身也是置顶窗口、且实际排在某个叠加层之上时，才把可见叠加层重新置顶；前台是菜单、tooltip、输入法候选窗、开始菜单/Alt-Tab 等临时 shell 窗口时跳过，避免压住交互界面。实测 WPS 12.1 的“新建”弹层（`Qt5QWindowPopupSaveBits`）不再盖住光圈。参考了 [BongoCat ADR-0096](https://github.com/ayangweb/BongoCat/blob/master/docs/adr/0096-windows-topmost-foreground-order.md)、[PowerToys Always On Top 的置顶带说明](https://learn.microsoft.com/en-us/windows/powertoys/always-on-top)、[trycua 的周期性 z-order 维护](https://github.com/trycua/cua/blob/96c46d6528f3f68cd2e1f44882dcbb7dc46f9637/libs/cua-driver/rust/crates/platform-windows/src/overlay.rs) 与 [windows-topmost-widget 调研](https://github.com/mrr061119/windows-topmost-widget/blob/main/docs/01-research.md)；仅参考思路，未复制其代码。
- **Task Manager / 提权窗口下不再掉帧**：Task Manager 对管理员账户会自动提升；Windows UIPI 会在它获得焦点时阻挡普通权限程序的低级鼠标钩子。光圈此前只能退到 32 ms 轮询（约 30 fps），所以明显卡顿。现在若光标在动、但钩子已 50 ms 没有事件，就临时切到 6 ms 高分辨率轮询并调用 `timeBeginPeriod(1)`；钩子恢复或鼠标停止 250 ms 后自动退回 32 ms。用不触发 `WH_MOUSE_LL` 的 `SetCursorPos` 模拟同一阻断路径，跟随偏差 p95 从 79.3 px 降到约 26 px，停止移动后自适应轮询退出、空闲 CPU 回落到基线。原理参考 [Microsoft Q&A：Task Manager 聚焦时低级鼠标钩子被阻断](https://learn.microsoft.com/en-gb/answers/questions/4374067/wh-mouse-ll-i-recieve-mouse-event-messages-most-of)。
- **计时器重置图标**：按提供的 48×48 SVG 的贝塞尔路径重绘（圆弧 + 右上角箭头折线），不再使用容易看成圆圈的简化圆弧。
- **内存与空闲开销**：设置窗口第一次打开时才分配大面积分层位图、关闭即释放；托盘面板隐藏时释放表面；点击波纹窗口按需创建。启动私有字节由 10.0 MB 降到 5.2 MB，打开设置再关闭后的专用工作集由 16.3 MB 降到 11.9 MB，重复开关不增长（实测细节见下文）。
- **拖尾自交不再被“挖空”**：旧版用 GDI+ 路径默认 `Alternate` 规则填充自交带状路径，交叉部分会相互抵消成透明洞。新栅格器把轨迹切成短胶囊并按像素取核心层/光晕层的最大覆盖率，任意左右往返、重叠、自交都只是并集，不会出现透明区域。
- **设置界面彻底重做**：从旧版 9 个互相分散的页面改成 7 个按功能归类的页面；颜色、堆叠回到按键页，点击波纹与音效分成同页两张卡片，通用页只保留全局项，消除了重复开关。
- **渲染依赖收紧**：叠加层与设置界面改用 GDI+ 分层窗口；PE 导入只剩 `ADVAPI32 / COMDLG32 / GDI32 / gdiplus / KERNEL32 / ole32 / SHELL32 / USER32 / WINMM`，不再依赖 Direct2D、DirectWrite、WIC、DWM。
- **新增 Inno Setup 安装包**：每个用户安装、无需管理员权限、开始菜单/桌面快捷方式、卸载时清理开机启动项。

## 界面预览

### 鼠标高亮
![鼠标高亮](artifacts/01-highlight.png)

### 按键显示（外观、配色、位置、延迟与堆叠都在这一页）
![按键显示](artifacts/02-keys.png)

### 鼠标拖尾（预览路径本身是自交曲线）
![鼠标拖尾](artifacts/03-trail.png)

### 点击反馈（波纹与音效分组）
![点击反馈](artifacts/04-click.png)

### 计时器
![计时器](artifacts/05-timer.png)

计时器浮窗（实时截图，重置按钮使用新的 SVG 图标）：

![计时器浮窗](artifacts/live-timer.png)

### 通用（只放全局设置）
![通用](artifacts/06-general.png)

### 关于
![关于](artifacts/07-about.png)

深色主题预览：

![深色主题](artifacts/01-highlight-dark.png)

## 设计原则：一个功能一个页面

| 页面 | 内容 |
|---|---|
| 鼠标高亮 | 启用开关、光环样式、大小、不透明度、主题色 |
| 按键显示 | 启用开关、键帽皮肤、文字颜色、极简主色、显示位置（底部/顶部/跟随/自定义）、缩放、不透明度、停留延迟、显示普通字母键、堆叠与堆叠延迟 |
| 鼠标拖尾 | 启用开关、长度、停留时间、平滑度、宽度、不透明度、发光、颜色、恢复默认 |
| 点击反馈 | 波纹卡片：开关与左右键颜色；音效卡片：开关、预设、自定义导入、音量、试听 |
| 计时器 | 启停开关、模式、倒计时时长、小时位、自动开始、停止归零、开始/暂停、立即归零 |
| 通用 | 开机启动、全局快捷键录制、主题、配置目录、统一重置 |
| 关于 | 版本、仓库/Releases/哔哩哔哩链接、复制仓库地址、Win7 与依赖说明 |

高亮、按键、拖尾和计时器页顶部是实时预览，主开关紧跟预览；点击反馈用“波纹”和“音效”两张功能卡片承载各自的开关。键帽、高亮、拖尾预览直接复用真实叠加层的绘制/栅格代码，避免“设置里好看、实际不一样”。

## 功能

- **鼠标高亮**：光环、双环、准星、光点四种样式；大小 20–80 px、不透明度 30–100%、8 个预设色 + 自定义颜色。
- **按键显示**：
  - 全局低级键盘钩子，只做屏幕绘制，不记录、不写盘、不发送按键；
  - 修饰键排序 `Ctrl → Shift → Alt → Win`，键帽间显示 `+`；
  - 普通字母键默认过滤；Backspace、Enter、Delete、方向键等功能键仍显示；
  - 4 套键帽皮肤（经典/极简/机械/Win98），极简皮肤支持自动主色或自定义主色，文字颜色支持自动或自定义；
  - 70–150% 缩放、20–100% 不透明度、0–2000 ms 延迟；
  - 位置：底部居中、顶部居中、跟随光标、自定义位置（全屏定位遮罩，`Ctrl + S` 残影跟随鼠标，左键确认，右键/`Esc` 取消）；
  - 堆叠：最多保留 5 条，每行独立淡入淡出与停留时间，旧行收起时下一行平滑上移；
  - 旧组合键淡出时，按下的新修饰键/新按键会尽快接管显示；已按住的组合键触发键不会被新修饰键抹掉；
  - IME 或快速输入不会复活旧快照；丢失的物理 key-up 由 `GetAsyncKeyState` 校正。
- **鼠标拖尾**：独立于鼠标高亮；长度、停留时间、平滑度、宽度、不透明度、发光、自动/自定义颜色；最多 2 倍长度与宽度，1200 ms 停留时间；停止移动后整体淡出。
- **点击反馈**：左右键波纹颜色可调，中键为青绿色；5 套内置音效（默认/轻柔/清脆/木质/合成）左右声道版本 + 自定义 WAV/MP3；0–100% 音量，PCM 串行播放避免 `wdmaud.drv` 重入问题，短音效自动补静音。
- **浮动计时器**：正计时/倒计时（1–99 分钟）、小时位、自动开始、停止归零、分段 `S1 02:31`、播放/暂停/归零按钮、右键模式菜单、可拖动并保存位置；时间码使用 DSEG7 字体。
- **设置窗口**：任务栏/Alt+Tab 可见；自绘圆角无边框窗口，标题栏可拖动；最小化按钮；`Esc` 关闭；修改实时生效并 500 ms 防抖保存；滑块/开关/色板/分段按钮全部自绘；快捷键录制支持冲突检测与 `Esc` 取消。
- **主题**：跟随系统、浅色、深色；Win7 无系统暗色设置时“跟随系统”等同浅色。
- **托盘**：左键切换高亮；右键自定义顶部面板，可独立开关高亮、按键显示、计时器、鼠标拖尾、点击波纹、点击音效；打开设置、退出。
- **其他**：单实例（二次启动会唤起已有实例的设置窗口）、开机启动（HKCU Run）、无管理员权限、完全离线。

## 下载 / 安装

GitHub Releases（安装包与便携包）：<https://github.com/Three-LEI/ZaYuCursorHalo/releases/latest>

### 安装包（推荐）

构建后生成：

```text
release\ZaYuCursorHalo-Setup-1.0.0-win7-x86.exe
```

安装行为：

- 按用户安装到 `%LOCALAPPDATA%\Programs\ZaYuCursorHalo`，**不需要管理员权限**；
- 创建开始菜单快捷方式，可选桌面快捷方式；
- 安装完成后可直接启动；
- 卸载时清理开始菜单/桌面快捷方式、卸载信息以及 HKCU Run 中的 `ZaYuCursorHalo` 自启动项；
- 保留 `%APPDATA%\ZaYuCursorHalo` 中的用户配置与自定义音效。

生成方法见 [BUILD.md](BUILD.md)。

### 便携运行

直接运行 `dist\ZaYuCursorHalo.exe`。不需要安装，也不需要任何运行库。

## 命令行参数

```text
--settings            启动时打开设置窗口
--tray-panel          启动时打开托盘面板
--quiet               隐藏启动警告弹窗（用于自动化）
--screenshots <dir>   离屏渲染 7 个设置页到目录后退出（开发/回归用）
--dark                与 --screenshots 搭配，生成深色主题截图
```

## 键盘与鼠标操作

- **设置窗口**：鼠标点击控件；标题栏空白区域拖动；`Esc` 关闭；录制快捷键时按 `Esc` 取消。
- **托盘面板**：鼠标点击各行；`Esc` 关闭；点击别处自动收起。
- **计时器浮窗**：点击左侧拖动点拖动；播放/暂停、重置、标记分段按钮；右键打开模式菜单。
- **自定义按键位置**：全屏定位模式下左键确认，右键或 `Esc` 取消。
- **全局快捷键**：默认 `Ctrl + Alt + H`，切换鼠标高亮；可在“通用”页重新录制。

## 配置

配置文件：`%APPDATA%\ZaYuCursorHalo\config.ini`（UTF-8 BOM；也支持读取旧版 UTF-16LE BOM）。

```ini
[general]
enabled=1
start_with_windows=0
hotkey=Ctrl+Alt+H
theme=light
show_keys=1
first_run=0

[highlight]
radius=40
opacity=95
color=5B8DFF
style=ring

[keys]
skin=minimal
position=bottom
delay_ms=650
show_letter_keys=0
stack=0
stack_delay_ms=650
scale_percent=100
opacity_percent=100
style_color=auto
text_color=auto
custom_x=0
custom_y=0
custom_set=0

[effects]
click_ripple=0
click_sound=0
left_color=5B8DFF
right_color=FF6B6B
volume=100
sound_preset=default
sound_file=

[timer]
enabled=1
auto_start=0
show_hours=1
reset_on_stop=0
mode=up
countdown_minutes=5
x=0
y=0
has_position=0

[trail]
enabled=0
length_percent=100
lifetime_ms=320
smoothness=70
width_percent=100
opacity_percent=100
glow_percent=60
color_auto=1
color=5B8DFF
```

从 v0.3.x 升级时：

- 原有 `[general]`、`[highlight]`、`[keys]`、`[effects]`、`[timer]`、`[trail]` 键值会被读取并钳制到新范围；
- `skin=neon/paper/terminal` 统一归一为 `minimal`；
- `[keys]` 的 `style_color` 与 `text_color` 继续生效；旧的 `fill_color`、`border_color`、`background_image` 不再参与新皮肤渲染。

## 构建与验证

```bat
scripts\build-win7-x86.cmd
```

该命令会重新生成 CMake 工程，以 x86 + MSVC v141 + `/MT` + `/SUBSYSTEM:WINDOWS,6.01` 编译，运行 Win7 门禁与 119 项单元检查。

```powershell
dist\ZaYuCursorHaloTests.exe --dump-dir artifacts
tools\smoke-test.ps1 -Exe dist\ZaYuCursorHalo.exe
tools\perf-check.ps1 -Exe dist\ZaYuCursorHalo.exe -DurationSeconds 3
tools\perf-check.ps1 -Exe dist\ZaYuCursorHalo.exe -DurationSeconds 3 -InputMode setcursor
scripts\build-installer.ps1 -Version 1.0.0 -IsccPath "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
```

完整环境、门禁、截图与打包步骤见 [BUILD.md](BUILD.md)。安装包由 [installer/ZaYuCursorHalo.iss](installer/ZaYuCursorHalo.iss) 生成，中文向导翻译文件位于 [installer/ChineseSimplified.isl](installer/ChineseSimplified.isl)（来自 Inno Setup 社区翻译）。

## 性能与内存（本机实测）

测量工具已放在仓库里：[tools/perf-check.ps1](tools/perf-check.ps1)。它使用单独的“仅鼠标高亮”配置，临时替换并在结束时恢复用户配置与开机启动项。

| 指标 | 改造前 | 改造后 |
|---|---|---|
| 光标跟随偏差（3 秒高频合成移动）平均 / p95 | 18.4 px / 53.0 px | 7.5 px / 18.0 px |
| 钩子被 UIPI 阻断（`SetCursorPos` 模拟）平均 / p95 | 29.3 px / 79.3 px | 9.1 px / 26.0 px |
| 设置窗口打开后再关闭：专用工作集 | 16.3 MB | 11.9 MB |
| 启动私有字节（Private Bytes） | 10.0 MB | 5.2 MB |
| 空闲 CPU（2 秒采样） | ≈0 ms | ≈0 ms |

- 测试环境：Windows 11 x64，2560×1440 @ 125% 缩放；数值会随系统负载与鼠标回报率波动。
- 测试中的移动输入由脚本以约 3 ms 间隔合成，属于高频压力场景；普通 125 Hz 鼠标的实际 CPU 开销通常更低。为了换取跟随流畅度，移动期间的合成 CPU 约从 0.08–0.13 秒/3 秒升到约 0.16–0.20 秒/3 秒；静止时的采样值约为 0（TotalProcessorTime 计量粒度 15.6 ms，个别运行会显示 0 或 15.6 ms）。
- “钩子被 UIPI 阻断”一行用 `SetCursorPos` 移动光标：它不会进入 `WH_MOUSE_LL`，因此等价于 Task Manager 等提权窗口聚焦时的钩子失效路径。适配后的 6 ms 轮询在停止移动 250 ms 后退出，`post_motion_idle_cpu_ms` 回到 0 ms。
- `Get-Process` 的 Working Set（约 21 MB）包含 GDI+、Shell、User32 等系统共享 DLL 的页面，并不能全部算作应用私有内存；任务管理器“专用工作集”才是更贴近“常驻内存”的数字。当前专用内存已接近仅保留 Win32/GDI+ 叠加层所需的下限。

## Win7 兼容状态（如实说明）

- **目标**：Windows 7 SP1 x86；`/SUBSYSTEM:WINDOWS,6.01`，x86，MSVC v141，`/MT`。
- **构建门禁**：PASS；实际静态导入仅 9 个 Win7 自带的系统 DLL，不含 API set、UCRT、VC 运行库、Direct2D、DirectWrite、WIC、DWM 或 Magnification。
- **本轮实测环境**：Windows 11 x64（2560×1440 @ 125% 缩放）；单元测试、交互冒烟测试、真实鼠标/键盘走查、设置交互、性能/内存回归与安装包静默安装/卸载均通过。另于 2026-12-15 由用户在 Windows 7 真机测试，应用成功运行。
- **Win7 真机验证范围**：已确认在 Windows 7 真机上可以启动并运行；Aero/基本主题、多 DPI、按键/拖尾/计时器/点击音效及 UIPI 等逐项功能结果尚未全部归档。后续可按 [docs/win7-compatibility.md](docs/win7-compatibility.md) 的清单继续补充，当前不把每一项功能都写成“Win7 全功能兼容”。
- 界面为简体中文，依赖系统自带中文字体；中文版 Win7 默认带有微软雅黑。英文版 Win7 若未安装东亚语言包，中文显示可能受影响。
- 叠加层无法覆盖独占全屏（exclusive fullscreen）程序、UAC/锁屏等安全桌面以及部分系统 UIAccess 窗口；置顶守护只处理“前台窗口本身是置顶窗口”的场景，其他始终置顶但非前台的第三方窗口仍由 Windows 的置顶带规则决定上下顺序。
- Task Manager 等高完整性前台窗口下，键帽显示、点击波纹和点击音效仍依赖低级钩子，会被 Windows UIPI 阻断；需要这些功能时可手动以管理员身份运行本工具（会触发 UAC，当前默认不要求管理员）。光圈跟随已用非管理员轮询兜底解决。

更多文档：

- [BUILD.md](BUILD.md)：构建、测试、截图、安装包
- [docs/architecture.md](docs/architecture.md)：重写架构、状态机与栅格器
- [docs/win7-compatibility.md](docs/win7-compatibility.md)：Win7 约束、导入清单、真机回归清单
- [docs/verification.md](docs/verification.md)：本轮实际验证记录
- [RELEASE_NOTES_v1.0.0.md](RELEASE_NOTES_v1.0.0.md)：v1.0.0 发布说明、安装包校验值
- [CHANGELOG.md](CHANGELOG.md)：版本变更
- [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)：第三方组件

## 许可证

- 项目：[MIT](LICENSE)
- 第三方：minimp3（CC0 1.0）、DSEG7 Modern 字体（SIL OFL 1.1）、Inno Setup 简体中文语言文件（随 Inno Setup 翻译分发）
- 交互行为研究参考：[Keyviz](https://github.com/mulaRahul/keyviz)（GPL-3.0，仅参考行为与 issue 记录，未包含其源码/资源/二进制）

---

制作：**three-lei × DeepSeek**
