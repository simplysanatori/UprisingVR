// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <utility>
#include "uprising_vr/one_screen/aim/pointer_hold.h"

#ifdef UPRISING_VR_WAYLAND
#include <cstring>
#include <string_view>
#include <QGuiApplication>
#include <QWindow>
#include <pointer-constraints-unstable-v1-client-protocol.h>
#include <qpa/qplatformnativeinterface.h>
#include <relative-pointer-unstable-v1-client-protocol.h>
#include <wayland-client.h>
#include "common/logging/log.h"

namespace UprisingVr::Aim {

struct PointerHold::Parts {
    std::function<void(Vec2)> moved;
    QNativeInterface::QWaylandApplication* app = nullptr;
    zwp_pointer_constraints_v1* constraints = nullptr;
    zwp_relative_pointer_manager_v1* movements = nullptr;

    Kind kind = Kind::None;
    wl_surface* surface = nullptr;
    wl_pointer* pointer = nullptr;
    zwp_locked_pointer_v1* lock = nullptr;
    zwp_confined_pointer_v1* keep = nullptr;
    zwp_relative_pointer_v1* movement = nullptr;

    void Drop() {
        if (lock) {
            zwp_locked_pointer_v1_destroy(std::exchange(lock, nullptr));
        }
        if (keep) {
            zwp_confined_pointer_v1_destroy(std::exchange(keep, nullptr));
        }
        if (movement) {
            zwp_relative_pointer_v1_destroy(std::exchange(movement, nullptr));
        }
        kind = Kind::None;
        surface = nullptr;
        pointer = nullptr;
        wl_display_flush(app->display());
    }
};

namespace {

struct Found {
    zwp_pointer_constraints_v1* constraints = nullptr;
    zwp_relative_pointer_manager_v1* movements = nullptr;
};

constexpr wl_registry_listener kRegistry{
    .global =
        [](void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t) {
            auto& found = *static_cast<Found*>(data);
            const std::string_view what{interface};
            if (what == zwp_pointer_constraints_v1_interface.name) {
                found.constraints = static_cast<zwp_pointer_constraints_v1*>(
                    wl_registry_bind(registry, name, &zwp_pointer_constraints_v1_interface, 1));
            } else if (what == zwp_relative_pointer_manager_v1_interface.name) {
                found.movements = static_cast<zwp_relative_pointer_manager_v1*>(wl_registry_bind(
                    registry, name, &zwp_relative_pointer_manager_v1_interface, 1));
            }
        },
    .global_remove = [](void*, wl_registry*, uint32_t) {},
};

constexpr zwp_locked_pointer_v1_listener kLock{
    .locked = [](void*, zwp_locked_pointer_v1*) { LOG_INFO(Frontend, "aim: pointer locked"); },
    .unlocked = [](void*, zwp_locked_pointer_v1*) { LOG_INFO(Frontend, "aim: pointer unlocked"); },
};

constexpr zwp_confined_pointer_v1_listener kKeep{
    .confined = [](void*, zwp_confined_pointer_v1*) { LOG_INFO(Frontend, "aim: pointer kept in"); },
    .unconfined = [](void*,
                     zwp_confined_pointer_v1*) { LOG_INFO(Frontend, "aim: pointer let out"); },
};

} // namespace

std::unique_ptr<PointerHold> PointerHold::Create(std::function<void(Vec2)> moved) {
    auto* app =
        qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>() : nullptr;
    wl_display* display = app ? app->display() : nullptr;
    if (!display) {
        return nullptr;
    }
    // A queue of our own for the one question, so nothing of Qt's is handled in between.
    Found found;
    wl_event_queue* queue = wl_display_create_queue(display);
    auto* asker = static_cast<wl_display*>(wl_proxy_create_wrapper(display));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(asker), queue);
    wl_registry* registry = wl_display_get_registry(asker);
    wl_proxy_wrapper_destroy(asker);
    wl_registry_add_listener(registry, &kRegistry, &found);
    wl_display_roundtrip_queue(display, queue);
    wl_registry_destroy(registry);
    // What they make later is handled with Qt's own events, on its thread.
    if (found.constraints) {
        wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(found.constraints), nullptr);
    }
    if (found.movements) {
        wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(found.movements), nullptr);
    }
    wl_event_queue_destroy(queue);
    auto parts = std::make_unique<Parts>();
    parts->moved = std::move(moved);
    parts->app = app;
    parts->constraints = found.constraints;
    parts->movements = found.movements;
    auto hold = std::unique_ptr<PointerHold>(new PointerHold(std::move(parts)));
    if (!found.constraints || !found.movements) {
        LOG_WARNING(Frontend, "aim: this compositor can't lock the pointer");
        return nullptr;
    }
    return hold;
}

PointerHold::PointerHold(std::unique_ptr<Parts> parts) : parts_(std::move(parts)) {}

PointerHold::~PointerHold() {
    if (!qGuiApp) {
        return; // Qt closed the connection
    }
    parts_->Drop();
    if (parts_->constraints) {
        zwp_pointer_constraints_v1_destroy(parts_->constraints);
    }
    if (parts_->movements) {
        zwp_relative_pointer_manager_v1_destroy(parts_->movements);
    }
}

void PointerHold::Hold(Kind kind, QWindow* window) {
    auto* const surface =
        window && window->handle()
            ? static_cast<wl_surface*>(
                  QGuiApplication::platformNativeInterface()->nativeResourceForWindow("surface",
                                                                                      window))
            : nullptr;
    wl_pointer* const pointer = parts_->app->pointer();
    if (kind == parts_->kind && surface == parts_->surface && pointer == parts_->pointer) {
        return;
    }
    parts_->Drop(); // first: a surface can have only one
    if (kind == Kind::None || !surface || !pointer) {
        return;
    }
    parts_->kind = kind;
    parts_->surface = surface;
    parts_->pointer = pointer;
    if (kind == Kind::Keep) {
        parts_->keep = zwp_pointer_constraints_v1_confine_pointer(
            parts_->constraints, surface, pointer, nullptr,
            ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT);
        zwp_confined_pointer_v1_add_listener(parts_->keep, &kKeep, nullptr);
    } else {
        parts_->lock =
            zwp_pointer_constraints_v1_lock_pointer(parts_->constraints, surface, pointer, nullptr,
                                                    ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT);
        zwp_locked_pointer_v1_add_listener(parts_->lock, &kLock, nullptr);
        // As fast as the desktop's pointer, so the mouse's speed is the same on X11.
        static constexpr zwp_relative_pointer_v1_listener movement{
            .relative_motion = [](void* data, zwp_relative_pointer_v1*, uint32_t, uint32_t,
                                  wl_fixed_t x, wl_fixed_t y, wl_fixed_t, wl_fixed_t) {
                static_cast<Parts*>(data)->moved({static_cast<float>(wl_fixed_to_double(x)),
                                                  static_cast<float>(wl_fixed_to_double(y))});
            }};
        parts_->movement =
            zwp_relative_pointer_manager_v1_get_relative_pointer(parts_->movements, pointer);
        zwp_relative_pointer_v1_add_listener(parts_->movement, &movement, parts_.get());
    }
    wl_display_flush(parts_->app->display());
}

void PointerHold::LetGo() {
    if (parts_->kind != Kind::None) {
        parts_->Drop();
    }
}

} // namespace UprisingVr::Aim

#else // no Wayland where it was built

namespace UprisingVr::Aim {

struct PointerHold::Parts {};
std::unique_ptr<PointerHold> PointerHold::Create(std::function<void(Vec2)>) {
    return nullptr;
}
PointerHold::PointerHold(std::unique_ptr<Parts> parts) : parts_(std::move(parts)) {}
PointerHold::~PointerHold() = default;
void PointerHold::Hold(Kind, QWindow*) {}
void PointerHold::LetGo() {}

} // namespace UprisingVr::Aim

#endif
