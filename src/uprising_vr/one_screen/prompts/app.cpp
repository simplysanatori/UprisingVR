// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>
#include "common/frame_way.h"
#include "common/logging/log.h"
#include "core/core.h"
#include "core/hle/service/apt/apt.h"
#include "core/memory.h"
#include "uprising_vr/menu/controls.h"
#include "uprising_vr/one_screen/prompts/app.h"
#include "uprising_vr/one_screen/prompts/prompts.h"
#include "uprising_vr/window/host.h"

namespace UprisingVr::Prompts {

namespace {

namespace Painted = VideoCore::Painted;

// All of it is the emulation thread's. A worker gets copies (PaintLater).
Symbols g_symbols;
std::vector<FontSheet> g_font; ///< its addresses are physical
const uint8_t* g_font_from = nullptr;

const FontSheet* InFont(const Painted::Texture& t) {
    const auto it = std::find_if(g_font.begin(), g_font.end(),
                                 [&](const FontSheet& s) { return s.address == t.addr; });
    return it != g_font.end() && it->width == t.width && it->height == t.height &&
                   it->format == t.format
               ? &*it
               : nullptr;
}

bool Wants(const Painted::Texture& t) {
    return SizeOfASheet(t.width, t.height, t.format) || InFont(t);
}

bool Knows(const Painted::Texture& t, const Painted::Picture& game) {
    return InFont(t) || Find(game, t.format);
}

void MakeLarge(const Painted::Texture& t, Painted::Picture& picture) {
    Enlarge(picture, t.width);
}

/// The buttons as they are now, copied: a worker may paint them while they change here.
std::function<bool(Painted::Picture&)> PaintLater(const Painted::Texture& t,
                                                  const Painted::Picture& game) {
    std::vector<Patch> patches;
    const char* name = nullptr;
    if (const FontSheet* font = InFont(t)) {
        patches = font->patches;
    } else if (const Sheet* sheet = Find(game, t.format)) {
        patches.assign(sheet->patches.begin(), sheet->patches.end());
        name = sheet->name; // a literal
    }
    return [width = t.width, patches = std::move(patches), name,
            symbols = g_symbols](Painted::Picture& picture) {
        if (!Paint(picture, width, patches, symbols)) {
            return false;
        }
        if (name) {
            LOG_INFO(Frontend, "prompts: {} is painted on", name);
        }
        return true;
    };
}

bool PaintOn(const Painted::Texture& t, const Painted::Picture& game, Painted::Picture& picture) {
    return PaintLater(t, game)(picture);
}

constexpr Painted::Painter kPainter{&Wants, &Knows, &MakeLarge, &PaintOn, &PaintLater};

/// True: another font, or it moved.
bool LookForFont() {
    const auto apt = Service::APT::GetModule(Core::System::GetInstance());
    const auto font = apt ? apt->RelocatedSharedFont() : Service::APT::Module::SharedFont{};
    if (font.data.data() == g_font_from) {
        return false;
    }
    g_font_from = font.data.data();
    g_font = font.data.empty() ? std::vector<FontSheet>{} : FontButtons(font.data, font.address);
    for (FontSheet& sheet : g_font) {
        sheet.address = sheet.address - Memory::LINEAR_HEAP_VADDR + Memory::FCRAM_PADDR;
    }
    LOG_INFO(Frontend, "prompts: the font has buttons in {} textures", g_font.size());
    return true;
}

} // namespace

void AtVBlank() {
    using Common::FrameWay::Way;
    constexpr int kEvery = 15; // a quarter of a second
    static int wait = 0;
    const Way way = Common::FrameWay::g_now.way.load(std::memory_order_relaxed);
    if (!g_wanted.load(std::memory_order_relaxed) || way == Way::AngelsAim) {
        if (Painted::g_painter.load(std::memory_order_relaxed)) {
            Painted::g_painter.store(nullptr, std::memory_order_release);
        }
        wait = 0;
        return;
    }
    if (wait-- > 0) {
        return;
    }
    wait = kEvery;
    const Symbols now = Menu::PromptSymbols(way == Way::Window, Window::PlaysWithKeys());
    const bool font = LookForFont();
    if (now != g_symbols || font) {
        g_symbols = now;
        Painted::g_again.fetch_add(1, std::memory_order_relaxed);
    }
    Painted::g_painter.store(&kPainter, std::memory_order_release);
}

void Uninstall() {
    Painted::g_painter.store(nullptr);
}

} // namespace UprisingVr::Prompts
