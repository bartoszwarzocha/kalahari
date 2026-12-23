// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file font_dialog.cpp
/// @brief Format > Font...

#include "kalahari/gui/dialogs/font_dialog.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/typographic_characters.h"
#include "kalahari/editor/character_format.h"
#include "kalahari/editor/kml_format_registry.h"
#include "kalahari/editor/render_context.h"
#include "kalahari/gui/dialogs/color_palettes.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/widgets/color_menu.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDoubleValidator>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <optional>

namespace kalahari::gui::dialogs {

using editor::CharacterFormat;

namespace {

/// @brief Room between the columns of a tab and between its fields
constexpr int COLUMN_SPACING = 16;
constexpr int FIELD_SPACING = 6;

/// @brief The rows a list of fonts, styles or sizes shows
constexpr int LIST_ROWS = 4;

/// @brief The least widths of the lists of fonts, styles and sizes
constexpr int FAMILY_LIST_WIDTH = 200;
constexpr int STYLE_LIST_WIDTH = 130;
constexpr int SIZE_LIST_WIDTH = 64;

/// @brief The sizes a font may have, in points, as in Word
constexpr double MIN_SIZE = 1.0;
constexpr double MAX_SIZE = 1638.0;

/// @brief The largest size the preview draws, in points: a larger one would not fit in it
constexpr qreal PREVIEW_MAX_POINTS = 26.0;

/// @brief The size the preview likes: its width and height
constexpr int PREVIEW_WIDTH = 192;
constexpr int PREVIEW_HEIGHT = 56;

/// @brief An index or a raised small capital is drawn at this share of the size, this share
///        of the ascent up or down
constexpr qreal INDEX_SCALE = 0.66;
constexpr qreal SUPERSCRIPT_RISE = 0.4;
constexpr qreal SUBSCRIPT_DROP = 0.2;

/// @brief The letter spacing a change from Normal starts with, in points, as in Word
constexpr double FIRST_SPACING = 1.0;

/// @brief The rows of the box of the letter spacing: Normal, Expanded, Condensed
constexpr int NORMAL_ROW = 0;
constexpr int EXPANDED_ROW = 1;
constexpr int CONDENSED_ROW = 2;

/// @brief The step of the field of the letter spacing, in points
constexpr double SPACING_STEP = 0.1;

/// @brief The row of the effects and of the preview in the tab of the font
constexpr int EFFECTS_ROW = 5;

/// @brief The lengths of the samples: at most this many characters of the selection
constexpr int SAMPLE_LENGTH = 40;

/// @brief How far apart two sizes may be and still be the same to a hundredth of a point
constexpr qreal SAME_SIZE = 0.005;

/// @brief Sizes the same to a hundredth of a point
bool sameSize(qreal a, qreal b)
{
    return std::abs(a - b) < SAME_SIZE;
}

/// @brief A number of points as the fields show it: "12", "10,5"
QString pointsText(qreal points)
{
    return QLocale().toString(points, 'g', 4);
}

/// @brief The state of a checkbox for a part of the selection: half checked when only a part
///        of it has the format
Qt::CheckState stateOf(std::optional<bool> checked)
{
    if (!checked) {
        return Qt::PartiallyChecked;
    }
    return *checked ? Qt::Checked : Qt::Unchecked;
}

/// @brief Whether the selection has @p value of a part of the format: none when it has several
template <typename T>
std::optional<bool> sameAs(const std::optional<T>& part, T value)
{
    if (!part) {
        return std::nullopt;
    }
    return *part == value;
}

/// @brief The rows a key moves by in a list of fonts, styles or sizes; 0: it does not move
int listStep(int key)
{
    switch (key) {
        case Qt::Key_Up:
            return -1;
        case Qt::Key_Down:
            return 1;
        case Qt::Key_PageUp:
            return -LIST_ROWS;
        case Qt::Key_PageDown:
            return LIST_ROWS;
        default:
            return 0;
    }
}

/// @brief The row of the letter spacing @p spacing in the box of the spacing
int spacingRow(double spacing)
{
    if (spacing > 0) {
        return EXPANDED_ROW;
    }
    return spacing < 0 ? CONDENSED_ROW : NORMAL_ROW;
}

/// @brief Calls a function with each new state of a checkbox (Qt 6.7 renamed the signal)
template <typename Function>
void onCheckStateChanged(QCheckBox* box, QObject* context, Function function)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    QObject::connect(box, &QCheckBox::checkStateChanged, context, function);
#else
    QObject::connect(box, &QCheckBox::stateChanged, context,
                     [function](int state) { function(static_cast<Qt::CheckState>(state)); });
#endif
}

}  // namespace

// =============================================================================
// FontPreview
// =============================================================================

FontPreview::FontPreview(QWidget* parent)
    : QFrame(parent)
{
    setFrameShape(QFrame::StyledPanel);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
    setMinimumHeight(PREVIEW_HEIGHT);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void FontPreview::showFormat(const CharacterFormat& format, const QString& sample)
{
    m_format = format;
    m_sample = sample;
    update();
}

QFont FontPreview::sampleFont() const
{
    QFont sampleFont = font();
    if (m_format.family && !m_format.family->isEmpty()) {
        sampleFont.setFamilies({*m_format.family});
    }
    const qreal size = std::min(m_format.size.value_or(sampleFont.pointSizeF()), PREVIEW_MAX_POINTS);
    const bool index = m_format.position && *m_format.position != QTextCharFormat::AlignNormal;
    sampleFont.setPointSizeF(index ? size * INDEX_SCALE : size);
    sampleFont.setBold(m_format.bold.value_or(false));
    sampleFont.setItalic(m_format.italic.value_or(false));
    sampleFont.setUnderline(m_format.underline.value_or(false));
    sampleFont.setStrikeOut(m_format.strikethrough.value_or(false));
    sampleFont.setCapitalization(m_format.capitals.value_or(QFont::MixedCase));
    // The spacing in points, as the editor's layout draws it
    if (m_format.letterSpacing && *m_format.letterSpacing != 0.0) {
        sampleFont.setLetterSpacing(QFont::AbsoluteSpacing,
                                    *m_format.letterSpacing * logicalDpiY() / editor::POINTS_PER_INCH);
    }
    return sampleFont;
}

QSize FontPreview::sizeHint() const
{
    return {PREVIEW_WIDTH, PREVIEW_HEIGHT};
}

void FontPreview::paintEvent(QPaintEvent* event)
{
    QFrame::paintEvent(event);
    QPainter painter(this);
    const QFont shownFont = sampleFont();
    painter.setFont(shownFont);
    const QFontMetricsF metrics(shownFont);
    const QRectF area = contentsRect().adjusted(FIELD_SPACING, 0, -FIELD_SPACING, 0);
    const QString text = metrics.elidedText(m_sample, Qt::ElideRight, area.width());
    const qreal width = metrics.horizontalAdvance(text);

    // The baseline in the middle; an index above or under it
    qreal baseline = area.center().y() + ((metrics.ascent() - metrics.descent()) / 2);
    if (m_format.position == QTextCharFormat::AlignSuperScript) {
        baseline -= metrics.ascent() * SUPERSCRIPT_RISE / INDEX_SCALE;
    } else if (m_format.position == QTextCharFormat::AlignSubScript) {
        baseline += metrics.ascent() * SUBSCRIPT_DROP / INDEX_SCALE;
    }
    const QPointF start(area.center().x() - (width / 2.0), baseline);

    if (m_format.highlight && m_format.highlight->isValid()) {
        painter.fillRect(QRectF(start.x(), baseline - metrics.ascent(), width, metrics.height()),
                         *m_format.highlight);
    }
    painter.setPen(m_format.color && m_format.color->isValid() ? *m_format.color
                                                                : palette().color(QPalette::Text));
    painter.drawText(start, text);
}

// =============================================================================
// FontDialog
// =============================================================================

const QList<qreal>& FontDialog::offeredSizes()
{
    static const QList<qreal> sizes = {8, 9, 10, 10.5, 11, 12, 13, 14, 16, 18, 20,
                                       22, 24, 26, 28, 36, 48, 72};
    return sizes;
}

FontDialog::FontDialog(const CharacterFormat& shown, const QString& sample, QWidget* parent)
    : KalahariDialog(parent)
    , m_shown(shown)
    , m_format(shown)
{
    setHeading(tr("Font"),
               tr("The look of the selected text; the paragraph style stays as it is."));
    setHeadingIcon(QStringLiteral("format.font"));
    setCompactHeading(true);
    setAcceptText(tr("OK"));

    // The start of the selection, on one line; without one a sentence
    QString text = sample.simplified();
    if (text.size() > SAMPLE_LENGTH) {
        text = text.left(SAMPLE_LENGTH).trimmed() + core::ELLIPSIS;
    }
    //: The preview of Format > Font when no text is selected. In Polish: Mgła zeszła nad rzekę
    m_sample = text.isEmpty() ? tr("The mist came down over the river") : text;

    m_tabs = new QTabWidget(this);
    m_tabs->addTab(createFontTab(), tr("&Font"));
    m_tabs->addTab(createAdvancedTab(), tr("Ad&vanced"));
    contentLayout()->addWidget(m_tabs, 1);

    updatePreviews();
    m_familyField->setFocus();
}

void FontDialog::showForStyle(const QString& styleName)
{
    //: The window Format > Font opened from the window of a paragraph style. In Polish:
    //: Czcionka stylu „%1”
    setHeading(tr("Font of the Style \"%1\"").arg(styleName),
               //: In Polish: Czcionka, jej styl i rozmiar oraz podkreślenie akapitów stylu.
               tr("The font, its style and size, and the underline of the paragraphs in the "
                  "style."));
    // A style sets no colors, other effects or letter spacing
    for (QWidget* part : {static_cast<QWidget*>(m_colorButton),
                          static_cast<QWidget*>(m_highlightButton),
                          static_cast<QWidget*>(m_strikethrough),
                          static_cast<QWidget*>(m_superscript), static_cast<QWidget*>(m_subscript),
                          static_cast<QWidget*>(m_smallCaps), static_cast<QWidget*>(m_allCaps)}) {
        part->hide();
    }
    const QList<QLabel*> labels = findChildren<QLabel*>();
    for (QLabel* label : labels) {
        if (label->buddy() == m_colorButton || label->buddy() == m_highlightButton) {
            label->hide();
        }
    }
    m_tabs->removeTab(m_tabs->indexOf(m_advancedPreview->parentWidget()));
    m_tabs->setTabBarAutoHide(true);
}

QWidget* FontDialog::createFontTab()
{
    auto* tab = new QWidget(m_tabs);
    auto* grid = new QGridLayout(tab);
    grid->setHorizontalSpacing(COLUMN_SPACING);
    grid->setVerticalSpacing(FIELD_SPACING);
    addFieldWithList(grid, tr("Fo&nt"), 0, m_familyField, m_familyList);
    addFieldWithList(grid, tr("St&yle"), 1, m_styleField, m_styleList);
    addFieldWithList(grid, tr("&Size"), 2, m_sizeField, m_sizeList);
    grid->setColumnStretch(0, 3);
    grid->setColumnStretch(1, 2);
    grid->setColumnStretch(2, 1);
    fillFamilies();
    fillStyles();
    fillSizes();

    // Each list shows a few rows; its width is the column's, not the width of its longest
    // item, so that a long name of a font does not widen the window
    for (QListWidget* list : {m_familyList, m_styleList, m_sizeList}) {
        list->setFixedHeight((list->sizeHintForRow(0) * LIST_ROWS) + (list->frameWidth() * 2));
        list->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }
    m_familyList->setMinimumWidth(FAMILY_LIST_WIDTH);
    m_styleList->setMinimumWidth(STYLE_LIST_WIDTH);
    m_sizeList->setMinimumWidth(SIZE_LIST_WIDTH);

    addColors(grid);
    addEffects(grid);
    return tab;
}

void FontDialog::addFieldWithList(QGridLayout* grid, const QString& label, int column,
                                  QLineEdit*& field, QListWidget*& list)
{
    // A field over its list: what is typed is found in the list, a row of the list goes in
    // the field
    QWidget* tab = grid->parentWidget();
    auto* title = new QLabel(label, tab);
    field = new QLineEdit(tab);
    list = new QListWidget(tab);
    title->setBuddy(field);
    list->setFocusPolicy(Qt::ClickFocus);
    grid->addWidget(title, 0, column);
    auto* box = new QVBoxLayout();
    box->setSpacing(0);
    box->addWidget(field);
    box->addWidget(list);
    grid->addLayout(box, 1, column);
    // The arrows in the field move in the list, as in Word
    field->installEventFilter(this);
    connect(field, &QLineEdit::textEdited, this,
            [this, list](const QString& typed) { findInList(list, typed); });
}

void FontDialog::fillFamilies()
{
    // The fonts of the system
    QStringList families = QFontDatabase::families();
    families.removeIf([](const QString& family) { return QFontDatabase::isPrivateFamily(family); });
    m_familyList->addItems(families);
    if (m_format.family) {
        m_familyField->setText(*m_format.family);
        findInList(m_familyList, *m_format.family);
    }
    connect(m_familyList, &QListWidget::currentTextChanged, this, [this](const QString& family) {
        if (m_updating || family.isEmpty()) {
            return;
        }
        m_familyField->setText(family);
        m_format.family = family;
        updatePreviews();
    });
    connect(m_familyField, &QLineEdit::textEdited, this, [this](const QString& typed) {
        m_format.family = typedFamily(typed);
        updatePreviews();
    });
}

std::optional<QString> FontDialog::typedFamily(const QString& typed) const
{
    QString family = typed.trimmed();
    const QList<QListWidgetItem*> same = m_familyList->findItems(family, Qt::MatchFixedString);
    if (!same.isEmpty()) {
        return same.first()->text();
    }
    if (family.isEmpty()) {
        return m_shown.family;
    }
    return family;
}

void FontDialog::fillStyles()
{
    // The styles: regular, italic, bold and both
    m_styleList->addItems({tr("Regular"), tr("Italic"), tr("Bold"), tr("Bold Italic")});
    if (m_format.bold && m_format.italic) {
        const int row = (*m_format.bold ? Bold : Regular) + (*m_format.italic ? 1 : 0);
        m_updating = true;
        m_styleList->setCurrentRow(row);
        m_updating = false;
        m_styleField->setText(m_styleList->item(row)->text());
    }
    connect(m_styleList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (!m_updating && row >= 0) {
            m_styleField->setText(m_styleList->item(row)->text());
        }
        chooseStyle(row);
    });
    connect(m_styleField, &QLineEdit::textEdited, this, [this](const QString& typed) {
        const QList<QListWidgetItem*> same =
            m_styleList->findItems(typed.trimmed(), Qt::MatchFixedString);
        if (!same.isEmpty()) {
            chooseStyle(m_styleList->row(same.first()));
        }
    });
}

void FontDialog::chooseStyle(int row)
{
    if (m_updating || row < 0) {
        return;
    }
    m_format.bold = row == Bold || row == BoldItalic;
    m_format.italic = row == Italic || row == BoldItalic;
    updatePreviews();
}

void FontDialog::fillSizes()
{
    // The sizes, or any other typed
    for (const qreal size : offeredSizes()) {
        m_sizeList->addItem(pointsText(size));
    }
    auto* sizeValidator = new QDoubleValidator(MIN_SIZE, MAX_SIZE, 1, m_sizeField);
    sizeValidator->setNotation(QDoubleValidator::StandardNotation);
    m_sizeField->setValidator(sizeValidator);
    if (m_format.size) {
        m_sizeField->setText(pointsText(*m_format.size));
        findInList(m_sizeList, pointsText(*m_format.size));
    }
    connect(m_sizeList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_updating || row < 0) {
            return;
        }
        m_format.size = offeredSizes().at(row);
        m_sizeField->setText(pointsText(*m_format.size));
        updatePreviews();
    });
    connect(m_sizeField, &QLineEdit::textEdited, this, [this](const QString& typed) {
        m_format.size = typedSize(typed);
        updatePreviews();
    });
}

std::optional<qreal> FontDialog::typedSize(const QString& typed) const
{
    bool ok = false;
    const double size = QLocale().toDouble(typed.trimmed(), &ok);
    if (ok && size >= MIN_SIZE && size <= MAX_SIZE) {
        return size;
    }
    return m_shown.size;
}

void FontDialog::addColors(QGridLayout* grid)
{
    // The colors, as the submenus of the Format menu give them
    QWidget* tab = grid->parentWidget();
    auto* colorLabel = new QLabel(tr("Font &color"), tab);
    auto* highlightLabel = new QLabel(tr("&Highlight color"), tab);
    m_colorButton = new QPushButton(tab);
    m_highlightButton = new QPushButton(tab);
    colorLabel->setBuddy(m_colorButton);
    highlightLabel->setBuddy(m_highlightButton);
    m_colorMenu = new ColorMenu(
        ColorMenu::Kind::Text, [this]() { return m_format.color.value_or(QColor()); }, this);
    m_highlightMenu = new ColorMenu(
        ColorMenu::Kind::Highlight, [this]() { return m_format.highlight.value_or(QColor()); },
        this);
    m_colorButton->setMenu(m_colorMenu);
    m_highlightButton->setMenu(m_highlightMenu);
    connect(m_colorMenu, &ColorMenu::colorChosen, this, [this](const QColor& color) {
        m_format.color = color;
        showColor(m_colorButton, m_format.color, false);
        updatePreviews();
    });
    connect(m_highlightMenu, &ColorMenu::colorChosen, this, [this](const QColor& color) {
        m_format.highlight = color;
        showColor(m_highlightButton, m_format.highlight, true);
        updatePreviews();
    });
    showColor(m_colorButton, m_format.color, false);
    showColor(m_highlightButton, m_format.highlight, true);
    grid->addWidget(colorLabel, 2, 0);
    grid->addWidget(highlightLabel, 2, 1, 1, 2);
    grid->addWidget(m_colorButton, 3, 0);
    auto* highlightRow = new QHBoxLayout();
    highlightRow->addWidget(m_highlightButton, 1);
    highlightRow->addStretch(1);
    grid->addLayout(highlightRow, 3, 1, 1, 2);
}

void FontDialog::addEffects(QGridLayout* grid)
{
    // The effects, in two columns, and the preview
    QWidget* tab = grid->parentWidget();
    auto* effectsLabel = new QLabel(tr("Effects"), tab);
    auto* previewLabel = new QLabel(tr("Preview"), tab);
    m_underline = createEffect(tr("&Underline"), m_format.underline);
    m_strikethrough = createEffect(tr("Stri&kethrough"), m_format.strikethrough);
    m_superscript = createEffect(tr("Su&perscript"),
                                 sameAs(m_format.position, QTextCharFormat::AlignSuperScript));
    m_subscript = createEffect(tr("Subscrip&t"),
                               sameAs(m_format.position, QTextCharFormat::AlignSubScript));
    m_smallCaps = createEffect(tr("S&mall caps"), sameAs(m_format.capitals, QFont::SmallCaps));
    m_allCaps = createEffect(tr("&All caps"), sameAs(m_format.capitals, QFont::AllUppercase));
    auto* effects = new QGridLayout();
    effects->setHorizontalSpacing(COLUMN_SPACING);
    effects->setVerticalSpacing(FIELD_SPACING);
    effects->addWidget(m_underline, 0, 0);
    effects->addWidget(m_strikethrough, 1, 0);
    effects->addWidget(m_superscript, 2, 0);
    effects->addWidget(m_subscript, 0, 1);
    effects->addWidget(m_smallCaps, 1, 1);
    effects->addWidget(m_allCaps, 2, 1);
    effects->setRowStretch(3, 1);
    m_preview = new FontPreview(tab);
    grid->addWidget(effectsLabel, 4, 0);
    grid->addWidget(previewLabel, 4, 1, 1, 2);
    grid->addLayout(effects, EFFECTS_ROW, 0);
    grid->addWidget(m_preview, EFFECTS_ROW, 1, 1, 2);
    connectEffects();
}

void FontDialog::connectEffects()
{
    onCheckStateChanged(m_underline, this, [this](Qt::CheckState state) {
        if (state != Qt::PartiallyChecked) {
            m_format.underline = state == Qt::Checked;
            updatePreviews();
        }
    });
    onCheckStateChanged(m_strikethrough, this, [this](Qt::CheckState state) {
        if (state != Qt::PartiallyChecked) {
            m_format.strikethrough = state == Qt::Checked;
            updatePreviews();
        }
    });
    // An index takes the other off, as a kind of capitals does
    connectExclusive(m_superscript, m_subscript);
    connectExclusive(m_subscript, m_superscript);
    connectExclusive(m_smallCaps, m_allCaps);
    connectExclusive(m_allCaps, m_smallCaps);
}

void FontDialog::connectExclusive(QCheckBox* box, QCheckBox* other)
{
    onCheckStateChanged(box, this, [this, other](Qt::CheckState state) {
        if (m_updating) {
            return;
        }
        if (state == Qt::Checked && other->checkState() != Qt::Unchecked) {
            m_updating = true;
            other->setTristate(false);
            other->setCheckState(Qt::Unchecked);
            m_updating = false;
        }
        readEffects();
    });
}

QWidget* FontDialog::createAdvancedTab()
{
    auto* tab = new QWidget(m_tabs);
    auto* column = new QVBoxLayout(tab);
    column->setSpacing(FIELD_SPACING);
    column->addWidget(createSpacingGroup(tab));
    column->addWidget(new QLabel(tr("Preview"), tab));
    m_advancedPreview = new FontPreview(tab);
    column->addWidget(m_advancedPreview);
    column->addStretch(1);

    // The spacing of the text: none, more or less; a selection with more than one: empty
    m_updating = true;
    if (m_format.letterSpacing) {
        const double spacing = *m_format.letterSpacing;
        m_spacingBox->setCurrentIndex(spacingRow(spacing));
        setSpacingRange(spacing < 0);
        m_spacingField->setValue(std::abs(spacing));
        m_spacingField->setEnabled(spacing != 0.0);
    } else {
        m_spacingBox->setCurrentIndex(-1);
        m_spacingField->setEnabled(false);
    }
    m_updating = false;
    connect(m_spacingBox, &QComboBox::currentIndexChanged, this, &FontDialog::chooseSpacing);
    connect(m_spacingField, &QDoubleSpinBox::valueChanged, this, [this]() {
        if (!m_updating) {
            readSpacing();
        }
    });
    return tab;
}

QGroupBox* FontDialog::createSpacingGroup(QWidget* tab)
{
    auto* group = new QGroupBox(tr("Character spacing"), tab);
    auto* rows = new QVBoxLayout(group);
    auto* row = new QHBoxLayout();
    row->setSpacing(FIELD_SPACING);
    m_spacingBox = new QComboBox(group);
    m_spacingBox->addItems({tr("Normal"), tr("Expanded"), tr("Condensed")});
    m_spacingBox->setAccessibleName(tr("Character spacing"));
    //: Format > Font, the letter spacing: Expanded "by" 1.5 pt. In Polish: o
    auto* byLabel = new QLabel(tr("&by"), group);
    m_spacingField = new QDoubleSpinBox(group);
    m_spacingField->setDecimals(1);
    m_spacingField->setSingleStep(SPACING_STEP);
    //: The unit of the letter spacing, points. In Polish: pt
    m_spacingField->setSuffix(tr(" pt"));
    byLabel->setBuddy(m_spacingField);
    row->addWidget(m_spacingBox, 1);
    row->addWidget(byLabel);
    row->addWidget(m_spacingField, 1);
    rows->addLayout(row);
    auto* note = new QLabel(
        tr("Expanded spacing moves the letters of the selected text apart, condensed spacing "
           "brings them closer together."),
        group);
    note->setWordWrap(true);
    note->setForegroundRole(QPalette::PlaceholderText);
    rows->addWidget(note);
    return group;
}

void FontDialog::setSpacingRange(bool condensed)
{
    m_spacingField->setRange(0.0, condensed ? -editor::MIN_LETTER_SPACING
                                            : editor::MAX_LETTER_SPACING);
}

void FontDialog::chooseSpacing(int index)
{
    if (m_updating) {
        return;
    }
    m_updating = true;
    m_spacingField->setEnabled(index > NORMAL_ROW);
    setSpacingRange(index == CONDENSED_ROW);
    if (index > NORMAL_ROW && m_spacingField->value() == 0.0) {
        m_spacingField->setValue(FIRST_SPACING);
    }
    if (index == NORMAL_ROW) {
        m_spacingField->setValue(0.0);
    }
    m_updating = false;
    readSpacing();
}

QCheckBox* FontDialog::createEffect(const QString& text, std::optional<bool> checked)
{
    auto* box = new QCheckBox(text, this);
    // Half checked while the selection has it in part; once clicked it is on or off
    box->setTristate(!checked.has_value());
    box->setCheckState(stateOf(checked));
    connect(box, &QCheckBox::clicked, box, [box]() { box->setTristate(false); });
    return box;
}

bool FontDialog::eventFilter(QObject* watched, QEvent* event)
{
    // Up and Down in a field move in its list, Page Up and Page Down by its page
    if (event->type() == QEvent::KeyPress &&
        moveInList(watched, *static_cast<QKeyEvent*>(event))) {
        return true;
    }
    return KalahariDialog::eventFilter(watched, event);
}

QListWidget* FontDialog::listOf(const QObject* field) const
{
    if (field == m_familyField) {
        return m_familyList;
    }
    if (field == m_styleField) {
        return m_styleList;
    }
    return field == m_sizeField ? m_sizeList : nullptr;
}

bool FontDialog::moveInList(QObject* field, const QKeyEvent& key) const
{
    QListWidget* list = listOf(field);
    const int step = listStep(key.key());
    if (list == nullptr || list->count() == 0 || key.modifiers() != Qt::NoModifier || step == 0) {
        return false;
    }
    const int last = list->count() - 1;
    if (list->currentRow() < 0) {
        list->setCurrentRow(step > 0 ? 0 : last);
    } else {
        list->setCurrentRow(std::clamp(list->currentRow() + step, 0, last));
    }
    if (auto* edit = qobject_cast<QLineEdit*>(field)) {
        edit->selectAll();
    }
    return true;
}

void FontDialog::findInList(QListWidget* list, const QString& text)
{
    const QString typed = text.trimmed();
    if (typed.isEmpty()) {
        return;
    }
    for (int row = 0; row < list->count(); ++row) {
        if (list->item(row)->text().startsWith(typed, Qt::CaseInsensitive)) {
            m_updating = true;
            list->setCurrentRow(row);
            list->scrollToItem(list->item(row), QAbstractItemView::PositionAtTop);
            m_updating = false;
            return;
        }
    }
}

void FontDialog::readEffects()
{
    const auto readPair = [](QCheckBox* first, QCheckBox* second, auto onFirst, auto onSecond,
                             auto off, auto& part) {
        if (first->checkState() == Qt::Checked) {
            part = onFirst;
        } else if (second->checkState() == Qt::Checked) {
            part = onSecond;
        } else if (first->checkState() == Qt::Unchecked &&
                   second->checkState() == Qt::Unchecked) {
            part = off;
        }
    };
    std::optional<QTextCharFormat::VerticalAlignment> position = m_shown.position;
    readPair(m_superscript, m_subscript, QTextCharFormat::AlignSuperScript,
             QTextCharFormat::AlignSubScript, QTextCharFormat::AlignNormal, position);
    m_format.position = position;
    std::optional<QFont::Capitalization> capitals = m_shown.capitals;
    readPair(m_smallCaps, m_allCaps, QFont::SmallCaps, QFont::AllUppercase, QFont::MixedCase,
             capitals);
    m_format.capitals = capitals;
    updatePreviews();
}

void FontDialog::readSpacing()
{
    switch (m_spacingBox->currentIndex()) {
        case NORMAL_ROW:
            m_format.letterSpacing = 0.0;
            break;
        case EXPANDED_ROW:
            m_format.letterSpacing = m_spacingField->value();
            break;
        case CONDENSED_ROW:
            m_format.letterSpacing = -m_spacingField->value();
            break;
        default:
            m_format.letterSpacing = m_shown.letterSpacing;
            break;
    }
    updatePreviews();
}

void FontDialog::showColor(QPushButton* button, const std::optional<QColor>& color, bool highlight)
{
    const int side = button->fontMetrics().height();
    const QColor border = palette().color(QPalette::Mid);
    if (!color) {
        // Not the same in all of the selection
        button->setIcon(swatchIcon(QColor(), border, side));
        button->setText(QString());
        return;
    }
    if (!color->isValid()) {
        button->setIcon(highlight ? core::ArtProvider::getInstance().getIcon(
                                        QStringLiteral("format.noColor"))
                                  : swatchIcon(palette().color(QPalette::Text), border, side));
        //: The color of a text: the editor's, which follows its paper
        button->setText(highlight ? tr("None") : tr("Automatic"));
        return;
    }
    button->setIcon(swatchIcon(*color, border, side));
    const QString name = paletteColorName(colorPalettes(), *color);
    button->setText(name.isEmpty() ? color->name().toUpper() : name);
}

void FontDialog::updatePreviews()
{
    m_preview->showFormat(m_format, m_sample);
    if (m_advancedPreview != nullptr) {
        m_advancedPreview->showFormat(m_format, m_sample);
    }
}

CharacterFormat FontDialog::changes() const
{
    CharacterFormat changes;
    const auto changed = [](const auto& now, const auto& before, auto& change) {
        if (now && now != before) {
            change = now;
        }
    };
    changed(m_format.family, m_shown.family, changes.family);
    if (m_format.size && (!m_shown.size || !sameSize(*m_format.size, *m_shown.size))) {
        changes.size = m_format.size;
    }
    changed(m_format.bold, m_shown.bold, changes.bold);
    changed(m_format.italic, m_shown.italic, changes.italic);
    changed(m_format.underline, m_shown.underline, changes.underline);
    changed(m_format.strikethrough, m_shown.strikethrough, changes.strikethrough);
    changed(m_format.position, m_shown.position, changes.position);
    changed(m_format.capitals, m_shown.capitals, changes.capitals);
    if (m_format.letterSpacing &&
        (!m_shown.letterSpacing || !sameSize(*m_format.letterSpacing, *m_shown.letterSpacing))) {
        changes.letterSpacing = m_format.letterSpacing;
    }
    changed(m_format.color, m_shown.color, changes.color);
    changed(m_format.highlight, m_shown.highlight, changes.highlight);
    return changes;
}

} // namespace kalahari::gui::dialogs
