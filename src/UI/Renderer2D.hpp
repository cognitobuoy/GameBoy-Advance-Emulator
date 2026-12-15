#pragma once

#include "MemoryArena.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <glad/gl.h>

namespace gba
{
struct Color
{
    float r;
    float g;
    float b;
    float a{1.0F};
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
    void DrawText(float x, float y, float scale, std::string_view text, Color color);
    void DrawBitmapIcon(BitmapIcon icon, float x, float y, float size, Color color);
    [[nodiscard]] GLuint LoadImage(std::string_view path);
    [[nodiscard]] GLuint CreateImage(int width, int height, const void* pixels);
    void UpdateImage(GLuint image, int width, int height, const void* pixels);
    void DrawImage(GLuint image, float x, float y, float width, float height);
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
    };
    enum class ShapeType
    {
        Solid,
        RoundedQuad,
        Line
    };
    [[nodiscard]] Vertex MakeVertex(float x, float y, Color color, float u, float v,
                                    float textureSlot, float localX, float localY, float shapeWidth,
                                    float shapeHeight, float radius, ShapeType shapeType) const;
    void AppendQuad(float x, float y, float width, float height, Color color);
    void AppendRoundedQuad(float x, float y, float width, float height, float radius, Color color);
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
    GLuint whiteTexture_{0};
    GLuint fontAtlas_{0};
    memory::Vector<GLuint> ownedTextures_;
};
} // namespace gba
