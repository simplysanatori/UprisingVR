// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

namespace UprisingVr {

/// ReadNumber by strtof, as the NDK's C++ library has no from_chars for it. Only right where the
/// decimal mark is always a point, as in Android's C library.
inline bool ReadFloatWithC(std::string_view text, float& out) {
    // What from_chars doesn't take: a space or a plus first, and hex.
    if (text.empty() || text.front() == '+' ||
        text.find_first_not_of("0123456789.eE+-") != text.npos) {
        return false;
    }
    const std::string whole{text};
    char* end = nullptr;
    const float number = std::strtof(whole.c_str(), &end);
    if (end != whole.c_str() + whole.size() || !std::isfinite(number)) {
        return false;
    }
    out = number;
    return true;
}

/// The whole text as a finite number, in the same form in every language.
inline bool ReadNumber(std::string_view text, float& out) {
#ifdef __ANDROID__
    return ReadFloatWithC(text, out);
#else
    float number = 0.0f;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc{} || end != text.data() + text.size() || !std::isfinite(number)) {
        return false;
    }
    out = number;
    return true;
#endif
}

} // namespace UprisingVr
