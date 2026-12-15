#include "EmulatorCore.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
struct Button
{
    std::string_view name;
    std::uint32_t mask;
};

// Loudest sample magnitude across all frames, and how many frames produced any non-silent sample.
struct AudioSummary
{
    int peak{0};
    std::uint32_t audibleFrames{0};

    void Add(const gba::memory::Vector<std::int16_t>& samples)
    {
        int framePeak = 0;
        for (const auto sample : samples)
        {
            framePeak = std::max(framePeak, sample < 0 ? -static_cast<int>(sample) : sample);
        }
        peak = std::max(peak, framePeak);
        if (framePeak != 0)
        {
            ++audibleFrames;
        }
    }
};

struct FrameSummary
{
    std::uint64_t hash{14695981039346656037ULL};
    std::size_t nonBlackPixels{0U};
};

constexpr std::array<Button, 10U> buttons{{
    {"A", 1U << 0U},
    {"B", 1U << 1U},
    {"Select", 1U << 2U},
    {"Start", 1U << 3U},
    {"Right", 1U << 4U},
    {"Left", 1U << 5U},
    {"Up", 1U << 6U},
    {"Down", 1U << 7U},
    {"R", 1U << 8U},
    {"L", 1U << 9U},
}};

[[nodiscard]] bool ParseFrameCount(std::string_view text, std::uint32_t& frameCount)
{
    const auto result = std::from_chars(text.data(), text.data() + text.size(), frameCount);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size() && frameCount > 0U &&
           frameCount <= 10000U;
}

[[nodiscard]] FrameSummary Summarize(const gba::memory::Vector<std::uint32_t>& pixels)
{
    FrameSummary summary;
    for (const auto pixel : pixels)
    {
        const auto red = static_cast<std::uint8_t>((pixel >> 16U) & 0xFFU);
        const auto green = static_cast<std::uint8_t>((pixel >> 8U) & 0xFFU);
        const auto blue = static_cast<std::uint8_t>(pixel & 0xFFU);
        summary.nonBlackPixels += red != 0U || green != 0U || blue != 0U ? 1U : 0U;
        summary.hash = (summary.hash ^ pixel) * 1099511628211ULL;
    }
    return summary;
}

[[nodiscard]] bool WritePpm(const std::filesystem::path& path, const gba::EmulatorCore& emulator)
{
    std::ofstream image(path, std::ios::binary | std::ios::trunc);
    if (!image)
    {
        return false;
    }
    image << "P6\n" << emulator.Width() << ' ' << emulator.Height() << "\n255\n";
    for (const auto pixel : emulator.Pixels())
    {
        image.put(static_cast<char>((pixel >> 16U) & 0xFFU));
        image.put(static_cast<char>((pixel >> 8U) & 0xFFU));
        image.put(static_cast<char>(pixel & 0xFFU));
    }
    return image.good();
}

[[nodiscard]] std::string Diagnose(const gba::EmulatorCoreDiagnostics& diagnostics,
                                   const FrameSummary& initial, const FrameSummary& final,
                                   bool inputChangedImage)
{
    if (diagnostics.hasUnimplementedInstruction)
    {
        return "unsupported CPU instruction";
    }
    if (diagnostics.hasUnsupportedSoftwareInterrupt)
    {
        return "unsupported BIOS software interrupt";
    }
    if ((diagnostics.displayControl & (1U << 7U)) != 0U)
    {
        return "forced blank is enabled";
    }
    if ((diagnostics.displayControl & 7U) > 5U)
    {
        return "display mode is unsupported";
    }
    if (final.nonBlackPixels == 0U && diagnostics.waitingForInterrupt)
    {
        const auto requestedFlags = diagnostics.interruptFlags & diagnostics.waitingInterruptMask;
        if (requestedFlags == 0U)
        {
            return "CPU is waiting for an interrupt flag that never became pending";
        }
        if (diagnostics.waitingRequiresEnabledInterrupt &&
            (diagnostics.interruptEnable & requestedFlags) == 0U)
        {
            return "CPU HALT is waiting, but the requested interrupt is disabled in IE";
        }
    }
    if (final.nonBlackPixels == 0U && diagnostics.displayControl == 0U)
    {
        if (diagnostics.nonZeroVideoRamBytes != 0U)
        {
            return "game wrote VRAM but DISPCNT is still zero; startup did not enable display";
        }
        return diagnostics.waitingForFrame ? "CPU yields in a frame wait before enabling display; "
                                             "inspect BIOS wait, IRQ flags, and startup flow"
                                           : "CPU has not enabled display output; inspect startup "
                                             "flow and display register writes";
    }
    if (final.nonBlackPixels == 0U)
    {
        const auto mode = diagnostics.displayControl & 7U;
        if (mode == 4U)
        {
            if (diagnostics.nonZeroBitmapBytes == 0U)
            {
                return "mode 4 is selected but the active bitmap page is empty; inspect CPU/DMA "
                       "VRAM writes";
            }
            if (diagnostics.nonZeroPaletteBytes == 0U)
            {
                return "mode 4 bitmap has data but palette RAM is empty";
            }
            return "mode 4 bitmap and palette contain data but output is black; inspect palette "
                   "indices and renderer mapping";
        }
        if (mode == 3U || mode == 5U)
        {
            if (diagnostics.nonZeroBitmapBytes == 0U)
            {
                return "bitmap mode is selected but the active VRAM page is empty; inspect CPU/DMA "
                       "writes";
            }
            return "bitmap VRAM contains data but output is black; inspect display page and "
                   "renderer mapping";
        }
        return "frame is black; inspect enabled backgrounds, tile maps, palette data, and VRAM "
               "writes";
    }
    if (!inputChangedImage)
    {
        return "button run matches neutral run; input was not visibly processed or game logic is "
               "waiting";
    }
    if (initial.hash == final.hash)
    {
        return "image returned to its initial state after input sweep";
    }
    return "visible output; inspect button captures for the changed state";
}

void WriteCsvText(std::ostream& output, std::string_view value)
{
    output.put('"');
    for (const auto character : value)
    {
        if (character == '"')
        {
            output.put('"');
        }
        output.put(character);
    }
    output.put('"');
}

void WriteDiagnostics(std::ostream& output, const gba::EmulatorCoreDiagnostics& diagnostics)
{
    output << std::hex << diagnostics.programCounter << ',' << diagnostics.cpsr << ','
           << diagnostics.displayControl << ',' << diagnostics.interruptEnable << ','
           << diagnostics.interruptFlags << ',' << diagnostics.interruptMasterEnable << ','
           << diagnostics.keyInput << ',' << diagnostics.keyControl << ','
           << diagnostics.waitingInterruptMask << ',' << diagnostics.biosInterruptCheckFlags << ','
           << diagnostics.nonZeroVideoRamBytes << ',' << diagnostics.nonZeroBitmapBytes << ','
           << diagnostics.nonZeroPaletteBytes << std::dec << ','
           << (diagnostics.waitingRequiresEnabledInterrupt ? "true" : "false") << ','
           << diagnostics.instructionsExecuted << ','
           << (diagnostics.waitingForFrame ? "true" : "false") << ','
           << (diagnostics.waitingForInterrupt ? "true" : "false") << ','
           << (diagnostics.hasUnimplementedInstruction ? "true" : "false") << ',' << std::hex
           << diagnostics.unimplementedInstructionAddress << ','
           << diagnostics.unimplementedInstruction << std::dec << ','
           << (diagnostics.hasUnsupportedSoftwareInterrupt ? "true" : "false") << ',' << std::hex
           << diagnostics.unsupportedSoftwareInterruptAddress << ','
           << diagnostics.unsupportedSoftwareInterruptNumber << ','
           << diagnostics.generalRegisters[0] << ',' << diagnostics.generalRegisters[1] << ','
           << diagnostics.generalRegisters[2] << ',' << diagnostics.generalRegisters[3] << ','
           << diagnostics.generalRegisters[4] << std::dec;
}

[[nodiscard]] std::vector<std::filesystem::path> FindRoms(const std::filesystem::path& romDirectory)
{
    std::vector<std::filesystem::path> roms;
    for (const auto& entry : std::filesystem::directory_iterator(romDirectory))
    {
        if (!entry.is_regular_file())
        {
            continue;
        }
        auto extension = entry.path().extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char character)
                       { return static_cast<char>(std::tolower(character)); });
        if (extension == ".gba" || extension == ".agb")
        {
            roms.push_back(entry.path());
        }
    }
    std::sort(roms.begin(), roms.end());
    return roms;
}

[[nodiscard]] int RunTester(int argc, char** argv)
{
    if (argc < 3 || argc > 5)
    {
        std::cerr << "Usage: EmulatorRomTester <rom-directory> <output-directory> "
                     "[startup-frames=60] [frames-per-button=5]\n";
        return EXIT_FAILURE;
    }

    std::uint32_t startupFrames = 60U;
    std::uint32_t framesPerButton = 5U;
    if ((argc >= 4 && !ParseFrameCount(argv[3], startupFrames)) ||
        (argc >= 5 && !ParseFrameCount(argv[4], framesPerButton)))
    {
        std::cerr << "Frame counts must be between 1 and 10000.\n";
        return EXIT_FAILURE;
    }

    const std::filesystem::path romDirectory(argv[1]);
    const std::filesystem::path outputDirectory(argv[2]);
    if (!std::filesystem::is_directory(romDirectory))
    {
        std::cerr << "ROM directory does not exist: " << romDirectory.string() << '\n';
        return EXIT_FAILURE;
    }
    const auto roms = FindRoms(romDirectory);
    if (roms.empty())
    {
        std::cerr << "No .gba or .agb ROMs found in " << romDirectory.string() << '\n';
        return EXIT_FAILURE;
    }

    const auto screenshotDirectory = outputDirectory / "screenshots";
    const auto saveDirectory = outputDirectory / "saves";
    const auto neutralSaveDirectory = outputDirectory / "neutral-saves";
    std::filesystem::create_directories(screenshotDirectory);
    std::filesystem::create_directories(saveDirectory);
    std::filesystem::create_directories(neutralSaveDirectory);
    std::ofstream summaryCsv(outputDirectory / "summary.csv", std::ios::trunc);
    std::ofstream buttonCsv(outputDirectory / "buttons.csv", std::ios::trunc);
    if (!summaryCsv || !buttonCsv)
    {
        std::cerr << "Could not create tester CSV files in " << outputDirectory.string() << '\n';
        return EXIT_FAILURE;
    }
    summaryCsv
        << "rom,load_ok,start_black,final_black,changed_after_input,input_changed_image,"
           "start_hash,final_hash,pc,cpsr,dispcnt,ie,if,ime,keyinput,keycnt,wait_mask,bios_if,"
           "nonzero_vram,nonzero_active_bitmap,nonzero_palette,wait_requires_ie,instructions,"
           "waiting_frame,waiting_interrupt,"
           "has_unimplemented,unimplemented_pc,unimplemented_instruction,has_unsupported_swi,"
           "swi_pc,swi_number,r0,r1,r2,r3,r4,diagnosis\n";
    buttonCsv << "rom,button,black,changed_from_start,differs_from_neutral,hash,pc,cpsr,dispcnt,"
                 "ie,if,ime,keyinput,keycnt,wait_mask,bios_if,nonzero_vram,nonzero_active_bitmap,"
                 "nonzero_palette,wait_requires_ie,instructions,waiting_frame,waiting_interrupt,"
                 "has_unimplemented,unimplemented_pc,unimplemented_instruction,"
                 "has_unsupported_swi,swi_pc,swi_number,r0,r1,r2,r3,r4\n";

    std::size_t failedLoads = 0U;
    for (const auto& romPath : roms)
    {
        const auto romName = romPath.filename().string();
        const auto screenshotStem = romPath.stem().string();
        const auto gameScreenshotDirectory = screenshotDirectory / screenshotStem;
        std::filesystem::create_directories(gameScreenshotDirectory);

        gba::EmulatorCore emulator;
        gba::EmulatorCore neutralEmulator;
        if (!emulator.Load(romPath.string(), saveDirectory.string()))
        {
            ++failedLoads;
            WriteCsvText(summaryCsv, romName);
            summaryCsv << ",false,,,,,,,,,,,,\n";
            std::cout << "LOAD FAILED " << romName << '\n';
            continue;
        }
        if (!neutralEmulator.Load(romPath.string(), neutralSaveDirectory.string()))
        {
            ++failedLoads;
            WriteCsvText(summaryCsv, romName);
            summaryCsv << ",false,,,,,,,,,,,,,,\n";
            std::cout << "NEUTRAL LOAD FAILED " << romName << '\n';
            continue;
        }

        emulator.SetKeys(0U);
        neutralEmulator.SetKeys(0U);
        AudioSummary audio;
        for (std::uint32_t frame = 0U; frame < startupFrames; ++frame)
        {
            emulator.RunFrame();
            audio.Add(emulator.AudioSamples());
            neutralEmulator.RunFrame();
        }
        const auto initial = Summarize(emulator.Pixels());
        if (!WritePpm(gameScreenshotDirectory / "initial.ppm", emulator))
        {
            std::cerr << "Could not write initial screenshot for " << romName << '\n';
            return EXIT_FAILURE;
        }

        for (const auto& button : buttons)
        {
            emulator.SetKeys(button.mask);
            for (std::uint32_t frame = 0U; frame < framesPerButton; ++frame)
            {
                emulator.RunFrame();
                audio.Add(emulator.AudioSamples());
                neutralEmulator.RunFrame();
            }
            const auto pressed = Summarize(emulator.Pixels());
            const auto neutral = Summarize(neutralEmulator.Pixels());
            const auto diagnostics = emulator.Diagnostics();
            WriteCsvText(buttonCsv, romName);
            buttonCsv << ',' << button.name << ','
                      << (pressed.nonBlackPixels == 0U ? "true" : "false") << ','
                      << (pressed.hash != initial.hash ? "true" : "false") << ','
                      << (pressed.hash != neutral.hash ? "true" : "false") << ',' << std::hex
                      << pressed.hash << std::dec << ',';
            WriteDiagnostics(buttonCsv, diagnostics);
            buttonCsv << '\n';
            if (!WritePpm(gameScreenshotDirectory / ("button-" + std::string(button.name) + ".ppm"),
                          emulator))
            {
                std::cerr << "Could not write button screenshot for " << romName << '\n';
                return EXIT_FAILURE;
            }
            emulator.SetKeys(0U);
            emulator.RunFrame();
            neutralEmulator.RunFrame();
        }

        const auto final = Summarize(emulator.Pixels());
        const auto neutralFinal = Summarize(neutralEmulator.Pixels());
        const auto diagnostics = emulator.Diagnostics();
        const bool inputChangedImage = final.hash != neutralFinal.hash;
        if (!WritePpm(gameScreenshotDirectory / "final.ppm", emulator))
        {
            std::cerr << "Could not write final screenshot for " << romName << '\n';
            return EXIT_FAILURE;
        }
        WriteCsvText(summaryCsv, romName);
        summaryCsv << ",true," << (initial.nonBlackPixels == 0U ? "true" : "false") << ','
                   << (final.nonBlackPixels == 0U ? "true" : "false") << ','
                   << (final.hash != initial.hash ? "true" : "false") << ','
                   << (inputChangedImage ? "true" : "false") << ',' << std::hex << initial.hash
                   << ',' << final.hash << std::dec << ',';
        WriteDiagnostics(summaryCsv, diagnostics);
        summaryCsv << ',';
        WriteCsvText(summaryCsv, Diagnose(diagnostics, initial, final, inputChangedImage));
        summaryCsv << '\n';
        std::cout << (final.nonBlackPixels == 0U ? "BLACK " : "OK ") << romName
                  << "; final=" << (final.nonBlackPixels == 0U ? "black" : "visible")
                  << "; framebuffer=" << (initial.hash == final.hash ? "unchanged" : "changed")
                  << "; input-effect=" << (inputChangedImage ? "visible" : "not visible")
                  << "; audio-peak=" << audio.peak << "; audible-frames=" << audio.audibleFrames
                  << "; PC=0x" << std::hex << diagnostics.programCounter << "; DISPCNT=0x"
                  << diagnostics.displayControl << std::dec << "; "
                  << Diagnose(diagnostics, initial, final, inputChangedImage) << '\n';
        [[maybe_unused]] const bool unloaded = emulator.Unload();
        [[maybe_unused]] const bool neutralUnloaded = neutralEmulator.Unload();
    }

    summaryCsv.flush();
    buttonCsv.flush();
    if (!summaryCsv.good() || !buttonCsv.good())
    {
        std::cerr << "Could not finish writing tester CSV files.\n";
        return EXIT_FAILURE;
    }
    std::cout << "Tested " << roms.size() << " ROMs; load failures=" << failedLoads
              << "; results=" << outputDirectory.string() << '\n';
    return failedLoads == 0U ? EXIT_SUCCESS : EXIT_FAILURE;
}
} // namespace

int main(int argc, char** argv)
{
    return RunTester(argc, argv);
}
