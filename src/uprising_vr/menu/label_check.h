// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// For the tests and the menu dump: is every word on a drawn page clear of the controls beside it,
// and inside its row and its control? The look notes where its rows and controls go, the kit
// notes the words.

#pragma once

#include <algorithm>
#include <string>
#include <vector>
#include "frame_xr/menu/look.h"
#include "frame_xr/menu/md3.h"

namespace UprisingVr::Menu {

class LabelCheck {
public:
    explicit LabelCheck(FrameXr::Menu::Kit& kit_) : kit{kit_} {
        using namespace FrameXr::Menu;
        was = CurrentLook();
        FrameXr::Menu::Look look = was;
        Parts& p = look.parts;
        g_parts = was.parts;
        g_texts.clear();
        g_controls.clear();
        g_rows.clear();
        g_depth = 0;
        p.row = [](Kit& k, const Rect& r, float radius, State st, bool whole) {
            g_rows.push_back({r, k.Clipped()});
            g_parts.row(k, r, radius, st, whole);
        };
        p.button = [](Kit& k, const Rect& r, ButtonStyle b, char32_t icon, const std::string& label,
                      State st, Type t) {
            const Drawn drawn(k, "button", r);
            g_parts.button(k, r, b, icon, label, st, t);
        };
        p.segmented = [](Kit& k, const Rect& r, const std::vector<std::string>& options,
                         int selected, int hover, int pressed, bool disabled) {
            const std::vector<float> e = g_parts.segment_edges(k, r, options);
            const Drawn drawn(k, "choice", r, e);
            g_parts.segmented(k, r, options, selected, hover, pressed, disabled);
        };
        p.toggle = [](Kit& k, const Rect& r, bool on, State st) {
            const float w = std::clamp(r.W(), 104.0f, Dim::kControlW); // as look.cpp draws it
            const Drawn drawn(k, "switch", {r.x1 - w, r.y0, r.x1, r.y1});
            g_parts.toggle(k, r, on, st);
        };
        p.slider = [](Kit& k, const Rect& r, float t, const std::string& value, State st, int stops,
                      bool with_value) {
            const Drawn drawn(k, "slider", r);
            g_parts.slider(k, r, t, value, st, stops, with_value);
        };
        p.menu_button = [](Kit& k, const Rect& r, const std::string& value, bool open, State st,
                           bool recommended) {
            const Drawn drawn(k, "menu button", r);
            g_parts.menu_button(k, r, value, open, st, recommended);
        };
        SetLook(look);
        kit.RecordText(&g_texts);
    }
    ~LabelCheck() {
        kit.RecordText(nullptr);
        FrameXr::Menu::SetLook(was);
    }
    LabelCheck(const LabelCheck&) = delete;
    LabelCheck& operator=(const LabelCheck&) = delete;

    /// How many words in rows were measured.
    int Measured() const {
        return measured;
    }

    /// What's wrong on the page drawn since, a line each. Not for a page with something over it (an
    /// open list, a dialog). `cut`: a word cut short with "\u2026" too, as only long names may be.
    std::vector<std::string> Faults(bool cut = false) {
        using namespace FrameXr::Menu;
        std::vector<std::string> out;
        const auto on_view = [](const Rect& r, const Rect& clip) {
            return clip.Contains(r.Cx(), r.y0 + 1.0f) && clip.Contains(r.Cx(), r.y1 - 1.0f);
        };
        for (std::size_t i = 0; i < g_texts.size(); i++) {
            const DrawnText& t = g_texts[i];
            if (!on_view(t.box, t.clip)) {
                continue;
            }
            const Control* own = nullptr;
            for (const Control& c : g_controls) {
                own = i >= c.from && i < c.to ? &c : own;
            }
            if (own) { // its own words, a choice's between its edges
                float x0 = own->r.x0, x1 = own->r.x1;
                for (std::size_t e = 0; e + 1 < own->edges.size(); e++) {
                    if (t.box.Cx() >= own->edges[e] && t.box.Cx() < own->edges[e + 1]) {
                        x0 = own->edges[e];
                        x1 = own->edges[e + 1];
                    }
                }
                if (t.box.x0 < x0 + 2.0f || t.box.x1 > x1 - 2.0f) {
                    out.push_back("\"" + t.text + "\" leaves its " + own->part);
                }
            } else {
                for (const Control& c : g_controls) {
                    // only as much of it as a scrolled list shows
                    if (std::min({t.box.x1, c.r.x1, c.clip.x1}) >
                            std::max({t.box.x0, c.r.x0, c.clip.x0}) &&
                        std::min({t.box.y1, c.r.y1, c.clip.y1}) >
                            std::max({t.box.y0, c.r.y0, c.clip.y0})) {
                        out.push_back("\"" + t.text + "\" meets a " + c.part);
                    }
                }
            }
            for (const Ground& row : g_rows) {
                if (row.r.Contains(t.box.x0 + 1.0f, t.box.Cy())) {
                    measured++;
                    if (t.box.x1 > row.r.x1 - 8.0f) {
                        out.push_back("\"" + t.text + "\" leaves its row");
                    }
                    if (cut && !own && t.text.ends_with("\xE2\x80\xA6")) {
                        out.push_back("\"" + t.text + "\" is cut short");
                    }
                }
            }
        }
        g_texts.clear();
        g_controls.clear();
        g_rows.clear();
        return out;
    }

private:
    struct Ground {
        FrameXr::Menu::Rect r, clip;
    };
    struct Control {
        std::string part;
        FrameXr::Menu::Rect r, clip;
        std::vector<float> edges;     ///< a choice's
        std::size_t from = 0, to = 0; ///< its words in g_texts
    };
    /// A control while the look draws it (one inside another counts as the outer one).
    struct Drawn {
        Drawn(const FrameXr::Menu::Kit& k, const char* part, const FrameXr::Menu::Rect& r,
              std::vector<float> edges = {}) {
            if (g_depth++ == 0) {
                g_controls.push_back(
                    {part, r, k.Clipped(), std::move(edges), g_texts.size(), g_texts.size()});
            }
        }
        ~Drawn() {
            if (--g_depth == 0) {
                g_controls.back().to = g_texts.size();
            }
        }
    };

    FrameXr::Menu::Kit& kit;
    FrameXr::Menu::Look was;
    int measured = 0;
    // The look's parts are plain functions
    static inline FrameXr::Menu::Parts g_parts;
    static inline std::vector<FrameXr::Menu::DrawnText> g_texts;
    static inline std::vector<Control> g_controls;
    static inline std::vector<Ground> g_rows;
    static inline int g_depth = 0;
};

} // namespace UprisingVr::Menu
