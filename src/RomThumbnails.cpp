#include "RomThumbnails.hpp"

#include "EmulatorCore.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>

namespace gba
{
namespace
{
// Bump when the capture rules or the emulator's picture change, so old cached images are
// regenerated. Version 4 follows the renderer gaining windows, color effects, and mosaic.
constexpr std::string_view thumbnailCacheVersion = "thumbnail-v4";

[[nodiscard]] std::uint64_t Fnv1a(std::string_view value, std::uint64_t hash)
{
    for (const char character : value)
    {
        hash ^= static_cast<std::uint8_t>(character);
        hash *= 1099511628211ULL;
    }
    return hash;
}

[[nodiscard]] bool ReadPpmField(std::istream& input, int& value)
{
    input >> std::ws;
    while (input.peek() == '#')
    {
        memory::String comment;
        std::getline(input, comment);
        input >> std::ws;
    }
    return static_cast<bool>(input >> value);
}
} // namespace

float ScoreThumbnailFrame(std::span<const std::uint32_t> pixels)
{
    if (pixels.empty())
    {
        return 0.0F;
    }
    // Quantize to 4 bits per channel and sample every other pixel; that is plenty to tell a
    // title screen from a blank or single-color one.
    constexpr std::size_t bucketCount = 4096U;
    std::bitset<bucketCount> seen;
    std::array<std::uint16_t, bucketCount> counts{};
    double lumaSum = 0.0;
    double lumaSquareSum = 0.0;
    std::size_t samples = 0;
    std::uint16_t dominantCount = 0;
    for (std::size_t index = 0; index < pixels.size(); index += 2U)
    {
        const std::uint32_t pixel = pixels[index];
        const std::uint32_t red = (pixel >> 16U) & 0xFFU;
        const std::uint32_t green = (pixel >> 8U) & 0xFFU;
        const std::uint32_t blue = pixel & 0xFFU;
        const std::size_t bucket = ((red >> 4U) << 8U) | ((green >> 4U) << 4U) | (blue >> 4U);
        seen.set(bucket);
        if (counts[bucket] < 0xFFFFU)
        {
            ++counts[bucket];
        }
        dominantCount = std::max(dominantCount, counts[bucket]);
        const double luma = 0.299 * red + 0.587 * green + 0.114 * blue;
        lumaSum += luma;
        lumaSquareSum += luma * luma;
        ++samples;
    }
    const double count = static_cast<double>(samples);
    const double mean = lumaSum / count;
    const double variance = std::max(0.0, lumaSquareSum / count - mean * mean);
    const double distinctColors = static_cast<double>(seen.count());
    const double dominantShare = static_cast<double>(dominantCount) / count;
    const double score = std::log2(distinctColors) * 10.0 + std::sqrt(variance) * 0.5;
    // Publisher logos sit on one flat color; title screens and gameplay rarely do.
    const double coverage = 1.0 - dominantShare;
    return static_cast<float>(score * coverage * coverage);
}

std::uint32_t ThumbnailCaptureKeys(std::uint32_t frame, std::uint32_t firstButtonTapFrame)
{
    constexpr std::uint32_t tapPeriod = 75U;
    constexpr std::uint32_t tapLength = 4U;
    constexpr std::uint32_t buttonA = 1U << 0U;
    constexpr std::uint32_t buttonStart = 1U << 3U;
    if (firstButtonTapFrame == 0U || frame < firstButtonTapFrame)
    {
        return 0U;
    }
    const std::uint32_t elapsed = frame - firstButtonTapFrame;
    if (elapsed % tapPeriod >= tapLength)
    {
        return 0U;
    }
    return (elapsed / tapPeriod) % 2U == 0U ? buttonStart : buttonA;
}

std::optional<RomThumbnail> CaptureRomThumbnail(std::string_view romPath,
                                                const ThumbnailCaptureOptions& options,
                                                const std::function<bool()>& keepGoing)
{
    EmulatorCore emulator;
    if (!emulator.Load(romPath, {}, SaveMode::Discard))
    {
        return std::nullopt;
    }
    RomThumbnail best{emulator.Width(), emulator.Height(), {}};
    float bestScore = -1.0F;
    const std::uint32_t interval = std::max(1U, options.sampleInterval);
    std::uint32_t heldKeys = 0U;
    for (std::uint32_t frame = 1; frame <= options.frameCount; ++frame)
    {
        if (keepGoing && !keepGoing())
        {
            return std::nullopt;
        }
        const std::uint32_t keys = ThumbnailCaptureKeys(frame, options.firstButtonTapFrame);
        if (keys != heldKeys)
        {
            emulator.SetKeys(keys);
            heldKeys = keys;
        }
        emulator.RunFrame();
        if (frame < options.firstSampleFrame || (frame - options.firstSampleFrame) % interval != 0U)
        {
            continue;
        }
        const auto& pixels = emulator.Pixels();
        // Later frames get a small bonus: boot logos come first, title screens and play later.
        const float progress =
            static_cast<float>(frame) / static_cast<float>(std::max(1U, options.frameCount));
        const float score = ScoreThumbnailFrame(pixels) * (1.0F + 0.3F * progress);
        if (score >= bestScore)
        {
            bestScore = score;
            best.pixels.assign(pixels.begin(), pixels.end());
        }
    }
    if (best.pixels.empty())
    {
        const auto& pixels = emulator.Pixels();
        best.pixels.assign(pixels.begin(), pixels.end());
    }
    return best;
}

memory::String ThumbnailCachePath(std::string_view cacheDirectory, std::string_view romPath,
                                  std::uintmax_t fileSize, std::int64_t modifiedTime)
{
    std::array<char, 64> details{};
    const int detailLength = std::snprintf(details.data(), details.size(), "|%ju|%lld", fileSize,
                                           static_cast<long long>(modifiedTime));
    std::uint64_t hash = Fnv1a(thumbnailCacheVersion, 14695981039346656037ULL);
    hash = Fnv1a(romPath, hash);
    hash =
        Fnv1a(std::string_view(details.data(), static_cast<std::size_t>(std::max(0, detailLength))),
              hash);
    std::array<char, 32> fileName{};
    const int nameLength = std::snprintf(fileName.data(), fileName.size(), "%016llx.ppm",
                                         static_cast<unsigned long long>(hash));
    const auto path =
        std::filesystem::path(cacheDirectory) /
        std::string_view(fileName.data(), static_cast<std::size_t>(std::max(0, nameLength)));
    const auto nativePath = path.string();
    return {nativePath.begin(), nativePath.end()};
}

std::optional<RomThumbnail> LoadThumbnail(std::string_view path)
{
    std::ifstream file(std::filesystem::path(path), std::ios::binary);
    if (!file)
    {
        return std::nullopt;
    }
    memory::String magic;
    file >> magic;
    int width = 0;
    int height = 0;
    int maxValue = 0;
    if (magic != "P6" || !ReadPpmField(file, width) || !ReadPpmField(file, height) ||
        !ReadPpmField(file, maxValue) || width <= 0 || height <= 0 || width > 1024 ||
        height > 1024 || maxValue != 255)
    {
        return std::nullopt;
    }
    file.get();
    const auto pixelCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    memory::Vector<std::uint8_t> rgb(pixelCount * 3U);
    if (!file.read(reinterpret_cast<char*>(rgb.data()), static_cast<std::streamsize>(rgb.size())))
    {
        return std::nullopt;
    }
    RomThumbnail thumbnail{static_cast<unsigned>(width), static_cast<unsigned>(height), {}};
    thumbnail.pixels.resize(pixelCount);
    for (std::size_t index = 0; index < pixelCount; ++index)
    {
        thumbnail.pixels[index] = 0xFF000000U |
                                  (static_cast<std::uint32_t>(rgb[index * 3U]) << 16U) |
                                  (static_cast<std::uint32_t>(rgb[index * 3U + 1U]) << 8U) |
                                  static_cast<std::uint32_t>(rgb[index * 3U + 2U]);
    }
    return thumbnail;
}

bool SaveThumbnail(std::string_view path, const RomThumbnail& thumbnail)
{
    if (thumbnail.width == 0U || thumbnail.height == 0U ||
        thumbnail.pixels.size() != static_cast<std::size_t>(thumbnail.width) * thumbnail.height)
    {
        return false;
    }
    const std::filesystem::path filePath(path);
    std::error_code error;
    if (filePath.has_parent_path())
    {
        std::filesystem::create_directories(filePath.parent_path(), error);
        if (error)
        {
            return false;
        }
    }
    auto temporaryPath = filePath;
    temporaryPath += ".tmp";
    bool written = false;
    {
        std::ofstream file(temporaryPath, std::ios::binary | std::ios::trunc);
        if (file)
        {
            file << "P6\n" << thumbnail.width << ' ' << thumbnail.height << "\n255\n";
            memory::Vector<std::uint8_t> rgb(thumbnail.pixels.size() * 3U);
            for (std::size_t index = 0; index < thumbnail.pixels.size(); ++index)
            {
                const std::uint32_t pixel = thumbnail.pixels[index];
                rgb[index * 3U] = static_cast<std::uint8_t>((pixel >> 16U) & 0xFFU);
                rgb[index * 3U + 1U] = static_cast<std::uint8_t>((pixel >> 8U) & 0xFFU);
                rgb[index * 3U + 2U] = static_cast<std::uint8_t>(pixel & 0xFFU);
            }
            file.write(reinterpret_cast<const char*>(rgb.data()),
                       static_cast<std::streamsize>(rgb.size()));
            file.flush();
            written = file.good();
        }
    }
    if (written)
    {
        std::filesystem::rename(temporaryPath, filePath, error);
    }
    if (!written || error)
    {
        std::filesystem::remove(temporaryPath, error);
        return false;
    }
    return true;
}

ThumbnailLoader::ThumbnailLoader(unsigned workerCount, ThumbnailCaptureOptions options)
    : options_(options)
{
    workerCount = std::max(1U, workerCount);
    workers_.reserve(workerCount);
    for (unsigned index = 0; index < workerCount; ++index)
    {
        workers_.emplace_back([this](const std::stop_token& stopToken) { Work(stopToken); });
    }
}

ThumbnailLoader::~ThumbnailLoader()
{
    for (auto& worker : workers_)
    {
        worker.request_stop();
    }
    wake_.notify_all();
    workers_.clear();
}

void ThumbnailLoader::Reset()
{
    const std::lock_guard lock(mutex_);
    queue_.clear();
    results_.clear();
    ++generation_;
}

void ThumbnailLoader::Enqueue(ThumbnailJob job)
{
    {
        const std::lock_guard lock(mutex_);
        queue_.push_back(std::move(job));
    }
    wake_.notify_one();
}

void ThumbnailLoader::SetPaused(bool paused)
{
    {
        const std::lock_guard lock(mutex_);
        if (paused_ == paused)
        {
            return;
        }
        paused_ = paused;
    }
    wake_.notify_all();
}

memory::Vector<ThumbnailResult> ThumbnailLoader::TakeResults()
{
    memory::Vector<ThumbnailResult> results;
    const std::lock_guard lock(mutex_);
    results.swap(results_);
    return results;
}

std::size_t ThumbnailLoader::Pending() const
{
    const std::lock_guard lock(mutex_);
    return queue_.size() + running_;
}

bool ThumbnailLoader::WaitWhilePaused(const std::stop_token& stopToken)
{
    std::unique_lock lock(mutex_);
    return wake_.wait(lock, stopToken, [this] { return !paused_; });
}

void ThumbnailLoader::Work(const std::stop_token& stopToken)
{
    while (!stopToken.stop_requested())
    {
        ThumbnailJob job;
        std::uint64_t generation = 0;
        {
            std::unique_lock lock(mutex_);
            if (!wake_.wait(lock, stopToken, [this] { return !paused_ && !queue_.empty(); }))
            {
                return;
            }
            job = std::move(queue_.front());
            queue_.erase(queue_.begin());
            generation = generation_;
            ++running_;
        }

        std::optional<RomThumbnail> thumbnail;
        if (!job.cachePath.empty())
        {
            thumbnail = LoadThumbnail(job.cachePath);
        }
        bool abandoned = false;
        if (!thumbnail.has_value())
        {
            std::uint32_t framesSinceCheck = 0;
            thumbnail = CaptureRomThumbnail(job.romPath, options_,
                                            [&]
                                            {
                                                if (stopToken.stop_requested())
                                                {
                                                    return false;
                                                }
                                                // Checking the pause flag takes the lock, so only
                                                // do it every few frames.
                                                if (++framesSinceCheck < 15U)
                                                {
                                                    return true;
                                                }
                                                framesSinceCheck = 0;
                                                {
                                                    const std::lock_guard lock(mutex_);
                                                    if (generation != generation_)
                                                    {
                                                        return false;
                                                    }
                                                }
                                                return WaitWhilePaused(stopToken);
                                            });
            abandoned = !thumbnail.has_value() && stopToken.stop_requested();
            if (thumbnail.has_value() && !job.cachePath.empty())
            {
                [[maybe_unused]] const bool cached = SaveThumbnail(job.cachePath, *thumbnail);
            }
        }

        const std::lock_guard lock(mutex_);
        --running_;
        if (!abandoned && generation == generation_)
        {
            results_.push_back({job.index, std::move(thumbnail)});
        }
    }
}
} // namespace gba
