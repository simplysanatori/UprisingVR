// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <cstddef>
#include <catch2/catch_test_macros.hpp>
#include "common/bounded_threadsafe_queue.h"

namespace {

int g_alive = 0;

struct Counted {
    Counted() {
        ++g_alive;
    }
    explicit Counted(int value_) : value{value_} {
        ++g_alive;
    }
    Counted(const Counted& other) : value{other.value} {
        ++g_alive;
    }
    Counted& operator=(const Counted&) = default;
    ~Counted() {
        --g_alive;
    }
    int value = 0;
};

} // namespace

TEST_CASE("Bounded queue: an entry's place is used again, and nothing of the one before is left",
          "[common][queue]") {
    constexpr std::size_t kPlaces = 8;
    g_alive = 0;
    {
        Common::MPSCQueue<Counted, kPlaces> queue;
        const int made = g_alive;
        for (int i = 0; i < 100; i++) {
            queue.EmplaceWait(i);
            REQUIRE(queue.TryEmplace(1000 + i));
            Counted out;
            queue.PopWait(out);
            CHECK(out.value == i);
            REQUIRE(queue.TryPop(out));
            CHECK(out.value == 1000 + i);
        }
        CHECK(g_alive == made);
    }
    CHECK(g_alive == 0);
}
