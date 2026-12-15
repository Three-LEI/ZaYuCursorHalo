#include "core/sound.h"

#include "core/base.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#define MINIMP3_IMPLEMENTATION
#pragma warning(push)
#pragma warning(disable : 4244 4267 4456 4457 4459 4706)
#include "minimp3_ex.h"
#pragma warning(pop)

namespace app
{
namespace sound
{
namespace
{
constexpr uint64_t kMaxClickDurationMs = 15000;
constexpr size_t kMaxSoundFileBytes = 32 * 1024 * 1024;

uint32_t ReadLE32(const uint8_t* data)
{
    return static_cast<uint32_t>(data[0]) |
        (static_cast<uint32_t>(data[1]) << 8) |
        (static_cast<uint32_t>(data[2]) << 16) |
        (static_cast<uint32_t>(data[3]) << 24);
}

void WriteLE16(uint8_t*& cursor, unsigned value)
{
    *cursor++ = static_cast<uint8_t>(value & 0xFF);
    *cursor++ = static_cast<uint8_t>((value >> 8) & 0xFF);
}

void WriteLE32(uint8_t*& cursor, unsigned value)
{
    *cursor++ = static_cast<uint8_t>(value & 0xFF);
    *cursor++ = static_cast<uint8_t>((value >> 8) & 0xFF);
    *cursor++ = static_cast<uint8_t>((value >> 16) & 0xFF);
    *cursor++ = static_cast<uint8_t>((value >> 24) & 0xFF);
}

bool WritePcmWav(
    const std::wstring& path,
    const mp3d_sample_t* samples,
    size_t sampleCount,
    int channels,
    int sampleRate)
{
    const size_t dataBytes = sampleCount * sizeof(mp3d_sample_t);
    if (sampleCount == 0 || dataBytes > 0xFFFFFFFFull - 44)
        return false;

    uint8_t header[44] = {};
    uint8_t* cursor = header;
    std::memcpy(cursor, "RIFF", 4);
    cursor += 4;
    WriteLE32(cursor, static_cast<unsigned>(36 + dataBytes));
    std::memcpy(cursor, "WAVEfmt ", 8);
    cursor += 8;
    WriteLE32(cursor, 16);
    WriteLE16(cursor, 1);
    WriteLE16(cursor, static_cast<unsigned>(channels));
    WriteLE32(cursor, static_cast<unsigned>(sampleRate));
    WriteLE32(cursor, static_cast<unsigned>(sampleRate * channels * sizeof(mp3d_sample_t)));
    WriteLE16(cursor, static_cast<unsigned>(channels * sizeof(mp3d_sample_t)));
    WriteLE16(cursor, 16);
    std::memcpy(cursor, "data", 4);
    cursor += 4;
    WriteLE32(cursor, static_cast<unsigned>(dataBytes));

    std::vector<uint8_t> bytes(header, header + sizeof(header));
    const uint8_t* sampleBytes = reinterpret_cast<const uint8_t*>(samples);
    bytes.insert(bytes.end(), sampleBytes, sampleBytes + dataBytes);
    return WriteFileBytesAtomic(path, bytes.data(), bytes.size());
}

bool ValidateWavView(const WavView& view, std::wstring& error)
{
    if (view.format.wFormatTag != WAVE_FORMAT_PCM)
    {
        error = L"仅支持 PCM 编码的 WAV 文件。";
        return false;
    }
    if (view.format.nChannels != 1 && view.format.nChannels != 2)
    {
        error = L"仅支持单声道或双声道的 WAV 文件。";
        return false;
    }
    if (view.format.wBitsPerSample != 8 && view.format.wBitsPerSample != 16)
    {
        error = L"仅支持 8 位或 16 位 PCM WAV 文件。";
        return false;
    }
    if (view.format.nBlockAlign == 0 || view.format.nSamplesPerSec == 0 || view.format.nAvgBytesPerSec == 0)
    {
        error = L"WAV 文件格式信息不完整。";
        return false;
    }
    if (WavDurationMs(view) > kMaxClickDurationMs)
    {
        error = L"点击音效请控制在 15 秒以内。";
        return false;
    }
    return true;
}
} // namespace

bool ParseWav(const std::vector<uint8_t>& bytes, WavView& view)
{
    view = WavView();
    if (bytes.size() < 12 ||
        std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0)
    {
        return false;
    }

    const uint8_t* cursor = bytes.data() + 12;
    const uint8_t* end = bytes.data() + bytes.size();
    bool hasFormat = false;
    while (cursor + 8 <= end)
    {
        const uint32_t chunkSize = ReadLE32(cursor + 4);
        const uint8_t* body = cursor + 8;
        if (body + chunkSize > end)
            return false;
        if (std::memcmp(cursor, "fmt ", 4) == 0 && chunkSize >= 16)
        {
            const size_t copySize = (std::min)(sizeof(WAVEFORMATEX), static_cast<size_t>(chunkSize));
            std::memcpy(&view.format, body, copySize);
            if (copySize < sizeof(WAVEFORMATEX))
                view.format.cbSize = 0;
            hasFormat = true;
        }
        else if (std::memcmp(cursor, "data", 4) == 0)
        {
            view.data = body;
            view.dataSize = chunkSize;
        }
        cursor = body + chunkSize + (chunkSize & 1u);
    }
    if (!hasFormat || !view.data || view.dataSize == 0)
        return false;
    return true;
}

uint64_t WavDurationMs(const WavView& view)
{
    if (!view.format.nAvgBytesPerSec)
        return 0;
    return static_cast<uint64_t>(view.dataSize) * 1000 / view.format.nAvgBytesPerSec;
}

bool ImportClickSound(const std::wstring& source, const std::wstring& destination, std::wstring& error)
{
    error.clear();
    std::vector<uint8_t> bytes;
    if (!ReadFileBytes(source, bytes, kMaxSoundFileBytes) || bytes.empty())
    {
        error = L"无法读取该音频文件，或文件超过 32 MB。";
        return false;
    }

    WavView view;
    const bool isWav = ParseWav(bytes, view);
    if (isWav)
    {
        if (!ValidateWavView(view, error))
            return false;
        if (_wcsicmp(source.c_str(), destination.c_str()) == 0)
            return true;
        if (!EnsureParentDirectoryExists(destination) ||
            !WriteFileBytesAtomic(destination, bytes.data(), bytes.size()))
        {
            error = L"无法写入音效文件，请检查配置目录权限。";
            return false;
        }
        return true;
    }

    mp3dec_t decoder = {};
    mp3dec_file_info_t info = {};
    if (mp3dec_load_w(&decoder, source.c_str(), &info, nullptr, nullptr) != 0 ||
        !info.buffer || info.samples == 0 || info.hz <= 0 ||
        (info.channels != 1 && info.channels != 2))
    {
        if (info.buffer)
            free(info.buffer);
        error = L"无法解码该文件。请选择 8/16 位 PCM WAV 或有效的 MP3 文件。";
        return false;
    }

    const double seconds = static_cast<double>(info.samples) /
        (static_cast<double>(info.hz) * static_cast<double>(info.channels));
    if (seconds * 1000.0 > static_cast<double>(kMaxClickDurationMs))
    {
        free(info.buffer);
        error = L"点击音效请控制在 15 秒以内。";
        return false;
    }

    if (!EnsureParentDirectoryExists(destination) ||
        !WritePcmWav(destination, info.buffer, info.samples, info.channels, info.hz))
    {
        free(info.buffer);
        error = L"无法写入转换后的 WAV 文件，请检查配置目录权限。";
        return false;
    }
    free(info.buffer);
    return true;
}
} // namespace sound

SoundPlayer::~SoundPlayer()
{
    Stop();
}

bool SoundPlayer::Start(HINSTANCE instance)
{
    Stop();
    instance_ = instance;
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    wakeEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    readyEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stopEvent_ || !wakeEvent_ || !readyEvent_)
    {
        Stop();
        return false;
    }
    running_.store(true);
    try
    {
        thread_ = std::thread(&SoundPlayer::Run, this);
    }
    catch (...)
    {
        Stop();
        return false;
    }
    const DWORD wait = WaitForSingleObject(readyEvent_, 2000);
    if (wait != WAIT_OBJECT_0)
    {
        Stop();
        return false;
    }
    return true;
}

void SoundPlayer::Stop()
{
    running_.store(false);
    if (stopEvent_)
        SetEvent(stopEvent_);
    if (wakeEvent_)
        SetEvent(wakeEvent_);
    if (thread_.joinable())
        thread_.join();
    if (readyEvent_)
    {
        CloseHandle(readyEvent_);
        readyEvent_ = nullptr;
    }
    if (wakeEvent_)
    {
        CloseHandle(wakeEvent_);
        wakeEvent_ = nullptr;
    }
    if (stopEvent_)
    {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    jobs_.clear();
}

void SoundPlayer::PlayResource(UINT resourceId, int volumePercent)
{
    if (!running_.load() || volumePercent <= 0)
        return;
    Job job;
    job.resource = true;
    job.resourceId = resourceId;
    job.volume = (std::max)(0, (std::min)(100, volumePercent));
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (jobs_.size() >= 4)
            jobs_.pop_front();
        jobs_.push_back(std::move(job));
    }
    SetEvent(wakeEvent_);
}

void SoundPlayer::PlayFile(const std::wstring& path, int volumePercent)
{
    if (!running_.load() || volumePercent <= 0 || path.empty())
        return;
    Job job;
    job.resource = false;
    job.path = path;
    job.volume = (std::max)(0, (std::min)(100, volumePercent));
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (jobs_.size() >= 4)
            jobs_.pop_front();
        jobs_.push_back(std::move(job));
    }
    SetEvent(wakeEvent_);
}

std::vector<uint8_t> SoundPlayer::ReadJobBytes(const Job& job) const
{
    std::vector<uint8_t> bytes;
    if (job.resource)
    {
        HRSRC resource = FindResourceW(instance_, MAKEINTRESOURCEW(job.resourceId), L"WAVE");
        if (!resource)
            return bytes;
        HGLOBAL loaded = LoadResource(instance_, resource);
        const DWORD size = SizeofResource(instance_, resource);
        const void* data = loaded ? LockResource(loaded) : nullptr;
        if (!data || size == 0)
            return bytes;
        const uint8_t* first = static_cast<const uint8_t*>(data);
        bytes.assign(first, first + size);
    }
    else
    {
        ReadFileBytes(job.path, bytes, sound::kMaxSoundFileBytes);
    }
    return bytes;
}

void SoundPlayer::PlayFallback(const Job& job)
{
    if (job.resource)
    {
        PlaySoundW(MAKEINTRESOURCEW(job.resourceId), instance_, SND_RESOURCE | SND_ASYNC | SND_NODEFAULT);
    }
    else
    {
        PlaySoundW(job.path.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
    }
}

bool SoundPlayer::PlayJob(const Job& job)
{
    const int volume = (std::max)(0, (std::min)(100, job.volume));
    if (volume <= 0)
        return true;

    std::vector<uint8_t> bytes = ReadJobBytes(job);
    sound::WavView view;
    if (!sound::ParseWav(bytes, view) || view.format.wFormatTag != WAVE_FORMAT_PCM ||
        (view.format.nChannels != 1 && view.format.nChannels != 2) ||
        (view.format.wBitsPerSample != 8 && view.format.wBitsPerSample != 16) ||
        view.format.nBlockAlign == 0 || view.format.nSamplesPerSec == 0)
    {
        PlayFallback(job);
        return false;
    }

    std::vector<uint8_t> pcm(view.data, view.data + view.dataSize);
    if (view.format.wBitsPerSample == 16)
    {
        const size_t count = pcm.size() / sizeof(short);
        short* samples = reinterpret_cast<short*>(pcm.data());
        for (size_t i = 0; i < count; ++i)
            samples[i] = static_cast<short>((std::max)(-32768, (std::min)(32767, static_cast<int>(samples[i]) * volume / 100)));
    }
    else
    {
        for (uint8_t& sample : pcm)
            sample = static_cast<uint8_t>((std::max)(0, (std::min)(255, 128 + (static_cast<int>(sample) - 128) * volume / 100)));
    }

    const double durationMs = static_cast<double>(pcm.size()) / static_cast<double>(view.format.nAvgBytesPerSec) * 1000.0;
    if (durationMs < 150.0 && view.format.nBlockAlign > 0 && view.format.nSamplesPerSec > 0)
    {
        const size_t padFrames = static_cast<size_t>(view.format.nSamplesPerSec) * 60 / 1000;
        const size_t padBytes = padFrames * view.format.nBlockAlign;
        std::vector<uint8_t> padded(pcm.size() + padBytes * 2, view.format.wBitsPerSample == 8 ? 0x80 : 0x00);
        std::memcpy(padded.data() + padBytes, pcm.data(), pcm.size());
        pcm.swap(padded);
    }

    WAVEFORMATEX format = view.format;
    format.cbSize = 0;
    HWAVEOUT output = nullptr;
    MMRESULT opened = MMSYSERR_ERROR;
    for (int attempt = 0; attempt < 3 && running_.load(); ++attempt)
    {
        opened = waveOutOpen(&output, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL);
        if (opened == MMSYSERR_NOERROR)
            break;
        WaitForSingleObject(stopEvent_, 3);
    }
    if (opened != MMSYSERR_NOERROR)
    {
        PlayFallback(job);
        return false;
    }

    bool queued = false;
    WAVEHDR header = {};
    header.lpData = reinterpret_cast<LPSTR>(pcm.data());
    header.dwBufferLength = static_cast<DWORD>(pcm.size());
    if (waveOutPrepareHeader(output, &header, sizeof(header)) == MMSYSERR_NOERROR)
    {
        if (waveOutWrite(output, &header, sizeof(header)) == MMSYSERR_NOERROR)
        {
            queued = true;
            for (int i = 0; i < 6000 && running_.load(); ++i)
            {
                if ((header.dwFlags & WHDR_DONE) != 0)
                    break;
                if (WaitForSingleObject(stopEvent_, 5) == WAIT_OBJECT_0)
                    break;
            }
            if ((header.dwFlags & WHDR_DONE) == 0)
                waveOutReset(output);
        }
        waveOutUnprepareHeader(output, &header, sizeof(header));
    }
    waveOutClose(output);
    if (!queued && running_.load())
        PlayFallback(job);
    return queued;
}

void SoundPlayer::Run()
{
    if (readyEvent_)
        SetEvent(readyEvent_);
    HANDLE events[2] = {stopEvent_, wakeEvent_};
    while (running_.load())
    {
        const DWORD wait = WaitForMultipleObjects(2, events, FALSE, INFINITE);
        if (wait == WAIT_OBJECT_0 || wait == WAIT_FAILED)
            break;
        for (;;)
        {
            if (!running_.load())
                break;
            Job job;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (jobs_.empty())
                    break;
                job = std::move(jobs_.front());
                jobs_.pop_front();
            }
            PlayJob(job);
        }
    }
    running_.store(false);
}
} // namespace app
