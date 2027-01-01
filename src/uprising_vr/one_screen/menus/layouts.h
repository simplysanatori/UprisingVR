// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Where a menu's parts go, written down as text (layouts.cpp, `kLayouts`): a line for each thing,
// `#` and what follows it is a remark. Places are in the game's pixels, on its screens and in a
// picture 240 high and 400 wide; a wider one moves them by their anchor.
//
//   page MENU [TITLE] [battle]  the game's number of the menu. More pages with the same number: the
//                               first that fits what is up. battle: over a battle's picture.
//   part NAME FX FY TX TY SCALE ANCHOR [id=HEX [press=X,Y]] [clip=X0,Y0,X1,Y1 [round=R]] [still] [edge]
//        [under] [rest] [fine] [apart=A] [lines=Y0,HIGH] [each=N] [stretch=S] [onscreen] [cut]
//        [tiles] [row=V] [asks[=L]] [solid] [middle[=ROOM]] [flip] [beyond=N] [ends]
//                               FX FY of the game's screen goes to TX TY, SCALE times as large.
//                               ANCHOR: l, c, r  it stays at that side of a wider picture
//                                       0.3      so much of what is more goes to its left
//                                       w        as much wider as the picture is
//                                       v        as much larger, from the middle
//                               press: where the game is touched for it, when the middle of
//                               what it draws doesn't pick. id: what the game calls it when it's outlined, not for one a single
//                               tap picks (Back): pointing at it is a tap. still: pointing at
//                               it does nothing. edge: a dark edge round its words. under: placed,
//                               but in the game's own picture, for a background with a 3D figure
//                               before it. rest: a press on nothing is on it. fine: a press
//                               follows the pointer at once, on others only once it has clearly
//                               moved (pages.h TouchAt). apart, lines, each: kiu_menu.h Part.
//                               onscreen: what the game parks wholly off its screen isn't drawn.
//                               cut: clip and round cut its models too. tiles: no line where two of
//                               its tiles meet, a model's or the words'. row: every corner of its models samples this row of
//                               the texture (0 to 1), for one that has some on the border of two
//                               pictures. asks: a question's box, kiu_menu.h Part;
//                               L of the page's light is left. solid: its models, or its box's paper,
//                               are drawn three times, as they let some of what is behind through.
//                               middle: its words have their middle at TX, wherever the game has
//                               it, and are smaller if there's less than ROOM left at a side.
//                               stretch: wider by that, below 0 mirrored. flip: upside down.
//                               beyond: its words' quads that end at the side of the game's screen
//                               are N longer there. ends: they have an end of their own, so none
//                               is made for them in Angel's Aim's view (KiuMenu::SoftEdge).
//                               Of a question's box: wider=N its plain paper, on each side; centred
//                               its lines of text; nolines its models without their lines;
//                               even=X0,Y0,X1,Y1 its paper has one colour in there.
//   with PART PARTS             PARTS, with commas, are only there while PART is in the picture,
//   unless PART PARTS           or while it isn't. A part can have two of these.
//   else PART OTHER             while PART isn't there, its models are drawn as OTHER's.
//   before PART OTHER X         PART's words, which end at X in the game's picture, end just left
//                               of OTHER's.
//   mesh MODEL NODES PART       NODES: `*`, or names with commas. A name can end in `*`. The first
//                               line that fits a mesh counts. One without a name is @0, @1 ... by
//                               its number in the model.
//   top MODEL NODES PART        The same for the top screen's models only.
//   words SIDE X0 Y0 X1 Y1 PART [whole | asks PART2] [also]
//                               SIDE: top, bottom. The text, and other quads without a model, that
//                               are in the box; whole: that fill it.
//                               asks: a question's dim on the lower screen (it fills the box); the
//                               words after it go to PART2 while it's up. With the questions' page
//                               they are its `dialog`'s. also: and to what the
//                               lines after it say, so it's there twice.
//   floats LINE                 a `part` or `words` line only where the page floats in the view
//                               (Angel's Aim): a part of the same name is this one there.
//   need MODEL                  the page is this one only while that model is drawn.
//   without MODEL               only while it isn't.
//
// PART can be `drop` (not drawn) and `leave` (as the game has it, in its picture, wider). A mesh of
// the top screen that no line fits is left; of the bottom screen: something isn't known, the page
// isn't this one.
//
// Page 122 (layouts_questions.cpp) is every page's: its lines for the bottom screen's models come
// before the page's own.

#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "frame_xr/kiu_scene.h"
#include "video_core/kiu_menu.h"

namespace UprisingVr::Menus {

struct PageLayout;
/// The questions of all pages, one way.
struct Asking {
    const PageLayout* page = nullptr;
    bool dialog = false;   ///< the game's 2D box is up, whether or not this page has a line
    bool anything = false; ///< a model without a line may be a question's (Table::unknown)
};

struct PageLayout {
    struct Part {
        std::string name;
        VideoCore::KiuMenu::Point from, to;
        float scale = 1.0f;
        char anchor = 0; ///< w, v; 0: `side`
        float side = 0.0f;
        uint32_t id = 0;
        VideoCore::KiuMenu::Point press{-1, -1}; ///< kiu_menu.h Part
        VideoCore::KiuMenu::Box clip;
        std::vector<VideoCore::KiuMenu::Box> more;
        float round = 0;
        bool still = false, edge = false, light = false, pale = false, under = false, rest = false,
             onscreen = false, cut = false, tiles = false, fine = false, asks = false,
             solid = false, centred = false, no_lines = false;
        float wider = 0;
        VideoCore::KiuMenu::Box even;
        float leaves = VideoCore::KiuMenu::kAskLeaves;
        float row = -1;
        int each = 0;
        float stretch = 1.0f; ///< across, as well
        bool flip = false, middle = false, ends = false;
        float room = 0, beyond = 0;
        float apart = 0, lines_from = 0, lines = 0;
        int with = VideoCore::KiuMenu::kLeave, unless = VideoCore::KiuMenu::kLeave,
            also = VideoCore::KiuMenu::kLeave, other = VideoCore::KiuMenu::kLeave,
            before = VideoCore::KiuMenu::kLeave;
        float right = 0;

        VideoCore::KiuMenu::Place In(float wide) const;
    };
    struct Mesh {
        std::string model;
        std::vector<std::string> nodes;
        int part = VideoCore::KiuMenu::kLeave;
        bool top = false; ///< only there
    };
    struct Words {
        bool top = false;
        VideoCore::KiuMenu::Words at;
    };
    int menu = -1;
    std::string title;
    bool battle = false;
    std::vector<Part> parts;
    std::vector<Mesh> meshes;
    std::vector<Words> words;
    std::vector<std::string> needs, without;
    bool last = false; ///< KiuMenu::Under
    std::shared_ptr<const PageLayout> floats; ///< with its `floats` lines; null: it has none

    /// Null: it isn't this one that is up. `missing` gets the first of the bottom screen's meshes
    /// no line fits.
    std::shared_ptr<const VideoCore::KiuMenu::Table> For(const FrameXr::Kiu::Scene::Models& models,
                                                         float wide,
                                                         std::string* missing = nullptr,
                                                         const Asking& asking = {}) const;
};

/// `wrong` gets a line for each that can't be read.
std::vector<PageLayout> ReadLayouts(std::string_view text,
                                    std::vector<std::string>* wrong = nullptr);

/// The app's own: layouts.cpp's and the ones of the other files, a group of pages in each.
std::string_view OwnLayouts();
std::string_view RoomLayouts();   ///< layouts_rooms.cpp
std::string_view MatchLayouts();  ///< layouts_match.cpp
std::string_view StreetLayouts(); ///< layouts_street.cpp
std::string_view ListLayouts();   ///< layouts_lists.cpp
std::string_view ResultLayouts(); ///< layouts_results.cpp
std::string_view QuestionLayouts(); ///< layouts_questions.cpp

} // namespace UprisingVr::Menus
