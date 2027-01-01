// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Kid Icarus: Uprising's menus are models in one scene, the top screen's in some of its layers and
// the bottom screen's in others. This reads which models are in it, the names the game's files give
// them and their nodes, and where each mesh's vertices are for the GPU, so a draw can be told by
// the model it belongs to (video_core/kiu_menu.h). The names are the same in every language and
// build.
//
// Where to look (the scene's layers, a model's file and its nodes) was learnt from UprisingHack,
// a PC port of the game (https://github.com/patricksmill/UprisingHack, MIT); the scene's own
// pointer and the meshes' vertices were found in the running game.
//
// Pure, unit tested (src/tests/frame_xr/kiu_scene.cpp).

#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "video_core/kiu_menu.h"

namespace FrameXr::Kiu::Scene {

struct Mesh {
    uint32_t vertices = 0; ///< physical, its first vertex array's
    std::string node;      ///< the node it is drawn by; none: `@` and its number in the model
    bool operator==(const Mesh&) const = default;
};
struct Model {
    bool top = false;
    std::string name;
    std::vector<Mesh> meshes;
    bool operator==(const Model&) const = default;
};
using Models = std::vector<Model>;

/// In the game's data, the same place in both builds.
inline constexpr uint32_t kScene = 0xF2F1A0;
/// The scene's name, in it: "MainScene".
inline constexpr uint32_t kName = 0x20, kNameA = 0x6E69614D, kNameB = 0x6E656353;
inline constexpr uint32_t kLayers = 0xEC, kLayerSize = 0x28, kLayerCount = 0x13;
inline constexpr uint32_t kFirstBottom = 0xF; ///< the layers below are the top screen's
inline constexpr uint32_t kCmdl = 0x4C444D43;

namespace Detail {

template <typename Reader>
struct In {
    const Reader& m;
    uint32_t At(uint32_t a) const {
        uint32_t v = 0;
        return m.Read32(a, v) ? v : 0u;
    }
    /// The files' pointers are from where they are.
    uint32_t To(uint32_t a) const {
        const uint32_t v = At(a);
        return v != 0 ? a + v : 0u;
    }
    std::string Text(uint32_t a) const {
        std::string s;
        for (uint32_t i = 0; a != 0 && i < 32; ++i) {
            const uint32_t at = a + i;
            const char c = static_cast<char>(At(at & ~3u) >> (8 * (at & 3u)) & 0xFF);
            if (c == 0) {
                return s;
            }
            s += c;
        }
        return s;
    }
};

/// Where the GPU finds what the game has at `a`; 0: nowhere it draws from.
constexpr uint32_t Physical(uint32_t a) {
    return a >= 0x1F000000 && a < 0x1F600000   ? a - 0x1F000000 + 0x18000000
           : a >= 0x14000000 && a < 0x1C000000 ? a - 0x14000000 + 0x20000000
           : a >= 0x30000000 && a < 0x40000000 ? a - 0x30000000 + 0x20000000
                                               : 0u;
}

/// A list's bounds, of `size` byte entries, not more than `most`.
template <typename Reader>
std::pair<uint32_t, uint32_t> Range(const In<Reader>& g, uint32_t at, uint32_t most) {
    const uint32_t start = g.At(at), end = g.At(at + 4);
    return start != 0 && end >= start && end - start <= 4 * most ? std::pair{start, end}
                                                                 : std::pair{0u, 0u};
}

} // namespace Detail

/// The scene's models, each layer's as the game draws them, by their object. What tells whether
/// what Read gives is still so.
struct Drawn {
    uint32_t model = 0, file = 0, vertices = 0;
    bool top = false;
    bool operator==(const Drawn&) const = default;
};
template <typename Reader>
std::vector<Drawn> List(const Reader& m) {
    using namespace Detail;
    const In<Reader> g{m};
    std::vector<Drawn> out;
    const uint32_t scene = g.At(kScene);
    if (scene == 0 || g.At(scene + kName) != kNameA || g.At(scene + kName + 4) != kNameB) {
        return out;
    }
    const uint32_t layers = g.At(scene + kLayers);
    for (uint32_t l = 0; layers != 0 && l < kLayerCount; ++l) {
        const uint32_t list = g.At(layers + l * kLayerSize + 4);
        if (list == 0) {
            continue;
        }
        const auto [start, end] = Range(g, list + 0x18, 256);
        for (uint32_t at = start; at < end; at += 4) {
            const uint32_t model = g.At(at), file = model != 0 ? g.At(model + 8) : 0u;
            if (file == 0 || g.At(file + 4) != kCmdl) {
                continue;
            }
            // Its first shape's vertices: 0 while they are being loaded.
            const uint32_t shapes = g.To(file + 0xC8), shape = shapes != 0 ? g.To(shapes) : 0u;
            const uint32_t arrays = shape != 0 ? g.To(shape + 0x3C) : 0u;
            const uint32_t array = arrays != 0 ? g.To(arrays) : 0u;
            out.push_back({model, file, array != 0 ? g.At(array + 0x1C) : 0u, l < kFirstBottom});
        }
    }
    return out;
}

template <typename Reader>
Model ReadModel(const Reader& m, const Drawn& d) {
    using namespace Detail;
    const In<Reader> g{m};
    Model out;
    out.top = d.top;
    out.name = g.Text(g.To(d.file + 0xC));
    std::vector<std::string> nodes;
    if (const uint32_t names = g.To(d.file + 0xD0); names != 0) {
        const uint32_t count = g.At(names + 8);
        for (uint32_t i = 0; i < count && i < 256; ++i) {
            nodes.push_back(g.Text(g.To(names + 0x24 + 16 * i)));
        }
    }
    // The model's own list of its meshes, or its file's.
    std::vector<uint32_t> meshes;
    if (const auto [start, end] = Range(g, d.model + 0x170, 256); start != end) {
        for (uint32_t at = start; at < end; at += 4) {
            meshes.push_back(g.To(at));
        }
    } else if (const uint32_t table = g.To(d.file + 0xB8); table != 0) {
        for (uint32_t i = 0; i < g.At(d.file + 0xB4) && i < 256; ++i) {
            meshes.push_back(g.To(table + 4 * i));
        }
    }
    const uint32_t shapes = g.To(d.file + 0xC8), shape_count = g.At(d.file + 0xC4);
    for (std::size_t i = 0; i < meshes.size(); ++i) {
        const uint32_t mesh = meshes[i];
        const uint32_t index = mesh != 0 ? g.At(mesh + 0x18) : shape_count;
        if (shapes == 0 || index >= shape_count) {
            continue;
        }
        const uint32_t shape = g.To(shapes + 4 * index);
        const uint32_t arrays = shape != 0 ? g.To(shape + 0x3C) : 0u;
        const uint32_t array = arrays != 0 ? g.To(arrays) : 0u;
        const uint32_t vertices = array != 0 ? Physical(g.At(array + 0x1C)) : 0u;
        if (vertices != 0) {
            const uint32_t node = g.At(mesh + 0x24) >> 16;
            out.meshes.push_back({vertices, node < nodes.size() && !nodes[node].empty()
                                                ? nodes[node]
                                                : "@" + std::to_string(i)});
        }
    }
    return out;
}

/// Reads the models again only when the list of them changed.
class Watch {
public:
    /// True: they are others than before.
    template <typename Reader>
    bool Update(const Reader& m) {
        std::vector<Drawn> now = List(m);
        if (now == drawn) {
            return false;
        }
        drawn = std::move(now);
        models.clear();
        for (const Drawn& d : drawn) {
            models.push_back(ReadModel(m, d));
        }
        return true;
    }
    void Clear() {
        drawn.clear();
        models.clear();
    }
    const Models& Now() const {
        return models;
    }

private:
    std::vector<Drawn> drawn;
    Models models;
};

/// PauseRow's `list`.
inline constexpr uint32_t kPauseList = 0, kRoomPauseList = 2;

/// The row that is marked in the list behind a pause's Options, from 1, its way back being the
/// first; 0: the list isn't there or still comes. The pause's own three buttons open at one tap, so
/// theirs isn't told. `list`: the list's own number among its pages, a room's pause has another.
/// The same places in both games.
template <typename Reader>
uint32_t PauseRow(const Reader& m, uint32_t list = kPauseList) {
    // The page that is to be there and the one that is, the list or one behind a row; how far it
    // has come.
    constexpr uint32_t kBattleUi = 0xEE3098 + 0x140, kMarked = 0x2AB8, kTo = 0x2AB4, kAt = 0x2B28,
                       kThere = 0x2B34, kOne = 0x3F800000, kMost = 8;
    const Detail::In<Reader> g{m};
    const uint32_t ui = g.At(kBattleUi);
    if (ui == 0 || g.At(ui + kThere) != kOne || g.At(ui + kTo) != list || g.At(ui + kAt) != list) {
        return 0;
    }
    const uint32_t marked = g.At(ui + kMarked);
    return marked < kMost ? marked + 1 : 0u;
}

/// What the game has outlined in a menu, by the hash of its name or its number from 1, while it
/// would take another; 0: not known. The game has a list of its tasks, a task a list of what runs
/// in it, the page's own object in the task called MENUID_HOME. Its address is another one at each
/// visit.
template <typename Reader>
uint32_t Outlined(const Reader& m, int menu) {
    struct Page {
        int menu;
        uint32_t classes[2]; ///< EUR, USA Rev 1
        uint32_t outlined;   ///< and its name; `number`: a byte, 0 the first
        uint32_t moves;      ///< `moving`: to another one, at its next picture. 0: it doesn't say
        uint32_t state;      ///< says if the page takes another. 0: it always does
        uint32_t ready;      ///< while it's this
        uint32_t busy;       ///< or, not 0, while it isn't this
        bool number;
        uint32_t moving = 1; ///< the bit of `moves`
    };
    static constexpr Page kPages[] = {
        {1, {0xCF24DC, 0xCF243C}, 0x6C},
        {2, {0xCEC494, 0xCEC3F4}, 0x34},
        {3, {0xCFC470, 0xCFC3D0}, 0x5C, 0x150, 0x144, 0, 1}, // 1: the game's own guide has them
        {4, {0xCFBE3C, 0xCFBD9C}, 0x44},
        {10, {0xCF01F4, 0xCF0154}, 0x2E4},
        {11, {0xCFCAC8, 0xCFCA28}, 0x44},
        // It comes in with this bit for about 0.3 s. A tap by then marks the other button, but the
        // large picture stays what it was.
        {14, {0xCEC358, 0xCEC2B8}, 0x2E4, 0x374, 0x384, 1, 0, false, 8},
        {15, {0xCEED6C, 0xCEECCC}, 0xA0},
        {16, {0xCF82E8, 0xCF8248}, 0x44},
        {17, {0xCEAF38, 0xCEAE98}, 0x44},
        {19, {0xCF857C, 0xCF84DC}, 0x44},
        {21, {0xCF2430, 0xCF2390}, 0x44},
        {22, {0xCF2408, 0xCF2368}, 0x44},
        {23, {0xCFA0D4, 0xCFA034}, 0x60, 0, 0, 0, 0, true},
        {24, {0xCF9518, 0xCF9478}, 0x44},
        {25, {0xCF9C00, 0xCF9B60}, 0x44},
        {27, {0xCF00D8, 0xCF0038}, 0x58},
        {28, {0xCF2234, 0xCF2194}, 0x60},
        {32, {0xCF8338, 0xCF8298}, 0x420},
        {34, {0xCF74B4, 0xCF7414}, 0x3F8},
        {40, {0xCF2468, 0xCF23C8}, 0x44},
        {41, {0xCF2490, 0xCF23F0}, 0x304},
        {42, {0xCEE260, 0xCEE1C0}, 0xDC, 0, 0, 0, 0, true},
        {45, {0xCEC4BC, 0xCEC41C}, 0x44},
        {51, {0xCEE238, 0xCEE198}, 0x630, 0, 0x24C, 8, 0, true},
    };
    // A list's head and its links are {the owner, the next link, the one before}. A task's own link
    // is at +0x34 of it and names +0x28 as its owner; the list of what runs in it is at +0x50.
    static constexpr uint32_t kTasks = 0xF2F5FC, kOwner = 0x28, kRunning = 0x50, kNext = 4;
    constexpr int kMostTasks = 64, kMost = 16;
    const Detail::In<Reader> g{m};
    for (const Page& page : kPages) {
        if (page.menu != menu) {
            continue;
        }
        uint32_t link = g.At(kTasks + kNext);
        for (int t = 0; link != 0 && link != kTasks && t < kMostTasks;
             ++t, link = g.At(link + kNext)) {
            const uint32_t owner = g.At(link), running = owner - kOwner + kRunning;
            uint32_t node = owner != 0 ? g.At(running + kNext) : 0u;
            for (int i = 0; node != 0 && node != running && i < kMost;
                 ++i, node = g.At(node + kNext)) {
                const uint32_t object = g.At(node), type = object != 0 ? g.At(object) : 0u;
                if (type == page.classes[0] || type == page.classes[1]) {
                    const uint32_t state = page.state != 0 ? g.At(object + page.state) : 0u;
                    const bool busy =
                        (page.moves != 0 && (g.At(object + page.moves) & page.moving) != 0) ||
                        (page.state != 0 &&
                         (page.busy != 0 ? state == page.busy : state != page.ready));
                    const uint32_t it = g.At(object + page.outlined);
                    return busy ? 0u : page.number ? (it & 0xFF) + 1 : it;
                }
            }
        }
    }
    return 0;
}

/// How a program lays out the menu the game numbers `menu`, of these models, in a picture up to
/// `wide` times as wide as the game's own. Null: it doesn't, both screens are shown. Asked when any
/// of them changed. `floats`: for Angel's Aim's view (KiuMenu::Table::panel). `dialog`: the game's 2D
/// box is up (kiu_ui.h kDialogsAsk). `anything`: also with a model it doesn't know, which may be a
/// question's (KiuMenu::Table::unknown).
using Lay = std::shared_ptr<const VideoCore::KiuMenu::Table> (*)(int menu, const Models& models,
                                                                 float wide, bool floats, bool dialog,
                                                                 bool anything);
inline std::atomic<Lay> g_lay{nullptr};
/// The pause of a battle with a question over it, beside the numbers of common/frame_way.h.
inline constexpr int kPauseAsk = 102;
/// In a room (Together): the match's pause and the arena's Options; the match's end.
inline constexpr int kRoomPause = 104, kRoomOver = 105;
/// A battle's picture that isn't a chapter's (frame_xr/kiu_hud2.h KnowsBelow), and the game stands.
inline constexpr int kUnknownPause = 106;
/// The Practice Range's pause, and its Options' list.
inline constexpr int kPracticePause = 107;
/// Reticle/Camera, from the menus' Options too.
inline constexpr int kAdjust = 108;
/// Behind a pause's Options, in any battle.
inline constexpr int kPauseMore = 109, kPauseVolume = 110, kPauseConfig = 111;
/// Together's own places for two of these.
inline constexpr int kRoomAdjust = 112, kRoomConfig = 113;
/// Angel's Aim, the Practice Range or Try It! while he plays: the way out alone, which Try It! has no
/// pause for.
inline constexpr int kPracticeOut = 114;
/// A box of the game's with no menu up (kiu_ui.h AsksOutside): "Created extra data." before the
/// title of a game without a save.
inline constexpr int kBox = 115;
/// Control Configuration's last step, the buttons, behind a pause and in a room.
inline constexpr int kPauseButtons = 116, kRoomButtons = 117;
/// Another number: the menu is to be laid out anew.
inline std::atomic<int> g_lay_again{0};

} // namespace FrameXr::Kiu::Scene
