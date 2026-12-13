#include "EmulatorCore.hpp"

#include <mgba/core/blip_buf.h>
#include <mgba/core/core.h>

#include <algorithm>
#include <array>
#include <string>

namespace gba
{
EmulatorCore::~EmulatorCore()
{
    if (core_ != nullptr)
    {
        mCoreConfigDeinit(&core_->config);
        core_->deinit(core_);
    }
}

bool EmulatorCore::Load(std::string_view path)
{
    if (core_ != nullptr)
    {
        mCoreConfigDeinit(&core_->config);
        core_->deinit(core_);
        core_ = nullptr;
    }

    const std::string nativePath(path);
    core_ = mCoreFind(nativePath.c_str());
    if (core_ == nullptr)
    {
        return false;
    }
    mCoreInitConfig(core_, "gameboy-advance-emulator");
    if (!core_->init(core_))
    {
        mCoreConfigDeinit(&core_->config);
        core_->deinit(core_);
        core_ = nullptr;
        return false;
    }
    core_->desiredVideoDimensions(core_, &width_, &height_);
    pixels_.resize(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_));
    core_->setVideoBuffer(core_, reinterpret_cast<color_t*>(pixels_.data()), width_);
    if (!mCoreLoadFile(core_, nativePath.c_str()))
    {
        mCoreConfigDeinit(&core_->config);
        core_->deinit(core_);
        core_ = nullptr;
        pixels_.clear();
        width_ = 0;
        height_ = 0;
        return false;
    }
    core_->reset(core_);
    return true;
}

void EmulatorCore::RunFrame()
{
    if (core_ != nullptr)
    {
        core_->runFrame(core_);
        std::array<short, 4096> discardedSamples{};
        for (int channel = 0; channel < 2; ++channel)
        {
            auto* audioChannel = core_->getAudioChannel(core_, channel);
            int availableSamples = blip_samples_avail(audioChannel);
            while (availableSamples > 0)
            {
                const int bufferCapacity = static_cast<int>(discardedSamples.size());
                const int samplesToRead =
                    availableSamples < bufferCapacity ? availableSamples : bufferCapacity;
                blip_read_samples(audioChannel, discardedSamples.data(), samplesToRead, 0);
                availableSamples -= samplesToRead;
            }
        }
    }
}

void EmulatorCore::SetKeys(std::uint32_t keys)
{
    if (core_ != nullptr)
    {
        core_->setKeys(core_, keys);
    }
}

const memory::Vector<std::uint32_t>& EmulatorCore::Pixels() const
{
    return pixels_;
}

unsigned EmulatorCore::Width() const
{
    return width_;
}

unsigned EmulatorCore::Height() const
{
    return height_;
}
} // namespace gba
