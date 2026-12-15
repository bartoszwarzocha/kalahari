// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_note_numbers.cpp
/// @brief KalahariTextDocumentLayout: the numbers of the notes in the text

#include "kalahari/editor/detail/layout_notes_internal.h"

#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/text_footnotes.h>

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QTextLayout>
#include <QTextLine>
#include <QTextOption>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

using layout_notes::UNWRAPPED_NOTE_WIDTH;

/// @brief A note's number in the text and in front of its note: so much smaller than the
///        text
constexpr qreal NOTE_NUMBER_SCALE = 0.65;

/// @brief A font so many times larger (smaller below 1)
QFont scaledFont(QFont font, qreal factor) {
    if (font.pointSizeF() > 0) {
        font.setPointSizeF(font.pointSizeF() * factor);
    } else if (font.pixelSize() > 0) {
        font.setPixelSize(std::max(1, static_cast<int>(std::lround(font.pixelSize() * factor))));
    }
    return font;
}

/// @brief Lay out a text in one line without a width, as the lines measure it (the font's
///        design metrics)
void layOutUnwrapped(QTextLayout& layout) {
    QTextOption option;
    option.setWrapMode(QTextOption::NoWrap);
    option.setUseDesignMetrics(true);
    layout.setTextOption(option);
    layout.beginLayout();
    QTextLine line = layout.createLine();
    if (line.isValid()) {
        line.setLineWidth(UNWRAPPED_NOTE_WIDTH);
    }
    layout.endLayout();
}

/// @brief The width of a text in a font, as the lines measure it
qreal naturalWidth(const QString& text, const QFont& font) {
    QTextLayout layout(text, font);
    layOutUnwrapped(layout);
    return layout.lineCount() > 0 ? layout.lineAt(0).naturalTextWidth() : 0.0;
}

}  // namespace

void KalahariTextDocumentLayout::setFootnoteContext(const FootnoteContext& context) {
    if (context == m_footnoteContext) {
        return;
    }
    const bool endnotesChanged =
        context.endnotesHere != m_footnoteContext.endnotesHere ||
        context.otherEndnotes != m_footnoteContext.otherEndnotes ||
        context.otherEndnotesBefore != m_footnoteContext.otherEndnotesBefore;
    m_footnoteContext = context;
    m_captionNumbersDirty = true;
    if (m_fieldChars.empty() && !endnotesChanged) {
        return;  // nothing in the text shows the numbers: they are counted when asked for
    }
    // The numbers in the text and under the paragraphs, the book's endnotes after the last one
    const std::vector<std::pair<int, QString>> old = m_fieldSignatures;
    refreshFields(0, -1, 0, old);
}

const FootnoteNumbers& KalahariTextDocumentLayout::footnoteNumbers() const {
    if (m_captionNumbersDirty) {
        countFields();
    }
    return m_footnoteNumbers;
}

qreal KalahariTextDocumentLayout::noteNumberWidth(int position, const QTextFormat& format,
                                                  qreal* ascent, qreal* descent) const {
    const QFont font = fieldFont(position, format);
    const QFontMetricsF metrics(font);
    if (ascent != nullptr) {
        *ascent = metrics.ascent();
    }
    if (descent != nullptr) {
        *descent = metrics.descent();
    }
    return naturalWidth(footnoteNumbers().numberAt(position),
                        scaledFont(font, NOTE_NUMBER_SCALE));
}

void KalahariTextDocumentLayout::drawNoteNumber(QPainter* painter, const QRectF& rect,
                                                qreal ascent, int position,
                                                const QTextFormat& format) const {
    const QString number = footnoteNumbers().numberAt(position);
    if (number.isEmpty()) {
        return;
    }
    // Raised: its top where the top of the text around it is, in the color of the text
    const QFont font = fieldFont(position, format);
    const QFont small = scaledFont(font, NOTE_NUMBER_SCALE);
    const qreal textAscent = ascent >= 0.0 ? ascent : QFontMetricsF(font).ascent();
    const qreal top = rect.top() + std::max<qreal>(0.0, textAscent - QFontMetricsF(font).ascent());
    QTextLayout text(number, small);
    layOutUnwrapped(text);
    if (text.lineCount() > 0) {
        text.draw(painter, QPointF(rect.left(), top));
    }
}

}  // namespace kalahari::editor
