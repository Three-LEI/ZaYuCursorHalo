#pragma once

#include <windows.h>
#include <mmsystem.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace app
{
namespace sound
{
struct WavView
{
    WAVEFORMATEX format = {};
    const uint8_t* data = nullptr;
    DWORD dataSize = 0;
};

bool ParseWav(const std::vector<uint8_t>& bytes, WavView& view);
uint64_t WavDurationMs(const WavView& view);

// Validates source as a click sound (PCM WAV or MP3, <= 15 seconds) and writes
// a canonical PCM WAV to destination. If source already equals destination and
// is a valid WAV, the file is validated in place.
bool ImportClickSound(const std::wstring& source, const std::wstring& destination, std::wstring& error);
} // namespace sound

class SoundPlayer
{
public:
    SoundPlayer() = default;
    ~SoundPlayer();

    SoundPlayer(const SoundPlayer&) = delete;
    SoundPlayer& operator=(const SoundPlayer&) = delete;

    bool Start(HINSTANCE instance);
    void Stop();
    void PlayResource(UINT resourceId, int volumePercent);
    void PlayFile(const std::wstring& path, int volumePercent);

private:
    struct Job
    {
        bool resource = true;
        UINT resourceId = 0;
        std::wstring path;
        int volume = 100;
    };

    void Run();
    bool PlayJob(const Job& job);
    void PlayFallback(const Job& job);
    std::vector<uint8_t> ReadJobBytes(const Job& job) const;

    HINSTANCE instance_ = nullptr;
    std::thread thread_;
    HANDLE stopEvent_ = nullptr;
    HANDLE wakeEvent_ = nullptr;
    HANDLE readyEvent_ = nullptr;
    std::atomic<bool> running_{false};
    std::mutex mutex_;
    std::deque<Job> jobs_;
};
} // namespace app
