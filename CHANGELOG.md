# Changelog

## v1.0.0 — 2026-12-15

### Interaction and performance follow-up (2026-12-15)

- **Halo follow-through:** mouse movement notifications from the low-level hook now move the layered halo immediately on the UI thread; the halo is no longer driven by the 16 ms frame timer. Activity throttling switched from `GetTickCount64` (10–16 ms resolution) to `QueryPerformanceCounter` at ~167 Hz, and per-move `HWND_TOPMOST` reordering was removed (topmost z-order is established once on reveal). Measured p95 tracking deviation dropped from 53.0 px to 18.0 px in a 3-second synthetic high-frequency move test; idle CPU stayed at 0 ms in a 2-second sample.
- **Key display gestures:** suppression is now tied to the modifier mask captured when the chord was created. A fresh modifier press after those chord modifiers are released immediately replaces a fading row in non-stack mode (stacks add a row); an active chord whose trigger key is still held is protected. This removes the 600–800 ms blind wait when tapping a modifier again, and implements the release-and-press-again behavior requested in Keyviz issue #400. Reference research used Keyviz #400/#516; no GPL code was copied.
- **Overlay z-order guard:** `WS_EX_TOPMOST` only means topmost-band membership; a later topmost window can sit above our overlays. A 100 ms guard checks the actual foreground window: only when that window is topmost and above one of our overlays (e.g. WPS 12.1's `Qt5QWindowPopupSaveBits` new-document popup) are the visible overlays re-asserted in a fixed order. Menus, tooltips, IME windows, Start/Alt-Tab and other transient shell windows are skipped so the guard does not fight interactive UI. Behavior was verified against WPS 12.1 as well as a synthetic foreground topmost window. The design follows BongoCat ADR-0096, PowerToys' Always On Top documentation, trycua's periodic z-order enforcer and the windows-topmost-widget research; no code was copied. Known limits: exclusive fullscreen, secure desktop/UAC and some UIAccess windows.
- **UIPI / elevated-foreground fallback:** Task Manager auto-elevates and Windows UIPI blocks the low-level mouse hook while it has focus, which reduced halo tracking to the 32 ms poll (~30 fps). While the cursor is moving and no hook event has arrived for 50 ms, the app now temporarily switches the poll to 6 ms with `timeBeginPeriod(1)`; it restores 32 ms and `timeEndPeriod(1)` when the hook resumes or the cursor is idle for 250 ms. Simulated with `SetCursorPos` (which does not enter `WH_MOUSE_LL`): average/p95 lag went from 29.3/79.3 px to 9.1/26.0 px, and idle CPU after motion returned to 0 ms. Windows 7-compatible WinMM calls; other hook-based features (keycaps, click ripple/sound) remain subject to UIPI over elevated windows.
- Extended the interactive smoke test from 19 to 29 checks, adding real keyboard-injection coverage for immediate modifier replacement and active-chord protection, plus a foreground-topmost-window z-order regression.
- **Timer reset icon:** redrawn from the supplied 48×48 SVG's cubic Bézier arc and upper-right arrow polylines instead of a simplified circular arc.
- **Memory:** the hidden settings window now keeps only a 1×1 layered surface until first opened and releases its full surface (plus hit table and trail preview cache) on close and during custom placement. The tray panel releases its surface when hidden; click-ripple windows are created on demand. Startup Private Bytes measured 10.0 → 5.2 MB; private working set after opening/closing settings measured 16.3 → 11.9 MB and stayed flat over three open/close cycles.
- Added `tools/perf-check.ps1` for repeatable halo-lag, idle/moving CPU and memory measurements; updated README, architecture, verification and Win7 checklists.
- **Still not validated on a real Windows 7 SP1 machine**; the measurements above are from Windows 11 x64.

### Rewritten

- Complete rewrite in C++17 with a clean `core / gfx / effects / ui` split, still targeting Windows 7 SP1 x86 with `MSVC v141`, `/MT` and `/SUBSYSTEM:WINDOWS,6.01`.
- Settings UI rebuilt from scratch: self-drawn rounded window, 7 feature-oriented pages, shared previews, proper grouping (colors and stacking live on the key display page, ripple and sound are two cards on the click page, General only contains global options). The old duplicated switches were removed.
- Rendering moved to Win32 layered windows + GDI+ 32bpp premultiplied surfaces. Direct2D, DirectWrite, WIC and DWM are no longer imported.
- Core modules separated for testability: key state machine, software trail rasterizer, settings/INI codec, hooks, sound player.

### Fixed

- **Key display:** releasing the trigger key of a chord while a modifier is still held no longer rebuilds a single `Ctrl` row after the linger phase. Each chord is now an immutable snapshot; modifier-only rows are suppressed while the chord's modifiers remain held, then a fresh modifier press is treated as a new gesture. Also fixed related release-order, stack, filter, IME and synthetic key-up paths.
- **Mouse trail:** self-crossing paths no longer produce transparent holes. The rasterizer unions short round-capped stamps by per-pixel maximum coverage for core and glow layers instead of filling a self-intersecting path with the default alternate rule.
- **Timer display:** DSEG7 digits were clipped at the right edge; the measurement margin was widened. Capsule fill is opaque and renders consistently across DPI scales.
- **High-DPI settings window:** removed an incorrect fit clamp that forced the window to 100% at 125%/150% DPI on large screens.
- **Tray panel:** uses a system-font fallback chain; proper activation/deactivation and tooltip suppression.
- **Sound:** serialized PCM playback in one worker, per-sample volume scaling, MP3 import, 15-second limit, WAV validation.

### UI / UX

- New light and dark palettes; theme-aware previews.
- Page-local main toggle and preview-first layout.
- Custom key position mode with full-screen catcher, `Ctrl + S` ghost that follows the cursor, left click confirm, right click/Esc cancel; saves the exact physical cursor position.
- Tray panel rebuilt with master row, independent effect switches, open settings and exit.
- Timer widget with drag handle, play/pause, reset, segment mark, context menu and persistent position.

### Packaging / build

- Added Inno Setup script and Simplified Chinese wizard translation; per-user install, no administrator needed, uninstall cleans HKCU Run entries.
- Added `scripts\build-installer.ps1`; `scripts\build-win7-x86.cmd` now runs the existing gate **and** the new unit checks.
- Added `tests/tests.cpp` now covering 119 checks (including the follow-up gesture cases) and the `artifacts/trail-self-cross.png` proof generator.
- Added interactive smoke test `tools/smoke-test.ps1`.
- Added architecture, Win7 compatibility and verification docs.
- Legacy v0.3.x INI files (UTF-16LE BOM and old key names) are read and clamped; `neon/paper/terminal` skins normalize to `minimal`; `fill_color`, `border_color`, `background_image` are no longer used by the new keycap skins.

### Compatibility status

- Build gate PASS on Windows: x86, subsystem 6.01, no forbidden imports.
- Verification performed on Windows 11 x64 at 2560×1440 @ 125% DPI, including live keyboard/mouse input and installer silent install/uninstall.
- **Windows 7 real-machine run confirmed by the user on 2026-12-15** (application starts and runs successfully). Detailed per-feature Windows 7 results remain to be archived; see `docs/win7-compatibility.md`.

## v0.3.0 — 2026-11-20

### Added

- Click sound volume (0–100%) with per-sample PCM scaling for presets and custom WAVs.
- PCM previews are serialized and wait for `WHDR_DONE`, fixing rapid slider preview crashes in `wdmaud.drv`.
- Short click sounds get silence padding and waveOut retry/fallback, fixing intermittent silent wood previews.
- IME key-ups no longer restart the fade delay, so old hints cannot freeze half-faded while typing.
- Key display rebuilt around an immutable chord snapshot plus `GetAsyncKeyState` reconciliation; filtered typing keeps the original delay/fade instead of rebuilding stale keys or resetting the timer.
- Stack mode gives modifier-only rows the normal stack delay and fade instead of dropping Ctrl/Shift instantly.
- Mouse halo with ring, double-ring, crosshair and dot styles.
- Global keyboard display with 4 built-in skins and a minimal main color.
- Key display scale (70%–150%) and opacity (20%–100%), both inside the preview card.
- Settings window no longer suspends halo, key display, trail or click feedback.
- Timer digits use a smaller DSEG7 size with optical centering; capsule size changes keep the visual center stable.
- Custom-position placement now shows a translucent keyboard ghost for previewing.
- Key stack display with independent delay and enter/exit slide/fade animations.
- Floating timer: count-up/countdown, custom 1–99 minutes, segments and last split.
- Mouse trail is now independent of the halo master switch and works while highlighting is disabled.
- Added a dedicated Trail settings page with length, lifetime, smoothing, width, opacity, glow, and automatic/custom color.
- Trail endpoint fades out smoothly, follows at ~60 FPS, and has dedicated plus all-settings reset buttons.
- Follow-cursor key display now captures the cursor position once, stays below it, and exits stack rows upward without side flipping.
- Stack rows collapse their layout height while exiting, so the next row moves up continuously instead of jumping a full row.
- Stack window height is fixed for the display session, preventing bottom-center rows from simultaneously moving down with the window and up during collapse.
- Stack exits use two phases per row: downward fade, then an empty-slot collapse that moves the next row up; only then does that next row begin its own downward fade.
- Added an About page with repository/release links, version, license, third-party credits, clipboard copy, and a Bilibili profile button.
- Mouse trail, left/right click ripples and ten click-sound presets.
- WAV/MP3 click sound import; MP3 is decoded locally to PCM WAV.
- Tray panel, settings window, hotkey recording, theme and start-with-Windows.
- Settings window appears in the taskbar and Alt+Tab list.
- Taskbar-aware overlay ordering and click-through layered windows.

### Fixed

- Key hints now replace old ordinary keys while fast typing instead of
  accumulating stale chords.
- Filtered letter keys keep the existing hint's delay and fade-out animation
  instead of hiding immediately.
- HEX color input clamps the caret and handles numpad digits safely.
- Appearance color swatches no longer draw a second "selected" ring around the
  custom-color button.

### Compatibility

- Windows 7 SP1 x86 primary target.
- MSVC v141, `/MT`, `/SUBSYSTEM:WINDOWS,6.01`.
- Build gate checks x86, subsystem <= 6.01, and forbidden static imports.
- Win7 runtime validation is listed separately in
  `BUILD.md`; the current CI/host smoke test is on Windows 11.
