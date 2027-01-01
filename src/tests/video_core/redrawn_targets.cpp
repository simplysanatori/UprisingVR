// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <catch2/catch_test_macros.hpp>
#include "video_core/redrawn_targets.h"

using VideoCore::Redrawn::Targets;

TEST_CASE("redrawn targets: a picture drawn every frame, and one drawn once",
          "[video_core][redrawn]") {
    constexpr uint32_t screen = 0x18000000, kept = 0x18100000;
    Targets t;
    for (int frame = 0; frame < 3; ++frame) {
        REQUIRE_FALSE(t.EveryFrame(screen));
        t.Note(screen);
        t.Note(screen);
        REQUIRE_FALSE(t.EveryFrame(screen));
        t.Tick();
    }
    REQUIRE(t.EveryFrame(screen)); // before its first draw of this frame, and after
    t.Note(screen);
    t.Note(kept);
    REQUIRE(t.EveryFrame(screen));
    REQUIRE_FALSE(t.EveryFrame(kept));
    t.Tick();
    REQUIRE_FALSE(t.EveryFrame(kept));

    t.Tick(); // a frame without it: from the start again
    REQUIRE_FALSE(t.EveryFrame(screen));
    REQUIRE_FALSE(t.EveryFrame(0));
}

TEST_CASE("redrawn targets: many pictures in a frame don't push the screen's out",
          "[video_core][redrawn]") {
    constexpr uint32_t screen = 0x18000000;
    Targets t;
    for (int frame = 0; frame < 6; ++frame) {
        t.Note(screen);
        for (uint32_t i = 1; i <= 60; ++i) {
            t.Note(0x18000000 + i * 0x1000 + static_cast<uint32_t>(frame) * 0x100000);
        }
        t.Tick();
    }
    REQUIRE(t.EveryFrame(screen));
}

TEST_CASE("redrawn targets: a picture that went to a screen counts at once",
          "[video_core][redrawn]") {
    Targets t;
    REQUIRE_FALSE(t.DrawnAgain(0x18080000, 256 * 512 * 4));
    t.Sent(0x1809c000, 240, 400); // from inside a picture of 256 x 512
    t.Sent(0x18000000, 240, 320);
    t.Sent(0x18300000, 128, 256); // not a screen's size
    t.Sent(0, 240, 400);
    REQUIRE(t.DrawnAgain(0x18080000, 256 * 512 * 4));
    REQUIRE(t.DrawnAgain(0x18000000, 256 * 512 * 4));
    REQUIRE_FALSE(t.DrawnAgain(0x18300000, 256 * 512 * 4));
    REQUIRE_FALSE(t.DrawnAgain(0x18090000, 0x1000)); // ends before it
    REQUIRE_FALSE(t.DrawnAgain(0, 256 * 512 * 4));
    for (int i = 0; i < 9; ++i) {
        t.Tick();
    }
    REQUIRE(t.DrawnAgain(0x18080000, 256 * 512 * 4));
}
