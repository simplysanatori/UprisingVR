// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include <utility>
#include "uprising_vr/one_screen/menus/pointer.h"

namespace UprisingVr::Menus {

Touch Pointer::Update(const In& in) {
    if (in.page != page_) {
        const bool over = in.touch.pressed && was_pressed_;
        *this = {};
        page_ = in.page;
        over_ = over;
    }
    if (over_) {
        over_ = in.touch.pressed;
        return {};
    }
    const uint32_t under = in.of == in.page ? in.under : 0;
    bool began = in.touch.pressed && !was_pressed_, waited = false;
    bool ended = !in.touch.pressed && was_pressed_;
    was_pressed_ = in.touch.pressed;
    if (under != under_) {
        under_ = wants_ = under;
    }
    // A tap of ours, or the rest after it, goes on.
    const auto go_on = [&]() -> Touch {
        if (--left_ > 0) {
            return now_ == Do::Tap ? tap_ : Touch{};
        }
        now_ = now_ == Do::Tap ? Do::Rest : Do::Nothing;
        left_ = std::max(kRest, in.settles);
        return {};
    };
    if (began) {
        pressed_ = under;
        at_ = in.touch;
        // On top of a tap, or right after it, the game would take both for one press: it waits.
        kept_ = now_ != Do::Nothing;
        plain_ = false;
    }
    if (kept_) {
        wants_ = pick_ = 0;
        if (in.touch.pressed) {
            if (now_ != Do::Nothing) {
                return go_on();
            }
            began = waited = true;
        } else { // a click, over before it could be passed on
            pick_ = pressed_;
            plain_ = pressed_ == 0;
            wants_ = pressed_ != tapped_ ? pressed_ : 0;
            wait_ = kWait;
            ended = false;
        }
        kept_ = false;
    }
    if (in.touch.pressed) {
        // Right after the tap that outlines it, the outline is as good as there.
        const bool there = under == in.outlined || (waited && under == tapped_);
        now_ = Do::Nothing;
        wants_ = pick_ = 0;
        if (began) {
            pressed_ = in.outlined != 0 && !there ? under : 0;
            tapped_ = 0;
            passed_ = 0;
            at_ = in.touch;
        } else if (std::abs(in.touch.x - at_.x) + std::abs(in.touch.y - at_.y) > 0.05f) {
            pressed_ = 0; // a drag
        }
        ++passed_;
        return tap_ = in.touch;
    }
    if (ended) {
        pick_ = tapped_ = pressed_;
        wait_ = kWait;
        if (passed_ < kTap) { // too short for the game to see it for sure
            now_ = Do::Tap;
            left_ = kTap - passed_;
            return tap_;
        }
        now_ = Do::Rest;
        left_ = std::max(kRest, in.settles);
        return {};
    }
    if (now_ != Do::Nothing) {
        return go_on();
    }
    if (std::exchange(plain_, false)) {
        tap_ = {at_.x, at_.y, true};
    } else if (pick_ != 0) {
        if (in.outlined == pick_) {
            tap_ = {at_.x, at_.y, true};
            pick_ = 0;
        } else if (wants_ != 0 && in.outlined != 0) {
            tap_ = {at_.x, at_.y, true};
            wants_ = 0;
        } else {
            pick_ = --wait_ > 0 ? pick_ : 0;
            return {};
        }
    } else if (wants_ != 0 && in.outlined != 0) {
        const bool there = in.outlined == wants_;
        tapped_ = wants_;
        wants_ = 0;
        if (there) {
            return {};
        }
        tap_ = {in.x, in.y, true};
    } else {
        return {};
    }
    now_ = Do::Tap;
    left_ = kTap;
    return tap_;
}

} // namespace UprisingVr::Menus
