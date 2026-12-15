#include "AudioOutput.hpp"

#include "Logger.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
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
    // Each buffer holds about one emulated frame of 44.1 kHz stereo audio.
    struct Buffer
    {
        std::array<std::int16_t, 1536U> samples{};
        WAVEHDR header{};
        bool queued{false};
        bool prepared{false};
    };

    HWAVEOUT device{nullptr};
    std::array<Buffer, 8U> buffers{};
    std::size_t nextBuffer{0U};

    [[nodiscard]] bool BufferBusy(const Buffer& buffer) const
    {
        return buffer.queued && (buffer.header.dwFlags & WHDR_DONE) == 0U;
    }

    [[nodiscard]] std::size_t QueuedBufferCount() const
    {
        return static_cast<std::size_t>(std::count_if(buffers.begin(), buffers.end(),
                                                      [this](const Buffer& buffer)
                                                      { return BufferBusy(buffer); }));
    }

    // Queues up to one buffer of samples; returns how many samples were queued.
    [[nodiscard]] std::size_t QueueSamples(std::span<const std::int16_t> samples)
    {
        auto& buffer = buffers[nextBuffer];
        if (BufferBusy(buffer))
        {
            return 0U;
        }
        const auto sampleCount = std::min(samples.size(), buffer.samples.size()) & ~std::size_t{1U};
        if (sampleCount == 0U)
        {
            return 0U;
        }
        std::copy_n(samples.begin(), sampleCount, buffer.samples.begin());
        buffer.header.dwBufferLength = static_cast<DWORD>(sampleCount * sizeof(std::int16_t));
        const auto writeResult = waveOutWrite(device, &buffer.header, sizeof(WAVEHDR));
        if (writeResult != MMSYSERR_NOERROR)
        {
            GBA_LOG_WARNING("Could not submit a Windows audio buffer: %u",
                            static_cast<unsigned>(writeResult));
            return 0U;
        }
        buffer.queued = true;
        nextBuffer = (nextBuffer + 1U) % buffers.size();
        return sampleCount;
    }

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
        const auto resetResult = waveOutReset(device);
        if (resetResult != MMSYSERR_NOERROR)
        {
            GBA_LOG_WARNING("Could not reset the Windows audio output device: %u",
                            static_cast<unsigned>(resetResult));
            return;
        }
        for (auto& buffer : buffers)
        {
            if (buffer.prepared)
            {
                const auto unprepareResult =
                    waveOutUnprepareHeader(device, &buffer.header, sizeof(WAVEHDR));
                if (unprepareResult == MMSYSERR_NOERROR)
                {
                    buffer.prepared = false;
                }
                else
                {
                    GBA_LOG_WARNING("Could not release a Windows audio buffer: %u",
                                    static_cast<unsigned>(unprepareResult));
                }
            }
        }
        const auto closeResult = waveOutClose(device);
        if (closeResult == MMSYSERR_NOERROR)
        {
            device = nullptr;
        }
        else
        {
            GBA_LOG_WARNING("Could not close the Windows audio output device: %u",
                            static_cast<unsigned>(closeResult));
        }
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
            const auto drainResult = snd_pcm_drain(device);
            if (drainResult < 0)
            {
                GBA_LOG_WARNING("Could not drain the ALSA audio output device: %s",
                                snd_strerror(drainResult));
            }
            const auto closeResult = snd_pcm_close(device);
            if (closeResult < 0)
            {
                GBA_LOG_WARNING("Could not close the ALSA audio output device: %s",
                                snd_strerror(closeResult));
            }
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
    if (impl_->QueuedBufferCount() == 0U)
    {
        // Nothing is playing (start-up or an underrun): queue two frames of silence first so
        // small variations in frame timing do not starve the device again.
        constexpr std::array<std::int16_t, 1470U> silence{};
        for (int buffer = 0; buffer < 2; ++buffer)
        {
            [[maybe_unused]] const auto queuedSilence = impl_->QueueSamples(silence);
        }
    }
    // Spread the samples over as many free buffers as they need; if the device is full, the
    // rest is dropped rather than blocking the UI thread.
    while (!interleavedStereoSamples.empty())
    {
        const auto queued = impl_->QueueSamples(interleavedStereoSamples);
        if (queued == 0U)
        {
            return;
        }
        interleavedStereoSamples = interleavedStereoSamples.subspan(queued);
    }
#elif defined(GBA_AUDIO_ALSA)
    if (impl_->device == nullptr)
    {
        return;
    }
    const auto frameCount = static_cast<snd_pcm_uframes_t>(interleavedStereoSamples.size() / 2U);
    snd_pcm_uframes_t writtenFrames = 0U;
    while (writtenFrames < frameCount)
    {
        const auto* samples = interleavedStereoSamples.data() + writtenFrames * 2U;
        const auto written = snd_pcm_writei(impl_->device, samples, frameCount - writtenFrames);
        if (written > 0)
        {
            writtenFrames += static_cast<snd_pcm_uframes_t>(written);
            continue;
        }
        if (written == -EAGAIN)
        {
            const auto waitResult = snd_pcm_wait(impl_->device, -1);
            if (waitResult > 0)
            {
                continue;
            }
            if (waitResult == 0)
            {
                continue;
            }
            const auto recoveryResult = snd_pcm_recover(impl_->device, waitResult, 1);
            if (recoveryResult >= 0)
            {
                continue;
            }
            GBA_LOG_WARNING("Could not wait for the ALSA audio output device: %s",
                            snd_strerror(recoveryResult));
            return;
        }
        if (written == 0)
        {
            const auto waitResult = snd_pcm_wait(impl_->device, -1);
            if (waitResult >= 0)
            {
                continue;
            }
            const auto recoveryResult = snd_pcm_recover(impl_->device, waitResult, 1);
            if (recoveryResult >= 0)
            {
                continue;
            }
            GBA_LOG_WARNING("Could not wait for the ALSA audio output device: %s",
                            snd_strerror(recoveryResult));
            return;
        }
        const auto recoveryResult = snd_pcm_recover(impl_->device, static_cast<int>(written), 1);
        if (recoveryResult < 0)
        {
            GBA_LOG_WARNING("Could not recover the ALSA audio output device: %s",
                            snd_strerror(recoveryResult));
            return;
        }
    }
#else
    static_cast<void>(interleavedStereoSamples);
#endif
}

void AudioOutput::Stop()
{
#if defined(_WIN32)
    if (impl_->device != nullptr)
    {
        const auto resetResult = waveOutReset(impl_->device);
        if (resetResult == MMSYSERR_NOERROR)
        {
            for (auto& buffer : impl_->buffers)
            {
                buffer.queued = false;
            }
        }
        else
        {
            GBA_LOG_WARNING("Could not stop the Windows audio output device: %u",
                            static_cast<unsigned>(resetResult));
        }
    }
#elif defined(GBA_AUDIO_ALSA)
    if (impl_->device != nullptr)
    {
        const auto dropResult = snd_pcm_drop(impl_->device);
        if (dropResult < 0)
        {
            GBA_LOG_WARNING("Could not stop the ALSA audio output device: %s",
                            snd_strerror(dropResult));
        }
        const auto prepareResult = snd_pcm_prepare(impl_->device);
        if (prepareResult < 0)
        {
            GBA_LOG_WARNING("Could not prepare the ALSA audio output device: %s",
                            snd_strerror(prepareResult));
        }
    }
#endif
}
} // namespace gba
