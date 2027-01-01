// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include <utility>
#include "frame_xr/menu/bands.h"

namespace FrameXr::Menu {

int BandsFor(float px_per_dp) {
    constexpr float kHeadset = 1.8f;
    if (px_per_dp <= kHeadset) {
        return 1;
    }
    const int cores = static_cast<int>(std::thread::hardware_concurrency()) / 2;
    const float larger = px_per_dp / kHeadset;
    return std::clamp(static_cast<int>(std::ceil(larger * larger * 1.5f)), 1,
                      std::clamp(cores, 1, 8));
}

struct BandPainter::Band {
    explicit Band(float px_per_dp) : kit{px_per_dp} {}
    Kit kit;
    TabMenu menu;
    frame_xr::ui::Canvas canvas;
    std::thread thread;
};

BandPainter::BandPainter(float px_per_dp, int width_, int height_, int count,
                         TabMenu::DiagramDraw diagram)
    : width{width_}, height{height_} {
    for (int i = 0; i < std::max(count, 1); i++) {
        auto& band = *bands.emplace_back(std::make_unique<Band>(px_per_dp));
        band.menu.SetDiagram(diagram);
        band.canvas.band_y0 = height * i / count;
        band.canvas.band_y1 = height * (i + 1) / count;
    }
    for (std::size_t i = 1; i < bands.size(); i++) {
        bands[i]->thread = std::thread([this, &band = *bands[i]] { Work(band); });
    }
}

BandPainter::~BandPainter() {
    {
        std::scoped_lock lock{mutex};
        quit = true;
    }
    wake.notify_all();
    for (auto& band : bands) {
        if (band->thread.joinable()) {
            band->thread.join();
        }
    }
}

void BandPainter::Paint(Band& band) {
    band.canvas.Init(width, height);
    band.kit.Begin(band.canvas);
    band.menu.Draw(band.kit, *model, *view);
}

void BandPainter::Draw(const MenuModel& model_, const MenuView& view_) {
    auto& all = bands.front()->canvas;
    all.px.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    {
        std::scoped_lock lock{mutex};
        model = &model_;
        view = &view_;
        painting = static_cast<int>(bands.size()) - 1;
        round++;
    }
    wake.notify_all();
    Paint(*bands.front());
    std::unique_lock lock{mutex};
    done.wait(lock, [this] { return painting == 0; });
}

void BandPainter::Work(Band& band) {
    uint64_t last = 0;
    std::unique_lock lock{mutex};
    while (true) {
        wake.wait(lock, [&] { return quit || round != last; });
        if (quit) {
            return;
        }
        last = round;
        lock.unlock();
        Paint(band);
        const auto at = static_cast<std::ptrdiff_t>(band.canvas.band_y0) * width;
        const auto end = static_cast<std::ptrdiff_t>(band.canvas.band_y1) * width;
        std::copy(band.canvas.px.begin() + at, band.canvas.px.begin() + end,
                  bands.front()->canvas.px.begin() + at);
        lock.lock();
        if (--painting == 0) {
            done.notify_one();
        }
    }
}

std::vector<uint32_t>& BandPainter::Pixels() {
    return bands.front()->canvas.px;
}

const MenuLayout& BandPainter::Layout() const {
    return bands.front()->menu.Layout();
}

} // namespace FrameXr::Menu
