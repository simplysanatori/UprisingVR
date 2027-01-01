// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include <QChildEvent>
#include <QDialog>
#include <QFileDialog>
#include <QLayout>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPlainTextEdit>
#include <QRegion>
#include <QScreen>
#include <QVariant>
#include <QWindow>
#include "uprising_vr/look/colours.h"
#include "uprising_vr/window/dialog_frame.h"

namespace UprisingVr::Window {

namespace {

constexpr const char *kFramed = "uprisingFramed", *kScaled = "uprisingScaled";
constexpr float kRim = 4.0f, kRadius = 17.0f; // look.cpp's Card, dp

/// style.qss has the colours, this the sizes: the menu's.
QString SheetFor(float s) {
    const auto px = [s](float dp) { return QString::number(std::lround(dp * s)); };
    return QStringLiteral("QWidget { font-size: %1px; }"
                          "QLabel#headline { font-size: %2px; }"
                          "QPushButton { font-size: %1px; border-width: %3px; border-radius: %4px;"
                          " min-width: %5px; min-height: %6px; padding: %7px %8px; }"
                          "QPlainTextEdit, QTextEdit, QTextBrowser, QLineEdit, QComboBox, QSpinBox,"
                          " QTreeView, QListView { border-width: %3px; border-radius: %4px;"
                          " padding: %7px; }"
                          "QSpinBox QLineEdit { border-width: 0; padding: 0; }"
                          "QComboBox::drop-down, QSpinBox::up-button, QSpinBox::down-button {"
                          " width: %9px; }"
                          "QComboBox::down-arrow, QSpinBox::up-arrow, QSpinBox::down-arrow {"
                          " width: %4px; height: %4px; }"
                          "QCheckBox { spacing: %4px; }"
                          "QCheckBox::indicator { width: %8px; height: %8px; }"
                          // frame_pad_keyboard: ten keys beside each other
                          "QDialog#FramePadKeyboard QPushButton { min-width: %6px;"
                          " padding: %7px; }"
                          "QDialog#FramePadKeyboard QDialogButtonBox QPushButton {"
                          " min-width: %5px; }")
        .arg(px(18.0f), px(26.0f), px(3.0f), px(10.0f), px(110.0f), px(28.0f), px(4.0f), px(16.0f),
             px(24.0f));
}

void Scale(QLayout& layout, float s) {
    const auto of = [s](int v) { return static_cast<int>(std::lround(static_cast<float>(v) * s)); };
    const QMargins m = layout.contentsMargins();
    layout.setContentsMargins(of(m.left()), of(m.top()), of(m.right()), of(m.bottom()));
    if (layout.spacing() > 0) {
        layout.setSpacing(of(layout.spacing()));
    }
}

/// As high as its text is, its middle stays.
void Fit(QWidget& box) {
    QLayout* const layout = box.layout();
    if (!layout || !layout->hasHeightForWidth()) {
        return;
    }
    for (QWidget* part : box.findChildren<QWidget*>()) {
        part->updateGeometry(); // the layout remembers each one's height
    }
    layout->activate();
    const int h = std::max(box.minimumHeight(), layout->totalHeightForWidth(box.width()));
    const int more = h - box.height();
    box.resize(box.width(), h);
    box.move(box.x(), box.y() - more / 2);
}

void Paint(QWidget& box, float s) {
    QPainter painter(&box);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(box.rect(), Qt::transparent);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    const double rim = std::max(2.0, static_cast<double>(kRim * s)), r = kRadius * s;
    painter.setPen(QPen(QColor(Look::Colour::kInk), rim));
    painter.setBrush(QColor(Look::Colour::kDialog));
    painter.drawRoundedRect(QRectF(box.rect()).adjusted(rim / 2, rim / 2, -rim / 2, -rim / 2),
                            r - rim / 2, r - rim / 2);
}

} // namespace

bool DialogFrame::eventFilter(QObject* object, QEvent* event) {
    switch (event->type()) {
    case QEvent::ChildAdded:
    case QEvent::WindowTitleChange:
    case QEvent::Polish:
    case QEvent::Paint:
    case QEvent::Resize:
    case QEvent::Show:
    case QEvent::MouseButtonPress:
        break;
    default:
        return false;
    }
    if (event->type() == QEvent::Polish &&
        object->objectName() == QLatin1String("framePadFocusRing")) {
        auto* const ring = static_cast<QWidget*>(object); // frame_pad_nav's, in the system's blue
        QPalette colours = ring->palette();
        colours.setColor(QPalette::Highlight, QColor(Look::Colour::kPoint));
        ring->setPalette(colours);
        return false;
    }
    auto* box = qobject_cast<QDialog*>(object);
    if (!box || qobject_cast<QFileDialog*>(object) || object->inherits("ConfigureDialog")) {
        return false;
    }
    if (event->type() == QEvent::ChildAdded || event->type() == QEvent::WindowTitleChange) {
        // A message box makes its parts and its layout anew when its style changes. While its
        // constructor is at them that crashes, the title comes after them.
        const bool message = qobject_cast<QMessageBox*>(object);
        if (message != (event->type() == QEvent::WindowTitleChange) ||
            (message && !box->layout())) {
            return false;
        }
        // Its layout, first button or title: before it has a window of the system's.
        if (!box->testAttribute(Qt::WA_WState_Created) && !box->property(kFramed).isValid()) {
            // The sizes now: a label that got its font from another sheet first keeps it.
            const float s = scale_();
            box->setProperty(kFramed, s);
            box->setStyleSheet(SheetFor(s));
            box->setWindowFlag(Qt::FramelessWindowHint);
            box->setAttribute(Qt::WA_TranslucentBackground);
        }
        return false;
    }
    if (!box->property(kFramed).isValid()) {
        return false;
    }
    const float s = box->property(kFramed).toFloat();
    if (event->type() == QEvent::Polish) {
        if (box->property(kScaled).toBool()) {
            return false;
        }
        box->setProperty(kScaled, true);
        const auto of = [s](int v) {
            return static_cast<int>(std::lround(static_cast<float>(v) * s));
        };
        const QSize room = box->screen()->availableSize() * 0.9;
        box->setMinimumSize(
            QSize(of(box->minimumWidth()), of(box->minimumHeight())).boundedTo(room));
        if (qobject_cast<QMessageBox*>(object) && box->layout()) {
            box->layout()->setContentsMargins(20, 16, 20, 16);
        }
        for (QLayout* layout : box->findChildren<QLayout*>()) {
            Scale(*layout, s);
        }
        for (auto* text : box->findChildren<QPlainTextEdit*>()) {
            if (text->minimumHeight() == text->maximumHeight()) { // as many lines as before
                text->ensurePolished();
                text->setFixedHeight(text->fontMetrics().lineSpacing() * 3 + of(22));
            }
        }
        return false;
    }
    if (event->type() == QEvent::Show) {
        // Its height was made for other line breaks than its text has in the end, and a label that
        // can be selected has its font only once it shows.
        QMetaObject::invokeMethod(box, [box] { Fit(*box); }, Qt::QueuedConnection);
        return false;
    }
    if (event->type() == QEvent::Resize) {
        // Without a compositor there is no see-through: the corners aren't the window's then. A
        // pixel more than the paint has, its soft edge stays.
        QPainterPath path;
        path.addRoundedRect(QRectF(box->rect()).adjusted(-1, -1, 1, 1), kRadius * s, kRadius * s);
        box->setMask(QRegion(path.toFillPolygon().toPolygon()));
        return false;
    }
    if (event->type() == QEvent::Paint) {
        Paint(*box, s);
        return true;
    }
    // No title bar: it moves by its paper.
    if (static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton && box->windowHandle()) {
        box->windowHandle()->startSystemMove();
    }
    return false;
}

} // namespace UprisingVr::Window
