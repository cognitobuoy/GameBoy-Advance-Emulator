#include "MemoryArena.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace
{
using gba::memory::Allocate;
using gba::memory::Deallocate;
using gba::memory::GetUsage;

// Pointers are kept in a fixed array so the bookkeeping itself does not allocate.
constexpr std::size_t maxFrameObjects = 64;

struct FrameObjects
{
    std::array<void*, maxFrameObjects> pointers{};
    std::size_t count{0};

    void Add(void* pointer)
    {
        pointers[count++] = pointer;
    }
    void Release()
    {
        for (std::size_t index = 0; index < count; ++index)
        {
            Deallocate(pointers[index]);
        }
        count = 0;
    }
};

// One UI-like frame: the previous frame's objects are released, then objects that live until
// the next frame are made in between short-lived temporaries, as when a frame fills a widget
// map while building strings for each widget.
void RunFrame(FrameObjects& objects, std::size_t frame)
{
    objects.Release();
    for (std::size_t index = 0; index < 24U; ++index)
    {
        void* proxy = Allocate(16U, alignof(std::max_align_t));
        void* text = Allocate(32U + 16U * ((frame + index) % 4U), alignof(std::max_align_t));
        objects.Add(Allocate(40U, alignof(std::max_align_t)));
        Deallocate(text);
        Deallocate(proxy);
    }
}
} // namespace

TEST_CASE("Arena reuses freed memory for repeated allocations")
{
    const auto before = GetUsage();
    for (int iteration = 0; iteration < 10000; ++iteration)
    {
        void* block = Allocate(256U, alignof(std::max_align_t));
        Deallocate(block);
    }
    const auto after = GetUsage();
    REQUIRE(after.inUseBytes == before.inUseBytes);
    REQUIRE(after.liveAllocations == before.liveAllocations);
    REQUIRE(after.committedBytes <= before.committedBytes + 4096U);
}

TEST_CASE("Arena memory stays flat when frame objects mix with temporaries")
{
    FrameObjects objects;
    for (std::size_t frame = 0; frame < 200U; ++frame)
    {
        RunFrame(objects, frame);
    }
    const auto settled = GetUsage();
    for (std::size_t frame = 200U; frame < 20000U; ++frame)
    {
        RunFrame(objects, frame);
    }
    const auto after = GetUsage();
    objects.Release();

    // The same amount of memory is live every frame, so the committed range must not creep.
    REQUIRE(after.inUseBytes == settled.inUseBytes);
    REQUIRE(after.committedBytes <= settled.committedBytes + 16U * 1024U);
}

TEST_CASE("Arena coalesces freed neighbors and returns the free tail")
{
    const auto before = GetUsage();
    constexpr std::size_t count = 256;
    std::array<void*, count> blocks{};
    for (auto& block : blocks)
    {
        block = Allocate(4096U, alignof(std::max_align_t));
    }
    REQUIRE(GetUsage().inUseBytes == before.inUseBytes + count * 4096U);
    // Free every other block first so the rest must merge with neighbors on both sides.
    for (std::size_t index = 0; index < count; index += 2U)
    {
        Deallocate(blocks[index]);
    }
    for (std::size_t index = 1; index < count; index += 2U)
    {
        Deallocate(blocks[index]);
    }
    const auto after = GetUsage();
    REQUIRE(after.inUseBytes == before.inUseBytes);
    // Freed pages go back to the system, apart from the arena's 256 KiB of slack.
    REQUIRE(after.committedBytes <= before.committedBytes + 256U * 1024U + 4096U);
    REQUIRE(after.committedBytes < before.committedBytes + count * 4096U);

    // The merged space is one block again: a single allocation of all of it fits in place.
    void* large = Allocate(count * 4096U, alignof(std::max_align_t));
    REQUIRE(GetUsage().committedBytes <= before.committedBytes + count * 4096U + 2U * 4096U);
    Deallocate(large);
}

TEST_CASE("Arena honors large alignments")
{
    for (const std::size_t alignment : {16U, 64U, 256U, 4096U})
    {
        void* filler = Allocate(24U, alignof(std::max_align_t));
        void* aligned = Allocate(100U, alignment);
        REQUIRE(reinterpret_cast<std::uintptr_t>(aligned) % alignment == 0U);
        Deallocate(filler);
        Deallocate(aligned);
    }
}
