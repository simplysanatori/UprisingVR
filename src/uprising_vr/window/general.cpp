// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFile>
#include <QMetaObject>
#include <QUrl>
#include "citra_qt/citra_qt.h"
#include "common/file_util.h"
#include "common/frame_app.h"
#include "common/frame_way.h"
#include "common/logging/log.h"
#include "common/scm_rev.h"
#include "common/settings.h"
#include "core/core.h"
#include "core/hle/service/cfg/cfg.h"
#include "frame_xr/frame_xr.h"
#include "uprising_vr/menu/about.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/one_screen/ways/app.h"
#include "uprising_vr/refresh/app.h"
#include "uprising_vr/shaders/prepared.h"
#include "uprising_vr/window/general.h"
#include "uprising_vr/window/rooms.h"
#include "uprising_vr/window/rooms_in_vr.h"

namespace UprisingVr::Window {

namespace {

using Menu::Languages;

constexpr uint64_t kEurope = 0x0004000000030200, kAmerica = 0x0004000000030100;

std::atomic<int> g_language{0};
std::atomic_bool g_prepare_shaders{false}; ///< at the next start

/// Whose language g_language is. The menu asks for each drawing, the console is read when it is
/// another one: another game, after Restart, or a state's, which brings the language it was made in.
struct Read {
    std::mutex mutex;
    uint64_t title = 0;
    uint32_t loads = 0; ///< Common::FrameWay::LoadsSeen()
    std::weak_ptr<Service::CFG::Module> settings;
} g_read;

/// The running console's settings; none while it starts or a state is loaded.
struct Console {
    std::unique_lock<std::recursive_timed_mutex> held;
    std::shared_ptr<Service::CFG::Module> settings;
    /// `wait`: for another thread that has it for a moment.
    explicit Console(std::chrono::milliseconds wait) : held{Common::FrameWay::g_console, wait} {
        Core::System& system = Core::System::GetInstance();
        if (held && system.IsPoweredOn()) {
            settings = Service::CFG::GetModule(system);
        }
    }
};

Languages Which() {
    const uint64_t title = FrameXr::GameTitleId();
    const Languages which = title == kEurope    ? Languages::Europe
                            : title == kAmerica ? Languages::America
                                                : Languages::None;
    const uint32_t loads = Common::FrameWay::LoadsSeen();
    const std::scoped_lock lock{g_read.mutex};
    if (g_read.title != title || g_read.loads != loads ||
        (title != 0 && g_read.settings.expired())) {
        const Console console{std::chrono::milliseconds(0)};
        if (title != 0 && !console.settings) {
            return which; // the next drawing
        }
        int language = 0;
        if (console.settings) {
            const int now = console.settings->GetSystemLanguage();
            const auto all = Menu::LanguagesOf(which);
            for (std::size_t i = 0; i < all.size(); ++i) {
                if (all[i].console == now) {
                    language = static_cast<int>(i);
                }
            }
        }
        g_language = language;
        g_read.title = title;
        g_read.loads = loads;
        g_read.settings = console.settings;
    }
    return which;
}

void SetLanguage(int index) {
    const auto all = Menu::LanguagesOf(Which());
    const Console console{std::chrono::milliseconds(50)};
    if (index < 0 || index >= static_cast<int>(all.size()) || !console.settings) {
        return;
    }
    const Menu::Language& language = all[static_cast<std::size_t>(index)];
    console.settings->SetSystemLanguage(
        static_cast<Service::CFG::SystemLanguage>(language.console));
    console.settings->UpdateConfigNANDSavegame();
    g_language = index;
    LOG_INFO(Frontend, "the game's language: {}", language.name);
}

QString Read(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString{};
}

/// The notices are beside the program in a package.
std::string AboutText() {
    std::string text = std::string("**Version:** ") + Common::g_build_fullname +
                       "\n\n**Licence:** GNU General Public License, version 3\n\n" +
                       "**Source code:** " + Common::FrameApp::Get().project_url + "\n\n" +
                       Read(QStringLiteral(":/uprising/credits.md")).toStdString();
    const QString notices =
        Read(QCoreApplication::applicationDirPath() + QStringLiteral("/THIRD_PARTY_NOTICES.md"));
    return notices.isEmpty() ? text : text + "\n\n---\n\n" + notices.toStdString();
}

} // namespace

void ServeRows(bool settings_window) {
    g_prepare_shaders = Shaders::Wanted(FileUtil::GetUserPath(FileUtil::UserPath::UserDir));
    Menu::SetAboutText(&AboutText);
    Menu::SetPlacesChanged(&Ways::ShowChange);
    Menu::SetAppCalls({
        .fullscreen = &FrameIsFullscreen,
        .set_fullscreen =
            [](bool on) {
                QMetaObject::invokeMethod(
                    QCoreApplication::instance(),
                    [on] {
                        if (FrameIsFullscreen() != on) {
                            FrameToggleFullscreen();
                        }
                    },
                    Qt::QueuedConnection);
            },
        .volume =
            [] {
                return Settings::values.audio_muted
                           ? 0
                           : static_cast<int>(
                                 std::lround(Settings::values.volume.GetValue() * 100.0f));
            },
        .set_volume =
            [](int percent) {
                Settings::values.audio_muted = false;
                Settings::values.volume.SetValue(
                    static_cast<float>(std::clamp(percent, 0, 100)) / 100.0f);
            },
        .languages = &Which,
        .language = [] { return g_language.load(); },
        .set_language = &SetLanguage,
        .open_folder =
            [] {
                QMetaObject::invokeMethod(
                    QCoreApplication::instance(),
                    [] {
                        QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(
                            FileUtil::GetUserPath(FileUtil::UserPath::UserDir))));
                    },
                    Qt::QueuedConnection);
            },
        .display_rate = &Refresh::Wanted,
        .set_display_rate = &Refresh::Want,
        .no_display_rate = &Refresh::WhyNot,
        .open_rooms =
            [] {
                QMetaObject::invokeMethod(QCoreApplication::instance(), &OpenRooms,
                                          Qt::QueuedConnection);
            },
        .in_room = &InRoom,
        .rooms = &RoomsNow,
        .rooms_press = &PressInRooms,
        .prepare_shaders = [] { return g_prepare_shaders.load(); },
        .set_prepare_shaders =
            [](bool on) {
                g_prepare_shaders = on;
                Shaders::Want(FileUtil::GetUserPath(FileUtil::UserPath::UserDir), on);
            },
        .settings_window = settings_window,
    });
}

} // namespace UprisingVr::Window
