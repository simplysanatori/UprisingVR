// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <array>
#include <chrono>
#include <mutex>
#include <sstream>
#include <string>
#include <tuple>
#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMetaObject>
#include <QTimer>
#include "citra_qt/frame_open_folder.h"
#include "common/frame_flat.h"
#include "common/frame_test_switches.h"
#include "common/logging/log.h"
#include "common/settings.h"
#include "core/core.h"
#include "core/hle/service/cam/cam.h"
#include "frame_xr/frame_xr.h"
#include "frame_xr/kiu_scene.h"
#include "uprising_vr/display/app.h"
#include "uprising_vr/display/rows.h"
#include "uprising_vr/display/second_window.h"
#include "uprising_vr/display/values.h"
#include "uprising_vr/display/webcam.h"
#include "uprising_vr/one_screen/ways/app.h"
#include "uprising_vr/one_screen/ways/way_values.h"

namespace UprisingVr::Display {

namespace {

namespace FrameWay = Common::FrameWay;

// The names the cameras are registered with (citra_qt.cpp), "blank" is always there.
constexpr const char* kNoCamera = "blank";
constexpr const char* kPicture = "image";

void OnGui(void (*what)()) {
    QMetaObject::invokeMethod(QCoreApplication::instance(), what, Qt::QueuedConnection);
}

/// The running game's cameras are opened anew. A picture's reader must be told its
/// file: without one it asks for it in the middle of the game.
void Reopen() {
    const std::unique_lock console{FrameWay::g_console, std::chrono::milliseconds(20)};
    if (!console) { // it can be waiting for a camera's picture, which this thread has to give
        QTimer::singleShot(20, QCoreApplication::instance(), &Reopen);
        return;
    }
    FrameXr::Kiu::Scene::g_lay_again.fetch_add(1); // the AR cards' page goes by the camera
    Core::System& system = Core::System::GetInstance();
    if (!system.IsPoweredOn()) {
        return; // the next game has them
    }
    if (const auto cam = Service::CAM::GetModule(system)) {
        cam->ReloadEachCamera();
    }
}

// The three are one: whichever the game asks for.
void SetAll(const char* name) {
    for (auto& camera : Settings::values.camera_name) {
        camera = name;
    }
}

bool HasPicture() {
    const auto& file = Settings::values.camera_config[0];
    return !file.empty() && QFileInfo(QString::fromStdString(file)).isFile();
}

/// False: the player chose none.
bool ChoosePicture() {
    const QString from =
        HasPicture() ? QFileInfo(QString::fromStdString(Settings::values.camera_config[0])).path()
                     : QDir::homePath();
    const QString file = QFileDialog::getOpenFileName(
        QApplication::activeWindow(), QStringLiteral("Choose a Picture"), from,
        QStringLiteral("Pictures (*.png *.jpg *.jpeg *.bmp *.webp)"), nullptr,
        FrameOpenFolder::UseDialog() ? QFileDialog::DontUseNativeDialog : QFileDialog::Options{});
    if (file.isEmpty()) {
        return false;
    }
    for (auto& config : Settings::values.camera_config) {
        config = file.toStdString();
    }
    return true;
}

void SetPicture(bool ask) {
    if (FrameXr::VrShowing() && (ask || !HasPicture())) { // no window of Qt's shows there
        FrameXr::ShowToastText("Choose the camera's picture in Flat first."); // draft
        return;
    }
    if ((ask || !HasPicture()) && !ChoosePicture()) {
        return;
    }
    SetAll(kPicture);
    Reopen();
    LOG_INFO(Frontend, "display: the camera is a picture");
}

Camera CameraNow() {
    const std::string& name = Settings::values.camera_name[0];
    return name == kPicture && HasPicture() ? Camera::Picture
           : name == kWebcam                ? Camera::Webcam
                                            : Camera::None;
}

void SetCamera(Camera camera) {
    if (camera == Camera::Picture) {
        OnGui([] { SetPicture(false); });
        return;
    }
    if (camera == Camera::Webcam) {
        OnGui([] {
            SetAll(kWebcam);
            Reopen();
            WebcamChosen();
            LOG_INFO(Frontend, "display: the camera is the webcam");
        });
        return;
    }
    OnGui([] {
        SetAll(kNoCamera);
        Reopen();
        LOG_INFO(Frontend, "display: no camera");
    });
}

} // namespace

bool Follow(FrameWay::Way way) {
    const bool flat = way == FrameWay::Way::Window;
    const Layout::WindowView view =
        flat ? ViewNow(Settings::values.factor_3d.GetValue()) : Layout::WindowView{};
    const bool both = view.eyes != Layout::EyesShown::One;
    if (Settings::frame_flat_both_eyes.exchange(both) != both) {
        LOG_INFO(Frontend, "display: the window shows {}", both ? "both eyes" : "one eye");
    }
    Layout::g_window_view.store(view);
    WantSecondWindow(flat && !FrameWay::OneScreen() && ScreensNow() == Screens::SeparateWindows);
    static auto seen = std::tuple{Layout::WindowView{}, 0u, false,
                                  Settings::SecondWindow::Hidden}; // under Ways::Step's lock
    const auto now = std::tuple{view, g_screens.load(std::memory_order_relaxed),
                                Settings::values.use_integer_scaling.GetValue(),
                                Settings::frame_second_window.load()};
    return std::exchange(seen, now) != now;
}

void TestAid() {
    static std::string seen;
    const std::string asked =
        Common::FrameTestSwitches::Value("AZAHARFRAME_UPRISING_FLAT").value_or(std::string{});
    if (asked == seen) {
        return;
    }
    seen = asked;
    Ways::Values values;
    std::istringstream words(asked);
    for (std::string word; words >> word;) {
        const auto eq = word.find('=');
        if (eq != word.npos) {
            values[word.substr(0, eq)] = word.substr(eq + 1);
        }
    }
    LOG_INFO(Frontend, "display: test aid: {} ({} changed)", asked, Ways::Apply(values));
    Ways::Changed();
}

void Install() {
    Layout::g_vsync_off_with_xr = true;
    RegisterWebcam();
    InstallSecondWindow();
    SetCalls({
        .changed = [] { OnGui(&Ways::Changed); },
        .camera = &CameraNow,
        .set_camera = &SetCamera,
        .choose_picture = [] { OnGui([] { SetPicture(true); }); },
        .webcams = &Webcams,
        .webcam_changed = [] { OnGui([] { WebcamPicked(&Reopen); }); },
    });
}

} // namespace UprisingVr::Display
