#include "AudioOutput.hpp"

#include "Logger.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <mmsystem.h>
#elif defined(GBA_AUDIO_ALSA)
#include <alsa/asoundlib.h>
#endif

namespace gba
{
struct AudioOutput::Impl
{
#if defined(_WIN32)
    struct Buffer
    {
        std::array<std::int16_t, 1536U> samples{};
        WAVEHDR header{};
        bool queued{false};
        bool prepared{false};
    };

    HWAVEOUT device{nullptr};
    std::array<Buffer, 4U> buffers{};
    std::size_t nextBuffer{0U};

    Impl()
    {
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 2U;
        format.nSamplesPerSec = 44100U;
        format.wBitsPerSample = 16U;
        format.nBlockAlign = static_cast<WORD>(format.nChannels * format.wBitsPerSample / 8U);
        format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
        if (waveOutOpen(&device, WAVE_MAPPER, &format, 0U, 0U, CALLBACK_NULL) != MMSYSERR_NOERROR)
        {
            device = nullptr;
            GBA_LOG_WARNING("Could not open the Windows audio output device");
            return;
        }
        for (auto& buffer : buffers)
        {
            buffer.header.lpData = reinterpret_cast<LPSTR>(buffer.samples.data());
            buffer.header.dwBufferLength = static_cast<DWORD>(sizeof(buffer.samples));
            if (waveOutPrepareHeader(device, &buffer.header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
            {
                GBA_LOG_WARNING("Could not prepare a Windows audio buffer");
                Reset();
                return;
            }
            buffer.prepared = true;
        }
    }

    void Reset()
    {
        if (device == nullptr)
        {
            return;
        }
        waveOutReset(device);
        for (auto& buffer : buffers)
        {
            if (buffer.prepared)
            {
                waveOutUnprepareHeader(device, &buffer.header, sizeof(WAVEHDR));
                buffer.prepared = false;
            }
        }
        waveOutClose(device);
        device = nullptr;
    }

    ~Impl()
    {
        Reset();
    }
#elif defined(GBA_AUDIO_ALSA)
    snd_pcm_t* device{nullptr};

    Impl()
    {
        if (snd_pcm_open(&device, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0 ||
            snd_pcm_set_params(device, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, 2U,
                               44100U, 1, 40000U) < 0)
        {
            if (device != nullptr)
            {
                snd_pcm_close(device);
                device = nullptr;
            }
            GBA_LOG_WARNING("Could not open the ALSA audio output device");
        }
    }

    ~Impl()
    {
        if (device != nullptr)
        {
            snd_pcm_drain(device);
            snd_pcm_close(device);
        }
    }
#else
    Impl()
    {
        GBA_LOG_WARNING("This build has no supported host audio backend");
    }
#endif
};

AudioOutput::AudioOutput() : impl_(memory::MakeUnique<Impl>()) {}

AudioOutput::~AudioOutput() = default;

void AudioOutput::Submit(std::span<const std::int16_t> interleavedStereoSamples)
{
    if (interleavedStereoSamples.empty())
    {
        return;
    }
#if defined(_WIN32)
    if (impl_->device == nullptr)
    {
        return;
    }
    for (std::size_t attempt = 0U; attempt < impl_->buffers.size(); ++attempt)
    {
        auto& buffer = impl_->buffers[impl_->nextBuffer];
        impl_->nextBuffer = (impl_->nextBuffer + 1U) % impl_->buffers.size();
        if (buffer.queued && (buffer.header.dwFlags & WHDR_DONE) == 0U)
        {
            continue;
        }
        const auto sampleCount = std::min(interleavedStereoSamples.size(), buffer.samples.size());
        std::copy_n(interleavedStereoSamples.begin(), sampleCount, buffer.samples.begin());
        buffer.header.dwBufferLength = static_cast<DWORD>(sampleCount * sizeof(std::int16_t));
        if (waveOutWrite(impl_->device, &buffer.header, sizeof(WAVEHDR)) == MMSYSERR_NOERROR)
        {
            buffer.queued = true;
        }
        return;
    }
#elif defined(GBA_AUDIO_ALSA)
    if (impl_->device == nullptr)
    {
        return;
    }
    const auto frameCount = static_cast<snd_pcm_uframes_t>(interleavedStereoSamples.size() / 2U);
    auto written = snd_pcm_writei(impl_->device, interleavedStereoSamples.data(), frameCount);
    if (written < 0)
    {
        written = snd_pcm_recover(impl_->device, static_cast<int>(written), 1);
        if (written >= 0)
        {
            [[maybe_unused]] const snd_pcm_sframes_t queued =
                snd_pcm_writei(impl_->device, interleavedStereoSamples.data(), frameCount);
        }
    }
#else
    static_cast<void>(interleavedStereoSamples);
#endif
}
} // namespace gba
