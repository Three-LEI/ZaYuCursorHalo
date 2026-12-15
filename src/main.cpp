#include "app.h"

#include "core/base.h"
#include "core/settings.h"
#include "ui/settings_window.h"

#include <shellapi.h>

#include <string>
#include <vector>

namespace
{
struct CommandLineOptions
{
    bool openSettings = false;
    bool openTrayPanel = false;
    bool quiet = false;
    bool darkScreenshots = false;
    std::wstring screenshotDirectory;
};

CommandLineOptions ParseOptions()
{
    CommandLineOptions options;
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return options;
    for (int i = 1; i < argc; ++i)
    {
        const std::wstring arg = argv[i];
        if (app::EqualsNoCase(arg, L"--settings"))
        {
            options.openSettings = true;
        }
        else if (app::EqualsNoCase(arg, L"--tray-panel"))
        {
            options.openTrayPanel = true;
        }
        else if (app::EqualsNoCase(arg, L"--quiet"))
        {
            options.quiet = true;
        }
        else if (app::EqualsNoCase(arg, L"--dark"))
        {
            options.darkScreenshots = true;
        }
        else if (arg.size() >= 13 && _wcsnicmp(arg.c_str(), L"--screenshots", 13) == 0)
        {
            if (arg.size() > 13 && arg[13] == L'=')
                options.screenshotDirectory = arg.substr(14);
            else if (i + 1 < argc)
                options.screenshotDirectory = argv[++i];
        }
    }
    LocalFree(argv);
    return options;
}

int RunScreenshotMode(HINSTANCE instance, const CommandLineOptions& options)
{
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok)
        return 1;
    if (!app::EnsureDirectory(options.screenshotDirectory))
    {
        Gdiplus::GdiplusShutdown(token);
        return 2;
    }

    AppSettings settings = DefaultSettings();
    SettingsWindow window;
    int result = 0;
    if (!window.Initialize(instance, &settings, nullptr, true))
    {
        result = 3;
    }
    else
    {
        window.SetDark(options.darkScreenshots);
        for (int page = 0; page < SettingsWindow::PageCount(); ++page)
        {
            const std::wstring name = app::Format(
                L"%02d-%s%s.png",
                page + 1,
                SettingsWindow::PageKey(page).c_str(),
                options.darkScreenshots ? L"-dark" : L"");
            const std::wstring path = options.screenshotDirectory + L"\\" + name;
            window.RenderPageForScreenshot(page, path);
        }
    }
    window.Shutdown();
    Gdiplus::GdiplusShutdown(token);
    return result;
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    const CommandLineOptions options = ParseOptions();
    if (!options.screenshotDirectory.empty())
        return RunScreenshotMode(instance, options);

    HANDLE mutex = CreateMutexW(nullptr, FALSE, app::kMutexName);
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        HWND existing = nullptr;
        for (int attempt = 0; attempt < 20 && !existing; ++attempt)
        {
            existing = FindWindowW(app::kMainClass, nullptr);
            if (!existing)
                Sleep(50);
        }
        if (existing)
            PostMessageW(existing, app::kMsgShowSettings, 0, 0);
        else
            MessageBoxW(nullptr, L"ZaYuCursorHalo 已在运行。", app::kAppName, MB_OK | MB_ICONINFORMATION);
        CloseHandle(mutex);
        return 0;
    }

    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    App app;
    const int result = app.Run(instance, options.openSettings, options.openTrayPanel, options.quiet);
    if (SUCCEEDED(com))
        CoUninitialize();
    if (mutex)
        CloseHandle(mutex);
    return result;
}
