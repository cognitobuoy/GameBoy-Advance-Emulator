#include "MemoryArena.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <new>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace gba::memory
{
namespace
{
constexpr std::size_t arenaCapacity =
    sizeof(void*) >= 8U ? 1024U * 1024U * 1024U : 128U * 1024U * 1024U;
constexpr std::uint64_t allocationMarker = 0x4742414152454E41ULL;
// Free space kept committed past the last live block, so allocations that come and go at the
// top of the arena every frame do not commit and decommit pages each time.
constexpr std::size_t decommitSlack = 256U * 1024U;

struct alignas(std::max_align_t) Block
{
    std::size_t size{};
    Block* previousPhysical{};
    Block* nextPhysical{};
    Block* previousFree{};
    Block* nextFree{};
    bool isFree{true};
};

struct AllocationHeader
{
    Block* block{};
    std::size_t requestedSize{};
    std::uint64_t marker{};
};

[[nodiscard]] std::size_t AlignUp(std::size_t value, std::size_t alignment)
{
    if (value > std::numeric_limits<std::size_t>::max() - (alignment - 1U))
    {
        return std::numeric_limits<std::size_t>::max();
    }
    return (value + alignment - 1U) & ~(alignment - 1U);
}

[[nodiscard]] std::uintptr_t AlignAddress(std::uintptr_t value, std::size_t alignment)
{
    const auto remainder = value % alignment;
    return remainder == 0U ? value : value + (alignment - remainder);
}

class Arena
{
  public:
    Arena()
    {
#if defined(_WIN32)
        SYSTEM_INFO systemInfo{};
        GetSystemInfo(&systemInfo);
        pageSize_ = static_cast<std::size_t>(systemInfo.dwPageSize);
        base_ = static_cast<std::byte*>(
            VirtualAlloc(nullptr, arenaCapacity, MEM_RESERVE, PAGE_NOACCESS));
#else
        const long pageSize = sysconf(_SC_PAGESIZE);
        if (pageSize <= 0)
        {
            throw std::bad_alloc();
        }
        pageSize_ = static_cast<std::size_t>(pageSize);
        void* reservation =
            mmap(nullptr, arenaCapacity, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (reservation != MAP_FAILED)
        {
            base_ = static_cast<std::byte*>(reservation);
        }
#endif
        if (base_ == nullptr || pageSize_ == 0U || !Commit(pageSize_))
        {
            throw std::bad_alloc();
        }

        auto* firstBlock = std::construct_at(reinterpret_cast<Block*>(base_));
        firstBlock->size = arenaCapacity;
        firstBlock->isFree = true;
        freeHead_ = firstBlock;
    }

    [[nodiscard]] void* Allocate(std::size_t requestedSize, std::size_t requestedAlignment)
    {
        const std::size_t size = std::max<std::size_t>(requestedSize, 1U);
        const std::size_t alignment = std::max(requestedAlignment, alignof(std::max_align_t));
        if ((alignment & (alignment - 1U)) != 0U || size > arenaCapacity)
        {
            throw std::bad_alloc();
        }

        std::lock_guard lock(mutex_);
        for (Block* block = freeHead_; block != nullptr; block = block->nextFree)
        {
            const auto blockAddress = reinterpret_cast<std::uintptr_t>(block);
            const auto payloadAddress =
                AlignAddress(blockAddress + sizeof(Block) + sizeof(AllocationHeader), alignment);
            const auto baseAddress = reinterpret_cast<std::uintptr_t>(base_);
            if (payloadAddress < blockAddress || payloadAddress < baseAddress ||
                payloadAddress > baseAddress + arenaCapacity ||
                size > baseAddress + arenaCapacity - payloadAddress)
            {
                continue;
            }
            const auto endAddress = payloadAddress + size;
            const std::size_t usedSize =
                AlignUp(static_cast<std::size_t>(endAddress - blockAddress), alignof(Block));
            if (usedSize == std::numeric_limits<std::size_t>::max() || usedSize > block->size)
            {
                continue;
            }

            const std::size_t remainderSize = block->size - usedSize;
            const bool split = remainderSize >= sizeof(Block) + alignof(std::max_align_t);
            const std::size_t allocatedBlockSize = split ? usedSize : block->size;
            const auto blockOffset =
                static_cast<std::size_t>(blockAddress - reinterpret_cast<std::uintptr_t>(base_));
            // Keep the remainder header committed too. It can begin on the next page
            // when the allocation ends exactly at a page boundary.
            const std::size_t committedEnd =
                blockOffset + allocatedBlockSize + (split ? sizeof(Block) : 0U);
            if (!Commit(committedEnd))
            {
                throw std::bad_alloc();
            }

            if (split)
            {
                auto* remainder = std::construct_at(reinterpret_cast<Block*>(
                    reinterpret_cast<std::byte*>(block) + allocatedBlockSize));
                remainder->size = remainderSize;
                remainder->previousPhysical = block;
                remainder->nextPhysical = block->nextPhysical;
                remainder->isFree = true;
                if (remainder->nextPhysical != nullptr)
                {
                    remainder->nextPhysical->previousPhysical = remainder;
                }
                block->nextPhysical = remainder;
                block->size = allocatedBlockSize;
                // The remainder takes the block's place, which keeps the list in address order.
                ReplaceFree(block, remainder);
            }
            else
            {
                RemoveFree(block);
            }
            block->isFree = false;

            auto* allocationHeader = std::construct_at(
                reinterpret_cast<AllocationHeader*>(payloadAddress - sizeof(AllocationHeader)));
            allocationHeader->block = block;
            allocationHeader->requestedSize = size;
            allocationHeader->marker = allocationMarker;
            inUseBytes_ += size;
            peakInUseBytes_ = std::max(peakInUseBytes_, inUseBytes_);
            ++liveAllocations_;
            ++totalAllocations_;
            return reinterpret_cast<void*>(payloadAddress);
        }
        throw std::bad_alloc();
    }

    void Deallocate(void* allocation) noexcept
    {
        if (allocation == nullptr)
        {
            return;
        }

        const auto address = reinterpret_cast<std::uintptr_t>(allocation);
        const auto baseAddress = reinterpret_cast<std::uintptr_t>(base_);
        if (address < baseAddress + sizeof(AllocationHeader) ||
            address >= baseAddress + arenaCapacity)
        {
            std::terminate();
        }
        auto* allocationHeader =
            reinterpret_cast<AllocationHeader*>(address - sizeof(AllocationHeader));
        if (allocationHeader->marker != allocationMarker || allocationHeader->block == nullptr)
        {
            std::terminate();
        }

        std::lock_guard lock(mutex_);
        Block* block = allocationHeader->block;
        if (block->isFree || allocationHeader->requestedSize > inUseBytes_ ||
            liveAllocations_ == 0U)
        {
            std::terminate();
        }
        inUseBytes_ -= allocationHeader->requestedSize;
        --liveAllocations_;
        allocationHeader->marker = 0U;

        block->isFree = true;
        if (block->previousPhysical != nullptr && block->previousPhysical->isFree)
        {
            Block* previous = block->previousPhysical;
            RemoveFree(previous);
            previous->size += block->size;
            previous->nextPhysical = block->nextPhysical;
            if (block->nextPhysical != nullptr)
            {
                block->nextPhysical->previousPhysical = previous;
            }
            block = previous;
        }
        if (block->nextPhysical != nullptr && block->nextPhysical->isFree)
        {
            Block* next = block->nextPhysical;
            RemoveFree(next);
            block->size += next->size;
            block->nextPhysical = next->nextPhysical;
            if (block->nextPhysical != nullptr)
            {
                block->nextPhysical->previousPhysical = block;
            }
        }
        AddFree(block);
        DecommitFreeTail(block);
    }

    [[nodiscard]] Usage GetUsage() noexcept
    {
        std::lock_guard lock(mutex_);
        return {arenaCapacity,   committedBytes_,  inUseBytes_,
                peakInUseBytes_, liveAllocations_, totalAllocations_};
    }

  private:
    [[nodiscard]] bool Commit(std::size_t endOffset) noexcept
    {
        const std::size_t required = std::min(AlignUp(endOffset, pageSize_), arenaCapacity);
        if (required <= committedBytes_)
        {
            return true;
        }
        const std::size_t additionalBytes = required - committedBytes_;
#if defined(_WIN32)
        if (VirtualAlloc(base_ + committedBytes_, additionalBytes, MEM_COMMIT, PAGE_READWRITE) ==
            nullptr)
        {
            return false;
        }
#else
        if (mprotect(base_ + committedBytes_, additionalBytes, PROT_READ | PROT_WRITE) != 0)
        {
            return false;
        }
#endif
        committedBytes_ = required;
        return true;
    }

    void RemoveFree(Block* block) noexcept
    {
        if (block->previousFree != nullptr)
        {
            block->previousFree->nextFree = block->nextFree;
        }
        else
        {
            freeHead_ = block->nextFree;
        }
        if (block->nextFree != nullptr)
        {
            block->nextFree->previousFree = block->previousFree;
        }
        block->previousFree = nullptr;
        block->nextFree = nullptr;
    }

    // The free list is kept in address order, so Allocate's first fit is the lowest free block
    // that fits. Reusing low holes first keeps live blocks packed toward the start of the arena.
    // Otherwise blocks carved from the top would push the last live block ever higher, leaving
    // freed but still committed holes beneath it.
    void AddFree(Block* block) noexcept
    {
        Block* previous = nullptr;
        Block* next = freeHead_;
        while (next != nullptr && std::less<Block*>{}(next, block))
        {
            previous = next;
            next = next->nextFree;
        }
        block->previousFree = previous;
        block->nextFree = next;
        if (previous != nullptr)
        {
            previous->nextFree = block;
        }
        else
        {
            freeHead_ = block;
        }
        if (next != nullptr)
        {
            next->previousFree = block;
        }
    }

    // Puts replacement in block's place in the free list. No free block may lie between them.
    void ReplaceFree(Block* block, Block* replacement) noexcept
    {
        replacement->previousFree = block->previousFree;
        replacement->nextFree = block->nextFree;
        if (block->previousFree != nullptr)
        {
            block->previousFree->nextFree = replacement;
        }
        else
        {
            freeHead_ = replacement;
        }
        if (block->nextFree != nullptr)
        {
            block->nextFree->previousFree = replacement;
        }
        block->previousFree = nullptr;
        block->nextFree = nullptr;
    }

    void DecommitFreeTail(Block* block) noexcept
    {
        if (block->nextPhysical != nullptr || !block->isFree)
        {
            return;
        }
        const auto blockOffset =
            static_cast<std::size_t>(reinterpret_cast<std::byte*>(block) - base_);
        const std::size_t newCommittedBytes =
            std::max(pageSize_, AlignUp(blockOffset + sizeof(Block) + decommitSlack, pageSize_));
        if (newCommittedBytes >= committedBytes_)
        {
            return;
        }
        const std::size_t releasedBytes = committedBytes_ - newCommittedBytes;
#if defined(_WIN32)
        if (VirtualFree(base_ + newCommittedBytes, releasedBytes, MEM_DECOMMIT) == 0)
        {
            return;
        }
#else
        if (mprotect(base_ + newCommittedBytes, releasedBytes, PROT_NONE) != 0)
        {
            return;
        }
        static_cast<void>(madvise(base_ + newCommittedBytes, releasedBytes, MADV_DONTNEED));
#endif
        committedBytes_ = newCommittedBytes;
    }

    std::byte* base_{};
    std::size_t pageSize_{};
    std::size_t committedBytes_{};
    Block* freeHead_{};
    std::size_t inUseBytes_{};
    std::size_t peakInUseBytes_{};
    std::size_t liveAllocations_{};
    std::size_t totalAllocations_{};
    std::mutex mutex_;
};

[[nodiscard]] Arena& GetArena()
{
    // Keep the arena alive through static destruction, when other objects may still be freed.
    alignas(Arena) static std::byte storage[sizeof(Arena)];
    static Arena* arena = std::construct_at(reinterpret_cast<Arena*>(storage));
    return *arena;
}
} // namespace

void* Allocate(std::size_t size, std::size_t alignment)
{
    return GetArena().Allocate(size, alignment);
}

void Deallocate(void* allocation) noexcept
{
    GetArena().Deallocate(allocation);
}

Usage GetUsage() noexcept
{
    return GetArena().GetUsage();
}
} // namespace gba::memory

#if defined(GBA_ARENA_REPLACE_GLOBAL_NEW)
void* operator new(std::size_t size)
{
    return gba::memory::Allocate(size, alignof(std::max_align_t));
}

void* operator new[](std::size_t size)
{
    return gba::memory::Allocate(size, alignof(std::max_align_t));
}

void* operator new(std::size_t size, std::align_val_t alignment)
{
    return gba::memory::Allocate(size, static_cast<std::size_t>(alignment));
}

void* operator new[](std::size_t size, std::align_val_t alignment)
{
    return gba::memory::Allocate(size, static_cast<std::size_t>(alignment));
}

void* operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    try
    {
        return gba::memory::Allocate(size, static_cast<std::size_t>(alignment));
    }
    catch (...)
    {
        return nullptr;
    }
}

void* operator new[](std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    try
    {
        return gba::memory::Allocate(size, static_cast<std::size_t>(alignment));
    }
    catch (...)
    {
        return nullptr;
    }
}

void operator delete(void* allocation) noexcept
{
    gba::memory::Deallocate(allocation);
}

void operator delete[](void* allocation) noexcept
{
    gba::memory::Deallocate(allocation);
}

void operator delete(void* allocation, std::size_t) noexcept
{
    gba::memory::Deallocate(allocation);
}

void operator delete[](void* allocation, std::size_t) noexcept
{
    gba::memory::Deallocate(allocation);
}

void operator delete(void* allocation, std::align_val_t) noexcept
{
    gba::memory::Deallocate(allocation);
}

void operator delete[](void* allocation, std::align_val_t) noexcept
{
    gba::memory::Deallocate(allocation);
}

void operator delete(void* allocation, std::size_t, std::align_val_t) noexcept
{
    gba::memory::Deallocate(allocation);
}

void operator delete[](void* allocation, std::size_t, std::align_val_t) noexcept
{
    gba::memory::Deallocate(allocation);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
    try
    {
        return gba::memory::Allocate(size, alignof(std::max_align_t));
    }
    catch (...)
    {
        return nullptr;
    }
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept
{
    try
    {
        return gba::memory::Allocate(size, alignof(std::max_align_t));
    }
    catch (...)
    {
        return nullptr;
    }
}

void operator delete(void* allocation, const std::nothrow_t&) noexcept
{
    gba::memory::Deallocate(allocation);
}

void operator delete[](void* allocation, const std::nothrow_t&) noexcept
{
    gba::memory::Deallocate(allocation);
}

void operator delete(void* allocation, std::align_val_t, const std::nothrow_t&) noexcept
{
    gba::memory::Deallocate(allocation);
}

void operator delete[](void* allocation, std::align_val_t, const std::nothrow_t&) noexcept
{
    gba::memory::Deallocate(allocation);
}
#endif
