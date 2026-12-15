#include <catch2/catch_test_macros.hpp>

#include "MemoryArena.hpp"
#include "SingleInstance.hpp"

// Each test uses its own lock name, so test processes running side by side, and a running copy
// of the app, never share a lock.

TEST_CASE("Only the first single-instance lock with a name is primary")
{
    constexpr std::string_view name = "GameBoyAdvanceEmulator.Test.FirstWins";
    const gba::SingleInstance first(name);
    REQUIRE(first.IsPrimary());
    REQUIRE(first.PrimaryProcessId().has_value());

    const gba::SingleInstance second(name);
    CHECK(!second.IsPrimary());
    // A later copy learns which process is running, to bring its window forward.
    CHECK(second.PrimaryProcessId() == first.PrimaryProcessId());

    const gba::SingleInstance third(name);
    CHECK(!third.IsPrimary());
}

TEST_CASE("A single-instance lock is free again once its holder is gone")
{
    constexpr std::string_view name = "GameBoyAdvanceEmulator.Test.Release";
    {
        const auto first = gba::memory::MakeUnique<gba::SingleInstance>(name);
        REQUIRE(first->IsPrimary());
    }
    const gba::SingleInstance next(name);
    CHECK(next.IsPrimary());
}

TEST_CASE("Single-instance locks with different names do not interfere")
{
    const gba::SingleInstance first("GameBoyAdvanceEmulator.Test.NameA");
    const gba::SingleInstance second("GameBoyAdvanceEmulator.Test.NameB");
    CHECK(first.IsPrimary());
    CHECK(second.IsPrimary());
}
