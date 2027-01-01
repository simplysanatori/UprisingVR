// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/instance_lock.h"

#include <thread>

#ifdef _WIN32
#include <windows.h>
#include "common/string_util.h"
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace UprisingVr {

#ifdef _WIN32

InstanceLock::~InstanceLock() {
    if (handle) {
        CloseHandle(handle);
    }
}

InstanceLock::Result InstanceLock::Take(const std::string& path, std::chrono::milliseconds wait) {
    if (handle) {
        return Result::Taken;
    }
    const std::wstring wide = Common::UTF8ToUTF16W(path);
    const auto end = std::chrono::steady_clock::now() + wait;
    while (true) {
        const HANDLE file = CreateFileW(wide.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            handle = file;
            return Result::Taken;
        }
        const bool busy = GetLastError() == ERROR_SHARING_VIOLATION;
        if (!busy || std::chrono::steady_clock::now() >= end) {
            return busy ? Result::Busy : Result::None;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

#else

InstanceLock::~InstanceLock() {
    if (fd >= 0) {
        close(fd);
    }
}

InstanceLock::Result InstanceLock::Take(const std::string& path, std::chrono::milliseconds wait) {
    if (fd >= 0) {
        return Result::Taken;
    }
    const int file = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (file < 0) {
        return Result::None;
    }
    const auto end = std::chrono::steady_clock::now() + wait;
    while (flock(file, LOCK_EX | LOCK_NB) != 0) {
        const int error = errno;
        if (error == EINTR) {
            continue;
        }
        if (error != EWOULDBLOCK || std::chrono::steady_clock::now() >= end) {
            close(file);
            return error == EWOULDBLOCK ? Result::Busy : Result::None;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    fd = file;
    return Result::Taken;
}

#endif

} // namespace UprisingVr
