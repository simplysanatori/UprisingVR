// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string_view>
#include <utility>
#include "uprising_vr/look/colours.h"
#include "uprising_vr/menu/about.h"

namespace UprisingVr::Menu {

using namespace FrameXr::Menu;
using Kind = TextBlock::Kind;
using Run = TextBlock::Run;

namespace {

constexpr float kSize = 18.0f, kLine = 26.0f, kTitle = 23.0f, kTitleLine = 32.0f; // dp
constexpr float kGap = 12.0f, kOverTitle = 14.0f, kIndent = 22.0f, kEnds = 6.0f;

std::string (*g_text)() = nullptr;

std::string_view Trimmed(std::string_view s) {
    const auto from = s.find_first_not_of(" \t\r");
    return from == s.npos ? std::string_view{} : s.substr(from, s.find_last_not_of(" \t\r") - from + 1);
}

bool Numbered(std::string_view s) {
    const auto dot = s.find_first_not_of("0123456789");
    return dot != 0 && dot != s.npos && s.substr(dot).starts_with(". ");
}

/// **bold**, `code` and [words](address).
void AddRuns(std::vector<Run>& runs, std::string_view s) {
    bool strong = false;
    std::string now;
    const auto end = [&] {
        if (!now.empty()) {
            if (!runs.empty() && runs.back().strong == strong) {
                runs.back().text += now;
            } else {
                runs.push_back({now, strong});
            }
            now.clear();
        }
    };
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s.substr(i).starts_with("**")) {
            end();
            strong = !strong;
            ++i;
        } else if (s[i] == '`') {
        } else if (s[i] == '[') {
            const auto close = s.find("](", i);
            const auto last = close == s.npos ? s.npos : s.find(')', close);
            if (last == s.npos || s.find('[', i + 1) < close) {
                now += s[i];
                continue;
            }
            now += s.substr(i + 1, close - i - 1);
            i = last;
        } else {
            now += s[i];
        }
    }
    end();
}

/// A table's row: its first cell strong, the rest behind it, without the last one (a file).
TextBlock TableRow(std::string_view line) {
    std::vector<std::string> cells;
    line.remove_prefix(1);
    while (!line.empty()) {
        const auto bar = line.find('|');
        cells.emplace_back(Trimmed(line.substr(0, bar)));
        line.remove_prefix(bar == line.npos ? line.size() : bar + 1);
    }
    TextBlock b;
    const std::size_t n = cells.size() > 2 ? cells.size() - 1 : cells.size();
    for (std::size_t i = 0; i < n; ++i) {
        AddRuns(b.runs, i == 0 ? "**" + cells[i] + "**" : (i == 1 ? ": " : ", ") + cells[i]);
    }
    return b;
}

struct Piece {
    float x = 0.0f;
    std::string text;
    bool strong = false;
};
struct Line {
    float baseline = 0.0f; ///< from the text's top
    Kind kind = Kind::Text;
    bool dot = false;
    std::vector<Piece> pieces;
};
struct Page {
    float width = 0.0f, height = 0.0f;
    std::vector<Line> lines;
};

float WidthOf(const Kit& kit, Kind kind, bool strong, const std::string& s) {
    return kind == Kind::Title ? kit.TextWidthIn(Face::Heading, kTitle, s)
                               : kit.TextWidthSized(kSize, strong, s);
}

/// The block's words from `y` on, in lines; returns where it ends.
float Break(const Kit& kit, const TextBlock& b, float width, float y, std::vector<Line>& out) {
    const bool title = b.kind == Kind::Title;
    const float line_h = title ? kTitleLine : kLine, left = b.kind == Kind::Item ? kIndent : 0.0f;
    const float space = WidthOf(kit, b.kind, false, "a b") - WidthOf(kit, b.kind, false, "ab");
    const float base = title ? 24.0f : 19.0f;
    float x = left;
    bool gap = false;
    Line line{.baseline = y + base, .kind = b.kind, .dot = b.kind == Kind::Item};
    const auto next = [&] {
        out.push_back(std::exchange(line, {.kind = b.kind}));
        y += line_h;
        line.baseline = y + base;
        x = left;
        gap = false;
    };
    for (const Run& run : b.runs) {
        std::string_view rest = run.text;
        while (!rest.empty()) {
            const auto blanks = std::min(rest.find_first_not_of(' '), rest.size());
            gap = gap || blanks > 0;
            rest.remove_prefix(blanks);
            std::string word{rest.substr(0, rest.find(' '))};
            if (word.empty()) {
                break;
            }
            rest.remove_prefix(word.size());
            float w = WidthOf(kit, b.kind, run.strong, word);
            if (x > left && x + (gap ? space : 0.0f) + w > width) {
                next();
            }
            while (x + w > width && word.size() > 1) { // an address longer than a line
                std::size_t n = word.size();
                while (n > 1 && WidthOf(kit, b.kind, run.strong, word.substr(0, n)) > width - x) {
                    do {
                        --n;
                    } while (n > 1 && (static_cast<unsigned char>(word[n]) & 0xC0) == 0x80);
                }
                line.pieces.push_back({x, word.substr(0, n), run.strong});
                word.erase(0, n);
                next();
                w = WidthOf(kit, b.kind, run.strong, word);
            }
            const bool joined = !line.pieces.empty() && line.pieces.back().strong == run.strong;
            if (gap && x > left) {
                x += space;
                if (joined) {
                    line.pieces.back().text += ' ';
                }
            }
            if (joined) {
                line.pieces.back().text += word;
            } else {
                line.pieces.push_back({x, word, run.strong});
            }
            x += w;
            gap = false;
        }
    }
    if (!line.pieces.empty()) {
        next();
    }
    return y;
}

Page Laid(const Kit& kit, const std::string& text, float width) {
    Page page{.width = width};
    float y = kEnds;
    for (const TextBlock& b : BlocksOf(text)) {
        if (y > kEnds && !b.tight) {
            y += b.kind == Kind::Title ? kGap + kOverTitle : kGap;
        }
        if (b.kind == Kind::Rule) {
            page.lines.push_back({.baseline = y + 1.0f, .kind = b.kind});
            y += 2.0f;
            continue;
        }
        y = Break(kit, b, width, y, page.lines);
    }
    page.height = y + kEnds;
    return page;
}

} // namespace

std::vector<TextBlock> BlocksOf(const std::string& markdown) {
    std::vector<TextBlock> out;
    bool open = false, code = false, table = false;
    for (std::size_t at = 0; at < markdown.size();) {
        const auto nl = std::min(markdown.find('\n', at), markdown.size());
        const std::string_view line = Trimmed(std::string_view{markdown}.substr(at, nl - at));
        at = nl + 1;
        if (line.starts_with("```")) {
            code = !code;
            open = false;
            continue;
        }
        const bool was_table = std::exchange(table, !code && line.starts_with('|'));
        if (line.empty()) {
            open = false;
            continue;
        }
        if (table) {
            if (!was_table || line.starts_with("|---") || line.starts_with("| ---")) {
                continue; // the head
            }
            out.push_back(TableRow(line));
            out.back().tight = true;
            open = false;
            continue;
        }
        if (!code && line == "---") {
            out.push_back({.kind = Kind::Rule});
            open = false;
            continue;
        }
        if (!code && line.starts_with('#')) {
            TextBlock b{.kind = Kind::Title};
            AddRuns(b.runs, Trimmed(line.substr(line.find_first_not_of('#'))));
            out.push_back(std::move(b));
            open = false;
            continue;
        }
        const bool item = !code && (line.starts_with("- ") || line.starts_with("* "));
        if (item || !open || (!code && Numbered(line))) {
            out.push_back({.kind = item ? Kind::Item : Kind::Text,
                           .tight = item && !out.empty() && out.back().kind == Kind::Item});
        } else {
            AddRuns(out.back().runs, " ");
        }
        if (item) {
            AddRuns(out.back().runs, line.substr(2));
        } else if (code) {
            out.back().runs.push_back({std::string{line}, false});
        } else {
            AddRuns(out.back().runs, line);
        }
        open = true;
    }
    return out;
}

void SetAboutText(std::string (*text)()) {
    g_text = text;
}

float AboutPage(Kit& kit, const Rect& list, float scroll) {
    // The large window's page is drawn in bands, each by a thread.
    static std::mutex mutex;
    static std::string text;
    static Page page;
    const std::lock_guard lock{mutex};
    if (text.empty()) {
        text = g_text ? g_text()
                      : "**Version** 1.0\n\n**Azahar**, the 3DS emulator the game runs in.\n\n"
                        "---\n\n# Third-party notices\n\nA library, used under its licence.";
    }
    if (page.width != list.W()) {
        page = Laid(kit, text, list.W());
    }
    const float top = list.y0 - std::clamp(scroll, 0.0f, std::max(0.0f, page.height - list.H()));
    for (const Line& line : page.lines) {
        const float y = top + line.baseline;
        if (y < list.y0 - 8.0f || y > list.y1 + kTitleLine) {
            continue;
        }
        if (line.kind == Kind::Rule) {
            kit.Fill({list.x0, y - 1.0f, list.x1, y + 1.0f}, 0.0f, Tok::kOutlineVariant);
            continue;
        }
        if (line.dot) {
            kit.Dot(list.x0 + 8.0f, y - 6.0f, 3.0f, Look::Colour::kPurple);
        }
        for (const Piece& p : line.pieces) {
            if (line.kind == Kind::Title) {
                kit.TextIn(Face::Heading, list.x0 + p.x, y, kTitle, Look::Colour::kInk, p.text);
            } else {
                kit.TextSized(list.x0 + p.x, y, kSize, p.strong,
                              p.strong ? Look::Colour::kInk : Tok::kOnSurface, p.text);
            }
        }
    }
    return page.height;
}

} // namespace UprisingVr::Menu
