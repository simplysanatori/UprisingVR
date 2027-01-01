// Copyright 2026 AzaharVR
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <map>
#include <catch2/catch_test_macros.hpp>
#include <unistd.h>
#include "input_common/frame_battery.h"

namespace fs = std::filesystem;
using namespace InputCommon;

namespace {
struct Supplies {
    fs::path dir = fs::temp_directory_path() / ("frame_battery_" + std::to_string(getpid()));
    Supplies() {
        fs::remove_all(dir);
        fs::create_directories(dir);
    }
    ~Supplies() {
        fs::remove_all(dir);
    }
    void Set(const std::string& name, const std::map<std::string, std::string>& files) const {
        fs::create_directories(dir / name);
        for (const auto& [file, text] : files) {
            std::ofstream(dir / name / file) << text << "\n";
        }
    }
};
} // namespace

TEST_CASE("Battery: what the headset's files say", "[battery]") {
    const Supplies s;
    REQUIRE_FALSE(Battery::Read(s.dir / "none"));
    REQUIRE_FALSE(Battery::Read(s.dir)); // a PC

    // The Frame's three, the evening of the red sign
    const auto frame = [&](const char* status, const char* percent, const char* online) {
        s.Set("max1720x_bat_7-36",
              {{"type", "Battery"}, {"present", "1"}, {"status", status}, {"capacity", percent}});
        s.Set("pm8550b-charger", {{"type", "Unknown"}, {"online", online}});
        s.Set("tcpm-source-psy", {{"type", "USB"}, {"online", online}});
        const auto battery = Battery::Read(s.dir);
        REQUIRE(battery);
        return *battery;
    };
    CHECK_FALSE(frame("Discharging", "45", "0").plugged);
    CHECK(frame("Discharging", "45", "0").percent == 45);
    CHECK(frame("Charging", "45", "1").plugged);
    CHECK(frame("Discharging", "45", "1").plugged); // plugged in, the game takes more
    CHECK(frame("Full", "100", "1").plugged);
    CHECK_FALSE(frame("Discharging", "98", "0").plugged);

    // A controller's battery is not the headset's, nor its charger.
    s.Set("a_pad", {{"type", "Battery"}, {"scope", "Device"}, {"status", "Charging"},
                    {"capacity", "3"}});
    CHECK(frame("Discharging", "80", "0").percent == 80);
    CHECK_FALSE(frame("Discharging", "80", "0").plugged);
    // Nothing that can be read as a number
    s.Set("max1720x_bat_7-36", {{"capacity", "-1"}});
    CHECK_FALSE(Battery::Read(s.dir));
}

TEST_CASE("Battery: the 3DS's five levels", "[battery]") {
    CHECK(Battery::Level(0) == 1);
    CHECK(Battery::Level(5) == 1);
    CHECK(Battery::Level(6) == 2);
    CHECK(Battery::Level(10) == 2);
    CHECK(Battery::Level(11) == 3);
    CHECK(Battery::Level(30) == 3);
    CHECK(Battery::Level(31) == 4);
    CHECK(Battery::Level(45) == 4); // was 2, the red sign
    CHECK(Battery::Level(60) == 4);
    CHECK(Battery::Level(61) == 5);
    CHECK(Battery::Level(100) == 5);
}
