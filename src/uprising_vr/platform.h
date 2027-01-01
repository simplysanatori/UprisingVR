// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The few things that are asked of Linux and Windows in different ways. Paths are UTF-8 with '/'
// on both: the program's manifest makes UTF-8 the code page on Windows
// (windows/uprising-vr.manifest).

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace UprisingVr::Platform {

/// The home folder, without a slash at its end.
std::string HomeFolder();
/// Where programs keep their data: $XDG_DATA_HOME (else ~/.local/share), %APPDATA% on Windows.
std::string DataFolder();
/// The folder the program is in. Only for Windows; "" elsewhere.
std::string ProgramFolder();

/// A whole path: from the root, or on Windows from a drive or a share.
inline bool IsAbsolute(std::string_view path) {
#ifdef _WIN32
    const bool drive = path.size() > 2 && path[1] == ':' && (path[2] == '/' || path[2] == '\\');
    return drive || path.starts_with('/') || path.starts_with("\\\\");
#else
    return path.starts_with('/');
#endif
}

int ProcessId();
/// The most memory this process has had at once; 0 when the system doesn't say.
std::uint64_t PeakMemoryMb();

/// A portable Azahar VR keeps everything in a `user` folder beside azahar.exe, wherever it was
/// unzipped. Of these programs, the folders of the ones that are Azahar VR: azahar.exe with the
/// OpenXR loader and a `user` folder beside it (a plain Azahar has no loader). With a slash at
/// their end, each once.
std::vector<std::string> PortableUserFolders(const std::vector<std::string>& programs);
/// PortableUserFolders of what Windows can say where it is: an azahar.exe that runs, and the
/// targets of the shortcuts on the desktop and in the Start menu (Azahar VR's Create Shortcut makes
/// them there). Empty elsewhere.
std::vector<std::string> PortableAzaharVr();
#ifdef _WIN32
/// The targets of the shortcuts in a folder and in the folders right in it.
std::vector<std::string> ShortcutTargets(const std::string& folder);
#endif

/// A message box, for what would else only be said on a terminal: the Windows program has none.
/// Nothing on Linux.
void ShowError(const std::string& message);

/// A keyboard's scan code under X11 and Wayland: the kernel's code and 8.
inline int KeyFromX11(std::uint32_t scan) {
    return scan > 8 ? static_cast<int>(scan) - 8 : 0;
}

/// Windows' scan code as Qt has it (0x100: an extended key), as the kernel's code. The plain keys
/// have the same number.
inline int KeyFromWindows(std::uint32_t scan) {
    switch (scan) {
    case 0x45: // Pause
        return 119;
    case 0x11C: // keypad Enter
        return 96;
    case 0x11D: // right Ctrl
        return 97;
    case 0x135: // keypad /
        return 98;
    case 0x137: // Print Screen
        return 99;
    case 0x138: // right Alt
        return 100;
    case 0x145: // Num Lock
        return 69;
    case 0x147: // Home
        return 102;
    case 0x148: // Up
        return 103;
    case 0x149: // Page Up
        return 104;
    case 0x14B: // Left
        return 105;
    case 0x14D: // Right
        return 106;
    case 0x14F: // End
        return 107;
    case 0x150: // Down
        return 108;
    case 0x151: // Page Down
        return 109;
    case 0x152: // Insert
        return 110;
    case 0x153: // Delete
        return 111;
    case 0x15B: // left Windows key
        return 125;
    case 0x15C: // right Windows key
        return 126;
    case 0x15D: // Menu key
        return 127;
    default:
        return scan < 0x59 ? static_cast<int>(scan) : 0;
    }
}

/// The kernel's code of a key event's native scan code (frame_xr/input/key_names.h).
inline int KeyCode(std::uint32_t native_scan_code) {
#ifdef _WIN32
    return KeyFromWindows(native_scan_code);
#else
    return KeyFromX11(native_scan_code);
#endif
}

} // namespace UprisingVr::Platform
