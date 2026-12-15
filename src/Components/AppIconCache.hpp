#pragma once

#include "MemoryArena.hpp"
#include "UI/AppIcon.hpp"

#include <glad/gl.h>

#include <cstdint>

namespace gba
{
class Renderer2D;

namespace components
{
// The app icon in the current theme's colors, as textures. Each texture is drawn at its exact
// pixel size, because the renderer samples images without smoothing and a scaled icon would
// look jagged. Textures are rebuilt when the theme's colors change.
class AppIconCache
{
  public:
    explicit AppIconCache(Renderer2D& renderer) : renderer_(renderer) {}
    AppIconCache() = delete;
    AppIconCache(const AppIconCache&) = delete;
    AppIconCache& operator=(const AppIconCache&) = delete;
    ~AppIconCache();

    // Switches to colors, dropping textures made with other colors.
    void SetColors(const AppIconColors& colors);
    // A size x size texture of the icon, made on first use.
    [[nodiscard]] GLuint Texture(int size);

  private:
    struct Entry
    {
        int size;
        GLuint texture;
    };
    // Window resizing changes the empty-library icon's size each frame; keep a few sizes only.
    static constexpr std::size_t maxEntries_ = 4;

    void Clear();

    Renderer2D& renderer_;
    AppIconColors colors_{};
    bool hasColors_{false};
    memory::Vector<Entry> entries_;
};
} // namespace components
} // namespace gba
