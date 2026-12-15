# 架构与重写说明（1.0.0）

## 重写目标

1. 把界面和信息架构彻底重做，避免旧版“颜色在别页、堆叠在别页、同一个开关在多个页面重复”的问题。
2. 修复按键显示的状态机缺陷：长按修饰键期间触发组合键、松开主键后出现单个 `Ctrl` 残留。
3. 修复鼠标拖尾自交处的透明挖空。
4. 维持 Windows 7 SP1 x86 兼容，不引入新的运行时或 UCRT 依赖。
5. 提供一个 Inno Setup 安装包。
6. 改善光圈跟随流畅度，并在不牺牲功能的前提下压低静息内存。

## 目录

```text
src/
  main.cpp                 单实例、命令行、离屏截图模式
  app.h/.cpp               应用生命周期、设置应用、键盘/鼠标/托盘消息、自定义定位
  core/
    base.*                 时间、DPI、路径、格式化和文件工具
    keys.*                 键名、热键解析/格式化
    settings.*             AppSettings、INI 读写、旧版 UTF-16 配置兼容、开机启动
    key_display_core.*     纯逻辑的按键状态机
    trail_raster.*         纯逻辑的拖尾栅格器（最大覆盖率合成）
    input_hooks.*          独立线程的低级键盘/鼠标钩子
    sound.*                WAV 解析、MP3 导入、串行化 PCM 播放
  gfx/
    theme.*                浅色/深色配色
    draw.*                 分层表面、LayeredWindow 基类、GDI+ 绘图/文字/PNG 输出
    keycaps.*              共享键帽布局与绘制（真实叠加层 + 设置预览）
  effects/
    halo_overlay.*         鼠标光环
    key_overlay.*          按键显示窗口、动画、定位、自定义位置残影
    trail_overlay.*        鼠标拖尾窗口与采样
    click_ripples.*        点击波纹
    timer_widget.*         计时器浮窗
  ui/
    settings_window.*      设置窗口外壳、控件、事件、热键录制
    settings_pages.*       7 个设置页
    tray_panel.*           托盘面板
  app.rc / app.manifest / resource.h
tests/tests.cpp            单元检查与拖尾 proof 图
tools/perf-check.ps1       性能/内存回归脚本（不参与应用构建）
installer/                 Inno Setup 脚本与简体中文语言文件
```

## 线程模型

- **UI 线程**：所有窗口、GDI+ 绘制、设置、托盘面板、计时器以及状态机都在主线程；输入钩子线程只 `PostMessage`，音频线程只做 `waveOut` 播放，避免跨线程绘图/状态竞争。
- **帧定时器**：按键进出场、点击波纹、拖尾淡出、自定义定位时才使用 16 ms 帧定时器；光圈跟随不再由帧定时器驱动。没有动画时停止帧定时器。
- **轮询定时器**：只在需要时运行（高亮/拖尾/按键行存在/自定义定位），普通间隔 32 ms；检测到低级鼠标钩子被 UIPI 阻断时临时切到 6 ms（见下节），作为鼠标钩子漏通知时的兜底，并对被 IME 吞掉 key-up 的按键进行 `GetAsyncKeyState` 校正。
- **置顶守护定时器**：每 100 ms 运行一次轻量检查。前台不是置顶窗口时直接返回；只有前台窗口是外部的置顶窗口时，才同步枚举 Z 序并可能重新置顶。
- **音频线程**：一次只播放一个 PCM 流，内部队列最多 4 个任务，退出时等待线程结束。

## 输入与光圈跟随

- 低级键盘/鼠标钩子各在独立线程运行，回调只向主窗口 `PostMessage`，不直接操作窗口。
- 鼠标移动通知到达主线程后，立即 `GetCursorPos` 并更新光圈分层窗口位置，同时使用 `SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSENDCHANGING`；只有首次显示时设置一次 `HWND_TOPMOST`，后续移动不再重排 Z 序。
- 钩子线程使用 `QueryPerformanceCounter` 限流到 6 ms 上限（约 167 Hz），而不是 `GetTickCount64`；后者典型 10–16 ms 分辨率会把移动量化成明显台阶。该上限不会把常见 125 Hz 鼠标的报告频率进一步压低。
- 光圈单独开启时，鼠标移动不会启动帧定时器；仅高亮、无拖尾/按键/波纹/定位时，移动路径只做一次窗口位置更新。
- 系统 DPI 在进程启动时缓存（本程序为 System DPI aware，DPI 变化需重启生效），避免每次鼠标移动都调用 `GetDC/GetDeviceCaps`。
- 当前台是提权窗口（典型是 Task Manager，管理员账户下会自动提升）时，Windows 的 UIPI 会阻止普通权限进程收到 `WH_MOUSE_LL` 事件；仅靠 32 ms 的兜底轮询会让光圈降到约 30 fps。`OnPoll` 若发现光标在动、但低级钩子上次活动（QPC 时间戳）已超过 50 ms，会调用 `SetFastPoll(true)`：临时把轮询改为 6 ms，并成对调用 `timeBeginPeriod(1)`/`timeEndPeriod(1)`。钩子重新收到事件（`OnMouseActivity`）或光标静止 250 ms 后，自动回到 32 ms 并释放高精度定时器请求。这条兜底只处理光圈跟随，不改变其它输入功能。

## 叠加层 Z 序守护

Windows 的 `WS_EX_TOPMOST` 只是“置顶带”的成员资格，不是绝对最上层；其它应用后来显示的置顶窗口（例如 WPS 的 `Qt5QWindowPopupSaveBits` “新建”弹层）可以在不撤销我们样式的情况下排到叠加层上面。本项目参考公开实践实现了带条件的守护：

1. 每 100 ms 取 `GetForegroundWindow()`；隐藏窗口、本进程窗口、普通（非置顶）前台窗口直接跳过。普通窗口不可能压住置顶叠加层，因此常规使用几乎没有额外枚举开销。
2. 如果前台窗口本身是置顶窗口，先跳过明确的临时 shell UI：`#32768` 菜单、`tooltips_class32`、IME/输入法窗口、开始菜单、Alt-Tab、任务栏缩略图等。
3. 用一次同步 `EnumWindows` 从上到下比较前台窗口与当前所有可见叠加层（定位遮罩、按键残影、拖尾、波纹、计时器、光圈、托盘面板）。只有当前台窗口确实排在某个叠加层之前时，才进入下一步。
4. 依次对这些叠加层执行 `SetWindowPos(HWND_TOPMOST, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING)`，恢复“效果在下、交互面板在上”的固定顺序（定位遮罩 → 按键 → 拖尾 → 波纹 → 计时器 → 光圈 → 托盘面板）。

这比“每帧无条件 `HWND_TOPMOST`”温和：菜单、tooltip 等交互 UI 不会被当成需要抢过的对象；当 WPS 弹层成为前台置顶窗口时，光圈会重新排到它前面。实测 WPS 12.1 点击“+ 新建”后前台为置顶的 `Qt5QWindowPopupSaveBits`；改造后光圈在守护周期内回到它上方，用户反馈的遮挡场景不再复现。

无法覆盖的情况：独占全屏（exclusive fullscreen）程序、UAC/锁屏等安全桌面，以及部分系统 UIAccess 窗口；这是 Windows 的显示与安全边界，普通用户态应用不应强行绕过。另一个限制是：只有“前台窗口本身是置顶窗口”时才处理；与前台无关的其他始终置顶工具仍按系统置顶带规则排序。实现只参考了下列公开资料，没有复制第三方代码。

## 按键显示状态机（`core/key_display_core.*`）

每个提示行都是一条不可变快照：

```text
KeyDisplayRow { id, labels, bornAt, expireAt, trigger, active }
```

- 只有修饰键按下时，才可能创建 `trigger == 0` 的“仅修饰键”行。
- 按下非修饰键时会把当前修饰键和该键组成组合键；如果当前最后一行是活跃的“仅修饰键”行，则原地升级成组合键行，因此不会出现 `Ctrl` → `Ctrl+C` 的中间闪烁。
- 主键松开（或 IME 结束）后，行进入 linger：在设定的延迟内继续显示完整组合键，然后淡出。修饰键的后续抬起/继续按住不会重建“仅修饰键”行。
- 带修饰键的组合键创建时记录 `suppressedModifierMask_`（Ctrl/Shift/Alt/Win 的位掩码）。在掩码中的修饰键全部松开前，禁止生成“仅修饰键”行，避免“松开 C 但 Ctrl 仍按住”时出现单个 `Ctrl`；掩码释放后，之前被挡住的新的修饰键事件可以按新手势显示。
- 非堆叠模式下，新修饰键手势会在没有“活跃组合键”时**立即替换**淡出的旧行，不再等旧行完整淡出；如果旧组合键的触发键仍按住，则保护该组合键直到触发键松开。堆叠模式始终追加新行，但同样受掩码抑制与活跃修饰键行去重保护。
- `Tick` 在移除过期行后，若没有活跃“仅修饰键”行、无抑制、且当前有修饰键按住，可在两种模式下创建“仅修饰键”行；这保证快速重复按修饰键不会被旧行吞掉，也保证掩码释放后能及时显示仍按住的新修饰键。
- 被过滤的普通字母不进入物理按键表；否则在没有可见行时，缺失 key-up 可能污染后续按键。
- 状态机用时间戳计算淡出，不依赖 UI 定时器精确触发；轮询校正只会把物理已松开的键升级为正常 linger，不会绕过“不可重建旧快照”的规则。

回归测试（当前共 119 项检查）同时覆盖非堆叠/堆叠、修饰键释放顺序、IME、自动重复、普通字母过滤、合成 key-up、“释放多余 Ctrl 不会重建行”、快速重按修饰键、旧组合键淡出时的新修饰键手势，以及“触发键仍按住时保护旧组合键”。

## 拖尾栅格器（`core/trail_raster.*`）

旧实现把一个自交的 `GraphicsPath` 用 GDI+ 默认填充规则绘制，路径自交部分会相互抵消，产生透明空洞。

新实现不使用自交多边形填充：

1. 对采样点做 Catmull-Rom 平滑，得到高密度中心线。
2. 将中心线切成短线段胶囊（圆头），沿长度做宽度和 alpha 的收尾衰减。
3. 每个像素在核心层和光晕层分别取**最大覆盖率**，而不是把一条带子一次填充。
4. 最终 `core + glow * (1 - core)` 合成预乘 BGRA，经分层窗口一次性提交。

任意方向、任意重叠的轨迹都只是覆盖率的并集。`tests/tests.cpp` 使用反复左右扫动的重叠路径和一个自交“8”字路径验证中心线及交叉区域不会变透明，并验证输出像素满足预乘 alpha。

## 内存与资源

- 设置窗口在启动时只创建 1×1 的隐藏分层表面，首次打开时才按 DPI 分配完整的 1280×893（125% DPI）表面；关闭或进入自定义定位时释放表面、命中表和拖尾预览缓存，下次打开再重建。
- 托盘面板隐藏时同样释放表面与命中表；点击波纹的 4 个分层窗口全部按需创建，关闭点击波纹时不会预先占用任何窗口/位图。
- 光圈、按键显示等叠加层在静止时不做逐帧重绘；GDI+ 分层表面的 `UpdateLayeredWindow` 只在尺寸/外观变化时调用，移动只执行 `SetWindowPos`。
- 设置窗口首次打开后，进程会保留约 8 MB 的一次性渲染/字体缓存与堆占用；本机重复打开/关闭三轮不继续增长，也没有用 `EmptyWorkingSet` 之类手段强行压低数字。具体测量见 [verification.md](verification.md)。

## 设置界面信息架构（7 页）

| 页面 | 放什么 |
|---|---|
| 鼠标高亮 | 主开关、光环样式、大小、透明度、主题色。所有“外观/颜色”不再单独拆页。 |
| 按键显示 | 主开关、预览、键帽皮肤、文字颜色、极简主色、显示位置（含自定义定位）、缩放、不透明度、停留延迟、显示普通字母键、堆叠开关与堆叠延迟。 |
| 鼠标拖尾 | 主开关、实时预览、6 个参数、颜色、恢复默认。 |
| 点击反馈 | 两张卡片：点击波纹（开关、左右键颜色）与点击音效（开关、预设、导入、音量、左右试听），互不混杂。 |
| 计时器 | 主开关、浮窗预览、模式、倒计时时长、显示小时位、自动开始、停止归零、开始/暂停与立即归零。 |
| 通用 | 仅全局设置：开机启动、全局快捷键、主题、配置文件操作、统一重置。没有功能开关重复。 |
| 关于 | 版本、简介、仓库/Releases/哔哩哔哩/复制链接、Win7 兼容与第三方组件说明。 |

主开关统一紧跟在预览卡片之后（点击反馈为各功能卡片标题行内开关）；预览与真实叠加层共用同一套键帽绘制/拖尾栅格/光环绘制逻辑。窗口采用自绘圆角面板和无边框拖动，按钮、滑块、开关、色板均为自绘并支持鼠标悬停/拖动。

## 配置兼容

- 读取路径：`%APPDATA%\ZaYuCursorHalo\config.ini`；如果不存在，会尝试读取旧 `%APPDATA%\CursorHalo\config.ini`。
- 旧版 UTF-16LE BOM INI 和当前 UTF-8 BOM INI 都可读取；编辑器支持 `0xRRGGBB`。
- 保持原 section/key 名：`[general]`、`[highlight]`、`[keys]`、`[effects]`、`[timer]`、`[trail]`。
- 旧键 `style_color`、`text_color` 继续用于极简皮肤主色与键帽文字色；旧 `fill_color`、`border_color`、`background_image` 不再参与渲染（新皮肤使用内置材质）。
- 旧皮肤 `neon`/`paper`/`terminal` 归一为 `minimal`。

## 离屏截图模式

`ZaYuCursorHalo.exe --screenshots <dir> [--dark]` 用与设置窗口完全相同的绘制代码生成 7 张 PNG（浅色版与深色版），用于 README 和 UI 回归。它不会运行托盘/钩子/热键，不会改写配置。

## 参考实现（行为研究，不含第三方代码）

- [Keyviz](https://github.com/mulaRahul/keyviz)（GPL-3.0）的按键事件存储把按下事件按组保留，并让整组键在松开后 linger，同时用过滤器控制普通按键是否显示。本项目的键帽分组/停留、普通字母过滤和 IME/合成 key-up 校正受到该思路启发。
- Keyviz issue [#400](https://github.com/mulaRahul/keyviz/issues/400) 记录了“按住 Ctrl+Shift 时释放一个修饰键后，上一组组合键被改写/出现中间态”的问题；本项目因此明确：组合键用完后，仍按住的旧修饰键不能改写旧快照，只有松开后重新按下的修饰键才算新手势。
- Keyviz issue [#516](https://github.com/mulaRahul/keyviz/issues/516) 指出低层键盘钩子可能丢失 key-up，需要与系统真实按键状态对账；本项目在按键行存在时用 `GetAsyncKeyState` 做同样的校正，并且不把被过滤的普通字母放进待对账表，避免“幽灵键”污染过滤。
- [BongoCat ADR-0096](https://github.com/ayangweb/BongoCat/blob/master/docs/adr/0096-windows-topmost-foreground-order.md) 记录了 `WS_EX_TOPMOST` 只是置顶带成员、前台置顶窗口可以压住模型，以及“不要盲目抬高，否则会盖住菜单/tooltip”的经验。本项目的守护条件、前台判断与临时 UI 豁免参考了它，并把比较对象扩展到本程序的多个叠加层和前台上的 WPS 类置顶弹层。
- [PowerToys Always On Top](https://learn.microsoft.com/en-us/windows/powertoys/always-on-top) 明确说明无法保证位于其它置顶窗口之上，点名远程桌面、VMware 等自身置顶的窗口；这决定了我们没有承诺“盖住一切”。
- [trycua cursor overlay](https://github.com/trycua/cua/blob/96c46d6528f3f68cd2e1f44882dcbb7dc46f9637/libs/cua-driver/rust/crates/platform-windows/src/overlay.rs) 在 Windows 上按约 80 ms 周期维护 Z 序，说明周期性检查是这类叠加层的常规做法；本项目将周期设为 100 ms，并只在确实被前台置顶窗口压住时才重新排序。
- [windows-topmost-widget 调研](https://github.com/mrr061119/windows-topmost-widget/blob/main/docs/01-research.md) 汇总了置顶带、UIAccess/安全桌面、独占全屏等边界，用于确定本项目的已知限制说明。
- [Microsoft Q&A: WH_MOUSE_LL 在 Chrome / Task Manager 前台时收不到事件](https://learn.microsoft.com/en-gb/answers/questions/4374067/wh-mouse-ll-i-recieve-mouse-event-messages-most-of) 与 [Blocking Mouse Hook when Task Manager has focus](https://learn.microsoft.com/en-gb/answers/questions/2259268/blocking-mouse-hook-for-a-vb-net-application-when) 指出：管理员账户的 Task Manager 会自动提升到高完整性，普通权限进程的低级鼠标钩子会被 UIPI 阻断；常规解决方案是管理员/UIAccess 运行，或改用不依赖钩子的轮询。本项目选择保底的轮询降级，不要求管理员权限。
- [Stack Overflow: SetCursorPos 与 WH_MOUSE_LL](https://stackoverflow.com/questions/76922838/how-can-i-change-the-mouse-position-so-that-an-installed-low-level-mousehook-is) 确认 `SetCursorPos` 不进入低级鼠标钩子，因此本项目用它模拟 Task Manager 等高完整性窗口下的钩子失效路径来做性能回归。
- 以上均为公开资料与行为/缺陷模式的研究。本项目没有复制上述项目的源码、资源或二进制文件，仍以 MIT 许可证发布；若将来直接复用任何受许可证约束的代码，会单独处理许可证。
