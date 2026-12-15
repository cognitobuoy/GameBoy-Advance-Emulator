#pragma once

#include "MemoryArena.hpp"

#include <cstddef>
#include <string_view>

namespace gba
{
enum class TextEditKey
{
    Backspace,
    Delete,
    Left,
    Right,
    Home,
    End
};

// Editable UTF-8 text with a byte-offset cursor that always sits on a code point boundary.
// It holds no rendering state, so text fields and tests share the same editing rules.
class TextEdit
{
  public:
    TextEdit() = default;
    explicit TextEdit(std::size_t maxBytes) : maxBytes_(maxBytes) {}

    [[nodiscard]] const memory::String& Text() const
    {
        return text_;
    }
    [[nodiscard]] std::size_t Cursor() const
    {
        return cursor_;
    }
    // The number of code points before the cursor, used to place the caret.
    [[nodiscard]] std::size_t CursorColumn() const;
    [[nodiscard]] std::size_t Columns() const;
    [[nodiscard]] bool Empty() const
    {
        return text_.empty();
    }
    // Replaces the text and moves the cursor to the end.
    void SetText(std::string_view text);
    void Clear();
    // Moves the cursor to just before the code point at column, or to the end.
    void SetCursorColumn(std::size_t column);
    // Inserts a printable code point at the cursor. Returns false when it is rejected because
    // it is a control character, an invalid code point, or would exceed the size limit.
    [[nodiscard]] bool Insert(char32_t codepoint);
    // Applies an editing key. Returns true when the text or the cursor changed.
    [[nodiscard]] bool Apply(TextEditKey key);

  private:
    [[nodiscard]] std::size_t PreviousBoundary(std::size_t offset) const;
    [[nodiscard]] std::size_t NextBoundary(std::size_t offset) const;

    memory::String text_;
    std::size_t cursor_{0};
    std::size_t maxBytes_{4096};
};
} // namespace gba
