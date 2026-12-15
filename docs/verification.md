# 验证记录

> 验证日期：2026-12-15  
> 环境：Windows 11 x64 开发机，2560×1440 @ 125% 缩放，System DPI 120；PowerShell 5.1。  
> 目标平台仍为 Windows 7 SP1 x86；2026-12-15 用户已确认在 Windows 7 真机成功运行，验证范围详见 [win7-compatibility.md](win7-compatibility.md)。

## 构建与门禁

```text
scripts\build-win7-x86.cmd
PASS: x86, subsystem <= 6.01, no Win7-forbidden static imports.
```

PE 导入：

```text
ADVAPI32.dll, COMDLG32.dll, GDI32.dll, gdiplus.dll, KERNEL32.dll,
ole32.dll, SHELL32.dll, USER32.dll, WINMM.dll
```

## 单元检查

```text
dist\ZaYuCursorHaloTests.exe --dump-dir artifacts
Checks passed: 119, failed: 0
ALL TESTS PASSED
```

覆盖场景：

- Ctrl 长按 → 点击 C → 松开 C：保持 `Ctrl+C`，延迟后淡出，期间绝不变成单个 `Ctrl`。
- 释放顺序：先松 Ctrl 再松 C；释放 Ctrl 期间重新按 C/D；旧快照淡出后再按 Ctrl。
- 堆叠模式：新行入栈、旧行先过期、无额外 `Ctrl` 行。
- 仅修饰键行的标签更新与淡出、普通字母过滤、自动重复去重。
- 新修饰键手势：快速重按 Ctrl 立即替换淡出行；旧组合键淡出时新修饰键立即接管；组合键触发键仍按住时保护旧组合键；组合键修饰键全部松开后的抑制解除。
- IME 结束当前提示；合成 key-up 校正不产生残留。
- 热键解析/格式化、默认热键。
- INI 保存/读取往返（含中文路径）；旧 UTF-16LE 旧版 INI 的兼容读取与越界钳制。
- 拖尾：反复左右扫动的重叠路径中心线/带内无透明洞；自交“8”字交叉处保持填充；预乘 alpha 检查；零透明度返回空图。

单元测试的拖尾证明图：[`artifacts/trail-self-cross.png`](../artifacts/trail-self-cross.png)。

## 交互冒烟测试

```text
powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke-test.ps1 -Exe dist\ZaYuCursorHalo.exe
```

结果：29 项全部通过。

```text
application stays alive after startup
halo overlay is visible at startup
key overlay window exists
trail overlay window exists
topmost test window created
topmost test window became the foreground window
halo is re-raised above a foreground topmost window
second instance opens the single-instance settings window
second instance exits after signaling the first instance
Ctrl+Alt+H toggles the halo
Ctrl+Alt+H toggles the halo back
key overlay starts hidden
holding Ctrl shows the Ctrl keycap
Ctrl+C is visible while C is held
Ctrl+C is wider than Ctrl alone (179 > 102)
Ctrl+C stays visible during its linger delay
releasing C does not shrink the snapshot to Ctrl (179 vs 179)
Ctrl+C fades out normally while Ctrl is still held
releasing the leftover Ctrl does not rebuild a Ctrl row
Ctrl+C is lingering just before the fresh Shift press
fresh Shift is shown immediately
fresh Shift replaced the fading Ctrl+C promptly (113 vs 179)
fresh Shift row fades out cleanly
active Ctrl+C chord is visible before the protection check
fresh Shift does not erase an active chord whose trigger C is still held
active chord fades after its trigger is released
settings window closes on WM_CLOSE
trail overlay is visible while the mouse moves
trail overlay fades out after movement stops
```

## 额外人工/自动化验证

- 设置窗口：在 125% DPI 下启动、导航切换（鼠标点击）、切换堆叠开关、拖动/点击缩放滑块、快捷键录制（Ctrl+Shift+K）、恢复默认、自定义按键位置（进入定位遮罩、移动残影、左键确认）均通过，配置保存到 INI。
- 延迟表面：设置窗口打开、关闭、再次打开正常；关闭时设置窗口隐藏并释放表面，自定义定位期间同样释放，定位结束后重新分配并恢复显示；定位期间光圈隐藏、结束后恢复。
- 置顶守护：真实 WPS 12.1.0.29690 主窗口在前台（普通窗口）时启动应用，再点击“+ 新建”；其前台弹层为置顶的 `Qt5QWindowPopupSaveBits`，改造后光圈在守护周期内置顶到弹层上方（与用户反馈的遮挡现象对应）。冒烟测试另创建外部置顶测试窗口、点击使其成为前台窗口，验证光圈重新排到其上方。
- 临时 shell UI 保留：在普通（非置顶）前台窗口场景下创建一个置顶的 `tooltips_class32` 测试窗口，等待守护周期后它仍位于光圈之上，没有被盲目抬高覆盖。
- 托盘面板：显示、点击“点击波纹”开关、点击“打开设置”均通过；通知回调的右键打开面板、左键切换高亮通过。
- 计时器浮窗：开始/暂停按钮点击后秒数递增，DSEG7 数字完整显示，胶囊底色和阴影正常；重置图标按提供的 SVG 路径重绘并做了实时截图检查（[artifacts/live-timer.png](../artifacts/live-timer.png)，放大检查过 125% DPI 下的形状）。
- 鼠标拖尾：真实鼠标事件快速左右扫动 1200 ms 生命周期配置下，窗口覆盖重叠轨迹，未见透明挖空。
- 点击波纹：启用后点击产生圆环并按时消失。
- 单实例：`--settings` 二次启动会唤起已存在实例的设置窗口。
- 安装包：静默安装到临时目录，检查程序版本 1.0.0.0，运行 `unins000.exe /VERYSILENT` 后目录被清理。

## Win7 真机验证

- 2026-12-15：用户反馈已在 Windows 7 平台测试，应用成功运行。
- 目前确认的范围是启动与运行；Aero / 基本主题、96/120/144 DPI、按键/拖尾/计时器/点击音效、WPS 置顶面板、Task Manager 下的 UIPI 兜底及安装/卸载等逐项结果尚未全部归档。

## 未完成项

- Windows 7 真机的逐项功能归档（启动与运行已由用户确认成功；自动化与完整走查仍在 Windows 11 上执行）。
- Win7 Aero / 基本主题、125%/150% DPI 真机截图。
- 对真实扬声器输出的听感检查（点击音效只验证了调用链不崩溃；无音频设备回退由 `PlaySoundW` 兜底）。

## 性能与内存实测

工具：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\perf-check.ps1 -Exe dist\ZaYuCursorHalo.exe -DurationSeconds 3
powershell -NoProfile -ExecutionPolicy Bypass -File tools\perf-check.ps1 -Exe dist\ZaYuCursorHalo.exe -DurationSeconds 3 -InputMode setcursor
```

测量配置为“仅开启鼠标高亮”（关闭按键显示、拖尾、计时器、点击反馈），配置和自启动值在结束后恢复。输入是脚本以约 3 ms 间隔注入的正弦鼠标移动，持续 3 秒，属于高频压力场景。对比对象是同一日保存的改造前 1.0.0 可执行文件和改造后可执行文件；数值会随系统负载和鼠标注入频率波动。

| 指标 | 改造前 | 改造后 |
|---|---|---|
| 光标/光圈中心偏差：平均 / p95 / 最大 | 18.4 / 53.0 / 73.2 px | 7.5 / 18.0 / 20.1 px |
| 移动期间 CPU（3 秒合成输入） | 78–125 ms | 156–203 ms |
| 空闲 CPU（2 秒） | ≈0 ms | ≈0 ms |
| 启动 Working Set / Private Bytes / 专用工作集 | 20.9 / 10.0 / 4.2 MB | 20.9 / 5.2 / 4.2 MB |
| 打开设置再关闭后的 Working Set / Private Bytes / 专用工作集 | 49.9 / 22.0 / 16.3 MB | 45.6 / 17.1 / 11.9 MB |

说明：

- 改造后跟随偏差明显下降，代价是移动时更频繁地调用 `SetWindowPos`，合成压力输入下移动 CPU 上升；空闲状态约为 0 ms（空闲时不重绘叠加层，轮询定时器只做轻量光标检查；`TotalProcessorTime` 粒度为 15.6 ms）。
- `WorkingSet` 包含 `gdiplus.dll`、`shell32.dll`、`user32.dll` 等系统 DLL 的共享页面，不能全部视为应用私有内存；Private Bytes 和专用工作集更反映应用自身占用。
- 设置窗口首次打开时准备字体/渲染缓存，关闭后会保留约 8 MB 一次性占用；连续打开/关闭三轮后专用工作集维持约 12 MB，没有逐次增长；峰值（设置窗口打开时）接近改造前，这是因为窗口本身的层级表面仍需在显示期间存在。
- `SystemDpi` 已被缓存，避免每次鼠标移动都调用 `GetDC/GetDeviceCaps`；`GetTickCount64` 的低分辨率节流改为 `QueryPerformanceCounter`。

## Task Manager / UIPI 钩子阻断

Task Manager 对管理员组成员会自动提升到高完整性；普通权限进程的低级鼠标钩子在它获得焦点时会被 Windows UIPI 阻断。这会表现为光标仍在动、但应用收不到鼠标钩子事件。为了复现这条路径而不触发 UAC，本次使用 `SetCursorPos` 注入移动：它不会进入 `WH_MOUSE_LL`（见 [Stack Overflow](https://stackoverflow.com/questions/76922838/how-can-i-change-the-mouse-position-so-that-an-installed-low-level-mousehook-is)），与提权窗口聚焦时的钩子失效行为一致。

| 指标 | 适配前（仅 32 ms 轮询） | 适配后（自适应 6 ms 轮询） |
|---|---|---|
| 光圈跟随偏差：平均 / p95 / 最大 | 29.3 / 79.3 / 98.3 px | 9.1 / 26.0 / 53.0 px |
| 运动停止后的空闲 CPU（2 秒采样） | — | 0 ms |

- 适配后的数据来自 `tools\perf-check.ps1 -InputMode setcursor`；正常钩子模式仍为平均 7.8 px / p95 18.0 px（最终一次测量）。
- 自动测试没有打开提权后的 Task Manager 本身（避免弹出 UAC 凭据窗口），而是用不经过低级钩子的 `SetCursorPos` 模拟同一输入路径；Task Manager 会阻断 `WH_MOUSE_LL` 这一行为有 [Microsoft Q&A](https://learn.microsoft.com/en-gb/answers/questions/4374067/wh-mouse-ll-i-recieve-mouse-event-messages-most-of) 和 [另一个 Q&A](https://learn.microsoft.com/en-gb/answers/questions/2259268/blocking-mouse-hook-for-a-vb-net-application-when) 的明确记录。
- 适配逻辑：钩子超过 50 ms 没有事件而轮询检测到光标移动时，临时切到 6 ms 并调用 `timeBeginPeriod(1)`；钩子恢复或光标静止 250 ms 后回退 32 ms 并调用 `timeEndPeriod(1)`。`post_motion_idle_cpu_ms` 显示回退后的空闲 CPU 为 0 ms。
- 这个兜底只作用于光圈跟随。按键显示、点击波纹、点击音效仍依赖低级钩子，在提权窗口聚焦时会继续被 UIPI 阻断；若需要这些功能覆盖提权窗口，需要以管理员身份运行或使用 UIAccess，当前默认都不启用。

## GitHub 参考实现研究

- 参考了 [Keyviz](https://github.com/mulaRahul/keyviz) 的按键分组、松开后 linger、过滤器优先判定普通按键等行为，以及 issue [#400](https://github.com/mulaRahul/keyviz/issues/400)（修饰键仍按住时不应重写上一组组合键；需要再次显示修饰键时应松开后重新按下）和 issue [#516](https://github.com/mulaRahul/keyviz/issues/516)（低层钩子可能丢失 key-up，必须用系统真实按键状态对账）的问题记录。
- 本项目把上述行为落实为：组合键不可变快照、按组合键创建时的修饰键掩码抑制残留、新修饰键手势及时替换淡出行、组合键触发键仍按住时保护旧行，以及已有的 `GetAsyncKeyState` 校正。
- 只作为行为和缺陷模式研究，没有复制 Keyviz 源码、资源或二进制；Keyviz 为 GPL-3.0，本项目仍为 MIT。
- 置顶守护另外参考了 [BongoCat ADR-0096](https://github.com/ayangweb/BongoCat/blob/master/docs/adr/0096-windows-topmost-foreground-order.md)、[PowerToys Always On Top](https://learn.microsoft.com/en-us/windows/powertoys/always-on-top)、[trycua cursor overlay](https://github.com/trycua/cua/blob/96c46d6528f3f68cd2e1f44882dcbb7dc46f9637/libs/cua-driver/rust/crates/platform-windows/src/overlay.rs) 和 [windows-topmost-widget 调研](https://github.com/mrr061119/windows-topmost-widget/blob/main/docs/01-research.md)；这些资料明确了置顶带、前台置顶窗口、菜单/tooltip 豁免和无法覆盖的安全桌面/独占全屏边界。
