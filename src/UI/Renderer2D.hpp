#pragma once

#include "MemoryArena.hpp"
#include "UI/Color.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <glad/gl.h>

namespace gba
{
// Bold text draws each glyph twice, the second copy shifted right by BoldOffset.
enum class FontWeight : std::uint8_t
{
    Regular,
    Bold
};

enum class BitmapIcon
{
    ChevronUp,
    ChevronDown
};

class Renderer2D
{
  public:
    Renderer2D();
    ~Renderer2D();
    Renderer2D(const Renderer2D&) = delete;
    Renderer2D& operator=(const Renderer2D&) = delete;

    void BeginFrame(int width, int height, Color clearColor);
    void DrawQuad(float x, float y, float width, float height, Color color);
    void DrawRoundedQuad(float x, float y, float width, float height, float radius, Color color);
    void DrawLine(float x1, float y1, float x2, float y2, float thickness, Color color);
    void DrawCircle(float x, float y, float radius, Color color);
    void DrawTriangle(float ax, float ay, float bx, float by, float cx, float cy, Color color);
    void DrawText(float x, float y, float scale, std::string_view text, Color color,
                  FontWeight weight = FontWeight::Regular);
    void DrawBitmapIcon(BitmapIcon icon, float x, float y, float size, Color color);
    // A rounded rectangle border of the given thickness drawn inside the rectangle's edge.
    void DrawRoundedOutline(float x, float y, float width, float height, float radius,
                            float thickness, Color color);
    // A soft shadow for a rounded rectangle; blur is how far the shadow fades past its edge.
    void DrawShadow(float x, float y, float width, float height, float radius, float blur,
                    Color color);
    // A rounded rectangle whose color blends from start to end, top to bottom or left to right.
    void DrawGradient(float x, float y, float width, float height, float radius, Color start,
                      Color end, bool horizontal = false);
    [[nodiscard]] GLuint LoadImage(std::string_view path);
    [[nodiscard]] GLuint CreateImage(int width, int height, const void* pixels);
    void UpdateImage(GLuint image, int width, int height, const void* pixels);
    // Releases an image made by LoadImage or CreateImage.
    void DeleteImage(GLuint image);
    void DrawImage(GLuint image, float x, float y, float width, float height);
    // Draws an image multiplied by tint and clipped to rounded corners.
    void DrawImage(GLuint image, float x, float y, float width, float height, Color tint,
                   float radius);
    // Multiplies the alpha of everything drawn afterwards, for fading whole pages in and out.
    void SetOpacity(float opacity);
    [[nodiscard]] float Opacity() const;
    // Width of text drawn at scale with the built-in 6-pixel-advance bitmap font.
    [[nodiscard]] static float MeasureText(std::string_view text, float scale,
                                           FontWeight weight = FontWeight::Regular);
    // How far bold text's second glyph copy is shifted, in whole pixels.
    [[nodiscard]] static float BoldOffset(float scale);
    void Flush();
    void EndFrame();

  private:
    static constexpr std::size_t maxBatchQuads_ = 10000;
    static constexpr std::size_t maxTextureSlots_ = 16;

    struct Vertex
    {
        float x;
        float y;
        float r;
        float g;
        float b;
        float a;
        float u;
        float v;
        float textureSlot;
        float localX;
        float localY;
        float shapeWidth;
        float shapeHeight;
        float radius;
        float shapeType;
        float shapeParameter;
    };
    enum class ShapeType
    {
        Solid,
        RoundedQuad,
        Line,
        RoundedOutline,
        Shadow
    };
    // A rounded shape covering (x, y, width, height); the drawn quad extends by spread so
    // antialiasing and blur have room. Colors are given for the top-left, top-right,
    // bottom-right, and bottom-left corners.
    struct RoundedShape
    {
        float x{0.0F};
        float y{0.0F};
        float width{0.0F};
        float height{0.0F};
        float radius{0.0F};
        float parameter{0.0F};
        float spread{2.0F};
        ShapeType type{ShapeType::RoundedQuad};
        std::array<Color, 4> colors{};
        GLuint texture{0};
    };
    [[nodiscard]] Vertex MakeVertex(float x, float y, Color color, float u, float v,
                                    float textureSlot, float localX, float localY, float shapeWidth,
                                    float shapeHeight, float radius, ShapeType shapeType,
                                    float shapeParameter = 0.0F) const;
    void AppendQuad(float x, float y, float width, float height, Color color);
    void AppendRoundedQuad(float x, float y, float width, float height, float radius, Color color);
    void AppendRoundedShape(const RoundedShape& shape);
    void AppendTriangle(float ax, float ay, float bx, float by, float cx, float cy, Color color);
    void AppendTexturedQuad(float x, float y, float width, float height, Color color,
                            GLuint texture, float u0, float v0, float u1, float v1);
    void EnsureBatchCapacity();
    [[nodiscard]] std::size_t TextureSlot(GLuint texture);
    void StoreQuad(const std::array<Vertex, 4>& vertices);
    void Triangle(float ax, float ay, float bx, float by, float cx, float cy, Color color);
    void Quad(float x, float y, float width, float height, Color color);
    void FlushVertices();
    GLuint program_{0};
    GLuint vao_{0};
    GLuint vbo_{0};
    GLuint ebo_{0};
    GLint viewportLocation_{-1};
    int viewportWidth_{1};
    int viewportHeight_{1};
    memory::Vector<Vertex> vertices_;
    std::array<GLuint, maxTextureSlots_> textureSlots_{};
    std::size_t textureSlotCount_{0};
    std::size_t quadCount_{0};
    float opacity_{1.0F};
    GLuint whiteTexture_{0};
    GLuint fontAtlas_{0};
    memory::Vector<GLuint> ownedTextures_;
};
} // namespace gba
