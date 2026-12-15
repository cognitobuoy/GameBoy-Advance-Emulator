#include "Logger.hpp"
#include "UI/Renderer2D.hpp"
#include "Window.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>

[[nodiscard]] int RunRenderer2DDemo(int, char**)
{
    try
    {
        constexpr int canvasWidth = 1000;
        constexpr int canvasHeight = 700;
        constexpr gba::Color background{0.055F, 0.067F, 0.086F, 1.0F};
        constexpr gba::Color panel{0.11F, 0.13F, 0.16F, 1.0F};
        constexpr gba::Color text{0.91F, 0.93F, 0.96F, 1.0F};
        constexpr gba::Color muted{0.62F, 0.67F, 0.73F, 1.0F};
        constexpr gba::Color cyan{0.20F, 0.82F, 0.88F, 1.0F};
        constexpr gba::Color violet{0.62F, 0.47F, 0.95F, 1.0F};
        constexpr gba::Color orange{0.98F, 0.58F, 0.28F, 1.0F};

        gba::Window window(1000, 700, "Renderer2D Feature Demo");
        gba::Renderer2D renderer;
        const auto nativeBadgePath =
            (std::filesystem::path(GBA_EMULATOR_ASSET_DIR) / "app_icon.ppm").string();
        const gba::memory::String badgePath(nativeBadgePath.begin(), nativeBadgePath.end());
        const auto badge = renderer.LoadImage(badgePath);
        std::array<GLuint, 17> slotProbeImages{};
        for (auto& image : slotProbeImages)
        {
            image = renderer.LoadImage(badgePath);
        }

        while (!window.ShouldClose())
        {
            int width = 0, height = 0;
            window.FramebufferSize(width, height);
            const float scale =
                std::clamp(std::min(static_cast<float>(width) / static_cast<float>(canvasWidth),
                                    static_cast<float>(height) / static_cast<float>(canvasHeight)),
                           0.55F, 1.5F);
            const float originX = (static_cast<float>(width) - canvasWidth * scale) * 0.5F;
            const float originY = (static_cast<float>(height) - canvasHeight * scale) * 0.5F;
            const auto x = [originX, scale](float value) { return originX + value * scale; };
            const auto y = [originY, scale](float value) { return originY + value * scale; };

            renderer.BeginFrame(width, height, background);
            renderer.DrawText(x(30), y(24), 3.0F * scale, "RENDERER2D", text);
            renderer.DrawText(x(34), y(62), 1.4F * scale,
                              "SOLID SHAPES TEXTURES BITMAP TEXT AND BATCH FLUSHING", muted);

            renderer.DrawRoundedQuad(x(30), y(102), 440.0F * scale, 238.0F * scale, 18.0F * scale,
                                     panel);
            renderer.DrawText(x(52), y(122), 1.7F * scale, "SHADER SHAPES", cyan);
            renderer.DrawQuad(x(58), y(174), 72.0F * scale, 58.0F * scale, cyan);
            renderer.DrawRoundedQuad(x(150), y(174), 94.0F * scale, 58.0F * scale, 16.0F * scale,
                                     violet);
            renderer.DrawCircle(x(300), y(203), 31.0F * scale, orange);
            renderer.DrawLine(x(54), y(265), x(438), y(265), 5.0F * scale, text);
            renderer.DrawLine(x(58), y(294), x(210), y(318), 8.0F * scale, cyan);
            renderer.DrawLine(x(248), y(318), x(248), y(285), 4.0F * scale, violet);
            renderer.DrawText(x(58), y(321), 1.0F * scale, "QUAD ROUNDED CIRCLE CAPSULE LINES",
                              muted);

            renderer.DrawRoundedQuad(x(490), y(102), 480.0F * scale, 238.0F * scale, 18.0F * scale,
                                     panel);
            renderer.DrawText(x(512), y(122), 1.7F * scale, "TEXTURED BATCHES", cyan);
            renderer.DrawImage(badge, x(520), y(164), 120.0F * scale, 120.0F * scale);
            renderer.DrawRoundedQuad(x(665), y(163), 124.0F * scale, 124.0F * scale, 16.0F * scale,
                                     violet);
            renderer.DrawImage(badge, x(679), y(177), 96.0F * scale, 96.0F * scale);
            renderer.DrawText(x(816), y(178), 1.1F * scale, "PPM IMAGE", text);
            renderer.DrawText(x(816), y(202), 1.0F * scale, "TEXTURE SLOT", muted);
            renderer.DrawText(x(816), y(224), 1.0F * scale, "SHARED BATCH", muted);
            renderer.DrawImage(badge, x(816), y(250), 48.0F * scale, 48.0F * scale);
            renderer.DrawImage(badge, x(874), y(250), 48.0F * scale, 48.0F * scale);
            renderer.DrawText(x(512), y(284), 0.8F * scale, "UNIQUE TEXTURES TEST SLOT FLUSH",
                              muted);
            for (std::size_t index = 0; index < slotProbeImages.size(); ++index)
            {
                const float imageX = 520.0F + static_cast<float>(index % 9) * 24.0F;
                const float imageY = 304.0F + static_cast<float>(index / 9) * 18.0F;
                renderer.DrawImage(slotProbeImages[index], x(imageX), y(imageY), 14.0F * scale,
                                   14.0F * scale);
            }

            renderer.Flush();

            renderer.DrawRoundedQuad(x(30), y(366), 940.0F * scale, 280.0F * scale, 18.0F * scale,
                                     panel);
            renderer.DrawText(x(52), y(388), 1.7F * scale, "BITMAP ATLAS TEXT", cyan);
            renderer.DrawText(x(58), y(432), 1.0F * scale, "SMALL LABEL", text);
            renderer.DrawText(x(58), y(459), 2.0F * scale, "MEDIUM SCALE", violet);
            renderer.DrawText(x(58), y(505), 3.0F * scale, "LARGE SCALE", orange);
            renderer.DrawText(x(320), y(459), 2.0F * scale, "BOLD", violet, gba::FontWeight::Bold);
            renderer.DrawText(x(500), y(432), 1.8F * scale, "0123456789", text);
            renderer.DrawText(x(500), y(466), 1.8F * scale, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", cyan);
            renderer.DrawText(x(500), y(503), 1.3F * scale, "REPEATED TEXTURE ATLAS QUADS", muted);
            renderer.DrawLine(x(58), y(555), x(940), y(555), 2.0F * scale, muted);
            renderer.DrawText(x(58), y(582), 1.1F * scale,
                              "TOP LEFT ORIGIN DEFERRED DRAWING EXPLICIT FLUSH", text);
            renderer.EndFrame();
            window.SwapBuffers();
            window.PollEvents();
        }
    }
    catch (const std::exception& error)
    {
        GBA_LOG_ERROR("Renderer demo failed: %s", error.what());
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
