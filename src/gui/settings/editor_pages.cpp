// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_pages.cpp
/// @brief Settings pages: Editor > General, Colors, Cursor, Pages and Margins
///
/// The editors follow these settings by themselves (EditorPanel subscribes to them).

#include "kalahari/core/page_start.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/settings_schema.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/core/typographic_characters.h"
#include "kalahari/editor/clipboard_handler.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/render_context.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/panels/figures_panel.h"
#include "kalahari/gui/panels/footnotes_panel.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/settings/settings_pages.h"
#include "kalahari/gui/utils/chapter_cursor.h"
#include "kalahari/gui/widgets/color_config_widget.h"
#include "kalahari/gui/widgets/length_spin_box.h"
#include "kalahari/gui/widgets/standalone_info_bar.h"

#include <nlohmann/json_fwd.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFontMetricsF>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// The ranges of the fields of the pages
constexpr int MIN_FONT_SIZE = 8;                  ///< Font of the text, in points
constexpr int MAX_FONT_SIZE = 32;
constexpr double MAX_LINE_SPACING = 3.0;          ///< Times the font's line height
constexpr double LINE_SPACING_STEP = 0.1;
constexpr int MAX_PARAGRAPH_SPACING = 48;         ///< Space after a paragraph, in pixels
constexpr int MAX_FIRST_LINE_INDENT = 96;         ///< In pixels
constexpr int MAX_TAB_SIZE = 16;                  ///< In spaces
constexpr int MIN_CURSOR_LINE_PERCENT = 10;       ///< Typewriter: the cursor line's height in
constexpr int MAX_CURSOR_LINE_PERCENT = 90;       ///< the view, from the top
constexpr int CURSOR_LINE_PERCENT_STEP = 5;
constexpr int MAX_CURSOR_WIDTH = 5;               ///< The line cursor, in pixels
constexpr int MIN_BLINK_INTERVAL_MS = 100;        ///< The cursor's blinking
constexpr int MAX_BLINK_INTERVAL_MS = 2000;
constexpr int BLINK_INTERVAL_STEP_MS = 50;
constexpr double MIN_PAGE_SIDE_MM = 50.0;         ///< Each side of a page format of one's own
constexpr double MAX_PAGE_SIDE_MM = 500.0;
constexpr int MAX_PAGE_GAP = 100;                 ///< Between the pages, in pixels
constexpr int MAX_TEXT_FRAME_WIDTH = 5;           ///< The border of a text frame, in pixels
constexpr int MAX_MARGIN_NUMBERS_INTERVAL = 100;  ///< A number every this many lines
constexpr int MIN_MARGIN_NUMBERS_SIZE = 6;        ///< The numbers' font, in points
constexpr int MAX_MARGIN_NUMBERS_SIZE = 24;

/// Size of the font of the scene break preview, over the dialog's font
constexpr qreal SCENE_BREAK_PREVIEW_SCALE = 1.3;

/// Width of the scene break preview, in letters M of its font
constexpr qreal SCENE_BREAK_PREVIEW_EMS = 6.0;

/// Length of the short line of the scene break preview, as a share of its width
constexpr qreal SCENE_BREAK_PREVIEW_LINE_SHARE = 0.5;

/// A scene break as the editor draws it, in the editor's font
class SceneBreakPreview : public QWidget {
public:
    explicit SceneBreakPreview(QWidget* parent = nullptr) : QWidget(parent) {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        setFamily(font().family());
    }

    void setLook(editor::SceneBreakLook look) {
        m_look = look;
        update();
    }

    void setFamily(const QString& family) {
        m_font = font();
        m_font.setFamily(family);
        if (m_font.pointSizeF() > 0) {
            m_font.setPointSizeF(m_font.pointSizeF() * SCENE_BREAK_PREVIEW_SCALE);
        }
        updateGeometry();
        update();
    }

    [[nodiscard]] QSize sizeHint() const override {
        const QFontMetricsF metrics(m_font);
        return {static_cast<int>(std::ceil(metrics.horizontalAdvance(QLatin1Char('M')) *
                                           SCENE_BREAK_PREVIEW_EMS)),
                static_cast<int>(std::ceil(metrics.height()))};
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter painter(this);
        painter.setPen(palette().color(QPalette::WindowText));
        if (const QString text = editor::sceneBreakText(m_look); !text.isEmpty()) {
            painter.setFont(m_font);
            painter.drawText(rect(), Qt::AlignCenter, text);
        } else if (m_look == editor::SceneBreakLook::Line) {
            const qreal length = std::round(width() * SCENE_BREAK_PREVIEW_LINE_SHARE);
            const qreal left = std::round((width() - length) / 2.0);
            const qreal middle = std::round(height() / 2.0);
            painter.drawLine(QPointF(left, middle), QPointF(left + length, middle));
        }
    }

private:
    editor::SceneBreakLook m_look = editor::SceneBreakLook::Asterisks;
    QFont m_font;
};

/// Height of a page of the mirror margins preview, in lines of the dialog's font
constexpr qreal SPREAD_PREVIEW_PAGE_LINES = 7.0;

/// Lines of text on the full height of a page of the mirror margins preview
constexpr qreal SPREAD_PREVIEW_TEXT_LINES = 28.0;

/// Size of the page numbers of the mirror margins preview, over the dialog's font
constexpr qreal SPREAD_PREVIEW_NUMBER_SCALE = 0.8;

/// How opaque the lines of text and the edges of the pages of the preview are drawn, in the
/// color of the dialog's text
constexpr float SPREAD_PREVIEW_LINES_OPACITY = 0.35F;
constexpr float SPREAD_PREVIEW_EDGE_OPACITY = 0.45F;

/// Height of a line of text of the preview, as a share of the distance between the lines
constexpr qreal SPREAD_PREVIEW_LINE_SHARE = 0.4;

/// The pages of the preview: 2 and 3, side by side
constexpr int SPREAD_PAGES = 2;

/// The lines of the previews on the middle of a pixel, sharp
using editor::HALF_PIXEL;

/// Pages 2 and 3 of a chapter side by side, as an open book: with mirror margins the inner
/// ones meet at the binding between them. To the scale of the page format, in the dialog's
/// colors
class SpreadPreview : public QWidget {
public:
    explicit SpreadPreview(QWidget* parent = nullptr) : QWidget(parent) {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    }

    /// The page format and its margins, in millimetres
    void setPage(const QSizeF& size, double top, double bottom, double inner, double outer) {
        if (size.width() > 0.0 && size.height() > 0.0) {
            m_size = size;
        }
        m_margins.top = top;
        m_margins.bottom = bottom;
        m_margins.inner = inner;
        m_margins.outer = outer;
        updateGeometry();
        update();
    }

    [[nodiscard]] QSize sizeHint() const override {
        const QSizeF page = pageSize();
        return {static_cast<int>(std::ceil(page.width() * SPREAD_PAGES)) + 1,
                static_cast<int>(std::ceil(page.height())) + 1};
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter painter(this);
        const QSizeF page = pageSize();
        const qreal scale = page.height() / m_size.height();
        const QColor text = palette().color(QPalette::Text);
        QColor lines = text;
        lines.setAlphaF(SPREAD_PREVIEW_LINES_OPACITY);
        QColor edge = text;
        edge.setAlphaF(SPREAD_PREVIEW_EDGE_OPACITY);
        QFont numberFont = font();
        if (numberFont.pointSizeF() > 0) {
            numberFont.setPointSizeF(numberFont.pointSizeF() * SPREAD_PREVIEW_NUMBER_SCALE);
        }
        painter.setFont(numberFont);
        const qreal pitch = page.height() / SPREAD_PREVIEW_TEXT_LINES;

        for (int side = 0; side < SPREAD_PAGES; ++side) {
            // Page 2 is a left page: its inner margin is on the right, at the binding
            const QRectF sheet(HALF_PIXEL + (side * page.width()), HALF_PIXEL, page.width(),
                               page.height());
            const double left = side == 0 ? m_margins.outer : m_margins.inner;
            const double right = side == 0 ? m_margins.inner : m_margins.outer;
            painter.fillRect(sheet, palette().color(QPalette::Base));
            const QRectF frame(sheet.left() + (left * scale), sheet.top() + (m_margins.top * scale),
                               sheet.width() - ((left + right) * scale),
                               sheet.height() - ((m_margins.top + m_margins.bottom) * scale));
            if (frame.width() > 0.0 && frame.height() > 0.0) {
                // The lines of text down to the last one whose upper half is in the frame
                const qreal lastTop = frame.bottom() - (pitch / 2.0);
                for (int line = 0; frame.top() + (line * pitch) <= lastTop; ++line) {
                    const qreal y = frame.top() + (line * pitch);
                    painter.fillRect(
                        QRectF(frame.left(), y, frame.width(), pitch * SPREAD_PREVIEW_LINE_SHARE),
                        lines);
                }
            }
            painter.setPen(edge);
            painter.drawRect(sheet);
            painter.drawText(QRectF(sheet.left(), sheet.bottom() - (m_margins.bottom * scale),
                                    sheet.width(), m_margins.bottom * scale),
                             Qt::AlignCenter | Qt::TextDontClip, QString::number(side + 2));
        }
        // The binding
        painter.setPen(text);
        painter.drawLine(QPointF(HALF_PIXEL + page.width(), HALF_PIXEL),
                         QPointF(HALF_PIXEL + page.width(), HALF_PIXEL + page.height()));
    }

private:
    /// The size of a page on the screen, in pixels
    [[nodiscard]] QSizeF pageSize() const {
        const qreal height = std::round(fontMetrics().height() * SPREAD_PREVIEW_PAGE_LINES);
        return {std::round(height * m_size.width() / m_size.height()), height};
    }

    QSizeF m_size = editor::PageLayout().pageSizeMm();  ///< Until setPage(): of a new book
    editor::PageMarginsConfig m_margins;                ///< Until setPage(): of a new book
};

/// The line the numbers of the margin numbers preview start at: line 12 of a chapter...
constexpr int NUMBERS_PREVIEW_LINE = 12;

/// ...in its paragraph 4
constexpr int NUMBERS_PREVIEW_PARAGRAPH = 4;

/// Width of the text of the margin numbers preview, in letters M of its font
constexpr qreal NUMBERS_PREVIEW_TEXT_EMS = 10.0;

/// Space between the numbers and the text of the margin numbers preview, in letters M of
/// the text's font
constexpr qreal NUMBERS_PREVIEW_GAP_EMS = 0.6;

/// Room around the text inside a paper of the margin numbers preview, in letters M of the
/// text's font
constexpr qreal NUMBERS_PREVIEW_PADDING_EMS = 0.4;

/// Room between a paper of the margin numbers preview and its name, in pixels
constexpr qreal NUMBERS_PREVIEW_CAPTION_GAP = 2.0;

/// How opaque the papers of the margin numbers preview are while its fields are greyed out:
/// the papers keep their own colors
constexpr qreal NUMBERS_PREVIEW_DISABLED_OPACITY = 0.5;

/// The papers of the margin numbers preview: the light and the dark one
constexpr int NUMBERS_PREVIEW_PAPERS = 2;

/// The lines of the paragraph of the margin numbers preview
constexpr int NUMBERS_PREVIEW_LINES = 2;

/// The margin numbers on the light and on the dark paper, at two lines of one paragraph in
/// the editor's font. The numbers have their font, their color and their size next to the
/// text, as in the editor. The papers side by side; in a narrow window one under the other
class MarginNumbersPreview : public QWidget {
public:
    /// @param lines The two lines of the paragraph
    /// @param captions The names of the light and of the dark paper
    MarginNumbersPreview(QStringList lines, QStringList captions,
                         QWidget* parent = nullptr)
        : QWidget(parent), m_lines(std::move(lines)), m_captions(std::move(captions)) {
        QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
        policy.setHeightForWidth(true);
        setSizePolicy(policy);
    }

    /// The numbers as the fields show them
    void setNumbers(editor::MarginNumbering numbering, int interval, const QString& family,
                    qreal points, const QColor& color) {
        m_numbering = numbering;
        m_interval = std::max(1, interval);
        m_numbersFamily = family;
        m_numbersPoints = points;
        m_color = color;
        updateGeometry();
        update();
    }

    /// The editor's text and paper, as stored
    void setText(const QString& family, qreal points, const std::pair<QColor, QColor>& light,
                 const std::pair<QColor, QColor>& dark) {
        m_textFamily = family;
        m_textPoints = points;
        m_light = light;
        m_dark = dark;
        updateGeometry();
        update();
    }

    [[nodiscard]] QSize sizeHint() const override {
        const Geometry geometry = measure();
        return {sideBySideWidth(geometry), rowHeight(geometry)};
    }

    [[nodiscard]] QSize minimumSizeHint() const override {
        const Geometry geometry = measure();
        return {static_cast<int>(std::ceil(geometry.box.width())) + 1, rowHeight(geometry)};
    }

    [[nodiscard]] bool hasHeightForWidth() const override { return true; }

    [[nodiscard]] int heightForWidth(int width) const override {
        const Geometry geometry = measure();
        const int row = rowHeight(geometry);
        return width >= sideBySideWidth(geometry)
            ? row
            : (row * NUMBERS_PREVIEW_PAPERS) + static_cast<int>(std::round(geometry.spacing / 2));
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter painter(this);
        const Geometry geometry = measure();
        const QFontMetricsF textMetrics(geometry.textFont);
        const QFontMetricsF numberMetrics(geometry.numbersFont);
        const bool sideBySide = width() >= sideBySideWidth(geometry);
        for (int paper = 0; paper < NUMBERS_PREVIEW_PAPERS; ++paper) {
            const auto& [background, foreground] = paper == 0 ? m_light : m_dark;
            const QRectF box = sideBySide
                ? geometry.box.translated(
                      HALF_PIXEL + (paper * (geometry.box.width() + geometry.spacing)), HALF_PIXEL)
                : geometry.box.translated(
                      HALF_PIXEL,
                      HALF_PIXEL +
                          (paper * (rowHeight(geometry) + std::round(geometry.spacing / 2))));
            painter.save();
            if (!isEnabled()) {
                painter.setOpacity(NUMBERS_PREVIEW_DISABLED_OPACITY);
            }
            painter.fillRect(box, background);
            painter.setPen(palette().color(QPalette::Mid));
            painter.drawRect(box);
            painter.setClipRect(box);
            for (int line = 0; line < NUMBERS_PREVIEW_LINES; ++line) {
                const qreal baseline = box.top() + geometry.padding +
                                       (line * textMetrics.lineSpacing()) + textMetrics.ascent();
                const qreal textLeft = box.left() + geometry.textLeft;
                painter.setFont(geometry.textFont);
                painter.setPen(foreground);
                painter.drawText(QPointF(textLeft, baseline), m_lines.value(line));
                if (const QString number = numberAt(line); !number.isEmpty()) {
                    painter.setFont(geometry.numbersFont);
                    painter.setPen(m_color);
                    painter.drawText(QPointF(textLeft - geometry.gap -
                                                 numberMetrics.horizontalAdvance(number),
                                             baseline),
                                     number);
                }
            }
            painter.restore();
            painter.setFont(font());
            painter.setPen(palette().color(QPalette::WindowText));
            painter.drawText(QRectF(box.left(), box.bottom(), box.width(), geometry.caption),
                             Qt::AlignLeft | Qt::AlignBottom, m_captions.value(paper));
        }
    }

private:
    /// The fonts and the places of the preview
    struct Geometry {
        QFont textFont;
        QFont numbersFont;
        qreal padding = 0.0;   ///< Around the text, inside the paper
        qreal gap = 0.0;       ///< Between the numbers and the text
        qreal textLeft = 0.0;  ///< From the left edge of the paper
        QRectF box;            ///< One paper
        qreal spacing = 0.0;   ///< Between the papers
        qreal caption = 0.0;   ///< Height of the name under a paper
    };

    [[nodiscard]] Geometry measure() const {
        Geometry geometry;
        geometry.textFont = font();
        geometry.textFont.setFamily(m_textFamily);
        geometry.numbersFont = font();
        geometry.numbersFont.setFamily(m_numbersFamily);
        // As large next to the text as in the editor
        if (geometry.textFont.pointSizeF() > 0 && m_textPoints > 0) {
            geometry.numbersFont.setPointSizeF(
                std::max(1.0, geometry.textFont.pointSizeF() * m_numbersPoints / m_textPoints));
        }
        const QFontMetricsF textMetrics(geometry.textFont);
        const qreal em = textMetrics.horizontalAdvance(QLatin1Char('M'));
        geometry.padding = std::round(em * NUMBERS_PREVIEW_PADDING_EMS);
        geometry.gap = std::round(em * NUMBERS_PREVIEW_GAP_EMS);
        geometry.textLeft = geometry.padding +
            std::ceil(QFontMetricsF(geometry.numbersFont).horizontalAdvance(QStringLiteral("000"))) +
            geometry.gap;
        geometry.box = QRectF(0.0, 0.0,
                              std::ceil(geometry.textLeft + (em * NUMBERS_PREVIEW_TEXT_EMS) +
                                        geometry.padding),
                              std::ceil((2 * geometry.padding) +
                                        (textMetrics.lineSpacing() * NUMBERS_PREVIEW_LINES)));
        geometry.spacing = std::round(em);
        geometry.caption = fontMetrics().height() + NUMBERS_PREVIEW_CAPTION_GAP;
        return geometry;
    }

    /// The width of the papers side by side
    static int sideBySideWidth(const Geometry& geometry) {
        return static_cast<int>(std::ceil((geometry.box.width() * NUMBERS_PREVIEW_PAPERS) +
                                          geometry.spacing)) +
               1;
    }

    /// The height of a paper with its name
    static int rowHeight(const Geometry& geometry) {
        return static_cast<int>(std::ceil(geometry.box.height() + geometry.caption)) + 1;
    }

    /// The number at a line of the preview; none where the interval leaves it out
    [[nodiscard]] QString numberAt(int line) const {
        const auto atInterval = [this](int from) {
            return (from + m_interval - 1) / m_interval * m_interval;
        };
        switch (m_numbering) {
            case editor::MarginNumbering::Lines: {
                const int number = atInterval(NUMBERS_PREVIEW_LINE) + line;
                return number % m_interval == 0 ? QString::number(number) : QString();
            }
            case editor::MarginNumbering::Paragraphs:
                // One paragraph: its number at its first line
                return line == 0 ? QString::number(atInterval(NUMBERS_PREVIEW_PARAGRAPH)) : QString();
            case editor::MarginNumbering::None:
                break;
        }
        return {};
    }

    QStringList m_lines;
    QStringList m_captions;
    editor::MarginNumbering m_numbering = editor::MarginNumbering::None;
    int m_interval = 1;
    QString m_numbersFamily;
    qreal m_numbersPoints = editor::MarginNumbers().pointSize;  ///< Until setNumbers(): the default
    QColor m_color;
    QString m_textFamily;
    qreal m_textPoints = 0.0;  ///< Unknown until setText(): the numbers keep their own size
    std::pair<QColor, QColor> m_light;  ///< Background, text
    std::pair<QColor, QColor> m_dark;   ///< Background, text
};

}  // namespace

// ============================================================================
// Editor > General
// ============================================================================

EditorGeneralPage::EditorGeneralPage(CommandRegistry& commands, Part part, QWidget* parent)
    : SettingsPage(parent)
    , m_commands(commands)
{
    if (part == Part::Writing) {
        createWriting();
    } else {
        createText();
    }
    pageLayout()->addStretch();
}

void EditorGeneralPage::createText()
{
    QFormLayout* font = addGroup(tr("Editor Font"));
    auto* family = new QFontComboBox();
    family->setFontFilters(QFontComboBox::AllFonts);
    addField(font, tr("Font Family:"), family, "editor.fontFamily");
    auto* size = new QSpinBox();
    size->setRange(MIN_FONT_SIZE, MAX_FONT_SIZE);
    size->setSuffix(tr(" pt"));
    addField(font, tr("Font Size:"), size, "editor.fontSize");

    // A view setting: the chapter files are not changed
    QFormLayout* typography = addGroup(tr("Typography"));
    auto* lineHeight = new QDoubleSpinBox();
    lineHeight->setRange(1.0, MAX_LINE_SPACING);
    lineHeight->setSingleStep(LINE_SPACING_STEP);
    lineHeight->setDecimals(1);
    lineHeight->setToolTip(tr("Multiple of the font's line height (1.0 = single spacing)"));
    addField(typography, tr("Line Spacing:"), lineHeight, "editor.lineHeight");
    auto* paragraphSpacing = new LengthSpinBox(LengthUnit::Pixels, 0, MAX_PARAGRAPH_SPACING);
    addField(typography, tr("Space After Paragraph:"), paragraphSpacing, "editor.paragraphSpacing");
    auto* indent = new QCheckBox(tr("Indent First Line:"));
    auto* indentSize = new LengthSpinBox(LengthUnit::Pixels, 0, MAX_FIRST_LINE_INDENT);
    typography->addRow(indent, indentSize);
    bind(indent, "editor.firstLineIndent");
    bind(indentSize, "editor.indentSize");
    const auto syncIndent = [indent, indentSize]() { indentSize->setEnabled(indent->isChecked()); };
    connect(indent, &QCheckBox::toggled, this, syncIndent);
    whenLoaded(syncIndent);

    //: The group of Settings > Editor > General with the tab stops. In Polish: Tabulatory
    QFormLayout* tabsForm = addGroup(tr("Tabs"));
    // How far apart the tab stops are: every first-line indent of the paragraph's style, or
    // every few spaces of its font
    auto* tabStops = new QComboBox();
    tabStops->setObjectName(QStringLiteral("tabStops"));
    tabStops->addItem(tr("Paragraph Indent"), QString::fromLatin1(editor::TAB_STOPS_INDENT));
    tabStops->addItem(tr("Number of Spaces"), QString::fromLatin1(editor::TAB_STOPS_SPACES));
    auto* tabSize = new QSpinBox();
    tabSize->setObjectName(QStringLiteral("tabSize"));
    tabSize->setRange(1, MAX_TAB_SIZE);
    auto* tabRow = new QWidget();
    auto* tabLayout = new QHBoxLayout(tabRow);
    tabLayout->setContentsMargins(0, 0, 0, 0);
    tabLayout->addWidget(tabStops);
    tabLayout->addWidget(tabSize);
    tabLayout->addStretch();
    auto* tabLabel = new QLabel(tr("Tab Size:"));
    tabLabel->setBuddy(tabStops);
    tabsForm->addRow(tabLabel, tabRow);
    bind(tabStops, "editor.tabStops");
    bind(tabSize, "editor.tabSize");
    addFieldNote(tabsForm,
                 tr("Tab types a tab character, also at the start of a paragraph. With Paragraph "
                    "Indent the tab stops are as far apart as the first-line indent of the "
                    "paragraph's style; a style without one, as a heading, has them as far apart "
                    "as the indent above."));
    const auto syncTabs = [tabStops, tabSize]() {
        tabSize->setEnabled(tabStops->currentData().toString() ==
                            QString::fromLatin1(editor::TAB_STOPS_SPACES));
        tabSize->setSuffix(tr(" space(s)", nullptr, tabSize->value()));
    };
    connect(tabStops, &QComboBox::currentIndexChanged, this, syncTabs);
    connect(tabSize, &QSpinBox::valueChanged, this, syncTabs);
    whenLoaded(syncTabs);

    //: The group of Settings > Editor > General with the look of the scene breaks. In Polish:
    //: Podziały scen
    QFormLayout* sceneForm = addGroup(tr("Scene Breaks"));
    // How the scene breaks look, shown next to the choice in the editor's font
    auto* sceneBreak = new QComboBox();
    const auto addLook = [sceneBreak](const QString& text, editor::SceneBreakLook look) {
        sceneBreak->addItem(text, editor::sceneBreakLookName(look));
    };
    addLook(tr("* * * (three asterisks)"), editor::SceneBreakLook::Asterisks);
    addLook(tr("%1 (asterism)").arg(core::ASTERISM), editor::SceneBreakLook::Asterism);
    addLook(tr("%1 (fleuron)").arg(core::FLEURON), editor::SceneBreakLook::Fleuron);
    addLook(tr("Short line"), editor::SceneBreakLook::Line);
    addLook(tr("Blank line"), editor::SceneBreakLook::Blank);
    auto* preview = new SceneBreakPreview();
    preview->setObjectName(QStringLiteral("sceneBreakPreview"));
    auto* sceneBreakRow = new QWidget();
    auto* sceneBreakLayout = new QHBoxLayout(sceneBreakRow);
    sceneBreakLayout->setContentsMargins(0, 0, 0, 0);
    sceneBreakLayout->addWidget(sceneBreak);
    sceneBreakLayout->addWidget(preview);
    sceneBreakLayout->addStretch();
    auto* sceneBreakLabel = new QLabel(tr("Scene Break Look:"));
    sceneBreakLabel->setBuddy(sceneBreak);
    sceneForm->addRow(sceneBreakLabel, sceneBreakRow);
    bind(sceneBreak, "editor.sceneBreak.style");
    connect(sceneBreak, &QComboBox::currentIndexChanged, preview, [sceneBreak, preview]() {
        preview->setLook(editor::sceneBreakLookFromName(sceneBreak->currentData().toString()));
    });
    connect(family, &QFontComboBox::currentFontChanged, preview,
            [preview](const QFont& chosen) { preview->setFamily(chosen.family()); });
    whenLoaded([sceneBreak, family, preview]() {
        preview->setLook(editor::sceneBreakLookFromName(sceneBreak->currentData().toString()));
        preview->setFamily(family->currentFont().family());
    });
    addFieldNote(sceneForm, tr("Choose from: * * *, %1, %2, a short line, a blank line. Changes "
                               "only the look: the file keeps the scene break.")
                                .arg(QString(core::ASTERISM), QString(core::FLEURON)));
}

void EditorGeneralPage::createWriting()
{
    QFormLayout* behavior = addGroup(tr("Editor Behavior"));
    // What Edit > Paste does with text of other programs: their headings, quotes, emphasis and
    // lines in the look of the place it goes to, also their fonts, sizes and colors, or only
    // the text. The Edit menu has a paste for each of them too
    auto* pasteMode = new QComboBox();
    pasteMode->addItem(tr("Merge Formatting"), QString::fromLatin1(editor::PASTE_MODE_MERGE));
    pasteMode->addItem(tr("Keep Source Formatting"),
                       QString::fromLatin1(editor::PASTE_MODE_SOURCE));
    pasteMode->addItem(tr("Keep Text Only"), QString::fromLatin1(editor::PASTE_MODE_TEXT));
    addField(behavior, tr("Paste Command:"), pasteMode, editor::PASTE_MODE_KEY);
    pasteMode->setObjectName(QStringLiteral("pasteMode"));  // SettingsDialog::openPage()
    QLabel* pasteNote = addFieldNote(behavior, QString());
    // With the keys Paste has now (the user may change them)
    const auto showPasteKeys = [this, pasteNote]() {
        const Command* command = m_commands.getCommand("edit.paste");
        const QString keys = command != nullptr && !command->shortcut.isEmpty()
            ? command->shortcut.toQKeySequence().toString(QKeySequence::NativeText)
            : QString();
        const QString paste = keys.isEmpty()
            ? tr("Edit > Paste pastes text of other programs this way.")
            : tr("Edit > Paste (%1) pastes text of other programs this way.").arg(keys);
        pasteNote->setText(
            paste + QLatin1Char(' ') +
            tr("The Edit menu has a paste for each way too. Merge Formatting keeps the headings, "
               "quotes, emphasis and lines, and gives the text the look of the place it is "
               "pasted to. Text copied in Kalahari keeps all its formatting, except with Paste "
               "Text Only."));
    };
    showPasteKeys();
    connect(&m_commands, &CommandRegistry::shortcutsChanged, pasteNote,
            showPasteKeys);
    // The fields on a gray background, so that they stand out of the text (as in Word)
    //: In Polish: Szare tło pól
    QCheckBox* shading =
        addCheckBox(behavior, tr("Gray background of fields"), "editor.fieldShading");
    shading->setObjectName(QStringLiteral("fieldShading"));  // SettingsDialog::openPage()
    const QString shadingNote = tr("The fields show values that change by themselves: the "
                                   "date, the book's title, the page number, the number of a "
                                   "caption.");
    shading->setToolTip(shadingNote);
    addOptionNote(behavior, shading, shadingNote);
    // A chapter opens where its cursor was when it was closed last, or at its start
    auto* opensAt = new QComboBox();
    opensAt->addItem(tr("Where You Last Edited"),
                     QString::fromLatin1(utils::CHAPTER_OPENS_WHERE_LEFT));
    opensAt->addItem(tr("At the Beginning"), QString::fromLatin1(utils::CHAPTER_OPENS_AT_START));
    addField(behavior, tr("Open a Chapter:"), opensAt, utils::CHAPTER_OPENS_AT_KEY);
    addFieldNote(behavior, tr("The place of the cursor is kept in the book for every chapter, "
                              "also after the program is closed."));

    // Turned on and off with View > Typewriter Scrolling
    QFormLayout* typewriter = addGroup(tr("Typewriter Scrolling"));
    QLabel* typewriterNote = addNote(typewriter, QString());
    // With the keys the command has now (the user may change them)
    const auto showTypewriterKeys = [this, typewriterNote]() {
        const Command* command = m_commands.getCommand("view.typewriter");
        const QString keys = command != nullptr && !command->shortcut.isEmpty()
            ? command->shortcut.toQKeySequence().toString(QKeySequence::NativeText)
            : QString();
        typewriterNote->setText(
            keys.isEmpty()
                ? tr("View > Typewriter Scrolling keeps the line you write at one height of the "
                     "view, in the Continuous and the Page Layout view.")
                : tr("View > Typewriter Scrolling (%1) keeps the line you write at one height of "
                     "the view, in the Continuous and the Page Layout view.")
                      .arg(keys));
    };
    showTypewriterKeys();
    connect(&m_commands, &CommandRegistry::shortcutsChanged, typewriterNote,
            showTypewriterKeys);
    auto* focus = new QSpinBox();
    focus->setRange(MIN_CURSOR_LINE_PERCENT, MAX_CURSOR_LINE_PERCENT);
    focus->setSingleStep(CURSOR_LINE_PERCENT_STEP);
    focus->setSuffix(tr(" % from the top"));
    focus->setToolTip(tr("Where the line with the cursor stays (50% = middle)"));
    // Stored as a fraction of the view's height
    addField(typewriter, tr("Cursor Line Height:"), focus, "editor.typewriter.focusPosition", 100.0);
    addCheckBox(typewriter, tr("Smooth scrolling"), "editor.typewriter.smoothScroll")
        ->setToolTip(tr("Glide to the next line instead of jumping"));

    // The counts of the whole program: the status bar, the panels, Distraction-Free writing
    QFormLayout* wordCount = addGroup(tr("Word Count"));
    wordCount->parentWidget()->setObjectName(QStringLiteral("wordCountGroup"));  // openPage()
    QCheckBox* dashes = addCheckBox(wordCount, tr("Count standalone dashes as words"),
                                    "editor.wordCount.dashesAsWords");
    addOptionNote(wordCount, dashes,
                  tr("A dash separated by spaces from the words around it, as at the start of a "
                     "line of dialogue. Microsoft Word counts it as a word, LibreOffice does "
                     "not."));
    //: In Polish: Licz słowa w przypisach
    addCheckBox(wordCount, tr("Count the words of footnotes and endnotes"),
                "editor.wordCount.notes")
        ->setObjectName(QStringLiteral("wordCountNotes"));  // SettingsDialog::openPage()

    // The cards of the Footnotes panel (View > Panels > Footnotes)
    //: The group of Settings > Editor > Writing with the cards of the Footnotes panel. In
    //: Polish: Przypisy
    QFormLayout* footnotes = addGroup(tr("Footnotes and Endnotes"));
    //: In Polish: Pokazuj słowa przed numerem
    QCheckBox* before = addCheckBox(footnotes, tr("Show the words before the number"),
                                    FootnotesPanel::BEFORE_SETTING);
    before->setObjectName(QStringLiteral("footnotesPanelBefore"));  // SettingsDialog::openPage()
    //: In Polish: Na kartach panelu „Przypisy” (Widok > Panele > Przypisy): ostatnie słowa
    //: tekstu przed numerem przypisu, by było wiadomo, czego przypis dotyczy.
    addOptionNote(footnotes, before,
                  tr("On the cards of the Footnotes panel (View > Panels > Footnotes): the last "
                     "words of the text before the note's number, to tell what the note is "
                     "about."));
    auto* lines = new QSpinBox();
    lines->setObjectName(QStringLiteral("footnotesPanelLines"));
    lines->setRange(FootnotesPanel::MIN_LINES, FootnotesPanel::MAX_LINES);
    //: In Polish: Wiersze treści przypisu na karcie:
    addField(footnotes, tr("Lines of a note's text on its card:"), lines,
             FootnotesPanel::LINES_SETTING);
    //: In Polish: Format > Ustawienia przypisów... ustala numerację przypisów tej książki i
    //: miejsce przypisów końcowych.
    addFieldNote(footnotes, tr("Format > Footnote Layout... sets the numbering of the notes of "
                               "the book and the place of the endnotes."));
}

// ============================================================================
// Editor > Colors
// ============================================================================

EditorColorsPage::EditorColorsPage(QWidget* parent)
    : SettingsPage(parent)
{
    addNote(pageLayout(), tr("The colors of the paper and of the text on it, of the desk around "
                             "the paper and of what is shown under the text. Each theme has its "
                             "own colors: these are the colors of the current theme."));

    // The paper is light or dark whatever the theme (View > Dark Paper)
    auto* darkMode = new QCheckBox(tr("Dark paper"));
    darkMode->setObjectName(QStringLiteral("editorDarkPaper"));
    darkMode->setToolTip(tr("Write on the dark paper, whatever the theme. View > Dark Paper "
                            "switches it as well."));
    pageLayout()->addWidget(darkMode);
    bind(darkMode, "editor.darkMode");

    // Each paper with its own colors, kept for each theme
    const auto paper = [this](const QString& title, const editor::PaperColorKeys& keys) {
        QFormLayout* form = addGroup(title);
        addThemeColor(form, tr("Paper"), keys.paper);
        addThemeColor(form, tr("Text"), keys.text);
        addThemeColor(form, tr("Dimmed text (Focus)"), keys.focusDimmed);
        addThemeColor(form, tr("Formatting marks"), keys.formattingMarks);
        //: The dashed vertical lines a Tab aligns the text to (Format > Align Text). In
        //: Polish: Linie tabulatorów
        addThemeColor(form, tr("Tab guides"), keys.tabGuide);
        addThemeColor(form, tr("Links"), keys.link);
        addThemeColor(form, tr("Table borders"), keys.tableLines);
        addThemeColor(form, tr("Table header rows"), keys.tableHeader);
        addThemeColor(form, tr("Table gridlines (no border)"), keys.tableGridlines);
        //: The marks at the sides of an image being cropped in the text. In Polish:
        //: Znaczniki przycinania obrazu
        addThemeColor(form, tr("Crop marks of an image"), keys.imageCropMarks);
        //: The dashed frame shown in the text for an image whose file is missing. In Polish:
        //: Ramka obrazu bez pliku
        addThemeColor(form, tr("Frame of an image without its file"), keys.imageMissing);
        //: The gray background of a caption's number and of a cross-reference in the text. In
        //: Polish: Pola (numery podpisów, odsyłacze)
        addThemeColor(form, tr("Fields (caption numbers, cross-references)"), keys.field);
        //: The background of a cross-reference whose caption was deleted. In Polish:
        //: Odsyłacze do usuniętych podpisów
        addThemeColor(form, tr("Cross-references to deleted captions"), keys.brokenField);
        //: The short line above the footnotes at the bottom of a page and under a paragraph.
        //: In Polish: Linia nad przypisami
        addThemeColor(form, tr("Line above the notes"), keys.noteLine);
        //: The frame a footnote's or an endnote's text is written in. In Polish: Ramka przypisu
        addThemeColor(form, tr("Frame of a note"), keys.noteFrame);
        //: The band at the spine on the card of a spread: the part of the pages hidden in the
        //: binding, shown only by the program. In Polish: Pas grzbietu rozkładówki
        addThemeColor(form, tr("Spine band of a spread"), keys.spreadFold);
        //: The dashed frame of the area of a spread's picture on its card. In Polish: Pole
        //: obrazu rozkładówki
        addThemeColor(form, tr("Picture area of a spread"), keys.spreadGuide);
        addThemeColor(form, tr("Around the paper"), keys.desk);
        addRestoreColorsButton(form);
    };
    paper(tr("Light Paper"), editor::LIGHT_PAPER_COLOR_KEYS);
    paper(tr("Dark Paper"), editor::DARK_PAPER_COLOR_KEYS);

    QFormLayout* both = addGroup(tr("On Both Papers"));
    addNote(both, tr("Shown translucent under the text, so the text stays readable on either "
                     "paper."));
    addThemeColor(both, tr("Selection"), editor::SELECTION_COLOR_KEY);
    addThemeColor(both, tr("Search hits"), editor::SEARCH_MATCH_COLOR_KEY);
    addThemeColor(both, tr("Current search hit"), editor::CURRENT_SEARCH_MATCH_COLOR_KEY);
    addRestoreColorsButton(both);

    //: The group of Settings > Editor > Colors with the shadow of the sheets. In Polish: Cień
    QFormLayout* shadow = addGroup(tr("Shadow"));
    //: In Polish: Półprzezroczysty, wokół kartek w widoku stron i na bokach widoku w trybie
    //: „Bez rozpraszania”.
    addNote(shadow, tr("Drawn translucent: around the sheets in the page view, and at the "
                       "sides of the view in Distraction-Free."));
    //: In Polish: Cień kartek
    addThemeColor(shadow, tr("Shadow of the sheets"), editor::PAGE_SHADOW_COLOR_KEY);
    addRestoreColorsButton(shadow);

    // The bars of the kinds on the cards of the Footnotes panel
    //: The group of Settings > Editor > Colors with the colors of the Footnotes panel. In
    //: Polish: Panel „Przypisy”
    QFormLayout* footnotes = addGroup(tr("Footnotes Panel"));
    //: In Polish: Przypisy dolne
    addThemeColor(footnotes, tr("Footnotes"), FootnotesPanel::FOOTNOTE_COLOR_KEY);
    //: In Polish: Przypisy końcowe
    addThemeColor(footnotes, tr("Endnotes"), FootnotesPanel::ENDNOTE_COLOR_KEY);
    addRestoreColorsButton(footnotes);

    // The bars and the titles of the kinds on the cards of the panel Images and Tables
    //: The group of Settings > Editor > Colors with the colors of the panel Images and Tables.
    //: In Polish: Panel „Obrazy i tabele”
    QFormLayout* figures = addGroup(tr("Images and Tables Panel"));
    //: In Polish: Obrazy
    addThemeColor(figures, tr("Images"), FiguresPanel::IMAGE_COLOR_KEY);
    //: In Polish: Tabele
    addThemeColor(figures, tr("Tables"), FiguresPanel::TABLE_COLOR_KEY);
    addRestoreColorsButton(figures);

    // The bar at the bottom of the text, which has to stand out (its gear opens this group)
    //: The group of Settings > Editor > Colors with the colors of the bar at the bottom of the
    //: text. In Polish: Pasek pod tekstem
    QFormLayout* bar = addGroup(tr("Bar Under the Text"));
    bar->parentWidget()->setObjectName(QStringLiteral("noticeBarGroup"));  // openPage()
    //: In Polish: Pasek na dole obszaru tekstu: odpowiedzi na polecenia, np. „Cofnij” po
    //: usunięciu, oraz informacja o pliku spoza książki.
    addNote(bar, tr("The bar at the bottom of the text area: the answers to commands, such as "
                    "Undo after a deletion, and the note of a file outside a book."));
    //: In Polish: Tło
    addThemeColor(bar, tr("Background"), StandaloneInfoBar::BACKGROUND_COLOR_KEY);
    //: In Polish: Obramowanie
    addThemeColor(bar, tr("Border"), StandaloneInfoBar::BORDER_COLOR_KEY);
    //: The color of the message of the bar. In Polish: Tekst komunikatu
    addThemeColor(bar, tr("Message"), StandaloneInfoBar::TEXT_COLOR_KEY);
    //: The color of the button of the bar, such as Undo. In Polish: Przycisk
    addThemeColor(bar, tr("Button"), StandaloneInfoBar::BUTTON_COLOR_KEY);
    //: In Polish: Napis na przycisku
    addThemeColor(bar, tr("Button text"), StandaloneInfoBar::BUTTON_TEXT_COLOR_KEY);
    addRestoreColorsButton(bar);

    pageLayout()->addStretch();
}

// ============================================================================
// Editor > Cursor
// ============================================================================

EditorCursorPage::EditorCursorPage(QWidget* parent)
    : SettingsPage(parent)
{
    addNote(pageLayout(), tr("Configure the appearance of the text cursor in the editor."));

    QFormLayout* style = addGroup(tr("Cursor Style"));
    auto* shape = new QComboBox();
    shape->addItem(tr("Line (|)"), static_cast<int>(editor::CursorStyle::Line));
    shape->addItem(tr("Block"), static_cast<int>(editor::CursorStyle::Block));
    shape->addItem(tr("Underline (_)"), static_cast<int>(editor::CursorStyle::Underline));
    shape->setToolTip(tr("Select the cursor shape:\n"
                         "- Line: vertical bar (|)\n"
                         "- Block: rectangle on character\n"
                         "- Underline: line under character (_)"));
    addField(style, tr("Style:"), shape, "editor.cursor.style");
    auto* lineWidth = new LengthSpinBox(LengthUnit::Pixels, 1, MAX_CURSOR_WIDTH);
    lineWidth->setToolTip(tr("Width of the line cursor (1-5 pixels)"));
    addField(style, tr("Cursor width:"), lineWidth, "editor.cursor.lineWidth");
    // The width is used by the line cursor only
    const auto showWidth = [style, shape, lineWidth]() {
        style->setRowVisible(lineWidth,
                             shape->currentData().toInt() == static_cast<int>(editor::CursorStyle::Line));
    };
    connect(shape, &QComboBox::currentIndexChanged, this, showWidth);
    whenLoaded(showWidth);

    QFormLayout* color = addGroup(tr("Cursor Color"));
    QCheckBox* custom = addCheckBox(color, tr("Use custom color"), "editor.cursor.useCustomColor");
    custom->setToolTip(tr("When unchecked, cursor uses the text color.\n"
                          "When checked, cursor uses a custom color."));
    auto* customColor = new ColorConfigWidget(tr("Custom Color"));
    customColor->setToolTip(tr("Custom cursor color (only used when 'Use custom color' is checked)"));
    color->addRow(customColor);
    bind(customColor, "editor.cursor.customColor");
    const auto syncColor = [custom, customColor]() { customColor->setEnabled(custom->isChecked()); };
    connect(custom, &QCheckBox::toggled, this, syncColor);
    whenLoaded(syncColor);

    QFormLayout* blink = addGroup(tr("Blinking"));
    QCheckBox* blinking = addCheckBox(blink, tr("Enable cursor blinking"), "editor.cursor.blinking");
    blinking->setToolTip(tr("Enable or disable cursor blinking animation"));
    auto* interval = new QSpinBox();
    interval->setRange(MIN_BLINK_INTERVAL_MS, MAX_BLINK_INTERVAL_MS);
    interval->setSingleStep(BLINK_INTERVAL_STEP_MS);
    interval->setToolTip(tr("Blink interval (100-2000 ms)"));
    QLabel* intervalLabel = addField(blink, tr("Blink interval (ms):"), interval, "editor.cursor.blinkInterval");
    const auto syncInterval = [blinking, interval, intervalLabel]() {
        interval->setEnabled(blinking->isChecked());
        intervalLabel->setEnabled(blinking->isChecked());
    };
    connect(blinking, &QCheckBox::toggled, this, syncInterval);
    whenLoaded(syncInterval);

    pageLayout()->addStretch();
}

// ============================================================================
// Editor > Pages and Margins
// ============================================================================

EditorPagesPage::EditorPagesPage(Part part, QWidget* parent)
    : SettingsPage(parent)
{
    if (part == Part::MarginNumbers) {
        addMarginNumbersGroup();
        pageLayout()->addStretch();
        return;
    }
    //: The intro of Settings > Editor > Pages and Margins. In Polish: Format stron i ich
    //: marginesy.
    addNote(pageLayout(), tr("The format of the pages and their margins."));

    // Every view: the continuous views show one endless page
    QFormLayout* page = addGroup(tr("Page"));
    auto* format = new QComboBox();
    format->addItem(tr("A4 (210 x 297 mm)"), QStringLiteral("A4"));
    format->addItem(tr("A5 (148 x 210 mm)"), QStringLiteral("A5"));
    format->addItem(tr("B5 (176 x 250 mm)"), QStringLiteral("B5"));
    format->addItem(tr("6 x 9 in (152 x 229 mm)"), QStringLiteral("6x9"));
    format->addItem(tr("Letter (8.5 x 11 in)"), QStringLiteral("Letter"));
    format->addItem(tr("Legal (8.5 x 14 in)"), QStringLiteral("Legal"));
    format->addItem(tr("Custom"), QStringLiteral("Custom"));
    addField(page, tr("Format:"), format, "editor.page.size");
    const auto sizeField = []() {
        return new LengthSpinBox(LengthUnit::Millimeters, MIN_PAGE_SIDE_MM, MAX_PAGE_SIDE_MM);
    };
    LengthSpinBox* width = sizeField();
    LengthSpinBox* height = sizeField();
    addField(page, tr("Width:"), width, "editor.page.customWidth");
    addField(page, tr("Height:"), height, "editor.page.customHeight");
    // The width and height are set for a custom format only
    const auto syncSize = [format, width, height]() {
        const bool custom = format->currentData().toString() == QStringLiteral("Custom");
        width->setEnabled(custom);
        height->setEnabled(custom);
    };
    connect(format, &QComboBox::currentIndexChanged, this, syncSize);
    whenLoaded(syncSize);
    auto* gap = new LengthSpinBox(LengthUnit::Pixels, 0, MAX_PAGE_GAP);
    gap->setToolTip(tr("Space between the pages and around them, at 100% zoom"));
    addField(page, tr("Gap between pages:"), gap, "editor.page.gap");
    addCheckBox(page, tr("Show page numbers"), "editor.page.showNumbers");
    // The numbers of the pages: of the printed book, or of each text on its own
    QComboBox* numbering = addChoice(
        page, tr("Page numbers:"),
        //: How the pages of a text are numbered in the editor. In Polish: W całej książce
        {{.text=tr("Through the whole book"), .value=QStringLiteral("book"),
          //: In Polish: Strony są numerowane w całej książce, w kolejności czytania: pierwsza
          //: strona tekstu ma numer po ostatniej stronie tekstu przed nim. Pasek stanu podaje
          //: stronę książki i stronę tekstu.
          .note=tr("The pages are numbered through the whole book, in reading order: the first page "
             "of a text has the number after the last page of the text before it. The status "
             "bar gives the page of the book and the page of the text.")},
         //: How the pages of a text are numbered in the editor. In Polish: Każdy tekst od 1
         {.text=tr("Each text from 1"), .value=QStringLiteral("text"),
          //: In Polish: Każdy tekst ma swoje numery stron, od 1.
          .note=tr("Each text has its own page numbers, from 1.")}},
        "editor.page.numbering");
    numbering->setObjectName(QStringLiteral("pageNumbering"));

    const auto marginField = [](const QString& toolTip) {
        auto* field = new LengthSpinBox(LengthUnit::Millimeters, 0.0, 100.0);
        field->setToolTip(toolTip);
        return field;
    };
    QFormLayout* margins = addGroup(tr("Page Margins"));
    LengthSpinBox* top = marginField(tr("Top margin of the page (up to 100 mm)"));
    LengthSpinBox* bottom = marginField(tr("Bottom margin of the page (up to 100 mm)"));
    LengthSpinBox* left = marginField(tr("Left margin of the page (up to 100 mm)"));
    LengthSpinBox* right = marginField(tr("Right margin of the page (up to 100 mm)"));
    left->setObjectName(QStringLiteral("pageLeft"));
    right->setObjectName(QStringLiteral("pageRight"));
    addField(margins, tr("Top:"), top, "editor.margins.pageTop");
    addField(margins, tr("Bottom:"), bottom, "editor.margins.pageBottom");
    QLabel* leftLabel = addField(margins, tr("Left:"), left, "editor.margins.pageLeft");
    QLabel* rightLabel = addField(margins, tr("Right:"), right, "editor.margins.pageRight");
    // Mirror margins: the inner one at the binding, the outer one at the edge, instead of the
    // left and the right one
    QCheckBox* mirror = addCheckBox(margins, tr("Mirror margins (for book binding)"),
                                    "editor.margins.mirrorEnabled");
    mirror->setObjectName(QStringLiteral("mirrorMargins"));
    // Where the texts start whose kind has no page of its own, as the chapters
    QComboBox* textsStart = addChoice(
        margins, tr("Texts start on:"),
        //: Where a chapter starts in the printed book. In Polish: Prawej stronie
        {{.text=tr("A right page"), .value=QString::fromLatin1(core::PAGE_START_RIGHT),
          //: In Polish: Przed tekstem, który zaczynałby się na lewej stronie, zostaje pusta
          //: lewa strona, jak w drukowanej książce.
          .note=tr("A text that would start on a left page has an empty left page before it, as in "
             "a printed book.")},
         //: Where a chapter starts in the printed book. In Polish: Następnej stronie, lewej lub
         //: prawej
         {.text=tr("The next page, left or right"), .value=QString::fromLatin1(core::PAGE_START_NEXT),
          //: In Polish: Bez pustych stron między tekstami.
          .note=tr("No empty pages between the texts.")}},
        core::TEXTS_START_KEY);
    textsStart->setObjectName(QStringLiteral("textsStart"));
    //: In Polish: Dotyczy rozdziałów i innych tekstów, których rodzaj nie ma swojej strony;
    //: strona tytułowa, dedykacja czy tytuł części zaczynają się tam, gdzie mówi typ książki.
    //: Tekst może mieć własną stronę we Właściwościach („Pierwsza strona”).
    textsStart->setToolTip(tr("For the chapters and the other texts whose kind has no page of "
                              "its own; the title page, the dedication or the title of a part "
                              "start where the book type says. A text can have a page of its "
                              "own in the Properties panel (\"First page\")."));
    LengthSpinBox* inner = marginField(tr("Inner margin of the page (up to 100 mm)"));
    LengthSpinBox* outer = marginField(tr("Outer margin of the page (up to 100 mm)"));
    inner->setObjectName(QStringLiteral("pageInner"));
    outer->setObjectName(QStringLiteral("pageOuter"));
    addField(margins, tr("Inner (binding):"), inner, "editor.margins.pageInner");
    addField(margins, tr("Outer (edge):"), outer, "editor.margins.pageOuter");
    auto* spread = new SpreadPreview();
    spread->setObjectName(QStringLiteral("mirrorMarginsPreview"));
    spread->setAccessibleName(tr("Preview of pages 2 and 3"));
    auto* spreadRow = new QWidget();
    auto* spreadLayout = new QHBoxLayout(spreadRow);
    spreadLayout->setContentsMargins(0, 0, 0, 0);
    spreadLayout->addWidget(spread, 0, Qt::AlignTop);
    //: In Polish: Strony 2 i 3 rozdziału. Strona 1 jest prawa, więc jej wewnętrzny margines
    //: jest po lewej. Rozdział może zaczynać się na lewej stronie: „Pierwsza strona” we
    //: Właściwościach.
    addNote(spreadLayout, tr("Pages 2 and 3 of a chapter. Page 1 is a right page, so its inner "
                             "margin is on the left. A chapter can start on a left page: "
                             "\"First page\" in the Properties panel."));
    margins->addRow(new QLabel(tr("Preview:")), spreadRow);
    const auto syncMirror = [margins, mirror, left, leftLabel, right, rightLabel, inner, outer,
                             spreadRow, textsStart]() {
        const bool mirrored = mirror->isChecked();
        for (QWidget* field : {static_cast<QWidget*>(left), static_cast<QWidget*>(leftLabel),
                               static_cast<QWidget*>(right), static_cast<QWidget*>(rightLabel)}) {
            field->setEnabled(!mirrored);
        }
        // Left and right pages are those of mirror margins
        textsStart->setEnabled(mirrored);
        if (QWidget* label = margins->labelForField(textsStart)) {
            label->setEnabled(mirrored);
        }
        margins->setRowVisible(inner, mirrored);
        margins->setRowVisible(outer, mirrored);
        margins->setRowVisible(spreadRow, mirrored);
    };
    connect(mirror, &QCheckBox::toggled, this, syncMirror);
    whenLoaded(syncMirror);
    // The preview follows the fields: the format, its size, the margins
    const auto syncSpread = [format, width, height, top, bottom, inner, outer, spread]() {
        editor::PageLayout layout;
        layout.pageSize = editor::PageLayout::pageSizeFromId(format->currentData().toString());
        layout.customWidth = width->storedValue();
        layout.customHeight = height->storedValue();
        spread->setPage(layout.pageSizeMm(), top->storedValue(), bottom->storedValue(),
                        inner->storedValue(), outer->storedValue());
    };
    connect(format, &QComboBox::currentIndexChanged, this, syncSpread);
    for (LengthSpinBox* field : {width, height, top, bottom, inner, outer}) {
        connect(field, &QDoubleSpinBox::valueChanged, this, syncSpread);
    }
    whenLoaded(syncSpread);

    // Seldom changed: a help to see where the margins are
    QFormLayout* frame = addAdvancedGroup(tr("Text Frame Border"));
    QCheckBox* showFrame = addCheckBox(frame, tr("Show text frame border"), "editor.textFrameBorder.show");
    showFrame->setToolTip(tr("Display a visible border around the text content area.\n"
                             "Useful for visualizing margin boundaries."));
    auto* frameColor = new ColorConfigWidget(tr("Border color"));
    frameColor->setToolTip(tr("Color of the text frame border"));
    frame->addRow(frameColor);
    bind(frameColor, "editor.textFrameBorder.color");
    auto* frameWidth = new LengthSpinBox(LengthUnit::Pixels, 1, MAX_TEXT_FRAME_WIDTH);
    frameWidth->setToolTip(tr("Border width (1-5 pixels)"));
    QLabel* frameWidthLabel = addField(frame, tr("Border width:"), frameWidth, "editor.textFrameBorder.width");
    const auto syncFrame = [showFrame, frameColor, frameWidth, frameWidthLabel]() {
        const bool shown = showFrame->isChecked();
        frameColor->setEnabled(shown);
        frameWidth->setEnabled(shown);
        frameWidthLabel->setEnabled(shown);
    };
    connect(showFrame, &QCheckBox::toggled, this, syncFrame);
    whenLoaded(syncFrame);

    pageLayout()->addStretch();
}

QComboBox* EditorPagesPage::addNumberingChoice(QFormLayout* numbers) {
    QComboBox* const mode = addChoice(numbers, tr("Number:"),
                                      {{.text = tr("None"),
                                        .value = QLatin1String(editor::MARGIN_NUMBERING_NONE),
                                        .note = QString()},
                                       {.text = tr("Lines"),
                                        .value = QLatin1String(editor::MARGIN_NUMBERING_LINES),
                                        .note = QString()},
                                       {.text = tr("Paragraphs"),
                                        .value = QLatin1String(editor::MARGIN_NUMBERING_PARAGRAPHS),
                                        .note = QString()}},
                                      std::string());
    mode->setObjectName(QStringLiteral("marginNumbersMode"));

    auto& settings = core::SettingsManager::getInstance();
    Binding modeBinding;
    modeBinding.key = []() { return std::string("editor.marginNumbers.mode"); };
    modeBinding.stored = [&settings]() {
        return nlohmann::json(settings.get<std::string>("editor.marginNumbers.mode"));
    };
    modeBinding.shown = [mode]() {
        return nlohmann::json(mode->currentData().toString().toStdString());
    };
    modeBinding.show = [mode](const nlohmann::json& value) {
        // A name the program does not know shows as None, as the editor takes it
        const editor::MarginNumbering numbering = editor::marginNumberingFromName(
            QString::fromStdString(value.is_string() ? value.get<std::string>() : std::string()));
        for (int index = 0; index < mode->count(); ++index) {
            if (editor::marginNumberingFromName(mode->itemData(index).toString()) == numbering) {
                mode->setCurrentIndex(index);
            }
        }
    };
    modeBinding.store = [&settings](const nlohmann::json& value) {
        settings.set<std::string>("editor.marginNumbers.mode", value.get<std::string>());
    };
    bindCustom(std::move(modeBinding));
    return mode;
}

void EditorPagesPage::addMarginNumbersGroup() {
    // Only on the screen. View > Margin Numbering and the Views toolbar change the same settings
    addNote(pageLayout(), tr("The numbering buttons on the Views toolbar and the commands of "
                             "View > Margin Numbering change the same settings as the fields "
                             "below."));
    QFormLayout* numbers = addGroup(tr("Margin Numbering"));
    numbers->parentWidget()->setObjectName(QStringLiteral("marginNumbersGroup"));
    QComboBox* const mode = addNumberingChoice(numbers);

    auto& settings = core::SettingsManager::getInstance();
    const auto chosen = [mode]() {
        return editor::marginNumberingFromName(mode->currentData().toString());
    };

    // The fields of the look, which the button Restore Defaults shows again
    std::vector<Binding*> look;
    auto* interval = new QSpinBox();
    interval->setObjectName(QStringLiteral("marginNumbersInterval"));
    interval->setRange(1, MAX_MARGIN_NUMBERS_INTERVAL);
    QLabel* intervalLabel =
        addField(numbers, tr("Interval:"), interval, "editor.marginNumbers.interval");
    look.push_back(&lastBinding());
    QLabel* intervalNote = addNote(numbers, QString());

    QCheckBox* restart = addCheckBox(numbers, tr("Restart on every page"),
                                     "editor.marginNumbers.restartEachPage");
    restart->setObjectName(QStringLiteral("marginNumbersRestart"));
    look.push_back(&lastBinding());
    auto* restartNoteRow = new QVBoxLayout();
    restartNoteRow->setContentsMargins(0, 0, 0, 0);
    alignWithText(addNote(restartNoteRow, tr("Line numbers in the Page Layout view only. In the "
                                             "Continuous view the numbers run through the whole "
                                             "chapter.")),
                  restart);
    numbers->addRow(restartNoteRow);

    // The look of the numbers, with its preview
    //: The group of Settings > Editor > Margin Numbering. In Polish: Wygląd numerów
    QFormLayout* numberLook = addGroup(tr("Look of the Numbers"));
    numberLook->parentWidget()->setObjectName(QStringLiteral("marginNumbersLookGroup"));
    auto* font = new QFontComboBox();
    font->setObjectName(QStringLiteral("marginNumbersFont"));
    font->setFontFilters(QFontComboBox::AllFonts);
    QLabel* fontLabel = addField(numberLook, tr("Font:"), font, "editor.marginNumbers.font");
    look.push_back(&lastBinding());
    auto* size = new QSpinBox();
    size->setObjectName(QStringLiteral("marginNumbersSize"));
    size->setRange(MIN_MARGIN_NUMBERS_SIZE, MAX_MARGIN_NUMBERS_SIZE);
    size->setSuffix(tr(" pt"));
    QLabel* sizeLabel = addField(numberLook, tr("Size:"), size, "editor.marginNumbers.size");
    look.push_back(&lastBinding());
    addFieldNote(numberLook, tr("At 100% zoom; the numbers grow and shrink with the text."));

    auto* color = new ColorConfigWidget(tr("Number color"));
    color->setObjectName(QStringLiteral("marginNumbersColor"));
    numberLook->addRow(color);
    bind(color, "editor.marginNumbers.color");
    look.push_back(&lastBinding());
    addNote(numberLook, tr("The same on the light and on the dark paper."));

    auto* preview = new MarginNumbersPreview(
        {tr("Fog settled on the river"), tr("long before dawn")},
        {tr("Light paper"), tr("Dark paper")});
    preview->setObjectName(QStringLiteral("marginNumbersPreview"));
    preview->setAccessibleName(tr("Preview of the margin numbers"));
    auto* previewLabel = new QLabel(tr("Preview:"));
    numberLook->addRow(previewLabel, preview);

    auto* restore = new QPushButton(tr("Restore Defaults"));
    restore->setObjectName(QStringLiteral("marginNumbersDefaults"));
    restore->setToolTip(tr("The default interval, font, size and color; the numbering stays "
                           "as chosen. Apply and OK store them."));
    // Under both groups: it restores the interval too
    auto* restoreRow = new QHBoxLayout();
    restoreRow->addWidget(restore);
    restoreRow->addStretch();
    pageLayout()->addLayout(restoreRow);

    // The preview: the numbers as the fields show them, the text as stored and the papers in
    // the current theme's colors
    const auto showPreview = [chosen, interval, font, size, color, preview]() {
        preview->setNumbers(chosen(), interval->value(), font->currentFont().family(),
                            size->value(), color->color());
    };
    whenLoaded([&settings, preview]() {
        const auto& themes = core::ThemeManager::getInstance();
        const editor::EditorColors own;
        const editor::PaperColorKeys& light = editor::LIGHT_PAPER_COLOR_KEYS;
        const editor::PaperColorKeys& dark = editor::DARK_PAPER_COLOR_KEYS;
        preview->setText(
            QString::fromStdString(settings.get<std::string>("editor.fontFamily")),
            settings.get<int>("editor.fontSize"),
            {themes.editorColor(light.paper, own.continuous.backgroundLight),
             themes.editorColor(light.text, own.continuous.textLight)},
            {themes.editorColor(dark.paper, own.continuous.backgroundDark),
             themes.editorColor(dark.text, own.continuous.textDark)});
    });

    // With None the fields are greyed out; Restart on every page counts lines only
    const auto syncNumbers = [chosen, interval, intervalLabel, intervalNote, restart, font,
                              fontLabel, size, sizeLabel, color, preview, previewLabel, restore,
                              showPreview]() {
        const editor::MarginNumbering numbering = chosen();
        const bool on = numbering != editor::MarginNumbering::None;
        for (QWidget* field : std::initializer_list<QWidget*>{
                 interval, intervalLabel, font, fontLabel, size, sizeLabel, color, preview,
                 previewLabel, restore}) {
            field->setEnabled(on);
        }
        restart->setEnabled(numbering == editor::MarginNumbering::Lines);
        intervalNote->setText(numbering == editor::MarginNumbering::Paragraphs
                                  ? tr("1: a number at every paragraph, 5: at every fifth one. "
                                       "Headings, scene breaks and empty paragraphs are not "
                                       "counted.")
                                  : tr("1: a number at every line, 5: at every fifth one."));
        showPreview();
    };
    connect(mode, &QComboBox::currentIndexChanged, this, syncNumbers);
    whenLoaded(syncNumbers);
    connect(interval, &QSpinBox::valueChanged, this, showPreview);
    connect(font, &QFontComboBox::currentFontChanged, this, showPreview);
    connect(size, &QSpinBox::valueChanged, this, showPreview);
    connect(color, &ColorConfigWidget::colorChanged, this, showPreview);
    connect(restore, &QPushButton::clicked, this, [look, showPreview]() {
        for (Binding* binding : look) {
            if (const nlohmann::json* value = core::settings_schema::defaultValue(binding->key())) {
                binding->show(*value);
            }
        }
        showPreview();
    });
}

} // namespace kalahari::gui
