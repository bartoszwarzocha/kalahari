// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file style_dialog_preview.cpp
/// @brief The preview of the window of a style: the paragraph before, the style's and the
/// one after, each in its look

#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/render_context.h"
#include "kalahari/gui/dialogs/style_dialog.h"

#include <QPainter>
#include <QTextLayout>

#include <algorithm>

namespace kalahari::gui::dialogs {

namespace {

/// The preview: its padding; the pixels of a point of the letters and of an indent or a
/// space, from a narrow preview to a wide one; the share of the space before and after
constexpr qreal PREVIEW_PADDING = 10.0;
constexpr qreal NARROW_WIDTH = 200.0;
constexpr qreal WIDE_WIDTH = 560.0;
constexpr qreal NARROW_LETTERS = 10.0 / 12.0;
constexpr qreal WIDE_LETTERS = 12.5 / 12.0;
constexpr qreal NARROW_SPACES = 0.42;
constexpr qreal WIDE_SPACES = 0.6;
constexpr qreal SPACE_SHARE = 0.8;
constexpr qreal MIN_LETTER_PIXELS = 6.0;
constexpr qreal MAX_LETTER_PIXELS = 40.0;
constexpr qreal MIN_LINE_WIDTH = 24.0;
constexpr qreal MIN_LINE_HEIGHT = 0.5;
constexpr float GREY_ALPHA = 0.45F;

/// How wide a preview is, from a narrow one (0) to a wide one (1)
qreal widthShare(int width) {
    return std::clamp((width - NARROW_WIDTH) / (WIDE_WIDTH - NARROW_WIDTH), 0.0, 1.0);
}

}  // namespace

StylePreview::StylePreview(QWidget* parent)
    : QFrame(parent) {
    setFrameShape(QFrame::StyledPanel);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void StylePreview::showStyle(const QVariantMap& before, const QVariantMap& style,
                             const QVariantMap& after) {
    m_before = before;
    m_style = style;
    m_after = after;
    update();
}

QFont StylePreview::styleFont() const {
    return fontOf(m_style);
}

QSize StylePreview::sizeHint() const {
    return minimumSize().expandedTo(minimumSizeHint());
}

QSize StylePreview::minimumSizeHint() const {
    return {static_cast<int>(NARROW_WIDTH) / 2, SHORT_HEIGHT / 2};
}

qreal StylePreview::letterScale() const {
    return NARROW_LETTERS + ((WIDE_LETTERS - NARROW_LETTERS) * widthShare(width()));
}

qreal StylePreview::spaceScale() const {
    return NARROW_SPACES + ((WIDE_SPACES - NARROW_SPACES) * widthShare(width()));
}

QFont StylePreview::fontOf(const QVariantMap& look) const {
    QFont font = this->font();
    const QString family = look.value(QStringLiteral("fontFamily")).toString();
    if (!family.isEmpty()) {
        font.setFamilies({family});
    }
    const qreal pixels =
        std::clamp(look.value(QStringLiteral("fontSize")).toDouble() * letterScale(),
                   MIN_LETTER_PIXELS, MAX_LETTER_PIXELS);
    font.setPointSizeF(pixels * editor::POINTS_PER_INCH / std::max(logicalDpiY(), 1));
    font.setBold(look.value(QStringLiteral("bold")).toBool());
    font.setItalic(look.value(QStringLiteral("italic")).toBool());
    font.setUnderline(look.value(QStringLiteral("underline")).toBool());
    return font;
}

qreal StylePreview::drawParagraph(QPainter& painter, const QString& text, const QVariantMap& look,
                                  qreal top, const QRectF& area) const {
    const qreal space = spaceScale();
    const auto length = [&look, space](const char* name) {
        return look.value(QLatin1String(name)).toDouble() * space;
    };
    // A hanging first line stays in the preview: the paragraph moves right by it
    const qreal firstLine = length("firstLineIndent");
    const qreal left = std::max(length("leftMargin"), -firstLine);
    const qreal right = std::max(length("rightMargin"), 0.0);
    const qreal width = std::max(area.width() - left - right, MIN_LINE_WIDTH);
    const qreal lineHeight =
        std::max(look.value(QStringLiteral("lineHeight")).toDouble(), MIN_LINE_HEIGHT);
    top += std::max(length("spaceBefore"), 0.0) * SPACE_SHARE;

    QTextLayout layout(text, fontOf(look), this);
    QTextOption option(
        editor::styleAlignmentOf(look.value(QStringLiteral("alignment")).toString()));
    option.setWrapMode(QTextOption::WordWrap);
    layout.setTextOption(option);
    layout.beginLayout();
    qreal y = top;
    bool first = true;
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        const qreal indent = first ? firstLine : 0.0;
        line.setLineWidth(std::max(width - indent, MIN_LINE_WIDTH));
        line.setPosition(QPointF(area.left() + left + indent, y));
        y += line.height() * lineHeight;
        first = false;
    }
    layout.endLayout();
    layout.draw(&painter, QPointF());
    return y + (std::max(length("spaceAfter"), 0.0) * SPACE_SHARE);
}

void StylePreview::paintEvent(QPaintEvent* event) {
    QFrame::paintEvent(event);
    QPainter painter(this);
    painter.setClipRect(contentsRect());
    const QRectF area = QRectF(contentsRect()).adjusted(PREVIEW_PADDING, PREVIEW_PADDING / 2,
                                                        -PREVIEW_PADDING, -PREVIEW_PADDING);
    QColor grey = palette().color(QPalette::Text);
    grey.setAlphaF(GREY_ALPHA);

    // The paragraph before in Normal, the style's, and the one after in its next style
    painter.setPen(grey);
    //: The paragraph before the one of the style in the preview of the window of a style.
    //: In Polish: Wieczorem wiatr ucichł i nad obozem zrobiło się cicho.
    qreal top = drawParagraph(
        painter, tr("In the evening the wind dropped and the camp went quiet."), m_before,
        area.top(), area);
    painter.setPen(palette().color(QPalette::Text));
    //: The paragraph of the style in its preview. In Polish: Pamiętał tamten ranek nad rzeką:
    //: mgła wisiała nisko, a łodzie stały jeszcze przy brzegu.
    top = drawParagraph(painter,
                        tr("He remembered that morning by the river: the mist hung low, and the "
                           "boats still lay by the bank."),
                        m_style, top, area);
    painter.setPen(grey);
    //: The paragraph after the one of the style in its preview. In Polish: Rano ruszyli dalej
    //: na północ, wzdłuż wyschniętego koryta.
    drawParagraph(painter, tr("In the morning they went on north, along the dry riverbed."),
                  m_after, top, area);
}

}  // namespace kalahari::gui::dialogs
