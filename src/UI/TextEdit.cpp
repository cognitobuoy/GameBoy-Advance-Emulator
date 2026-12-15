#include "UI/TextEdit.hpp"

#include <algorithm>
#include <array>

namespace gba
{
namespace
{
[[nodiscard]] bool IsContinuationByte(char character)
{
    return (static_cast<unsigned char>(character) & 0xC0U) == 0x80U;
}

[[nodiscard]] std::size_t CountCodePoints(std::string_view text)
{
    std::size_t count = 0;
    for (const char character : text)
    {
        if (!IsContinuationByte(character))
        {
            ++count;
        }
    }
    return count;
}
} // namespace

std::size_t TextEdit::CursorColumn() const
{
    return CountCodePoints(std::string_view(text_).substr(0, cursor_));
}

std::size_t TextEdit::Columns() const
{
    return CountCodePoints(text_);
}

void TextEdit::SetText(std::string_view text)
{
    std::size_t length = std::min(text.size(), maxBytes_);
    // When the limit falls inside a character, drop that whole character.
    while (length > 0 && length < text.size() && IsContinuationByte(text[length]))
    {
        --length;
    }
    text_.assign(text.substr(0, length));
    cursor_ = text_.size();
}

void TextEdit::Clear()
{
    text_.clear();
    cursor_ = 0;
}

void TextEdit::SetCursorColumn(std::size_t column)
{
    cursor_ = 0;
    while (column > 0 && cursor_ < text_.size())
    {
        cursor_ = NextBoundary(cursor_);
        --column;
    }
}

bool TextEdit::Insert(char32_t codepoint)
{
    if (codepoint < 0x20U || codepoint == 0x7FU || (codepoint >= 0x80U && codepoint < 0xA0U) ||
        (codepoint >= 0xD800U && codepoint <= 0xDFFFU) || codepoint > 0x10FFFFU)
    {
        return false;
    }
    std::array<char, 4> encoded{};
    std::size_t length = 0;
    if (codepoint <= 0x7FU)
    {
        encoded[0] = static_cast<char>(codepoint);
        length = 1;
    }
    else if (codepoint <= 0x7FFU)
    {
        encoded[0] = static_cast<char>(0xC0U | (codepoint >> 6U));
        encoded[1] = static_cast<char>(0x80U | (codepoint & 0x3FU));
        length = 2;
    }
    else if (codepoint <= 0xFFFFU)
    {
        encoded[0] = static_cast<char>(0xE0U | (codepoint >> 12U));
        encoded[1] = static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3FU));
        encoded[2] = static_cast<char>(0x80U | (codepoint & 0x3FU));
        length = 3;
    }
    else
    {
        encoded[0] = static_cast<char>(0xF0U | (codepoint >> 18U));
        encoded[1] = static_cast<char>(0x80U | ((codepoint >> 12U) & 0x3FU));
        encoded[2] = static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3FU));
        encoded[3] = static_cast<char>(0x80U | (codepoint & 0x3FU));
        length = 4;
    }
    if (text_.size() + length > maxBytes_)
    {
        return false;
    }
    text_.insert(cursor_, encoded.data(), length);
    cursor_ += length;
    return true;
}

bool TextEdit::Apply(TextEditKey key)
{
    const std::size_t previousCursor = cursor_;
    switch (key)
    {
    case TextEditKey::Backspace:
        if (cursor_ == 0)
        {
            return false;
        }
        {
            const std::size_t start = PreviousBoundary(cursor_);
            text_.erase(start, cursor_ - start);
            cursor_ = start;
        }
        return true;
    case TextEditKey::Delete:
        if (cursor_ >= text_.size())
        {
            return false;
        }
        text_.erase(cursor_, NextBoundary(cursor_) - cursor_);
        return true;
    case TextEditKey::Left:
        cursor_ = PreviousBoundary(cursor_);
        break;
    case TextEditKey::Right:
        cursor_ = NextBoundary(cursor_);
        break;
    case TextEditKey::Home:
        cursor_ = 0;
        break;
    case TextEditKey::End:
        cursor_ = text_.size();
        break;
    }
    return cursor_ != previousCursor;
}

std::size_t TextEdit::PreviousBoundary(std::size_t offset) const
{
    if (offset == 0)
    {
        return 0;
    }
    --offset;
    while (offset > 0 && IsContinuationByte(text_[offset]))
    {
        --offset;
    }
    return offset;
}

std::size_t TextEdit::NextBoundary(std::size_t offset) const
{
    if (offset >= text_.size())
    {
        return text_.size();
    }
    ++offset;
    while (offset < text_.size() && IsContinuationByte(text_[offset]))
    {
        ++offset;
    }
    return offset;
}
} // namespace gba
