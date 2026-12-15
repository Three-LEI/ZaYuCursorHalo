#include "core/base.h"

#include <shlobj.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwctype>

namespace app
{
uint64_t NowMs()
{
    return GetTickCount64();
}

int SystemDpi()
{
    // The process is system-DPI aware and a DPI change requires a restart.
    // Cache the value: the halo update path calls SystemScale() on every mouse
    // activity, and GetDC/GetDeviceCaps per update was measurable overhead.
    static const int dpi = []() {
        HDC dc = GetDC(nullptr);
        if (!dc)
            return 96;
        const int value = GetDeviceCaps(dc, LOGPIXELSX);
        ReleaseDC(nullptr, dc);
        return (value >= 72 && value <= 480) ? value : 96;
    }();
    return dpi;
}

float SystemScale()
{
    return static_cast<float>(SystemDpi()) / 96.0f;
}

std::wstring Format(const wchar_t* format, ...)
{
    wchar_t buffer[1024] = {};
    va_list args;
    va_start(args, format);
    _vsnwprintf_s(buffer, _countof(buffer), _TRUNCATE, format, args);
    va_end(args);
    return buffer;
}

std::wstring Trim(const std::wstring& value)
{
    size_t begin = 0;
    while (begin < value.size() && iswspace(value[begin]))
        ++begin;
    size_t end = value.size();
    while (end > begin && iswspace(value[end - 1]))
        --end;
    return value.substr(begin, end - begin);
}

std::wstring Lower(std::wstring value)
{
    for (wchar_t& ch : value)
        ch = static_cast<wchar_t>(towlower(ch));
    return value;
}

bool EqualsNoCase(const std::wstring& left, const std::wstring& right)
{
    return _wcsicmp(left.c_str(), right.c_str()) == 0;
}

std::wstring GetExecutablePath()
{
    std::wstring buffer(512, L'\0');
    for (;;)
    {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0)
            return std::wstring();
        if (length < buffer.size() - 1)
        {
            buffer.resize(length);
            return buffer;
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring GetRoamingAppData()
{
    wchar_t path[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA | CSIDL_FLAG_CREATE, nullptr, 0, path)) && path[0])
        return path;

    const DWORD length = GetEnvironmentVariableW(L"APPDATA", nullptr, 0);
    if (length > 1)
    {
        std::wstring value(length, L'\0');
        const DWORD written = GetEnvironmentVariableW(L"APPDATA", value.data(), length);
        value.resize(written);
        return value;
    }
    return L".";
}

std::wstring GetConfigDirectory()
{
    return GetRoamingAppData() + L"\\ZaYuCursorHalo";
}

std::wstring GetConfigPath()
{
    return GetConfigDirectory() + L"\\config.ini";
}

std::wstring GetLegacyConfigPath()
{
    return GetRoamingAppData() + L"\\CursorHalo\\config.ini";
}

std::wstring GetCustomClickSoundPath()
{
    return GetConfigDirectory() + L"\\click-custom.wav";
}

std::wstring GetParentDirectory(const std::wstring& path)
{
    const size_t pos = path.find_last_of(L"\\/");
    if (pos == std::wstring::npos)
        return L".";
    if (pos == 0)
        return path.substr(0, 1);
    return path.substr(0, pos);
}

std::wstring FileNameOf(const std::wstring& path)
{
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? path : path.substr(pos + 1);
}

bool EnsureDirectory(const std::wstring& path)
{
    if (path.empty())
        return false;
    if (CreateDirectoryW(path.c_str(), nullptr))
        return true;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

bool EnsureParentDirectoryExists(const std::wstring& filePath)
{
    const std::wstring parent = GetParentDirectory(filePath);
    if (parent.empty() || parent == L".")
        return true;
    if (EnsureDirectory(parent))
        return true;
    // Create nested directories one component at a time.
    std::wstring current;
    size_t start = 0;
    if (parent.size() >= 2 && parent[1] == L':')
    {
        current = parent.substr(0, 2);
        start = 2;
    }
    while (start <= parent.size())
    {
        size_t slash = parent.find_first_of(L"\\/", start);
        if (slash == std::wstring::npos)
            slash = parent.size();
        const std::wstring part = parent.substr(start, slash - start);
        if (!part.empty())
        {
            if (!current.empty() && current.back() != L'\\' && current.back() != L'/')
                current += L'\\';
            current += part;
            if (!EnsureDirectory(current))
                return false;
        }
        if (slash == parent.size())
            break;
        start = slash + 1;
    }
    const DWORD attributes = GetFileAttributesW(parent.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool FileExists(const std::wstring& path)
{
    if (path.empty())
        return false;
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::string WideToUtf8(const std::wstring& text)
{
    if (text.empty())
        return std::string();
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (length <= 0)
        return std::string();
    std::string result(static_cast<size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length, nullptr, nullptr);
    return result;
}

std::wstring Utf8ToWide(const std::string& text)
{
    if (text.empty())
        return std::wstring();
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0)
        return std::wstring();
    std::wstring result(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length);
    return result;
}

bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& bytes, size_t maxBytes)
{
    bytes.clear();
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || static_cast<uint64_t>(size.QuadPart) > maxBytes)
    {
        CloseHandle(file);
        return false;
    }
    bytes.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    const bool ok = ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr) != FALSE &&
        read == bytes.size();
    CloseHandle(file);
    if (!ok)
        bytes.clear();
    return ok;
}

bool WriteFileBytes(const std::wstring& path, const void* data, size_t size)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const bool ok = WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr) != FALSE &&
        written == size;
    const bool flushed = ok && FlushFileBuffers(file) != FALSE;
    CloseHandle(file);
    if (!ok || !flushed)
    {
        DeleteFileW(path.c_str());
        return false;
    }
    return true;
}

bool WriteFileBytesAtomic(const std::wstring& path, const void* data, size_t size)
{
    if (!EnsureParentDirectoryExists(path))
        return false;
    const std::wstring temporary = path + L".tmp";
    if (!WriteFileBytes(temporary, data, size))
        return false;
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DeleteFileW(temporary.c_str());
        return false;
    }
    return true;
}

std::wstring RgbToHex(unsigned rgb)
{
    return Format(L"%06X", rgb & 0xFFFFFFu);
}

unsigned HexToRgb(const std::wstring& text, unsigned fallback)
{
    const std::wstring trimmed = Trim(text);
    if (trimmed.empty())
        return fallback;
    if (trimmed.size() > 2 && trimmed[0] == L'0' && (trimmed[1] == L'x' || trimmed[1] == L'X'))
    {
        // Still accept 0xRRGGBB.
    }
    wchar_t* end = nullptr;
    const std::wstring value = (trimmed.size() > 2 && trimmed[0] == L'0' && (trimmed[1] == L'x' || trimmed[1] == L'X'))
        ? trimmed.substr(2)
        : trimmed;
    if (value.empty() || value.size() > 6)
        return fallback;
    const unsigned long parsed = wcstoul(value.c_str(), &end, 16);
    if (!end || *end != L'\0' || parsed > 0xFFFFFFul)
        return fallback;
    return static_cast<unsigned>(parsed);
}

std::wstring FormatDurationShort(uint64_t ms)
{
    const uint64_t seconds = ms / 1000;
    if (seconds < 60)
        return Format(L"%llu 秒", static_cast<unsigned long long>(seconds));
    return Format(L"%llu 分 %llu 秒",
        static_cast<unsigned long long>(seconds / 60),
        static_cast<unsigned long long>(seconds % 60));
}
} // namespace app
