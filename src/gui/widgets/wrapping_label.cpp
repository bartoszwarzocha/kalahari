// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file wrapping_label.cpp
/// @brief A label in one line where it has room, which wraps its text where it has less

#include "kalahari/gui/widgets/wrapping_label.h"

#include "kalahari/gui/utils/text_flags.h"

#include <QFontMetrics>
#include <QRect>
#include <QTextDocument>

namespace kalahari::gui {

namespace {

/// @brief Room for the text in QLabel's measuring (as in QLabelPrivate::sizeForWidth)
constexpr int MEASURE_ROOM = 2000;

} // namespace

WrappingLabel::WrappingLabel(const QString& text, QWidget* parent) : QLabel(text, parent) {
    setWordWrap(true);
}

QSize WrappingLabel::sizeHint() const {
    const bool richText = textFormat() == Qt::RichText ||
                          (textFormat() == Qt::AutoText && Qt::mightBeRichText(text()));
    if (richText || text().isEmpty()) {
        return QLabel::sizeHint();
    }
    // The text's lines as QLabel measures them, without wrapping
    const Qt::Alignment topLeft = Qt::AlignLeft | Qt::AlignTop;
    const int flags = buddy() != nullptr ? utils::textFlags(topLeft, {Qt::TextShowMnemonic})
                                         : utils::textFlags(topLeft, {});
    const QRect lines = fontMetrics().boundingRect(0, 0, MEASURE_ROOM, MEASURE_ROOM, flags, text());
    const QMargins margins = contentsMargins();
    const int width = lines.width() + (2 * margin()) + margins.left() + margins.right();
    return QSize(width, heightForWidth(width)).expandedTo(minimumSize());
}

} // namespace kalahari::gui
