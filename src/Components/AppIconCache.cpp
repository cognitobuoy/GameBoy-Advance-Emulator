#include "Components/AppIconCache.hpp"

#include "UI/Renderer2D.hpp"

#include <algorithm>

namespace gba::components
{
AppIconCache::~AppIconCache()
{
    Clear();
}

void AppIconCache::SetColors(const AppIconColors& colors)
{
    if (hasColors_ && colors == colors_)
    {
        return;
    }
    Clear();
    colors_ = colors;
    hasColors_ = true;
}

GLuint AppIconCache::Texture(int size)
{
    if (!hasColors_ || size <= 0)
    {
        return 0;
    }
    const auto found = std::find_if(entries_.begin(), entries_.end(),
                                    [size](const Entry& entry) { return entry.size == size; });
    if (found != entries_.end())
    {
        return found->texture;
    }
    if (entries_.size() >= maxEntries_)
    {
        // The oldest size is the least likely to be drawn again.
        renderer_.DeleteImage(entries_.front().texture);
        entries_.erase(entries_.begin());
    }
    const auto pixels = RenderAppIcon(size, colors_, PixelOrder::Bgra);
    const GLuint texture = renderer_.CreateImage(size, size, pixels.data());
    entries_.push_back({size, texture});
    return texture;
}

void AppIconCache::Clear()
{
    for (const Entry& entry : entries_)
    {
        renderer_.DeleteImage(entry.texture);
    }
    entries_.clear();
}
} // namespace gba::components
