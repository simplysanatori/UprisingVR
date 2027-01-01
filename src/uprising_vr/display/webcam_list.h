// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Which webcams there are, by what Linux says about its video devices: none is opened for it.

#pragma once

#include <string>
#include <vector>

namespace UprisingVr::Display {

struct WebcamAt {
    std::string name; ///< for the menu; of two alike the second one has a 2 after it
    int device = 0;   ///< /dev/video's number
    bool operator==(const WebcamAt&) const = default;
};

/// `sys`: /sys/class/video4linux, `udev`: /run/udev/data. A device udev knows isn't one without
/// ":capture:" (a webcam's second one, a loopback for the other direction); without udev the first
/// of each webcam's is.
std::vector<WebcamAt> WebcamsIn(const std::string& sys, const std::string& udev);

} // namespace UprisingVr::Display
