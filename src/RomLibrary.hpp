#pragma once

#include "MemoryArena.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace gba
{
// Fields of the cartridge header at 0x080000A0 (GBATEK "GBA Cartridge Header").
struct RomHeader
{
    memory::String title;      // 12 uppercase ASCII characters at 0xA0, trailing NULs removed.
    memory::String gameCode;   // 4 characters at 0xAC, such as "AXVE".
    memory::String makerCode;  // 2 characters at 0xB0, such as "01".
    std::uint8_t version{0};   // Software version at 0xBC.
    bool checksumValid{false}; // Complement check at 0xBD and fixed value 0x96 at 0xB2.
};

struct RomEntry
{
    memory::String displayName;
    memory::String path;
    RomHeader header;
    std::uintmax_t fileSize{0};
    std::int64_t modifiedTime{0};
    bool hasSave{false};
};

enum class RomSort
{
    Name,
    Size,
    Recent
};

inline constexpr std::size_t romHeaderSize = 0xC0U;

// Parses the cartridge header. Shorter input yields an empty header.
[[nodiscard]] RomHeader ParseRomHeader(std::span<const std::uint8_t> bytes);
// Turns a file name stem such as "Golden_Sun_(USA)_[!]" into "Golden Sun": removes bracketed
// dump and region tags, turns underscores into spaces, and collapses whitespace.
[[nodiscard]] memory::String MakeDisplayName(std::string_view fileStem);
// Localization key for the region letter, the last character of the game code; empty if unknown.
[[nodiscard]] std::string_view RegionKey(std::string_view gameCode);
// Formats a byte count as "512 KB" or "16 MB".
[[nodiscard]] memory::String FormatRomSize(std::uintmax_t bytes);
// Case-insensitive match of every space-separated term against the display name, header title,
// or game code. An empty query matches every ROM.
[[nodiscard]] bool MatchesSearch(const RomEntry& rom, std::string_view query);
// Indices of the ROMs matching query, ordered by sort. Ties keep display-name order.
[[nodiscard]] memory::Vector<std::size_t> FilterRoms(std::span<const RomEntry> roms,
                                                     std::string_view query, RomSort sort);
// Whether a cartridge save exists for the ROM, in saveDirectory or, when that is empty, beside it.
[[nodiscard]] bool RomHasSave(std::string_view romPath, std::string_view saveDirectory);
// Where the ROM's save-state checkpoint lives: a states folder in saveDirectory or, when that is
// empty, beside the ROM, named after the ROM file.
[[nodiscard]] memory::String RomStatePath(std::string_view romPath, std::string_view saveDirectory);
// Lists .gba and .agb files in directory, reading each header. Save files are looked up in
// saveDirectory so the library can show which games have progress.
[[nodiscard]] memory::Vector<RomEntry> ScanRomDirectory(std::string_view directory,
                                                        std::string_view saveDirectory);
} // namespace gba
