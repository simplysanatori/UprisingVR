// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <chrono>
#include <string>

namespace UprisingVr {

/// One running copy per user folder: two would write the same saves. Held through a lock on a file
/// there (flock; on Windows the file is held open and shared with nobody), so it ends with the
/// process, a crash too, and never stays behind. The programs the app starts don't inherit it.
class InstanceLock {
public:
    enum class Result {
        Taken,
        Busy, ///< another copy has it
        None, ///< the file can't be made, or the drive has no locks
    };

    InstanceLock() = default;
    ~InstanceLock();
    InstanceLock(const InstanceLock&) = delete;
    InstanceLock& operator=(const InstanceLock&) = delete;

    /// Tries for up to `wait`: a copy that starts itself again (PC, VR that couldn't start) still
    /// has the lock for a moment while the new one is already here.
    Result Take(const std::string& path, std::chrono::milliseconds wait);

private:
#ifdef _WIN32
    void* handle = nullptr;
#else
    int fd = -1;
#endif
};

} // namespace UprisingVr
