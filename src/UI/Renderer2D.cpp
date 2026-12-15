#include "Renderer2D.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace gba
{
namespace
{
[[nodiscard]] GLuint MakeShader(GLenum type, const char* source)
{
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE)
    {
        std::array<char, 1024> log{};
        glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
        glDeleteShader(shader);
        throw std::runtime_error(
            (memory::String("2D shader compilation failed: ") + log.data()).c_str());
    }
    return shader;
}

[[nodiscard]] std::array<std::uint8_t, 7> Glyph(char ch)
{
    using Rows = std::array<std::uint8_t, 7>;
    switch (ch)
    {
    case 'A':
        return Rows{14, 17, 17, 31, 17, 17, 17};
    case 'B':
        return Rows{30, 17, 17, 30, 17, 17, 30};
    case 'C':
        return Rows{14, 17, 16, 16, 16, 17, 14};
    case 'D':
        return Rows{30, 17, 17, 17, 17, 17, 30};
    case 'E':
        return Rows{31, 16, 16, 30, 16, 16, 31};
    case 'F':
        return Rows{31, 16, 16, 30, 16, 16, 16};
    case 'G':
        return Rows{14, 17, 16, 23, 17, 17, 15};
    case 'H':
        return Rows{17, 17, 17, 31, 17, 17, 17};
    case 'I':
        return Rows{14, 4, 4, 4, 4, 4, 14};
    case 'J':
        return Rows{7, 2, 2, 2, 18, 18, 12};
    case 'K':
        return Rows{17, 18, 20, 24, 20, 18, 17};
    case 'L':
        return Rows{16, 16, 16, 16, 16, 16, 31};
    case 'M':
        return Rows{17, 27, 21, 21, 17, 17, 17};
    case 'N':
        return Rows{17, 25, 21, 19, 17, 17, 17};
    case 'O':
        return Rows{14, 17, 17, 17, 17, 17, 14};
    case 'P':
        return Rows{30, 17, 17, 30, 16, 16, 16};
    case 'Q':
        return Rows{14, 17, 17, 17, 21, 18, 13};
    case 'R':
        return Rows{30, 17, 17, 30, 20, 18, 17};
    case 'S':
        return Rows{15, 16, 16, 14, 1, 1, 30};
    case 'T':
        return Rows{31, 4, 4, 4, 4, 4, 4};
    case 'U':
        return Rows{17, 17, 17, 17, 17, 17, 14};
    case 'V':
        return Rows{17, 17, 17, 17, 17, 10, 4};
    case 'W':
        return Rows{17, 17, 17, 21, 21, 21, 10};
    case 'X':
        return Rows{17, 17, 10, 4, 10, 17, 17};
    case 'Y':
        return Rows{17, 17, 10, 4, 4, 4, 4};
    case 'Z':
        return Rows{31, 1, 2, 4, 8, 16, 31};
    case '0':
        return Rows{14, 17, 19, 21, 25, 17, 14};
    case '1':
        return Rows{4, 12, 4, 4, 4, 4, 14};
    case '2':
        return Rows{14, 17, 1, 2, 4, 8, 31};
    case '3':
        return Rows{30, 1, 1, 14, 1, 1, 30};
    case '4':
        return Rows{2, 6, 10, 18, 31, 2, 2};
    case '5':
        return Rows{31, 16, 16, 30, 1, 1, 30};
    case '6':
        return Rows{14, 16, 16, 30, 17, 17, 14};
    case '7':
        return Rows{31, 1, 2, 4, 8, 8, 8};
    case '8':
        return Rows{14, 17, 17, 14, 17, 17, 14};
    case '9':
        return Rows{14, 17, 17, 15, 1, 1, 14};
    case '-':
        return Rows{0, 0, 0, 31, 0, 0, 0};
    case '.':
        return Rows{0, 0, 0, 0, 0, 12, 12};
    case ':':
        return Rows{0, 12, 12, 0, 12, 12, 0};
    case '/':
        return Rows{1, 2, 2, 4, 8, 8, 16};
    case '\\':
        return Rows{16, 8, 8, 4, 2, 2, 1};
    case '_':
        return Rows{0, 0, 0, 0, 0, 0, 31};
    case '(':
        return Rows{6, 8, 8, 8, 8, 8, 6};
    case ')':
        return Rows{12, 2, 2, 2, 2, 2, 12};
    case '[':
        return Rows{14, 8, 8, 8, 8, 8, 14};
    case ']':
        return Rows{14, 2, 2, 2, 2, 2, 14};
    case '{':
        return Rows{6, 4, 4, 8, 4, 4, 6};
    case '}':
        return Rows{12, 4, 4, 2, 4, 4, 12};
    case '!':
        return Rows{4, 4, 4, 4, 4, 0, 4};
    case '?':
        return Rows{14, 17, 1, 2, 4, 0, 4};
    case ',':
        return Rows{0, 0, 0, 0, 12, 4, 8};
    case ';':
        return Rows{0, 12, 12, 0, 12, 4, 8};
    case '\'':
        return Rows{4, 4, 8, 0, 0, 0, 0};
    case '"':
        return Rows{10, 10, 0, 0, 0, 0, 0};
    case '`':
        return Rows{8, 4, 0, 0, 0, 0, 0};
    case '+':
        return Rows{0, 4, 4, 31, 4, 4, 0};
    case '=':
        return Rows{0, 0, 31, 0, 31, 0, 0};
    case '*':
        return Rows{0, 21, 14, 31, 14, 21, 0};
    case '#':
        return Rows{10, 10, 31, 10, 31, 10, 10};
    case '&':
        return Rows{12, 18, 20, 8, 21, 18, 13};
    case '%':
        return Rows{24, 25, 2, 4, 8, 19, 3};
    case '<':
        return Rows{2, 4, 8, 16, 8, 4, 2};
    case '>':
        return Rows{8, 4, 2, 1, 2, 4, 8};
    case '|':
        return Rows{4, 4, 4, 4, 4, 4, 4};
    case '~':
        return Rows{0, 0, 8, 21, 2, 0, 0};
    case '^':
        return Rows{4, 10, 17, 0, 0, 0, 0};
    case '@':
        return Rows{14, 17, 23, 21, 23, 16, 14};
    case '$':
        return Rows{4, 15, 20, 14, 5, 30, 4};
    default:
        return Rows{};
    }
}

[[nodiscard]] std::array<std::uint8_t, 64> MakeChevronGlyph(bool pointsUp)
{
    constexpr int glyphSize = 8;
    constexpr int samplesPerAxis = 4;
    constexpr float radius = 0.8F;
    const float outsideY = pointsUp ? 5.0F : 2.0F;
    const float pointY = pointsUp ? 2.0F : 5.0F;
    const std::array<std::array<float, 4>, 2> segments{{
        {1.0F, outsideY, 4.0F, pointY},
        {4.0F, pointY, 7.0F, outsideY},
    }};
    std::array<std::uint8_t, glyphSize * glyphSize> pixels{};

    for (int y = 0; y < glyphSize; ++y)
    {
        for (int x = 0; x < glyphSize; ++x)
        {
            int coveredSamples = 0;
            for (int sampleY = 0; sampleY < samplesPerAxis; ++sampleY)
            {
                for (int sampleX = 0; sampleX < samplesPerAxis; ++sampleX)
                {
                    const float pointX = static_cast<float>(x) +
                                         (static_cast<float>(sampleX) + 0.5F) / samplesPerAxis;
                    const float pointYSample =
                        static_cast<float>(y) +
                        (static_cast<float>(sampleY) + 0.5F) / samplesPerAxis;
                    for (const auto& segment : segments)
                    {
                        const float dx = segment[2] - segment[0];
                        const float dy = segment[3] - segment[1];
                        const float lengthSquared = dx * dx + dy * dy;
                        const float projection = std::clamp(
                            ((pointX - segment[0]) * dx + (pointYSample - segment[1]) * dy) /
                                lengthSquared,
                            0.0F, 1.0F);
                        const float nearestX = segment[0] + projection * dx;
                        const float nearestY = segment[1] + projection * dy;
                        const float distanceX = pointX - nearestX;
                        const float distanceY = pointYSample - nearestY;
                        if (distanceX * distanceX + distanceY * distanceY <= radius * radius)
                        {
                            ++coveredSamples;
                            break;
                        }
                    }
                }
            }
            const auto pixel = static_cast<std::size_t>(y * glyphSize + x);
            pixels[pixel] = static_cast<std::uint8_t>(
                (coveredSamples * 255 + samplesPerAxis * samplesPerAxis / 2) /
                (samplesPerAxis * samplesPerAxis));
        }
    }
    return pixels;
}

[[nodiscard]] GLuint MakeProgram(const char* vertexSource, const char* fragmentSource)
{
    const GLuint vertex = MakeShader(GL_VERTEX_SHADER, vertexSource);
    const GLuint fragment = MakeShader(GL_FRAGMENT_SHADER, fragmentSource);
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE)
    {
        glDeleteProgram(program);
        throw std::runtime_error("Failed to link 2D renderer shader");
    }
    return program;
}

void SetTextureParameters()
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

[[nodiscard]] memory::Vector<std::uint8_t> MakeFontAtlas()
{
    constexpr int columns = 16;
    constexpr int cellWidth = 8;
    constexpr int cellHeight = 8;
    constexpr int width = columns * cellWidth;
    constexpr int height = 7 * cellHeight;
    memory::Vector<std::uint8_t> pixels(static_cast<std::size_t>(width * height * 4), 0);

    for (int code = 32; code <= 126; ++code)
    {
        const int glyphIndex = code - 32;
        const int cellX = (glyphIndex % columns) * cellWidth;
        const int cellY = (glyphIndex / columns) * cellHeight;
        const char glyphCharacter = code >= 'a' && code <= 'z' ? static_cast<char>(code - 'a' + 'A')
                                                               : static_cast<char>(code);
        const auto rows = Glyph(glyphCharacter);
        for (std::size_t row = 0; row < rows.size(); ++row)
        {
            for (int column = 0; column < 5; ++column)
            {
                if ((rows[row] & static_cast<std::uint8_t>(1U << (4 - column))) == 0U)
                {
                    continue;
                }
                const int x = cellX + 1 + column;
                const int y = cellY + static_cast<int>(row);
                const auto pixel = static_cast<std::size_t>((y * width + x) * 4);
                pixels[pixel] = 255;
                pixels[pixel + 1] = 255;
                pixels[pixel + 2] = 255;
                pixels[pixel + 3] = 255;
            }
        }
    }
    const std::array<std::array<std::uint8_t, cellWidth * cellHeight>, 2> chevrons{
        MakeChevronGlyph(true), MakeChevronGlyph(false)};
    for (std::size_t index = 0; index < chevrons.size(); ++index)
    {
        const int glyphIndex = 95 + static_cast<int>(index);
        const int cellX = (glyphIndex % columns) * cellWidth;
        const int cellY = (glyphIndex / columns) * cellHeight;
        for (int y = 0; y < cellHeight; ++y)
        {
            for (int x = 0; x < cellWidth; ++x)
            {
                const auto pixel = static_cast<std::size_t>(((cellY + y) * width + cellX + x) * 4);
                pixels[pixel] = 255;
                pixels[pixel + 1] = 255;
                pixels[pixel + 2] = 255;
                pixels[pixel + 3] = chevrons[index][static_cast<std::size_t>(y * cellWidth + x)];
            }
        }
    }
    return pixels;
}
} // namespace

Renderer2D::Renderer2D()
{
    constexpr char vertexSource[] = R"(#version 460 core
    layout(location = 0) in vec2 position;
    layout(location = 1) in vec4 vertex_color;
    layout(location = 2) in vec2 texture_coordinate;
    layout(location = 3) in float texture_slot;
    layout(location = 4) in vec2 vertex_local_position;
    layout(location = 5) in vec2 vertex_shape_size;
    layout(location = 6) in vec2 vertex_shape_data;
    layout(location = 7) in float vertex_shape_parameter;
    uniform vec2 viewport;
    out vec4 color;
    out vec2 uv;
    flat out int texture_index;
    out vec2 local_position;
    flat out vec2 shape_size;
    flat out float shape_radius;
    flat out int shape_type;
    flat out float shape_parameter;
    void main() {
      vec2 normalized = vec2(position.x / viewport.x * 2.0 - 1.0,
                             1.0 - position.y / viewport.y * 2.0);
      gl_Position = vec4(normalized, 0.0, 1.0);
      color = vertex_color;
      uv = texture_coordinate;
      texture_index = int(texture_slot);
      local_position = vertex_local_position;
      shape_size = vertex_shape_size;
      shape_radius = vertex_shape_data.x;
      shape_type = int(vertex_shape_data.y);
      shape_parameter = vertex_shape_parameter;
    }
  )";
    constexpr char fragmentSource[] = R"(#version 460 core
    in vec4 color;
    in vec2 uv;
    flat in int texture_index;
    in vec2 local_position;
    flat in vec2 shape_size;
    flat in float shape_radius;
    flat in int shape_type;
    flat in float shape_parameter;
    uniform sampler2D textures[16];
    out vec4 output_color;
    vec4 SampleTexture() {
      switch (texture_index) {
        case 0: return texture(textures[0], uv);
        case 1: return texture(textures[1], uv);
        case 2: return texture(textures[2], uv);
        case 3: return texture(textures[3], uv);
        case 4: return texture(textures[4], uv);
        case 5: return texture(textures[5], uv);
        case 6: return texture(textures[6], uv);
        case 7: return texture(textures[7], uv);
        case 8: return texture(textures[8], uv);
        case 9: return texture(textures[9], uv);
        case 10: return texture(textures[10], uv);
        case 11: return texture(textures[11], uv);
        case 12: return texture(textures[12], uv);
        case 13: return texture(textures[13], uv);
        case 14: return texture(textures[14], uv);
        case 15: return texture(textures[15], uv);
        default: return vec4(1.0);
      }
    }
    float RoundedRectangleDistance() {
      vec2 half_size = shape_size * 0.5;
      vec2 q = abs(local_position - half_size) - half_size + vec2(shape_radius);
      return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - shape_radius;
    }
    float CapsuleDistance() {
      vec2 point = local_position - shape_size * 0.5;
      float half_segment = max(shape_size.x * 0.5 - shape_radius, 0.0);
      vec2 q = abs(point) - vec2(half_segment, 0.0);
      return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - shape_radius;
    }
    void main() {
      vec4 fragment_color = SampleTexture() * color;
      if (shape_type == 4) {
        float distance = RoundedRectangleDistance();
        float blur = max(shape_parameter, 0.0001);
        float falloff = 1.0 - smoothstep(-blur * 0.5, blur, distance);
        fragment_color.a *= falloff * falloff;
      } else if (shape_type != 0) {
        float distance = shape_type == 2 ? CapsuleDistance() : RoundedRectangleDistance();
        if (shape_type == 3) {
          float half_thickness = shape_parameter * 0.5;
          distance = abs(distance + half_thickness) - half_thickness;
        }
        float antialias = max(fwidth(distance), 0.0001);
        fragment_color.a *= 1.0 - smoothstep(-antialias, antialias, distance);
      }
      output_color = fragment_color;
    }
  )";
    program_ = MakeProgram(vertexSource, fragmentSource);
    viewportLocation_ = glGetUniformLocation(program_, "viewport");

    std::array<GLint, maxTextureSlots_> samplers{};
    for (std::size_t index = 0; index < samplers.size(); ++index)
    {
        samplers[index] = static_cast<GLint>(index);
    }
    glUseProgram(program_);
    glUniform1iv(glGetUniformLocation(program_, "textures[0]"),
                 static_cast<GLsizei>(samplers.size()), samplers.data());

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    memory::Vector<GLuint> indices(maxBatchQuads_ * 6);
    for (std::size_t quad = 0; quad < maxBatchQuads_; ++quad)
    {
        const auto vertex = static_cast<GLuint>(quad * 4);
        const auto index = quad * 6;
        indices[index] = vertex;
        indices[index + 1] = vertex + 1;
        indices[index + 2] = vertex + 2;
        indices[index + 3] = vertex + 2;
        indices[index + 4] = vertex + 3;
        indices[index + 5] = vertex;
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(GLuint)),
                 indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)),
                          reinterpret_cast<void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)),
                          reinterpret_cast<void*>(6 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)),
                          reinterpret_cast<void*>(8 * sizeof(float)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)),
                          reinterpret_cast<void*>(9 * sizeof(float)));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 2, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)),
                          reinterpret_cast<void*>(11 * sizeof(float)));
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 2, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)),
                          reinterpret_cast<void*>(13 * sizeof(float)));
    glEnableVertexAttribArray(7);
    glVertexAttribPointer(7, 1, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)),
                          reinterpret_cast<void*>(15 * sizeof(float)));
    vertices_.reserve(maxBatchQuads_ * 4);

    glGenTextures(1, &whiteTexture_);
    glBindTexture(GL_TEXTURE_2D, whiteTexture_);
    SetTextureParameters();
    constexpr std::array<std::uint8_t, 4> whitePixel{255, 255, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, whitePixel.data());
    ownedTextures_.push_back(whiteTexture_);

    const auto fontPixels = MakeFontAtlas();
    glGenTextures(1, &fontAtlas_);
    glBindTexture(GL_TEXTURE_2D, fontAtlas_);
    SetTextureParameters();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 128, 56, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 fontPixels.data());
    ownedTextures_.push_back(fontAtlas_);
    textureSlots_[0] = whiteTexture_;
    textureSlotCount_ = 1;
}

Renderer2D::~Renderer2D()
{
    glDeleteBuffers(1, &vbo_);
    glDeleteBuffers(1, &ebo_);
    glDeleteVertexArrays(1, &vao_);
    glDeleteProgram(program_);
    glDeleteTextures(static_cast<GLsizei>(ownedTextures_.size()), ownedTextures_.data());
}

void Renderer2D::BeginFrame(int width, int height, Color clearColor)
{
    viewportWidth_ = width;
    viewportHeight_ = height;
    vertices_.clear();
    quadCount_ = 0;
    textureSlots_[0] = whiteTexture_;
    textureSlotCount_ = 1;
    opacity_ = 1.0F;
    glViewport(0, 0, width, height);
    glClearColor(clearColor.r, clearColor.g, clearColor.b, clearColor.a);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer2D::Triangle(float ax, float ay, float bx, float by, float cx, float cy, Color color)
{
    AppendTriangle(ax, ay, bx, by, cx, cy, color);
}

void Renderer2D::Quad(float x, float y, float width, float height, Color color)
{
    AppendQuad(x, y, width, height, color);
}

void Renderer2D::StoreQuad(const std::array<Vertex, 4>& vertices)
{
    vertices_.insert(vertices_.end(), vertices.begin(), vertices.end());
    ++quadCount_;
}

void Renderer2D::EnsureBatchCapacity()
{
    if (quadCount_ == maxBatchQuads_)
    {
        FlushVertices();
    }
}

std::size_t Renderer2D::TextureSlot(GLuint texture)
{
    for (std::size_t index = 0; index < textureSlotCount_; ++index)
    {
        if (textureSlots_[index] == texture)
        {
            return index;
        }
    }
    if (textureSlotCount_ == maxTextureSlots_)
    {
        FlushVertices();
    }
    const std::size_t slot = textureSlotCount_;
    textureSlots_[textureSlotCount_++] = texture;
    return slot;
}

Renderer2D::Vertex Renderer2D::MakeVertex(float x, float y, Color color, float u, float v,
                                          float textureSlot, float localX, float localY,
                                          float shapeWidth, float shapeHeight, float radius,
                                          ShapeType shapeType, float shapeParameter) const
{
    return {x,
            y,
            color.r,
            color.g,
            color.b,
            color.a * opacity_,
            u,
            v,
            textureSlot,
            localX,
            localY,
            shapeWidth,
            shapeHeight,
            radius,
            static_cast<float>(shapeType),
            shapeParameter};
}

void Renderer2D::AppendRoundedShape(const RoundedShape& shape)
{
    if (shape.width <= 0.0F || shape.height <= 0.0F)
    {
        return;
    }
    EnsureBatchCapacity();
    const GLuint texture = shape.texture == 0 ? whiteTexture_ : shape.texture;
    const float textureSlot = static_cast<float>(TextureSlot(texture));
    const float spread = shape.spread;
    const float left = shape.x - spread;
    const float top = shape.y - spread;
    const float right = shape.x + shape.width + spread;
    const float bottom = shape.y + shape.height + spread;
    // Texture coordinates continue past the edges so the image stays aligned with the shape.
    const float u0 = -spread / shape.width;
    const float v0 = -spread / shape.height;
    const float u1 = 1.0F + spread / shape.width;
    const float v1 = 1.0F + spread / shape.height;
    const float radius = std::clamp(shape.radius, 0.0F, std::min(shape.width, shape.height) * 0.5F);
    StoreQuad({MakeVertex(left, top, shape.colors[0], u0, v0, textureSlot, -spread, -spread,
                          shape.width, shape.height, radius, shape.type, shape.parameter),
               MakeVertex(right, top, shape.colors[1], u1, v0, textureSlot, shape.width + spread,
                          -spread, shape.width, shape.height, radius, shape.type, shape.parameter),
               MakeVertex(right, bottom, shape.colors[2], u1, v1, textureSlot, shape.width + spread,
                          shape.height + spread, shape.width, shape.height, radius, shape.type,
                          shape.parameter),
               MakeVertex(left, bottom, shape.colors[3], u0, v1, textureSlot, -spread,
                          shape.height + spread, shape.width, shape.height, radius, shape.type,
                          shape.parameter)});
}

void Renderer2D::DrawRoundedOutline(float x, float y, float width, float height, float radius,
                                    float thickness, Color color)
{
    if (thickness <= 0.0F)
    {
        return;
    }
    AppendRoundedShape({x,
                        y,
                        width,
                        height,
                        radius,
                        thickness,
                        2.0F,
                        ShapeType::RoundedOutline,
                        {color, color, color, color},
                        0});
}

void Renderer2D::DrawShadow(float x, float y, float width, float height, float radius, float blur,
                            Color color)
{
    const float spread = std::max(2.0F, blur) + 2.0F;
    AppendRoundedShape({x,
                        y,
                        width,
                        height,
                        radius,
                        std::max(0.5F, blur),
                        spread,
                        ShapeType::Shadow,
                        {color, color, color, color},
                        0});
}

void Renderer2D::DrawGradient(float x, float y, float width, float height, float radius,
                              Color start, Color end, bool horizontal)
{
    const std::array<Color, 4> colors = horizontal ? std::array<Color, 4>{start, end, end, start}
                                                   : std::array<Color, 4>{start, start, end, end};
    AppendRoundedShape({x, y, width, height, radius, 0.0F, radius > 0.0F ? 2.0F : 0.0F,
                        radius > 0.0F ? ShapeType::RoundedQuad : ShapeType::Solid, colors, 0});
}

void Renderer2D::DrawImage(GLuint image, float x, float y, float width, float height, Color tint,
                           float radius)
{
    AppendRoundedShape({x,
                        y,
                        width,
                        height,
                        radius,
                        0.0F,
                        radius > 0.0F ? 2.0F : 0.0F,
                        radius > 0.0F ? ShapeType::RoundedQuad : ShapeType::Solid,
                        {tint, tint, tint, tint},
                        image});
}

void Renderer2D::DeleteImage(GLuint image)
{
    if (image == 0 || image == whiteTexture_ || image == fontAtlas_)
    {
        return;
    }
    const auto owned = std::find(ownedTextures_.begin(), ownedTextures_.end(), image);
    if (owned == ownedTextures_.end())
    {
        return;
    }
    // A queued quad may still sample the texture, so draw it before the texture goes away.
    FlushVertices();
    glDeleteTextures(1, &image);
    ownedTextures_.erase(owned);
}

void Renderer2D::SetOpacity(float opacity)
{
    opacity_ = std::clamp(opacity, 0.0F, 1.0F);
}

float Renderer2D::Opacity() const
{
    return opacity_;
}

float Renderer2D::MeasureText(std::string_view text, float scale, FontWeight weight)
{
    if (text.empty())
    {
        return 0.0F;
    }
    const float width = (static_cast<float>(text.size()) * 6.0F - 1.0F) * scale;
    return weight == FontWeight::Bold ? width + BoldOffset(scale) : width;
}

float Renderer2D::BoldOffset(float scale)
{
    return std::max(1.0F, std::round(scale * 0.4F));
}

void Renderer2D::AppendQuad(float x, float y, float width, float height, Color color)
{
    EnsureBatchCapacity();
    StoreQuad({MakeVertex(x, y, color, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, width, height, 0.0F,
                          ShapeType::Solid),
               MakeVertex(x + width, y, color, 1.0F, 0.0F, 0.0F, width, 0.0F, width, height, 0.0F,
                          ShapeType::Solid),
               MakeVertex(x + width, y + height, color, 1.0F, 1.0F, 0.0F, width, height, width,
                          height, 0.0F, ShapeType::Solid),
               MakeVertex(x, y + height, color, 0.0F, 1.0F, 0.0F, 0.0F, height, width, height, 0.0F,
                          ShapeType::Solid)});
}

void Renderer2D::AppendRoundedQuad(float x, float y, float width, float height, float radius,
                                   Color color)
{
    if (radius <= 0.0F)
    {
        AppendQuad(x, y, width, height, color);
        return;
    }
    EnsureBatchCapacity();
    constexpr float fringe = 2.0F;
    StoreQuad(
        {MakeVertex(x - fringe, y - fringe, color, 0.0F, 0.0F, 0.0F, -fringe, -fringe, width,
                    height, radius, ShapeType::RoundedQuad),
         MakeVertex(x + width + fringe, y - fringe, color, 1.0F, 0.0F, 0.0F, width + fringe,
                    -fringe, width, height, radius, ShapeType::RoundedQuad),
         MakeVertex(x + width + fringe, y + height + fringe, color, 1.0F, 1.0F, 0.0F,
                    width + fringe, height + fringe, width, height, radius, ShapeType::RoundedQuad),
         MakeVertex(x - fringe, y + height + fringe, color, 0.0F, 1.0F, 0.0F, -fringe,
                    height + fringe, width, height, radius, ShapeType::RoundedQuad)});
}

void Renderer2D::AppendTriangle(float ax, float ay, float bx, float by, float cx, float cy,
                                Color color)
{
    EnsureBatchCapacity();
    const Vertex a =
        MakeVertex(ax, ay, color, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, ShapeType::Solid);
    const Vertex b =
        MakeVertex(bx, by, color, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, ShapeType::Solid);
    const Vertex c =
        MakeVertex(cx, cy, color, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, ShapeType::Solid);
    StoreQuad({a, b, c, c});
}

void Renderer2D::AppendTexturedQuad(float x, float y, float width, float height, Color color,
                                    GLuint texture, float u0, float v0, float u1, float v1)
{
    EnsureBatchCapacity();
    const float textureSlot = static_cast<float>(TextureSlot(texture));
    StoreQuad({MakeVertex(x, y, color, u0, v0, textureSlot, 0.0F, 0.0F, width, height, 0.0F,
                          ShapeType::Solid),
               MakeVertex(x + width, y, color, u1, v0, textureSlot, width, 0.0F, width, height,
                          0.0F, ShapeType::Solid),
               MakeVertex(x + width, y + height, color, u1, v1, textureSlot, width, height, width,
                          height, 0.0F, ShapeType::Solid),
               MakeVertex(x, y + height, color, u0, v1, textureSlot, 0.0F, height, width, height,
                          0.0F, ShapeType::Solid)});
}

void Renderer2D::DrawQuad(float x, float y, float width, float height, Color color)
{
    Quad(x, y, width, height, color);
}

void Renderer2D::DrawRoundedQuad(float x, float y, float width, float height, float radius,
                                 Color color)
{
    const float maxRadius = std::max(0.0F, std::min(width, height) * 0.5F);
    AppendRoundedQuad(x, y, width, height, std::clamp(radius, 0.0F, maxRadius), color);
}

void Renderer2D::DrawLine(float x1, float y1, float x2, float y2, float thickness, Color color)
{
    const float dx = x2 - x1, dy = y2 - y1;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length == 0.0F || thickness <= 0.0F)
    {
        return;
    }
    const float radius = thickness * 0.5F;
    const float directionX = dx / length;
    const float directionY = dy / length;
    constexpr float fringe = 2.0F;
    const float geometryRadius = radius + fringe;
    const float normalX = -directionY * geometryRadius;
    const float normalY = directionX * geometryRadius;
    const float startX = x1 - directionX * geometryRadius;
    const float startY = y1 - directionY * geometryRadius;
    const float endX = x2 + directionX * geometryRadius;
    const float endY = y2 + directionY * geometryRadius;
    const float shapeWidth = length + thickness;

    EnsureBatchCapacity();
    StoreQuad(
        {MakeVertex(startX + normalX, startY + normalY, color, 0.0F, 0.0F, 0.0F, -fringe, -fringe,
                    shapeWidth, thickness, radius, ShapeType::Line),
         MakeVertex(endX + normalX, endY + normalY, color, 1.0F, 0.0F, 0.0F, shapeWidth + fringe,
                    -fringe, shapeWidth, thickness, radius, ShapeType::Line),
         MakeVertex(endX - normalX, endY - normalY, color, 1.0F, 1.0F, 0.0F, shapeWidth + fringe,
                    thickness + fringe, shapeWidth, thickness, radius, ShapeType::Line),
         MakeVertex(startX - normalX, startY - normalY, color, 0.0F, 1.0F, 0.0F, -fringe,
                    thickness + fringe, shapeWidth, thickness, radius, ShapeType::Line)});
}

void Renderer2D::DrawCircle(float x, float y, float radius, Color color)
{
    constexpr int segments = 48;
    for (int i = 0; i < segments; ++i)
    {
        const float a = static_cast<float>(i) * 6.28318530718F / static_cast<float>(segments);
        const float b = static_cast<float>(i + 1) * 6.28318530718F / static_cast<float>(segments);
        Triangle(x, y, x + radius * std::cos(a), y + radius * std::sin(a), x + radius * std::cos(b),
                 y + radius * std::sin(b), color);
    }
}

void Renderer2D::DrawTriangle(float ax, float ay, float bx, float by, float cx, float cy,
                              Color color)
{
    Triangle(ax, ay, bx, by, cx, cy, color);
}

void Renderer2D::DrawText(float x, float y, float scale, std::string_view text, Color color,
                          FontWeight weight)
{
    const float boldOffset = weight == FontWeight::Bold ? BoldOffset(scale) : 0.0F;
    // Whole-pixel origins keep the bitmap glyphs crisp under nearest-neighbour sampling.
    x = std::round(x);
    y = std::round(y);
    float cursor = x;
    for (char ch : text)
    {
        const auto code = static_cast<unsigned char>(ch);
        if (code == static_cast<unsigned char>(' '))
        {
            cursor += 6.0F * scale;
            continue;
        }
        const int glyphCode = code >= 'a' && code <= 'z' ? code - 'a' + 'A' : code;
        const int safeGlyphCode = glyphCode >= 32 && glyphCode <= 126 ? glyphCode : '?';
        const auto glyphRows = Glyph(static_cast<char>(safeGlyphCode));
        if (std::none_of(glyphRows.begin(), glyphRows.end(),
                         [](std::uint8_t row) { return row != 0; }))
        {
            cursor += 6.0F * scale;
            continue;
        }
        const int glyphIndex = safeGlyphCode - 32;
        constexpr float atlasWidth = 128.0F;
        constexpr float atlasHeight = 56.0F;
        constexpr float cellWidth = 8.0F;
        constexpr float cellHeight = 8.0F;
        constexpr int columns = 16;
        const float cellX =
            static_cast<float>((glyphIndex % columns) * static_cast<int>(cellWidth));
        const float cellY =
            static_cast<float>((glyphIndex / columns) * static_cast<int>(cellHeight));
        const float u0 = (cellX + 1.0F) / atlasWidth;
        const float v0 = cellY / atlasHeight;
        const float u1 = (cellX + 6.0F) / atlasWidth;
        const float v1 = (cellY + 7.0F) / atlasHeight;
        AppendTexturedQuad(cursor, y, 5.0F * scale, 7.0F * scale, color, fontAtlas_, u0, v0, u1,
                           v1);
        if (boldOffset > 0.0F)
        {
            AppendTexturedQuad(cursor + boldOffset, y, 5.0F * scale, 7.0F * scale, color,
                               fontAtlas_, u0, v0, u1, v1);
        }
        cursor += 6.0F * scale;
    }
}

void Renderer2D::DrawBitmapIcon(BitmapIcon icon, float x, float y, float size, Color color)
{
    if (size <= 0.0F)
    {
        return;
    }
    const int glyphIndex = icon == BitmapIcon::ChevronUp ? 95 : 96;
    constexpr float atlasWidth = 128.0F;
    constexpr float atlasHeight = 56.0F;
    constexpr int columns = 16;
    constexpr int cellSize = 8;
    const float cellX = static_cast<float>((glyphIndex % columns) * cellSize);
    const float cellY = static_cast<float>((glyphIndex / columns) * cellSize);
    AppendTexturedQuad(x, y, size, size, color, fontAtlas_, cellX / atlasWidth, cellY / atlasHeight,
                       (cellX + cellSize) / atlasWidth, (cellY + cellSize) / atlasHeight);
}

void Renderer2D::Flush()
{
    FlushVertices();
}

void Renderer2D::EndFrame()
{
    FlushVertices();
}

void Renderer2D::FlushVertices()
{
    if (quadCount_ == 0)
    {
        return;
    }
    glUseProgram(program_);
    glUniform2f(viewportLocation_, static_cast<float>(viewportWidth_),
                static_cast<float>(viewportHeight_));
    for (std::size_t index = 0; index < textureSlotCount_; ++index)
    {
        glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(index));
        glBindTexture(GL_TEXTURE_2D, textureSlots_[index]);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(Vertex)),
                 vertices_.data(), GL_STREAM_DRAW);
    glBindVertexArray(vao_);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(quadCount_ * 6), GL_UNSIGNED_INT, nullptr);
    vertices_.clear();
    quadCount_ = 0;
    textureSlots_[0] = whiteTexture_;
    textureSlotCount_ = 1;
}

GLuint Renderer2D::LoadImage(std::string_view path)
{
    memory::String arenaPath(path);
    std::ifstream file(arenaPath.c_str(), std::ios::binary);
    if (!file)
    {
        throw std::runtime_error(memory::Concatenate("Could not open image asset: ", path).c_str());
    }
    memory::String magic;
    int width = 0, height = 0, maxValue = 0;
    file >> magic >> width >> height >> maxValue;
    file.get();
    if (magic != "P6" || width <= 0 || height <= 0 || maxValue != 255)
    {
        throw std::runtime_error(
            memory::Concatenate("Image must be a valid 8-bit P6 PPM: ", path).c_str());
    }
    const std::size_t byteCount =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3U;
    memory::Vector<unsigned char> pixels(byteCount);
    file.read(reinterpret_cast<char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
    if (!file)
    {
        throw std::runtime_error(memory::Concatenate("Truncated image asset: ", path).c_str());
    }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    SetTextureParameters();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE,
                 pixels.data());
    ownedTextures_.push_back(texture);
    return texture;
}

GLuint Renderer2D::CreateImage(int width, int height, const void* pixels)
{
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    SetTextureParameters();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
    ownedTextures_.push_back(texture);
    return texture;
}

void Renderer2D::UpdateImage(GLuint image, int width, int height, const void* pixels)
{
    glBindTexture(GL_TEXTURE_2D, image);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
}

void Renderer2D::DrawImage(GLuint image, float x, float y, float width, float height)
{
    AppendTexturedQuad(x, y, width, height, {1, 1, 1, 1}, image, 0.0F, 0.0F, 1.0F, 1.0F);
}
} // namespace gba
