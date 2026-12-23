// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file contrast_check.cpp
/// @brief The check of a window: whether the writer reads its texts against their background

#include "kalahari_tests/program/window_checks.h"

#include "kalahari_tests/program/findings.h"
#include "kalahari_tests/program/window_elements.h"
#include "kalahari_tests/program/window_watch.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QColor>
#include <QGroupBox>
#include <QHash>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QRadioButton>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFragment>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace kalahari::test {

namespace {

/// The least contrast of a text (WCAG 2.1, 1.4.3)
constexpr double LEAST_CONTRAST = 4.5;
/// ... of a large text: 18 points, or 14 points in bold
constexpr double LEAST_LARGE_CONTRAST = 3.0;
constexpr double LARGE_POINTS = 18.0;
constexpr double LARGE_BOLD_POINTS = 14.0;

/// The relative luminance of @p color (WCAG 2.1)
double luminanceOf(const QColor& color) {
    constexpr double LINEAR_UP_TO = 0.04045;
    constexpr double LINEAR_SLOPE = 12.92;
    constexpr double OFFSET = 0.055;
    constexpr double GAMMA = 2.4;
    const auto linear = [](double value) {
        return value <= LINEAR_UP_TO ? value / LINEAR_SLOPE
                                     : std::pow((value + OFFSET) / (1.0 + OFFSET), GAMMA);
    };
    constexpr double RED = 0.2126;
    constexpr double GREEN = 0.7152;
    constexpr double BLUE = 0.0722;
    return (RED * linear(color.redF())) + (GREEN * linear(color.greenF())) +
           (BLUE * linear(color.blueF()));
}

/// The contrast of two colors, from 1:1 to 21:1
double contrastOf(const QColor& first, const QColor& second) {
    constexpr double FLARE = 0.05;
    const double one = luminanceOf(first);
    const double other = luminanceOf(second);
    return (std::max(one, other) + FLARE) / (std::min(one, other) + FLARE);
}

/// The colors of the text of @p widget: of each part of a rich text, else of its role
QList<QColor> textColorsOf(const QWidget& widget) {
    const QPalette& palette = widget.palette();
    if (const auto* field = qobject_cast<const QLineEdit*>(&widget);
        field != nullptr && field->text().isEmpty()) {
        return {palette.color(QPalette::PlaceholderText)};
    }
    const QColor plain = palette.color(widget.foregroundRole());
    const auto* label = qobject_cast<const QLabel*>(&widget);
    if (label == nullptr || !Qt::mightBeRichText(label->text())) {
        return {plain};
    }
    QTextDocument document;
    document.setHtml(label->text());
    QList<QColor> colors;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        for (auto part = block.begin(); !part.atEnd(); ++part) {
            const QTextCharFormat format = part.fragment().charFormat();
            const QColor color = format.isAnchor() ? palette.color(QPalette::Link)
                                 : format.hasProperty(QTextFormat::ForegroundBrush)
                                     ? format.foreground().color()
                                     : plain;
            if (!part.fragment().text().trimmed().isEmpty() && !colors.contains(color)) {
                colors << color;
            }
        }
    }
    return colors;
}

/// The color most of @p rect of @p shot has: the background of a text there
QColor backgroundIn(const QImage& shot, const QRect& rect) {
    QHash<QRgb, int> counts;
    const QRect inside = rect.intersected(shot.rect());
    for (int y = inside.top(); y <= inside.bottom(); ++y) {
        for (int x = inside.left(); x <= inside.right(); ++x) {
            ++counts[shot.pixel(x, y)];
        }
    }
    QRgb most = 0;
    int mostCount = 0;
    for (auto each = counts.cbegin(); each != counts.cend(); ++each) {
        if (each.value() > mostCount) {
            most = each.key();
            mostCount = each.value();
        }
    }
    return QColor::fromRgb(most);
}

/// Whether the background in the shot shows a text of @p widget for certain: a label, a
/// check box or a group shows its text on its background; a button, a field or a list has
/// a frame and a gradient that may cover more of it
bool backgroundShowsText(const QWidget& widget) {
    return qobject_cast<const QLabel*>(&widget) != nullptr ||
           qobject_cast<const QCheckBox*>(&widget) != nullptr ||
           qobject_cast<const QRadioButton*>(&widget) != nullptr ||
           qobject_cast<const QGroupBox*>(&widget) != nullptr;
}

/// The least contrast the text of @p widget needs
double neededContrast(const QWidget& widget) {
    const QFont& font = widget.font();
    const double points = font.pointSizeF() > 0 ? font.pointSizeF()
                                                : font.pixelSize() * 72.0 / widget.logicalDpiY();
    const bool large = points >= LARGE_POINTS || (font.bold() && points >= LARGE_BOLD_POINTS);
    return large ? LEAST_LARGE_CONTRAST : LEAST_CONTRAST;
}

}  // namespace

QList<Finding> contrastProblems(QWidget& window) {
    QList<Finding> found;
    const QImage shot = window.grab().toImage();
    const double scale = shot.devicePixelRatio();
    for (const QWidget* widget : shownWidgets(window)) {
        if (!widget->isEnabled() || shownText(*widget).trimmed().isEmpty()) {
            continue;
        }
        // The part that shows: a text scrolled out of sight is not on the shot
        const QRect shown = widget->visibleRegion().boundingRect();
        if (shown.isEmpty()) {
            continue;
        }
        const QRect place(widget->mapTo(&window, shown.topLeft()) * scale, shown.size() * scale);
        const QColor background = backgroundIn(shot, place);
        const QColor ownBackground = widget->palette().color(widget->backgroundRole());
        const double needed = neededContrast(*widget);
        for (const QColor& text : textColorsOf(*widget)) {
            const double contrast = contrastOf(text, background);
            const bool low = contrast < needed &&
                             (backgroundShowsText(*widget) ||
                              contrastOf(text, ownBackground) < needed);
            if (low) {
                found << Finding{.check = QStringLiteral("contrast"),
                                 .window = classOf(window),
                                 .element = describe(*widget),
                                 .detail = QStringLiteral("%1 on %2: %3:1, at least %4:1")
                                               .arg(text.name(), background.name())
                                               .arg(contrast, 0, 'f', 1)
                                               .arg(needed, 0, 'f', 1)};
            }
        }
    }
    return found;
}

}  // namespace kalahari::test
