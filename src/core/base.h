#pragma once

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace app
{
constexpr wchar_t kAppName[] = L"ZaYuCursorHalo";
constexpr wchar_t kAppVersion[] = L"1.0.0";
constexpr wchar_t kAppVersionFull[] = L"1.0.0.0";
constexpr wchar_t kCredit[] = L"three-lei \u00D7 DeepSeek";
constexpr wchar_t kRepositoryUrl[] = L"https://github.com/Three-LEI/ZaYuCursorHalo";
constexpr wchar_t kReleasesUrl[] = L"https://github.com/Three-LEI/ZaYuCursorHalo/releases";
constexpr wchar_t kBilibiliUrl[] = L"https://space.bilibili.com/353544977";

constexpr wchar_t kMainClass[] = L"ZaYuCursorHalo.Main";
constexpr wchar_t kMutexName[] = L"Local\\ZaYuCursorHalo.Singleton";

constexpr UINT kMsgTray = WM_APP + 1;
constexpr UINT kMsgKey = WM_APP + 2;
constexpr UINT kMsgMouseActivity = WM_APP + 3;
constexpr UINT kMsgMouseClick = WM_APP + 4;
constexpr UINT kMsgShowSettings = WM_APP + 5;
constexpr UINT kMsgFirstRun = WM_APP + 6;

constexpr UINT_PTR kTimerFrame = 1;
constexpr UINT_PTR kTimerPoll = 2;
constexpr UINT_PTR kTimerSave = 3;
constexpr UINT_PTR kTimerTopmost = 4;

constexpr UINT kFrameIntervalMs = 16;
constexpr UINT kPollIntervalMs = 32;
constexpr UINT kPollIntervalFastMs = 6;
constexpr UINT kTopmostIntervalMs = 100;

struct Rgba
{
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;
};

inline Rgba Rgb(unsigned rgb, uint8_t alpha = 255)
{
    return Rgba{
        static_cast<uint8_t>((rgb >> 16) & 0xFF),
        static_cast<uint8_t>((rgb >> 8) & 0xFF),
        static_cast<uint8_t>(rgb & 0xFF),
        alpha};
}

inline Rgba WithAlpha(Rgba color, uint8_t alpha)
{
    color.a = alpha;
    return color;
}

inline Rgba Mix(Rgba a, Rgba b, float t)
{
    const auto mixChannel = [t](uint8_t x, uint8_t y) {
        const float value = static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t;
        return static_cast<uint8_t>((std::max)(0.0f, (std::min)(255.0f, value)));
    };
    return Rgba{
        mixChannel(a.r, b.r),
        mixChannel(a.g, b.g),
        mixChannel(a.b, b.b),
        mixChannel(a.a, b.a)};
}

uint64_t NowMs();
int SystemDpi();
float SystemScale();

std::wstring Format(const wchar_t* format, ...);
std::wstring Trim(const std::wstring& value);
std::wstring Lower(std::wstring value);
bool EqualsNoCase(const std::wstring& left, const std::wstring& right);

std::wstring GetExecutablePath();
std::wstring GetRoamingAppData();
std::wstring GetConfigDirectory();
std::wstring GetConfigPath();
std::wstring GetLegacyConfigPath();
std::wstring GetCustomClickSoundPath();
std::wstring GetParentDirectory(const std::wstring& path);
std::wstring FileNameOf(const std::wstring& path);
bool EnsureDirectory(const std::wstring& path);
bool EnsureParentDirectoryExists(const std::wstring& filePath);
bool FileExists(const std::wstring& path);

std::string WideToUtf8(const std::wstring& text);
std::wstring Utf8ToWide(const std::string& text);
bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& bytes, size_t maxBytes);
bool WriteFileBytes(const std::wstring& path, const void* data, size_t size);
bool WriteFileBytesAtomic(const std::wstring& path, const void* data, size_t size);

std::wstring RgbToHex(unsigned rgb);
unsigned HexToRgb(const std::wstring& text, unsigned fallback);

std::wstring FormatDurationShort(uint64_t ms);
} // namespace app
