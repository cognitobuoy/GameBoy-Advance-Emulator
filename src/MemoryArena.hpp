#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>
#include <new>

namespace gba::memory
{
struct Usage
{
    std::size_t reservedBytes;
    std::size_t committedBytes;
    std::size_t inUseBytes;
    std::size_t peakInUseBytes;
    std::size_t liveAllocations;
    std::size_t totalAllocations;
};

[[nodiscard]] Usage GetUsage() noexcept;
[[nodiscard]] void* Allocate(std::size_t size, std::size_t alignment);
void Deallocate(void* allocation) noexcept;

template <typename T>
class Allocator
{
  public:
    using value_type = T;
    using is_always_equal = std::true_type;
    using propagate_on_container_move_assignment = std::true_type;

    Allocator() noexcept = default;

    template <typename U>
    Allocator(const Allocator<U>&) noexcept
    {
    }

    [[nodiscard]] T* allocate(std::size_t count)
    {
        if (count > static_cast<std::size_t>(-1) / sizeof(T))
        {
            throw std::bad_array_new_length();
        }
        return static_cast<T*>(Allocate(count * sizeof(T), alignof(T)));
    }

    void deallocate(T* allocation, std::size_t) noexcept
    {
        Deallocate(allocation);
    }
};

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(const Allocator<T>&, const Allocator<U>&) noexcept
{
    return true;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool operator!=(const Allocator<T>&, const Allocator<U>&) noexcept
{
    return false;
}

using String = std::basic_string<char, std::char_traits<char>, Allocator<char>>;
using WString = std::basic_string<wchar_t, std::char_traits<wchar_t>, Allocator<wchar_t>>;
using StringView = std::string_view;

struct StringHash
{
    using is_transparent = void;

    template <typename T>
    [[nodiscard]] std::size_t operator()(const T& value) const noexcept
    {
        return std::hash<StringView>{}(StringView(value));
    }
};

struct StringEqual
{
    using is_transparent = void;

    template <typename Left, typename Right>
    [[nodiscard]] bool operator()(const Left& left, const Right& right) const noexcept
    {
        return StringView(left) == StringView(right);
    }
};

[[nodiscard]] inline String Concatenate(StringView left, StringView right)
{
    String result;
    result.reserve(left.size() + right.size());
    result.append(left);
    result.append(right);
    return result;
}

template <typename T>
using Vector = std::vector<T, Allocator<T>>;

template <typename Key, typename Value, typename Hash = std::hash<Key>,
          typename Equal = std::equal_to<Key>>
using UnorderedMap = std::unordered_map<Key, Value, Hash, Equal,
                                        Allocator<std::pair<const Key, Value>>>;

template <typename T>
struct Deleter
{
    void operator()(T* object) const noexcept
    {
        if (object != nullptr)
        {
            std::destroy_at(object);
            Deallocate(object);
        }
    }
};

template <typename T>
using UniquePtr = std::unique_ptr<T, Deleter<T>>;

template <typename T, typename... Arguments>
[[nodiscard]] UniquePtr<T> MakeUnique(Arguments&&... arguments)
{
    void* storage = Allocate(sizeof(T), alignof(T));
    try
    {
        return UniquePtr<T>(std::construct_at(static_cast<T*>(storage),
                                              std::forward<Arguments>(arguments)...));
    }
    catch (...)
    {
        Deallocate(storage);
        throw;
    }
}
} // namespace gba::memory
