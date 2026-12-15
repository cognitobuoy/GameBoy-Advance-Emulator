#pragma once

#include "MemoryArena.hpp"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>
#include <thread>

namespace gba
{
// A captured screen in the emulator's 0xAARRGGBB pixel format.
struct RomThumbnail
{
    unsigned width{0};
    unsigned height{0};
    memory::Vector<std::uint32_t> pixels;
};

struct ThumbnailCaptureOptions
{
    std::uint32_t frameCount{900};
    std::uint32_t firstSampleFrame{30};
    std::uint32_t sampleInterval{15};
    // From this frame on, START and A are tapped now and then to get past logos, language
    // menus, and "press start" screens. Zero disables the taps.
    std::uint32_t firstButtonTapFrame{240};
};

// The keypad bits (GBA KEYINPUT order) held on a capture frame: START and A alternate in short
// taps every 75 frames once firstButtonTapFrame is reached.
[[nodiscard]] std::uint32_t ThumbnailCaptureKeys(std::uint32_t frame,
                                                 std::uint32_t firstButtonTapFrame);

// Rates how much a frame shows: distinct colors and brightness spread raise the score, and a
// screen dominated by one color, such as a blank or fading screen, scores near zero.
[[nodiscard]] float ScoreThumbnailFrame(std::span<const std::uint32_t> pixels);
// Runs a ROM without touching its save file and keeps its most detailed sampled frame, usually
// a title screen. keepGoing is polled between frames; returning false abandons the capture.
[[nodiscard]] std::optional<RomThumbnail>
CaptureRomThumbnail(std::string_view romPath, const ThumbnailCaptureOptions& options,
                    const std::function<bool()>& keepGoing = {});
// The cache file for a ROM; it changes whenever the ROM's path, size, or modification time does.
[[nodiscard]] memory::String ThumbnailCachePath(std::string_view cacheDirectory,
                                                std::string_view romPath, std::uintmax_t fileSize,
                                                std::int64_t modifiedTime);
[[nodiscard]] std::optional<RomThumbnail> LoadThumbnail(std::string_view path);
// Writes a binary PPM through a temporary file so readers never see a partial image.
[[nodiscard]] bool SaveThumbnail(std::string_view path, const RomThumbnail& thumbnail);

struct ThumbnailJob
{
    std::size_t index{0};
    memory::String romPath;
    memory::String cachePath;
};

struct ThumbnailResult
{
    std::size_t index{0};
    std::optional<RomThumbnail> thumbnail;
};

// Produces thumbnails on background threads: a cached image when one exists, otherwise a fresh
// capture that is then cached. Results are collected on the UI thread with TakeResults.
class ThumbnailLoader
{
  public:
    explicit ThumbnailLoader(unsigned workerCount, ThumbnailCaptureOptions options = {});
    ~ThumbnailLoader();
    ThumbnailLoader() = delete;
    ThumbnailLoader(const ThumbnailLoader&) = delete;
    ThumbnailLoader& operator=(const ThumbnailLoader&) = delete;

    // Drops queued jobs and ignores results of jobs already running, e.g. after a rescan.
    void Reset();
    void Enqueue(ThumbnailJob job);
    // Paused workers stop between frames, so a running game keeps the CPU to itself.
    void SetPaused(bool paused);
    [[nodiscard]] memory::Vector<ThumbnailResult> TakeResults();
    // Jobs queued or running.
    [[nodiscard]] std::size_t Pending() const;

  private:
    void Work(const std::stop_token& stopToken);
    [[nodiscard]] bool WaitWhilePaused(const std::stop_token& stopToken);

    ThumbnailCaptureOptions options_;
    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    memory::Vector<ThumbnailJob> queue_;
    memory::Vector<ThumbnailResult> results_;
    std::uint64_t generation_{0};
    std::size_t running_{0};
    bool paused_{false};
    // Declared last so the threads stop before the state they use is destroyed.
    memory::Vector<std::jthread> workers_;
};
} // namespace gba
