#include "RomLibrary.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <system_error>
#include <utility>

#include <sys/stat.h>
#include <sys/types.h>

namespace gba
{
namespace
{
[[nodiscard]] char ToUpper(char character)
{
    return static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
}

[[nodiscard]] memory::String HeaderText(std::span<const std::uint8_t> bytes, std::size_t offset,
                                        std::size_t length)
{
    memory::String text;
    for (std::size_t index = offset; index < offset + length; ++index)
    {
        const auto character = bytes[index];
        if (character == 0U)
        {
            break;
        }
        if (character >= 32U && character <= 126U)
        {
            text.push_back(static_cast<char>(character));
        }
    }
    while (!text.empty() && text.back() == ' ')
    {
        text.pop_back();
    }
    return text;
}

[[nodiscard]] bool ContainsInsensitive(std::string_view haystack, std::string_view needle)
{
    if (needle.empty())
    {
        return true;
    }
    if (needle.size() > haystack.size())
    {
        return false;
    }
    for (std::size_t start = 0; start + needle.size() <= haystack.size(); ++start)
    {
        bool matched = true;
        for (std::size_t index = 0; index < needle.size(); ++index)
        {
            if (ToUpper(haystack[start + index]) != ToUpper(needle[index]))
            {
                matched = false;
                break;
            }
        }
        if (matched)
        {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool LessInsensitive(std::string_view left, std::string_view right)
{
    return std::lexicographical_compare(left.begin(), left.end(), right.begin(), right.end(),
                                        [](char a, char b) { return ToUpper(a) < ToUpper(b); });
}

[[nodiscard]] memory::String ToMemoryString(const std::filesystem::path& path)
{
    const auto nativePath = path.string();
    return {nativePath.begin(), nativePath.end()};
}

struct FileStats
{
    std::uintmax_t size{0};
    std::int64_t modifiedTime{0};
};

// Reads size and modification time (seconds since the Unix epoch) with the C runtime's stat.
// std::filesystem's size and time queries are avoided because clang-tidy's analyzer misreports
// MSVC's implementation of them (EnumCastOutOfRange on its internal stat flags).
[[nodiscard]] std::optional<FileStats> ReadFileStats(const std::filesystem::path& path)
{
#if defined(_WIN32)
    struct _stat64 info{};
    if (_wstat64(path.c_str(), &info) != 0)
    {
        return std::nullopt;
    }
#else
    struct stat info{};
    if (stat(path.c_str(), &info) != 0)
    {
        return std::nullopt;
    }
#endif
    return FileStats{static_cast<std::uintmax_t>(std::max<decltype(info.st_size)>(0, info.st_size)),
                     static_cast<std::int64_t>(info.st_mtime)};
}
} // namespace

RomHeader ParseRomHeader(std::span<const std::uint8_t> bytes)
{
    RomHeader header;
    if (bytes.size() < romHeaderSize)
    {
        return header;
    }
    header.title = HeaderText(bytes, 0xA0U, 12U);
    header.gameCode = HeaderText(bytes, 0xACU, 4U);
    header.makerCode = HeaderText(bytes, 0xB0U, 2U);
    header.version = bytes[0xBCU];
    std::uint8_t checksum = 0U;
    for (std::size_t index = 0xA0U; index <= 0xBCU; ++index)
    {
        checksum = static_cast<std::uint8_t>(checksum - bytes[index]);
    }
    checksum = static_cast<std::uint8_t>(checksum - 0x19U);
    header.checksumValid = bytes[0xB2U] == 0x96U && checksum == bytes[0xBDU];
    return header;
}

memory::String MakeDisplayName(std::string_view fileStem)
{
    memory::String name;
    int bracketDepth = 0;
    bool pendingSpace = false;
    for (const char character : fileStem)
    {
        if (character == '(' || character == '[' || character == '{')
        {
            ++bracketDepth;
            pendingSpace = !name.empty();
            continue;
        }
        if (character == ')' || character == ']' || character == '}')
        {
            bracketDepth = std::max(0, bracketDepth - 1);
            continue;
        }
        if (bracketDepth > 0)
        {
            continue;
        }
        if (character == '_' || character == ' ' || character == '\t')
        {
            pendingSpace = !name.empty();
            continue;
        }
        if (pendingSpace)
        {
            name.push_back(' ');
            pendingSpace = false;
        }
        name.push_back(character);
    }
    // Dump-set names often end in separators once their tags are gone, such as "Game -".
    while (!name.empty() && (name.back() == '-' || name.back() == ' ' || name.back() == '.'))
    {
        name.pop_back();
    }
    if (name.empty())
    {
        name.assign(fileStem);
    }
    return name;
}

std::string_view RegionKey(std::string_view gameCode)
{
    if (gameCode.size() != 4U)
    {
        return {};
    }
    switch (gameCode.back())
    {
    case 'E':
        return "region.usa";
    case 'P':
        return "region.europe";
    case 'J':
        return "region.japan";
    case 'D':
        return "region.germany";
    case 'F':
        return "region.france";
    case 'I':
        return "region.italy";
    case 'S':
        return "region.spain";
    case 'X':
    case 'Y':
        return "region.europe";
    default:
        return {};
    }
}

memory::String FormatRomSize(std::uintmax_t bytes)
{
    constexpr std::uintmax_t kibibyte = 1024U;
    constexpr std::uintmax_t mebibyte = kibibyte * kibibyte;
    std::array<char, 32> buffer{};
    if (bytes >= mebibyte)
    {
        // One decimal place when it carries information, such as 1.5 MB.
        const std::uintmax_t tenths = (bytes * 10U + mebibyte / 2U) / mebibyte;
        const auto written =
            tenths % 10U == 0U ? std::snprintf(buffer.data(), buffer.size(), "%ju MB", tenths / 10U)
                               : std::snprintf(buffer.data(), buffer.size(), "%ju.%ju MB",
                                               tenths / 10U, tenths % 10U);
        return {buffer.data(), static_cast<std::size_t>(std::max(0, written))};
    }
    const std::uintmax_t kilobytes = (bytes + kibibyte - 1U) / kibibyte;
    const auto written = std::snprintf(buffer.data(), buffer.size(), "%ju KB", kilobytes);
    return {buffer.data(), static_cast<std::size_t>(std::max(0, written))};
}

bool MatchesSearch(const RomEntry& rom, std::string_view query)
{
    std::size_t position = 0;
    while (position < query.size())
    {
        while (position < query.size() && query[position] == ' ')
        {
            ++position;
        }
        const std::size_t end = std::min(query.size(), query.find(' ', position));
        if (end > position)
        {
            const auto term = query.substr(position, end - position);
            if (!ContainsInsensitive(rom.displayName, term) &&
                !ContainsInsensitive(rom.header.title, term) &&
                !ContainsInsensitive(rom.header.gameCode, term))
            {
                return false;
            }
        }
        position = end;
    }
    return true;
}

memory::Vector<std::size_t> FilterRoms(std::span<const RomEntry> roms, std::string_view query,
                                       RomSort sort)
{
    memory::Vector<std::size_t> order;
    order.reserve(roms.size());
    for (std::size_t index = 0; index < roms.size(); ++index)
    {
        if (MatchesSearch(roms[index], query))
        {
            order.push_back(index);
        }
    }
    const auto byName = [&roms](std::size_t left, std::size_t right)
    { return LessInsensitive(roms[left].displayName, roms[right].displayName); };
    std::stable_sort(order.begin(), order.end(), byName);
    if (sort == RomSort::Size)
    {
        std::stable_sort(order.begin(), order.end(), [&roms](std::size_t left, std::size_t right)
                         { return roms[left].fileSize > roms[right].fileSize; });
    }
    else if (sort == RomSort::Recent)
    {
        std::stable_sort(order.begin(), order.end(), [&roms](std::size_t left, std::size_t right)
                         { return roms[left].modifiedTime > roms[right].modifiedTime; });
    }
    return order;
}

bool RomHasSave(std::string_view romPath, std::string_view saveDirectory)
{
    const std::filesystem::path rom(romPath);
    auto savePath =
        saveDirectory.empty() ? rom.parent_path() : std::filesystem::path(saveDirectory);
    savePath /= rom.filename();
    savePath.replace_extension(".sav");
    std::error_code error;
    return std::filesystem::exists(savePath, error);
}

memory::String RomStatePath(std::string_view romPath, std::string_view saveDirectory)
{
    const std::filesystem::path rom(romPath);
    auto statePath =
        saveDirectory.empty() ? rom.parent_path() : std::filesystem::path(saveDirectory);
    statePath /= "states";
    statePath /= rom.filename();
    statePath.replace_extension(".state");
    return memory::String(statePath.string());
}

memory::Vector<RomEntry> ScanRomDirectory(std::string_view directory,
                                          std::string_view saveDirectory)
{
    const std::filesystem::path romDirectory(directory);
    std::error_code error;
    std::filesystem::create_directories(romDirectory, error);
    memory::Vector<RomEntry> roms;
    std::filesystem::directory_iterator entries(romDirectory, error);
    if (error)
    {
        return roms;
    }
    for (const auto& entry : entries)
    {
        std::error_code entryError;
        if (!entry.is_regular_file(entryError))
        {
            continue;
        }
        auto extension = entry.path().extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char character)
                       { return static_cast<char>(std::tolower(character)); });
        if (extension != ".gba" && extension != ".agb")
        {
            continue;
        }
        std::ifstream file(entry.path(), std::ios::binary);
        if (!file)
        {
            continue;
        }
        std::array<std::uint8_t, romHeaderSize> headerBytes{};
        file.read(reinterpret_cast<char*>(headerBytes.data()),
                  static_cast<std::streamsize>(headerBytes.size()));
        const auto bytesRead =
            static_cast<std::size_t>(std::max<std::streamsize>(0, file.gcount()));

        RomEntry rom;
        rom.header = ParseRomHeader(std::span(headerBytes.data(), bytesRead));
        rom.displayName = MakeDisplayName(entry.path().stem().string());
        rom.path = ToMemoryString(entry.path());
        if (const auto stats = ReadFileStats(entry.path()))
        {
            rom.fileSize = stats->size;
            rom.modifiedTime = stats->modifiedTime;
        }
        rom.hasSave = RomHasSave(rom.path, saveDirectory);
        roms.push_back(std::move(rom));
    }
    std::sort(roms.begin(), roms.end(), [](const RomEntry& left, const RomEntry& right)
              { return LessInsensitive(left.displayName, right.displayName); });
    return roms;
}
} // namespace gba
