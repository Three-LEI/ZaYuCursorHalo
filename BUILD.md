# 构建、测试与打包

本文是 ZaYuCursorHalo 的唯一构建说明，面向从源码编译的读者。

## 目标

- 目标平台：**Windows 7 SP1 x86**
- 架构：x86（32 位）
- 运行时：`/MT` 静态运行库
- 子系统：`/SUBSYSTEM:WINDOWS,6.01`
- 渲染：Win32 + GDI+ 分层窗口
- 不依赖 .NET、Electron、WebView2、Qt、VC++ Redistributable

## 环境

推荐在 Windows 10/11 上构建，产物面向 Windows 7 SP1：

- Visual Studio 2022 Build Tools（仓库脚本使用其 MSVC **v141** x86 工具集）
- Windows SDK 10（当前构建脚本指定 `10.0.19041.0`）
- CMake（Visual Studio Build Tools 自带）
- PowerShell 5.1+
- Inno Setup 6.2+（仅生成安装包时需要）

`scripts\build-win7-x86.cmd` 会自动通过 `vswhere` 定位 VS 2022、自带 CMake 和工具集。

## 编译

```bat
git clone https://github.com/Three-LEI/ZaYuCursorHalo.git
cd ZaYuCursorHalo
scripts\build-win7-x86.cmd
```

脚本依次执行：

1. 用 CMake 重新生成 `build\win7-x86`（Visual Studio 17 2022、`-A Win32`、`-T v141`）；
2. 编译 `ZaYuCursorHalo` 与 `ZaYuCursorHaloTests`；
3. 复制 `dist\ZaYuCursorHalo.exe`；
4. 运行 Win7 兼容门禁 `scripts\check-win7-compat.ps1`，失败则拒绝；
5. 运行单元检查 `ZaYuCursorHaloTests.exe`，失败则拒绝，并复制到 `dist\ZaYuCursorHaloTests.exe`。

输出：

```text
dist\ZaYuCursorHalo.exe
dist\ZaYuCursorHaloTests.exe
```

CMake 目标定义见 [CMakeLists.txt](CMakeLists.txt)。

## Win7 门禁

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\check-win7-compat.ps1 -Exe dist\ZaYuCursorHalo.exe
```

检查内容：

- PE 机器类型为 x86；
- `SUBSYSTEM` 版本 ≤ 6.01；
- 无 API set（`api-ms-win-*` / `ext-ms-win-*`）；
- 无 `VCRUNTIME*` / `MSVCP*` / `ucrtbase.dll`；
- 无 `MAGNIFICATION.dll`、`SHCORE.dll`、`DCOMP.dll`、`D3D11_2.dll`；
- 无 `MagShowSystemCursor`、`GetDpiForWindow`、`GetDpiForMonitor` 等被禁静态导出。

1.0.0 的实际导入表：

```text
ADVAPI32.dll, COMDLG32.dll, GDI32.dll, gdiplus.dll, KERNEL32.dll,
ole32.dll, SHELL32.dll, USER32.dll, WINMM.dll
```

门禁 PASS 只证明 PE 结构、子系统版本和静态导入没有明显 Win8+ 依赖；不能替代 Win7 真机验证。

## 单元检查

```powershell
dist\ZaYuCursorHaloTests.exe
dist\ZaYuCursorHaloTests.exe --dump-dir artifacts
```

输出示例：

```text
ZaYuCursorHalo tests
Checks passed: 119, failed: 0
ALL TESTS PASSED
```

覆盖范围：

- 按键显示状态机：Ctrl 长按 + 轻点 C 并松开的回归、修饰键释放顺序、非堆叠/堆叠、IME、自动重复、过滤键、合成 key-up；
- 新修饰键手势：快速重按 Ctrl、组合键淡出时按下新修饰键立即接管、旧组合键触发键仍按住时的保护、组合键修饰键全部松开后的延迟显示与抑制解除；
- 拖尾栅格器：反复横扫重叠、自交“8”字曲线、零透明度、预乘 alpha；
- 配置：新 INI 往返（含中文路径）、旧 UTF-16LE BOM 配置兼容、越界钳制；
- 键名与热键解析/格式化。

`--dump-dir` 会输出 `trail-self-cross.png`（拖尾无洞证明图）。

## 交互冒烟测试

需要交互式桌面（会注入真实键盘/鼠标事件）。脚本会临时替换 `%APPDATA%\ZaYuCursorHalo\config.ini` 和 HKCU Run 自启动项，并在结束时恢复。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke-test.ps1 -Exe dist\ZaYuCursorHalo.exe
```

检查：

- 应用启动存活、光环出现；
- 单实例：第二次 `--settings` 唤起设置窗口；
- 全局快捷键 `Ctrl+Alt+H` 切换光环；
- 按键显示回归：按住 Ctrl 时宽 102 px、Ctrl+C 宽 179 px、松开 C 后仍为 179 px，延迟后消失且不出现单个 Ctrl；
- 新修饰键手势回归：Ctrl+C 淡出时按 Shift，宽度立即从 179 px 降到 113 px（不再等待旧行淡完）；C 仍按住时按 Shift 不会抹掉活跃的 Ctrl+C；
- 置顶守护回归：创建外部置顶测试窗口、点击使其成为前台窗口，光圈应在守护周期内重新排到其上方；
- 设置窗口关闭；
- 鼠标移动时拖尾窗口出现，停止后淡出。

共 29 项检查，完整结果见 [docs/verification.md](docs/verification.md)。

## 性能与内存回归

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\perf-check.ps1 -Exe dist\ZaYuCursorHalo.exe -DurationSeconds 3
powershell -NoProfile -ExecutionPolicy Bypass -File tools\perf-check.ps1 -Exe dist\ZaYuCursorHalo.exe -DurationSeconds 3 -InputMode setcursor
```

脚本会：

- 备份并在结束时恢复 `%APPDATA%\ZaYuCursorHalo\config.ini` 与 HKCU Run 中的自启动值；
- 用仅开启鼠标高亮的配置启动应用，测量空闲 2 秒的 CPU、Working Set、Private Bytes 和专用工作集；
- 以约 3 ms 间隔合成正弦鼠标移动 3 秒，读取光圈窗口与光标中心的偏差（平均/p95/max）、移动期间 CPU 和内存；
- `-InputMode setcursor` 改用不进入 `WH_MOUSE_LL` 的 `SetCursorPos` 注入，等价于 Task Manager 等提权窗口聚焦时的 UIPI 钩子阻断；脚本会先预热 300 ms 让自适应轮询接管，再在停止移动后额外测量 `post_motion_idle_cpu_ms`，确认 6 ms 轮询和 `timeBeginPeriod` 已正确退出；
- 通过第二次 `--settings` 启动打开设置窗口，再发送 `WM_CLOSE`，比较打开/关闭后的内存，用于确认隐藏后释放大面积分层表面。

参考结果和测量限制见 [docs/verification.md](docs/verification.md)。该脚本是性能回归工具，不参与 Win7 兼容门禁；它的输出会随系统负载、DPI 和鼠标注入频率波动。

## 设置页截图

```powershell
dist\ZaYuCursorHalo.exe --screenshots artifacts
dist\ZaYuCursorHalo.exe --screenshots artifacts --dark
```

该模式不启动托盘/钩子/热键，也不修改配置，只调用设置窗口绘制代码并保存 1024×714 PNG。输出命名：

```text
01-highlight.png   02-keys.png   03-trail.png   04-click.png
05-timer.png       06-general.png   07-about.png
（深色版本追加 -dark）
```

当前仓库的 `artifacts\` 就是由这些命令和 `ZaYuCursorHaloTests.exe --dump-dir artifacts` 生成并人工核对的。

真实桌面交互走查（Windows 11、125% 缩放）包含：

- 设置窗口：导航切换、堆叠开关、缩放滑块、快捷键录制、恢复默认、自定义定位；
- 托盘面板：开关、打开设置、通知回调左右键；
- 计时器：开始/暂停、DSEG 数字完整显示；
- 点击波纹、鼠标拖尾（真实鼠标事件）；
- 按键显示 50% 不透明度、长按 Ctrl + 轻点 C；
- 安装包静默安装与卸载。

## 安装包（Inno Setup）

脚本：[installer/ZaYuCursorHalo.iss](installer/ZaYuCursorHalo.iss)  
中文语言文件：[installer/ChineseSimplified.isl](installer/ChineseSimplified.isl)（Inno Setup 6.1+ 简体中文社区翻译）

```powershell
scripts\build-installer.ps1 -Version 1.0.0 -IsccPath "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
```

`-IsccPath` 可省略：脚本会在 `INNO_SETUP_ISCC` 环境变量、Inno Setup 6 的常见安装目录和 `tools\innosetup\ISCC.exe` 中查找。当前构建使用 Inno Setup 6.2.2 编译。

输出：

```text
release\ZaYuCursorHalo-Setup-1.0.0-win7-x86.exe
```

安装包特性：

- `MinVersion=6.1sp1`；
- `PrivilegesRequired=lowest`，安装到 `%LOCALAPPDATA%\Programs\ZaYuCursorHalo`，无需管理员；
- 简体中文向导，MIT 许可证页；
- 开始菜单快捷方式、可选桌面快捷方式；
- `AppMutex=Local\ZaYuCursorHalo.Singleton`，安装前提示关闭正在运行的程序；
- 卸载时删除 HKCU Run 中 `ZaYuCursorHalo`（以及旧的 `CursorHalo`）值，保留 `%APPDATA%\ZaYuCursorHalo` 用户配置；
- `[Registry]` 中使用 `ValueType: none` + `uninsdeletevalue`，安装时不创建自启动项。

静默安装/卸载验证命令（在临时目录中）：

```powershell
$target = "build\install-test"
Start-Process release\ZaYuCursorHalo-Setup-1.0.0-win7-x86.exe -Wait `
  -ArgumentList '/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/NOICONS',"/DIR=`"$((Resolve-Path .).Path)\$target`""
Start-Process "$target\unins000.exe" -Wait -ArgumentList '/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART'
```

本机实测：安装退出码 0，安装目录含 `ZaYuCursorHalo.exe`（版本 1.0.0.0）和卸载器；卸载退出码 0，目录被清理。

## 便携 zip

```powershell
scripts\package-release.ps1 -Version 1.0.0
```

生成 `release\ZaYuCursorHalo-v1.0.0-win7-x86-portable.zip`（exe、测试程序、文档、许可证；不包含旧版构建目录）。安装包请使用 `build-installer.ps1`。

## 目录

```text
src\             C++17 / Win32 / GDI+ 源码（core / gfx / effects / ui）
tests\           单元检查与拖尾证明图生成
installer\       Inno Setup 脚本与中文语言文件
res\             图标、音效、DSEG7 字体资源
third_party\     第三方许可证与 minimp3 头文件
scripts\         构建、门禁、安装包、便携包脚本
tools\           交互冒烟测试、图标生成脚本
docs\            架构、Win7 兼容与验证记录
artifacts\       README 截图与测试证明图
```

## Win7 真机验证与发布检查

1. 在干净 Win7 上安装/解压并启动（2026-12-15 用户已确认应用成功运行；仍有逐项功能待补充）；
2. 完成 [docs/win7-compatibility.md](docs/win7-compatibility.md) 的回归清单；
3. 记录 Aero/基本主题、125%/150% DPI、托盘、按键、拖尾、计时器、点击音效、安装与卸载的结果；
4. 真机结果已记录到 Release Notes（目前为“成功启动并运行”）；补充完整逐项结果后再扩大兼容性结论。

## 许可证

项目使用 MIT License；第三方组件见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
