// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/launcher/page_process.h"

#include <filesystem>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#include "common/string_util.h"
#elif defined(__ANDROID__)
#include "uprising_vr/android/app.h"
#else
#include <atomic>
#include <cerrno>
#include <csignal>

#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace UprisingVr {

namespace {

#ifdef _WIN32

/// This program again with the page's arguments; its exit code. A job object ends it with the app,
/// also when the app is killed.
int Run(const char*, const char* page, const std::string& mode, const std::string& game) {
    wchar_t path[2048];
    const DWORD length = GetModuleFileNameW(nullptr, path, 2048);
    if (length == 0 || length >= 2048) {
        return -1;
    }
    std::wstring line = L"\"" + std::wstring(path, length) + L"\" " +
                        Common::UTF8ToUTF16W(std::string{page} + " " + mode);
    if (!game.empty()) {
        // Quoted: a name can't hold a quote, and backslashes before the closing one are doubled.
        const std::wstring name = Common::UTF8ToUTF16W(game);
        const std::size_t last = name.find_last_not_of(L'\\');
        const std::size_t slashes = name.size() - (last == std::wstring::npos ? 0 : last + 1);
        line += L" \"" + name + std::wstring(slashes, L'\\') + L"\"";
    }

    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
        limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof(limit));
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    int code = -1;
    if (CreateProcessW(path, line.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr,
                       nullptr, &startup, &process)) {
        if (job) {
            AssignProcessToJobObject(job, process.hProcess);
        }
        AllowSetForegroundWindow(process.dwProcessId);
        ResumeThread(process.hThread);
        WaitForSingleObject(process.hProcess, INFINITE);
        DWORD status = 0;
        if (GetExitCodeProcess(process.hProcess, &status) && status < 256) {
            code = static_cast<int>(status);
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    if (job) {
        CloseHandle(job);
    }
    return code;
}

#elif defined(__ANDROID__)

/// An app can't start its program again there: another activity has it in its own process.
int Run(const char*, const char* page, const std::string&, const std::string& game) {
    return Android::RunPage(page, game);
}

#else

std::atomic<pid_t> g_page{0};
std::atomic<int> g_signal{0};

void PassOn(int sig) {
    g_signal = sig;
    if (const pid_t page = g_page; page > 0) {
        kill(page, sig);
    }
}

constexpr int kSignals[]{SIGTERM, SIGINT, SIGHUP};

int Run(const char* program, const char* page, const std::string& mode, const std::string& game) {
    const pid_t parent = getpid();
    const pid_t pid = fork();
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        if (getppid() == parent) {
            execl("/proc/self/exe", program, page, mode.c_str(),
                  game.empty() ? static_cast<const char*>(nullptr) : game.c_str(),
                  static_cast<char*>(nullptr));
        }
        _exit(127);
    }
    int code = -1;
    if (pid > 0) {
        g_page = pid;
        struct sigaction pass{};
        struct sigaction old[std::size(kSignals)];
        pass.sa_handler = PassOn;
        for (std::size_t i = 0; i < std::size(kSignals); ++i) {
            sigaction(kSignals[i], &pass, &old[i]);
        }
        int status = 0;
        pid_t ended;
        while ((ended = waitpid(pid, &status, 0)) < 0 && errno == EINTR) {
        }
        for (std::size_t i = 0; i < std::size(kSignals); ++i) {
            sigaction(kSignals[i], &old[i], nullptr);
        }
        g_page = 0;
        if (ended == pid && WIFEXITED(status) && WEXITSTATUS(status) != 127) {
            code = WEXITSTATUS(status);
        }
    }
    return code;
}

#endif

} // namespace

int RunPageProcess(const char* program, const std::string& mode, const std::string& user,
                   const std::string& game, const char* page) {
    // The controls help comes up the first time VR starts (frame_xr/vis/visuals.cpp's file): over
    // the page it's in the way, and the game wouldn't show it any more.
    const std::string seen = user + "frame-vr-controls-shown";
    std::error_code ec;
    const bool first = !std::filesystem::exists(seen, ec);
    if (first) {
        std::ofstream{seen};
    }

    const int code = Run(program, page, mode, game);
    if (first) {
        std::filesystem::remove(seen, ec);
    }
#if !defined(_WIN32) && !defined(__ANDROID__)
    if (const int sig = g_signal) {
        raise(sig); // meant for the app, not for the page alone
    }
#endif
    return code;
}

} // namespace UprisingVr
