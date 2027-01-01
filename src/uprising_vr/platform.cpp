// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/platform.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "common/file_util.h"

#ifdef _WIN32
#include <windows.h>

#include <psapi.h> // after windows.h
#include <shlobj.h>
#include <tlhelp32.h>
#include "common/string_util.h"
#else
#include <unistd.h>
#endif

namespace UprisingVr::Platform {

#ifdef _WIN32

namespace {

std::string Forward(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

std::string Known(const KNOWNFOLDERID& id) {
    PWSTR wide = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &wide))) {
        out = Common::UTF16ToUTF8(wide);
    }
    CoTaskMemFree(wide);
    return Forward(out);
}

std::vector<std::string> Running() {
    std::vector<std::string> out;
    const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list == INVALID_HANDLE_VALUE) {
        return out;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(list, &entry); more; more = Process32NextW(list, &entry)) {
        if (_wcsicmp(entry.szExeFile, L"azahar.exe") != 0) {
            continue;
        }
        const HANDLE process =
            OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        if (!process) {
            continue;
        }
        wchar_t path[2048];
        DWORD length = 2048;
        if (QueryFullProcessImageNameW(process, 0, path, &length)) {
            out.push_back(Forward(Common::UTF16ToUTF8(std::wstring(path, length))));
        }
        CloseHandle(process);
    }
    CloseHandle(list);
    return out;
}

} // namespace

std::vector<std::string> ShortcutTargets(const std::string& folder) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IShellLinkW* link = nullptr;
    IPersistFile* file = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                   reinterpret_cast<void**>(&link))) &&
        SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file)))) {
        std::error_code ec;
        for (fs::recursive_directory_iterator it{folder,
                                                 fs::directory_options::skip_permission_denied, ec};
             !ec && it != fs::recursive_directory_iterator{}; it.increment(ec)) {
            if (it.depth() > 0) { // one folder down, no more: a desktop can hold anything
                it.disable_recursion_pending();
            }
            if (it->path().extension() != ".lnk" ||
                FAILED(file->Load(it->path().c_str(), STGM_READ))) {
                continue;
            }
            // As written in the file: not resolved, which may search the disks and ask.
            wchar_t target[MAX_PATH];
            if (link->GetPath(target, MAX_PATH, nullptr, 0) == S_OK) {
                out.push_back(Forward(Common::UTF16ToUTF8(target)));
            }
        }
    }
    if (file) {
        file->Release();
    }
    if (link) {
        link->Release();
    }
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    return out;
}

std::vector<std::string> PortableAzaharVr() {
    std::vector<std::string> programs = Running();
    for (const auto* id : {&FOLDERID_Desktop, &FOLDERID_Programs}) {
        if (const std::string folder = Known(*id); !folder.empty()) {
            const auto targets = ShortcutTargets(folder);
            programs.insert(programs.end(), targets.begin(), targets.end());
        }
    }
    return PortableUserFolders(programs);
}

std::string HomeFolder() {
    return Known(FOLDERID_Profile);
}

std::string DataFolder() {
    return Known(FOLDERID_RoamingAppData);
}

std::string ProgramFolder() {
    return Forward(FileUtil::GetExeDirectory());
}

int ProcessId() {
    return static_cast<int>(GetCurrentProcessId());
}

std::uint64_t PeakMemoryMb() {
    PROCESS_MEMORY_COUNTERS memory{};
    return K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory))
               ? memory.PeakWorkingSetSize >> 20
               : 0;
}

void ShowError(const std::string& message) {
    MessageBoxW(nullptr, Common::UTF8ToUTF16W(message).c_str(), L"Uprising VR",
                MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

#else

std::string HomeFolder() {
    return FileUtil::GetHomeDirectory();
}

std::string DataFolder() {
    return FileUtil::GetUserDirectory("XDG_DATA_HOME");
}

std::string ProgramFolder() {
    return {};
}

int ProcessId() {
    return static_cast<int>(getpid());
}

std::uint64_t PeakMemoryMb() {
    std::ifstream status{"/proc/self/status"};
    for (std::string line; std::getline(status, line);) {
        if (line.starts_with("VmHWM:")) {
            return std::strtoull(line.c_str() + 6, nullptr, 10) >> 10;
        }
    }
    return 0;
}

void ShowError(const std::string&) {}

std::vector<std::string> PortableAzaharVr() {
    return {};
}

#endif

std::vector<std::string> PortableUserFolders(const std::vector<std::string>& programs) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    for (const std::string& program : programs) {
        const fs::path path{program};
        std::string name = path.filename().string();
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::error_code ec;
        const fs::path user = path.parent_path() / "user";
        if (name != "azahar.exe" || !fs::exists(path.parent_path() / "openxr_loader.dll", ec) ||
            !fs::is_directory(user, ec)) {
            continue;
        }
        std::string found = user.generic_string() + "/";
        if (std::find(out.begin(), out.end(), found) == out.end()) {
            out.push_back(std::move(found));
        }
    }
    return out;
}

} // namespace UprisingVr::Platform
