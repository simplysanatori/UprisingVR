// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A page of the in-game menu drawn by several threads, each its own rows of the same picture. The
// drawing's time goes with the pixels: about 35 ms for the headset's panel, 200 ms for a 4K window.

#pragma once

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "frame_xr/menu/tab_menu.h"

namespace FrameXr::Menu {

/// How many threads for a page this large; 1 at the headset's scale.
int BandsFor(float px_per_dp);

class BandPainter {
public:
    /// `diagram`: TabMenu::SetDiagram's, called from every one of the threads.
    BandPainter(float px_per_dp, int width, int height, int count, TabMenu::DiagramDraw diagram);
    ~BandPainter();
    BandPainter(const BandPainter&) = delete;
    BandPainter& operator=(const BandPainter&) = delete;

    /// Returns with the page done.
    void Draw(const MenuModel& model, const MenuView& view);
    std::vector<uint32_t>& Pixels();
    const MenuLayout& Layout() const;

private:
    struct Band;
    void Paint(Band& band);
    void Work(Band& band);

    const int width, height;
    std::vector<std::unique_ptr<Band>> bands; ///< the first is the caller's
    std::mutex mutex;
    std::condition_variable wake, done;
    const MenuModel* model = nullptr;
    const MenuView* view = nullptr;
    uint64_t round = 0;
    int painting = 0;
    bool quit = false;
};

} // namespace FrameXr::Menu
