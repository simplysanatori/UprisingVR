// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// About as a page of Settings: the version, the credits and the notices, a text that scrolls. The
// text is Markdown, as THIRD_PARTY_NOTICES.md is: headings, bold, lists, tables and code as plain
// lines. No link opens, in the headset there's no browser.

#pragma once

#include <string>
#include <vector>
#include "frame_xr/menu/md3.h"

namespace UprisingVr::Menu {

/// Where the page's text comes from, asked once, on the menu's drawing thread; not set: a sample.
void SetAboutText(std::string (*text)()); ///< before the menu's thread

/// AppMenu::about_page.
float AboutPage(FrameXr::Menu::Kit& kit, const FrameXr::Menu::Rect& list, float scroll);

/// A piece of the text as it is read, before it's broken into lines.
struct TextBlock {
    enum class Kind { Title, Text, Item, Rule } kind = Kind::Text;
    struct Run {
        std::string text;
        bool strong = false;
        bool operator==(const Run&) const = default;
    };
    std::vector<Run> runs;
    bool tight = false; ///< close under the one before: a table's or a code's next line
};
std::vector<TextBlock> BlocksOf(const std::string& markdown);

} // namespace UprisingVr::Menu
