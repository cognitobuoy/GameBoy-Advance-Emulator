#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace gba
{
// The name the app's single-instance lock is registered under.
inline constexpr std::string_view applicationInstanceName = "GameBoyAdvanceEmulator";

// A per-user lock that lets only one copy of the app run at a time, so two copies never write
// the same saves, states, or settings. Constructing it tries to take the lock; the first copy
// holds it until it is destroyed, and the lock is released by the system if that copy crashes.
// Windows uses a session-local named mutex; other systems use flock on a file in
// $XDG_RUNTIME_DIR, or in /tmp with the user ID in its name.
class SingleInstance
{
  public:
    // name identifies the lock; use letters, digits, dots, and dashes only.
    explicit SingleInstance(std::string_view name);
    SingleInstance() = delete;
    SingleInstance(const SingleInstance&) = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;
    SingleInstance(SingleInstance&&) = delete;
    SingleInstance& operator=(SingleInstance&&) = delete;
    ~SingleInstance();

    // True when this copy holds the lock and should run.
    [[nodiscard]] bool IsPrimary() const;
    // The process ID of the copy holding the lock: this process when primary, or the copy that
    // was already running. Empty when that copy has not recorded its ID yet.
    [[nodiscard]] std::optional<std::uint32_t> PrimaryProcessId() const;
    // Restores and brings to the front the running copy's window. Returns false when there is
    // no such window to show, such as while that copy is still starting, or on systems where
    // this is not supported.
    [[nodiscard]] bool ActivatePrimaryWindow() const;

  private:
#if defined(_WIN32)
    void* mutex_{nullptr};
    void* ownerMapping_{nullptr};
#else
    int lockFile_{-1};
#endif
    std::optional<std::uint32_t> primaryProcessId_;
    bool primary_{false};
};
} // namespace gba
