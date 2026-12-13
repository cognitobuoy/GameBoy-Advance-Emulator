#include "EmulatorCore.hpp"

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

namespace
{
[[nodiscard]] bool ParseFrameCount(std::string_view value, std::uint32_t& frameCount)
{
    const auto result = std::from_chars(value.data(), value.data() + value.size(), frameCount);
    return result.ec == std::errc{} && result.ptr == value.data() + value.size() &&
           frameCount > 0U && frameCount <= 10000U;
}

[[nodiscard]] bool ParseUnsigned(std::string_view value, int base, std::uint32_t& result)
{
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result, base);
    return parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size();
}

[[nodiscard]] int TraceRom(std::string_view romPath, std::string_view programCounterText,
                           std::string_view instructionCountText)
{
    if (programCounterText.starts_with("0x") || programCounterText.starts_with("0X"))
    {
        programCounterText.remove_prefix(2U);
    }
    std::uint32_t targetProgramCounter = 0U;
    std::uint32_t instructionLimit = 0U;
    if (!ParseUnsigned(programCounterText, 16, targetProgramCounter) ||
        !ParseUnsigned(instructionCountText, 10, instructionLimit) || instructionLimit == 0U)
    {
        std::cerr << "Trace PC must be hexadecimal and instruction limit must be positive.\n";
        return EXIT_FAILURE;
    }

    gba::EmulatorCore emulator;
    if (!emulator.Load(romPath))
    {
        std::cerr << "Could not load ROM: " << romPath << '\n';
        return EXIT_FAILURE;
    }
    for (std::uint32_t instruction = 0; instruction < instructionLimit; ++instruction)
    {
        const auto diagnostics = emulator.Diagnostics();
        if (diagnostics.programCounter == targetProgramCounter)
        {
            std::cout << "Reached PC=0x" << std::hex << targetProgramCounter << "; CPSR=0x"
                      << diagnostics.cpsr << "; registers r0-r4=";
            for (const auto value : diagnostics.generalRegisters)
            {
                std::cout << "0x" << value << ' ';
            }
            std::cout << std::dec << "; after " << instruction << " instructions\n";
            return EXIT_SUCCESS;
        }
        emulator.RunInstructions(1U);
    }
    std::cerr << "Did not reach requested PC within " << instructionLimit << " instructions.\n";
    return EXIT_FAILURE;
}

[[nodiscard]] int RunRomExecutionDemo(int argc, char** argv)
{
    if (argc == 5 && std::string_view(argv[2]) == "--trace")
    {
        return TraceRom(argv[1], argv[3], argv[4]);
    }
    if (argc < 2 || argc > 4)
    {
        std::cerr << "Usage: EmulatorRomDemo <game.gba> [frames] [output.ppm]\n"
                     "       EmulatorRomDemo <game.gba> --trace <hex-pc> <instruction-limit>\n";
        return EXIT_FAILURE;
    }

    std::uint32_t frameCount = 1U;
    if (argc >= 3 && !ParseFrameCount(argv[2], frameCount))
    {
        std::cerr << "Frame count must be between 1 and 10000.\n";
        return EXIT_FAILURE;
    }
    const std::string outputPath = argc >= 4 ? argv[3] : "rom-frame.ppm";

    gba::EmulatorCore emulator;
    if (!emulator.Load(argv[1]))
    {
        std::cerr << "Could not load ROM: " << argv[1] << '\n';
        return EXIT_FAILURE;
    }
    for (std::uint32_t frame = 0; frame < frameCount; ++frame)
    {
        emulator.RunFrame();
    }

    std::ofstream image(outputPath, std::ios::binary | std::ios::trunc);
    if (!image)
    {
        std::cerr << "Could not create frame image: " << outputPath << '\n';
        return EXIT_FAILURE;
    }
    image << "P6\n" << emulator.Width() << ' ' << emulator.Height() << "\n255\n";

    std::uint64_t hash = 14695981039346656037ULL;
    std::size_t nonBlackPixels = 0U;
    for (const auto pixel : emulator.Pixels())
    {
        const auto red = static_cast<std::uint8_t>((pixel >> 16U) & 0xFFU);
        const auto green = static_cast<std::uint8_t>((pixel >> 8U) & 0xFFU);
        const auto blue = static_cast<std::uint8_t>(pixel & 0xFFU);
        image.put(static_cast<char>(red));
        image.put(static_cast<char>(green));
        image.put(static_cast<char>(blue));
        nonBlackPixels += red != 0U || green != 0U || blue != 0U ? 1U : 0U;
        hash = (hash ^ pixel) * 1099511628211ULL;
    }
    if (!image)
    {
        std::cerr << "Could not finish writing frame image: " << outputPath << '\n';
        return EXIT_FAILURE;
    }
    const auto diagnostics = emulator.Diagnostics();
    std::cout << "Ran " << frameCount << " frame(s); non-black pixels=" << nonBlackPixels
              << "; framebuffer hash=0x" << std::hex << hash << "; PC=0x"
              << diagnostics.programCounter << "; CPSR=0x" << diagnostics.cpsr << "; DISPCNT=0x"
              << diagnostics.displayControl << std::dec
              << "; instructions=" << diagnostics.instructionsExecuted << "; r0-r4=" << std::hex;
    for (const auto value : diagnostics.generalRegisters)
    {
        std::cout << "0x" << value << ' ';
    }
    std::cout << std::dec;
    if (diagnostics.hasUnimplementedInstruction)
    {
        std::cout << "; first unsupported instruction=0x" << std::hex
                  << diagnostics.unimplementedInstruction << " at 0x"
                  << diagnostics.unimplementedInstructionAddress << std::dec;
    }
    if (diagnostics.waitingForFrame)
    {
        std::cout << "; CPU waiting for frame";
    }
    std::cout << "; image=" << outputPath << '\n';
    return EXIT_SUCCESS;
}
} // namespace

int main(int argc, char** argv)
{
    return RunRomExecutionDemo(argc, argv);
}
