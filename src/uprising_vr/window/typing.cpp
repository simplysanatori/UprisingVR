// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <cmath>
#include <utility>
#include <QKeyEvent>
#include "common/logging/log.h"
#include "frame_xr/menu/swkbd_view.h"
#include "frame_xr/swkbd.h"
#include "uprising_vr/window/typing.h"

namespace UprisingVr::Window {

namespace {

using FrameXr::Menu::Id;
using FrameXr::Menu::Target;
using FrameXr::Swkbd::KeyKind;

constexpr int64_t kRepeatFirstNs = 500'000'000, kRepeatEveryNs = 70'000'000;
constexpr float kAside = 1000.0f; ///< the focus knows a menu's rail on the left: clear of it

} // namespace

Typing::Typing() = default;

Typing::~Typing() {
    if (worker_.joinable()) {
        {
            std::scoped_lock lock{mutex_};
            quit_ = true;
        }
        wake_.notify_all();
        worker_.join();
    }
}

void Typing::Open(bool focus) {
    std::optional<FrameXr::Swkbd::Spec> spec;
    const uint64_t request = FrameXr::OpenKeyboardRequest(&spec);
    if (request == 0 || !spec) {
        return;
    }
    request_ = request;
    model_.emplace(std::move(*spec));
    hover_ = pressed_ = -1;
    held_ = back_ = true; // from the game: nothing until let go
    drawn_scale_ = 0.0f;
    {
        std::scoped_lock lock{mutex_};
        ++opened_;
        job_.reset();
        done_.reset();
    }
    focus_.Hide();
    if (focus) {
        focus_.Show(Keys(), {}, std::nullopt);
    }
    if (!worker_.joinable()) {
        worker_ = std::thread([this] { Work(); });
    }
    LOG_INFO(Frontend, "window: the game's keyboard opens");
}

void Typing::Leave() {
    if (model_) {
        model_.reset();
        FrameXr::CancelGameKeyboard(true);
    }
}

void Typing::Answer(const FrameXr::Swkbd::Result& result) {
    LOG_INFO(Frontend, "window: the game's keyboard: button {}", result.button);
    model_.reset();
    FrameXr::AnswerGameKeyboard(request_, result);
}

FrameXr::Menu::MenuLayout Typing::Keys() const {
    FrameXr::Menu::MenuLayout layout;
    const auto& keys = model_->GetLayout().keys;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const auto& r = keys[i].r;
        layout.hits.push_back({{r.x0 + kAside, r.y0, r.x1 + kAside, r.y1},
                               {Id::AppRow, static_cast<int>(i)}});
    }
    return layout;
}

bool Typing::Step(int64_t now_ns, const Input& in) {
    if (!model_) {
        return false;
    }
    if (FrameXr::OpenKeyboardRequest(nullptr) != request_) {
        model_.reset(); // the game stopped, or the menu closed
        return false;
    }
    if (const auto result = FrameXr::TypeQueuedKeys(*model_)) {
        Answer(*result);
        return false;
    }
    if (in.move != FrameXr::Menu::Focus::Dir::None) {
        if (focus_.shown()) {
            focus_.Move(in.move, Keys(), 0.0f);
        } else {
            auto near = in.pointer;
            if (near) {
                near->x += kAside;
            }
            focus_.Show(Keys(), {}, near);
        }
    }
    focus_.Follow(Keys(), 0.0f); // Shift and the pages change the keys
    hover_ = focus_.shown() ? focus_.On().index
             : in.pointer   ? model_->KeyAt(in.pointer->x, in.pointer->y)
                            : -1;

    // Keys type on the press, the game's buttons answer on the release, as in the headset.
    const auto kind = [this](int i) {
        const auto& keys = model_->GetLayout().keys;
        return i >= 0 && i < static_cast<int>(keys.size())
                   ? std::optional{keys[static_cast<std::size_t>(i)].kind}
                   : std::nullopt;
    };
    if ((in.pressed || (in.held && !held_)) && hover_ >= 0) {
        pressed_ = hover_;
        repeat_at_ns_ = now_ns + kRepeatFirstNs;
        const auto was = kind(pressed_);
        if (was != KeyKind::Button) {
            model_->Press(pressed_);
            if (kind(pressed_) != was) {
                pressed_ = -1;
            }
        }
    } else if (in.held && pressed_ >= 0 && hover_ == pressed_ &&
               kind(pressed_) == KeyKind::Backspace && now_ns >= repeat_at_ns_) {
        repeat_at_ns_ = now_ns + kRepeatEveryNs;
        model_->Backspace();
    }
    held_ = in.held;
    if (!in.held && pressed_ >= 0) {
        const int let_go = std::exchange(pressed_, -1);
        if (let_go == hover_ && kind(let_go) == KeyKind::Button) {
            if (const auto result = model_->Press(let_go)) {
                Answer(*result);
                return false;
            }
        }
    }
    if (in.back && !back_) {
        model_->Backspace();
    }
    back_ = in.back;
    return true;
}

void Typing::Key(const QKeyEvent* event) {
    if (!model_) {
        return;
    }
    focus_.Hide();
    std::optional<FrameXr::Swkbd::Result> result;
    switch (event->key()) {
    case Qt::Key_Backspace:
        model_->Backspace();
        break;
    case Qt::Key_Delete:
        model_->DeleteForward();
        break;
    case Qt::Key_Left:
        model_->MoveCaret(-1);
        break;
    case Qt::Key_Right:
        model_->MoveCaret(1);
        break;
    case Qt::Key_Home:
        model_->CaretHome();
        break;
    case Qt::Key_End:
        model_->CaretEnd();
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (event->isAutoRepeat()) {
            break;
        }
        if (event->modifiers() & Qt::ShiftModifier) {
            model_->NewLine();
        } else {
            result = model_->Enter();
        }
        break;
    case Qt::Key_Escape:
        if (!event->isAutoRepeat()) {
            result = model_->Escape();
        }
        break;
    default:
        if (const QString text = event->text(); !text.isEmpty() && text.at(0).isPrint()) {
            model_->InsertText(text.toStdString());
        }
        break;
    }
    if (result) {
        Answer(*result);
    }
}

std::shared_ptr<const VideoCore::OverlayPicture> Typing::Take(float px_per_dp) {
    std::scoped_lock lock{mutex_};
    if (model_ && (drawn_scale_ != px_per_dp || drawn_revision_ != model_->Revision() ||
                   drawn_hover_ != hover_ || drawn_pressed_ != pressed_)) {
        drawn_scale_ = px_per_dp;
        drawn_revision_ = model_->Revision();
        drawn_hover_ = hover_;
        drawn_pressed_ = pressed_;
        job_.emplace(Job{*model_, hover_, pressed_, px_per_dp});
        wake_.notify_one();
    }
    return std::exchange(done_, nullptr);
}

void Typing::Work() {
    std::unique_ptr<FrameXr::Menu::Kit> kit;
    float scale = 0.0f;
    frame_xr::ui::Canvas canvas;
    std::unique_lock lock{mutex_};
    while (true) {
        wake_.wait(lock, [this] { return quit_ || job_; });
        if (quit_) {
            return;
        }
        const Job job = std::move(*job_);
        job_.reset();
        const uint64_t opened = opened_;
        lock.unlock();
        if (!kit || scale != job.px_per_dp) {
            scale = job.px_per_dp;
            kit = std::make_unique<FrameXr::Menu::Kit>(scale);
        }
        const int w = static_cast<int>(std::lround(FrameXr::Swkbd::kPanelW * scale)),
                  h = static_cast<int>(std::lround(FrameXr::Swkbd::kPanelH * scale));
        canvas.Init(w, h);
        kit->Begin(canvas);
        FrameXr::Swkbd::Draw(*kit, job.model, job.hover, job.pressed);
        auto picture = std::make_shared<VideoCore::OverlayPicture>();
        picture->width = static_cast<u32>(w);
        picture->height = static_cast<u32>(h);
        picture->pixels = canvas.px;
        lock.lock();
        if (opened == opened_) {
            done_ = std::move(picture);
        }
    }
}

} // namespace UprisingVr::Window
