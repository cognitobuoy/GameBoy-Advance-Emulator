#include "EmulatorCore.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <fstream>
#include <string>

namespace gba
{
namespace
{
constexpr std::uint32_t cyclesPerFrame = 280896;
constexpr std::uint32_t flagNegative = 1U << 31U;
constexpr std::uint32_t flagZero = 1U << 30U;
constexpr std::uint32_t flagCarry = 1U << 29U;
constexpr std::uint32_t flagOverflow = 1U << 28U;

[[nodiscard]] bool IsThumb(std::uint32_t cpsr)
{
    return (cpsr & (1U << 5U)) != 0U;
}

[[nodiscard]] std::uint32_t ExpandColor(std::uint16_t color)
{
    const auto red = static_cast<std::uint32_t>(color & 31U);
    const auto green = static_cast<std::uint32_t>((color >> 5U) & 31U);
    const auto blue = static_cast<std::uint32_t>((color >> 10U) & 31U);
    return ((red << 3U | red >> 2U) << 16U) | ((green << 3U | green >> 2U) << 8U) |
           (blue << 3U | blue >> 2U) | 0xFF000000U;
}
} // namespace

bool EmulatorCore::Load(std::string_view path)
{
    std::ifstream file(std::string(path), std::ios::binary | std::ios::ate);
    if (!file)
    {
        return false;
    }
    const auto length = file.tellg();
    if (length < 0 || length > static_cast<std::streamoff>(32U * 1024U * 1024U))
    {
        return false;
    }
    rom_.resize(static_cast<std::size_t>(length));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(rom_.data()), length) || rom_.size() < 4U)
    {
        rom_.clear();
        return false;
    }
    ewram_.assign(256U * 1024U, 0);
    iwram_.assign(32U * 1024U, 0);
    vram_.assign(96U * 1024U, 0);
    palette_.assign(1024U, 0);
    oam_.assign(1024U, 0);
    io_.assign(1024U, 0);
    pixels_.assign(static_cast<std::size_t>(screenWidth) * screenHeight, 0xFF000000U);
    std::fill(std::begin(registers_), std::end(registers_), 0U);
    registers_[13] = 0x03007F00U;
    registers_[15] = 0x08000000U;
    cpsr_ = 0x1FU;
    displayControl_ = 0;
    keyInput_ = 0x03FF;
    loaded_ = true;
    return true;
}

std::uint8_t EmulatorCore::Read8(std::uint32_t address) const
{
    const auto region = address >> 24U;
    if (region == 2U)
    {
        return ewram_[(address - 0x02000000U) & 0x3FFFFU];
    }
    if (region == 3U)
    {
        return iwram_[(address - 0x03000000U) & 0x7FFFU];
    }
    if (region == 4U)
    {
        if (address >= 0x04000130U && address <= 0x04000131U)
        {
            return static_cast<std::uint8_t>(keyInput_ >> ((address & 1U) * 8U));
        }
        return io_[(address - 0x04000000U) & 0x3FFU];
    }
    if (region == 5U)
    {
        return palette_[(address - 0x05000000U) & 0x3FFU];
    }
    if (region == 6U)
    {
        return vram_[(address - 0x06000000U) % 0x18000U];
    }
    if (region == 7U)
    {
        return oam_[(address - 0x07000000U) & 0x3FFU];
    }
    if (region >= 8U && region <= 13U && !rom_.empty())
    {
        const auto offset = static_cast<std::size_t>(address & 0x01FFFFFFU) % rom_.size();
        return rom_[offset];
    }
    return 0;
}

std::uint16_t EmulatorCore::Read16(std::uint32_t address) const
{
    const auto alignedAddress = address & ~1U;
    return static_cast<std::uint16_t>(Read8(alignedAddress) |
                                      (static_cast<std::uint16_t>(Read8(alignedAddress + 1U)) <<
                                       8U));
}

std::uint32_t EmulatorCore::Read32(std::uint32_t address) const
{
    const auto alignedAddress = address & ~3U;
    return static_cast<std::uint32_t>(Read16(alignedAddress)) |
           (static_cast<std::uint32_t>(Read16(alignedAddress + 2U)) << 16U);
}

void EmulatorCore::Write8(std::uint32_t address, std::uint8_t value)
{
    const auto region = address >> 24U;
    if (region == 2U)
    {
        ewram_[(address - 0x02000000U) & 0x3FFFFU] = value;
    }
    else if (region == 3U)
    {
        iwram_[(address - 0x03000000U) & 0x7FFFU] = value;
    }
    else if (region == 4U && address < 0x04000400U)
    {
        io_[(address - 0x04000000U) & 0x3FFU] = value;
        if ((address & ~1U) == 0x04000000U)
        {
            auto current = displayControl_;
            const auto shift = static_cast<unsigned>((address & 1U) * 8U);
            current = static_cast<std::uint16_t>((current & ~(0xFFU << shift)) |
                                                 (static_cast<std::uint32_t>(value) << shift));
            displayControl_ = current;
        }
    }
    else if (region == 5U)
    {
        palette_[(address - 0x05000000U) & 0x3FFU] = value;
    }
    else if (region == 6U)
    {
        vram_[(address - 0x06000000U) % 0x18000U] = value;
    }
    else if (region == 7U)
    {
        oam_[(address - 0x07000000U) & 0x3FFU] = value;
    }
}

void EmulatorCore::Write16(std::uint32_t address, std::uint16_t value)
{
    Write8(address, static_cast<std::uint8_t>(value));
    Write8(address + 1U, static_cast<std::uint8_t>(value >> 8U));
}

void EmulatorCore::Write32(std::uint32_t address, std::uint32_t value)
{
    Write16(address, static_cast<std::uint16_t>(value));
    Write16(address + 2U, static_cast<std::uint16_t>(value >> 16U));
}

void EmulatorCore::StepArm()
{
    const auto address = registers_[15];
    const auto instruction = Read32(address);
    registers_[15] += 4U;
    const auto condition = instruction >> 28U;
    const bool n = (cpsr_ & flagNegative) != 0U;
    const bool z = (cpsr_ & flagZero) != 0U;
    const bool c = (cpsr_ & flagCarry) != 0U;
    const bool v = (cpsr_ & flagOverflow) != 0U;
    const std::array<bool, 16> conditions{z, !z, c, !c, n, !n, v, !v, c && !z,
                                          !c || z, n == v, n != v, !z && n == v,
                                          z || n != v, true, false};
    if (!conditions[condition])
    {
        return;
    }
    if ((instruction & 0x0FFFFFF0U) == 0x012FFF10U)
    {
        const auto target = registers_[instruction & 15U];
        cpsr_ = (cpsr_ & ~(1U << 5U)) | ((target & 1U) << 5U);
        registers_[15] = target & (IsThumb(cpsr_) ? ~1U : ~3U);
        return;
    }
    if ((instruction & 0x0E000000U) == 0x0A000000U)
    {
        const auto displacement = static_cast<std::int32_t>(instruction << 8U) >> 6U;
        if ((instruction & (1U << 24U)) != 0U)
        {
            registers_[14] = registers_[15] - 4U;
        }
        registers_[15] = static_cast<std::uint32_t>(static_cast<std::int32_t>(registers_[15]) +
                                                    displacement);
        return;
    }
    if ((instruction & 0x0C000000U) == 0x04000000U)
    {
        const auto rn = (instruction >> 16U) & 15U;
        const auto rd = (instruction >> 12U) & 15U;
        const bool registerOffset = (instruction & (1U << 25U)) != 0U;
        const auto offset = registerOffset ? registers_[instruction & 15U]
                                           : instruction & 0xFFFU;
        const auto base = registers_[rn];
        const bool up = (instruction & (1U << 23U)) != 0U;
        const auto adjusted = up ? base + offset : base - offset;
        const auto transferAddress = (instruction & (1U << 24U)) != 0U ? adjusted : base;
        const bool byte = (instruction & (1U << 22U)) != 0U;
        if ((instruction & (1U << 20U)) != 0U)
        {
            registers_[rd] = byte ? Read8(transferAddress) : Read32(transferAddress);
        }
        else if (byte)
        {
            Write8(transferAddress, static_cast<std::uint8_t>(registers_[rd]));
        }
        else
        {
            Write32(transferAddress, registers_[rd]);
        }
        if ((instruction & (1U << 21U)) != 0U || (instruction & (1U << 24U)) == 0U)
        {
            registers_[rn] = adjusted;
        }
        return;
    }
    if ((instruction & 0x0C000000U) != 0U)
    {
        return;
    }
    const auto opcode = (instruction >> 21U) & 15U;
    const auto rn = (instruction >> 16U) & 15U;
    const auto rd = (instruction >> 12U) & 15U;
    std::uint32_t operand = 0;
    if ((instruction & (1U << 25U)) != 0U)
    {
        const auto rotation = ((instruction >> 8U) & 15U) * 2U;
        operand = std::rotr(instruction & 0xFFU, static_cast<int>(rotation));
    }
    else
    {
        const auto rm = instruction & 15U;
        const auto shift = (instruction >> 7U) & 31U;
        operand = shift == 0U ? registers_[rm] : registers_[rm] << shift;
    }
    const auto left = registers_[rn];
    std::uint32_t result = 0;
    bool writeResult = true;
    bool setFlags = (instruction & (1U << 20U)) != 0U;
    switch (opcode)
    {
    case 0: result = left & operand; break;
    case 1: result = left ^ operand; break;
    case 2: result = left - operand; break;
    case 4: result = left + operand; break;
    case 8: result = left & operand; writeResult = false; setFlags = true; break;
    case 9: result = left ^ operand; writeResult = false; setFlags = true; break;
    case 10: result = left - operand; writeResult = false; setFlags = true; break;
    case 12: result = left | operand; break;
    case 13: result = operand; break;
    case 14: result = left & ~operand; break;
    case 15: result = ~operand; break;
    default: return;
    }
    if (writeResult)
    {
        registers_[rd] = result;
    }
    if (setFlags)
    {
        cpsr_ = (cpsr_ & 0x0FFFFFFFU) | (result & flagNegative) |
                (result == 0U ? flagZero : 0U);
    }
}

void EmulatorCore::StepThumb()
{
    const auto instruction = Read16(registers_[15]);
    registers_[15] += 2U;
    if ((instruction & 0xF800U) == 0xE000U)
    {
        const auto displacement = static_cast<std::int32_t>(instruction << 21U) >> 20U;
        registers_[15] = static_cast<std::uint32_t>(static_cast<std::int32_t>(registers_[15]) +
                                                    displacement);
        return;
    }
    if ((instruction & 0xF000U) == 0xD000U && (instruction & 0x0F00U) != 0x0F00U)
    {
        const auto condition = (instruction >> 8U) & 15U;
        const bool z = (cpsr_ & flagZero) != 0U;
        const bool c = (cpsr_ & flagCarry) != 0U;
        const bool n = (cpsr_ & flagNegative) != 0U;
        const bool v = (cpsr_ & flagOverflow) != 0U;
        const std::array<bool, 14> conditions{z, !z, c, !c, n, !n, v, !v, c && !z,
                                              !c || z, n == v, n != v, !z && n == v,
                                              z || n != v};
        if (condition < conditions.size() && conditions[condition])
        {
            const auto displacement = static_cast<std::int32_t>(static_cast<std::int8_t>(instruction & 0xFFU)) * 2;
            registers_[15] = static_cast<std::uint32_t>(static_cast<std::int32_t>(registers_[15]) + displacement);
        }
        return;
    }
    if ((instruction & 0xE000U) == 0x2000U)
    {
        const auto operation = (instruction >> 11U) & 3U;
        const auto rd = (instruction >> 8U) & 7U;
        const auto immediate = static_cast<std::uint32_t>(instruction & 0xFFU);
        const auto old = registers_[rd];
        std::uint32_t result = immediate;
        if (operation == 1U || operation == 3U)
        {
            result = old - immediate;
        }
        else if (operation == 2U)
        {
            result = old + immediate;
        }
        if (operation != 1U)
        {
            registers_[rd] = result;
        }
        cpsr_ = (cpsr_ & 0x0FFFFFFFU) | (result & flagNegative) |
                (result == 0U ? flagZero : 0U);
        return;
    }
    if ((instruction & 0xF000U) == 0x6000U)
    {
        const bool byte = (instruction & 0x1000U) != 0U;
        const bool load = (instruction & 0x0800U) != 0U;
        const auto offset = static_cast<std::uint32_t>((instruction >> 6U) & 31U) * (byte ? 1U : 4U);
        const auto rb = (instruction >> 3U) & 7U;
        const auto rd = instruction & 7U;
        const auto address = registers_[rb] + offset;
        if (load)
        {
            registers_[rd] = byte ? Read8(address) : Read32(address);
        }
        else if (byte)
        {
            Write8(address, static_cast<std::uint8_t>(registers_[rd]));
        }
        else
        {
            Write32(address, registers_[rd]);
        }
    }
}

void EmulatorCore::RunFrame()
{
    if (!loaded_)
    {
        return;
    }
    for (std::uint32_t cycle = 0; cycle < cyclesPerFrame; ++cycle)
    {
        if (IsThumb(cpsr_))
        {
            StepThumb();
        }
        else
        {
            StepArm();
        }
    }
    Render();
}

void EmulatorCore::Render()
{
    const auto mode = displayControl_ & 7U;
    if (mode == 3U)
    {
        for (std::size_t index = 0; index < pixels_.size(); ++index)
        {
            const auto byteOffset = index * 2U;
            const auto color = static_cast<std::uint16_t>(vram_[byteOffset] |
                                                          (static_cast<std::uint16_t>(vram_[byteOffset + 1U]) << 8U));
            pixels_[index] = ExpandColor(color);
        }
    }
    else if (mode == 4U)
    {
        const auto pageOffset = (displayControl_ & (1U << 4U)) != 0U ? 0xA000U : 0U;
        for (std::size_t index = 0; index < pixels_.size(); ++index)
        {
            const auto colorIndex = vram_[pageOffset + index];
            const auto paletteOffset = static_cast<std::size_t>(colorIndex) * 2U;
            const auto color = static_cast<std::uint16_t>(palette_[paletteOffset] |
                                                          (static_cast<std::uint16_t>(palette_[paletteOffset + 1U]) << 8U));
            pixels_[index] = ExpandColor(color);
        }
    }
    else if (mode == 5U)
    {
        const auto pageOffset = (displayControl_ & (1U << 4U)) != 0U ? 0xA000U : 0U;
        for (std::size_t index = 0; index < pixels_.size(); ++index)
        {
            const auto x = index % screenWidth;
            const auto y = index / screenWidth;
            if (x >= 160U || y >= 128U)
            {
                pixels_[index] = 0xFF000000U;
                continue;
            }
            const auto byteOffset = pageOffset + (y * 160U + x) * 2U;
            const auto color = static_cast<std::uint16_t>(vram_[byteOffset] |
                                                          (static_cast<std::uint16_t>(vram_[byteOffset + 1U]) << 8U));
            pixels_[index] = ExpandColor(color);
        }
    }
    else if (mode == 0U && (displayControl_ & (1U << 8U)) != 0U)
    {
        const auto backgroundControl = Read16(0x04000008U);
        const auto characterBase = static_cast<std::size_t>((backgroundControl >> 2U) & 3U) * 0x4000U;
        const auto screenBase = static_cast<std::size_t>((backgroundControl >> 8U) & 31U) * 0x800U;
        const auto size = (backgroundControl >> 14U) & 3U;
        const auto width = (size & 1U) != 0U ? 512U : 256U;
        const auto height = (size & 2U) != 0U ? 512U : 256U;
        const auto horizontalScroll = Read16(0x04000010U) & 0x1FFU;
        const auto verticalScroll = Read16(0x04000012U) & 0x1FFU;
        const bool eightBit = (backgroundControl & (1U << 7U)) != 0U;
        const auto blocksAcross = width / 256U;
        for (std::size_t y = 0; y < screenHeight; ++y)
        {
            for (std::size_t x = 0; x < screenWidth; ++x)
            {
                const auto worldX = (x + horizontalScroll) % width;
                const auto worldY = (y + verticalScroll) % height;
                const auto tileX = worldX / 8U;
                const auto tileY = worldY / 8U;
                const auto screenBlock = (tileY / 32U) * blocksAcross + tileX / 32U;
                const auto mapOffset = screenBase + screenBlock * 0x800U +
                                       ((tileY & 31U) * 32U + (tileX & 31U)) * 2U;
                const auto entry = static_cast<std::uint16_t>(vram_[mapOffset] |
                                   (static_cast<std::uint16_t>(vram_[mapOffset + 1U]) << 8U));
                auto pixelX = worldX & 7U;
                auto pixelY = worldY & 7U;
                if ((entry & (1U << 10U)) != 0U)
                {
                    pixelX = 7U - pixelX;
                }
                if ((entry & (1U << 11U)) != 0U)
                {
                    pixelY = 7U - pixelY;
                }
                const auto tileNumber = static_cast<std::size_t>(entry & 0x3FFU);
                std::uint8_t colorIndex = 0;
                if (eightBit)
                {
                    colorIndex = vram_[characterBase + tileNumber * 64U + pixelY * 8U + pixelX];
                }
                else
                {
                    const auto packed = vram_[characterBase + tileNumber * 32U + pixelY * 4U + pixelX / 2U];
                    const auto nibble = (pixelX & 1U) == 0U ? packed & 15U : packed >> 4U;
                    colorIndex = static_cast<std::uint8_t>(nibble + ((entry >> 8U) & 15U) * 16U);
                }
                const auto paletteOffset = static_cast<std::size_t>(colorIndex) * 2U;
                const auto color = static_cast<std::uint16_t>(palette_[paletteOffset] |
                                      (static_cast<std::uint16_t>(palette_[paletteOffset + 1U]) << 8U));
                pixels_[y * screenWidth + x] = ExpandColor(color);
            }
        }
    }
    else
    {
        std::fill(pixels_.begin(), pixels_.end(), 0xFF000000U);
    }
}

void EmulatorCore::SetKeys(std::uint32_t keys)
{
    keyInput_ = static_cast<std::uint16_t>(~keys) & 0x03FFU;
}

const memory::Vector<std::uint32_t>& EmulatorCore::Pixels() const
{
    return pixels_;
}

unsigned EmulatorCore::Width() const
{
    return screenWidth;
}

unsigned EmulatorCore::Height() const
{
    return screenHeight;
}
} // namespace gba
