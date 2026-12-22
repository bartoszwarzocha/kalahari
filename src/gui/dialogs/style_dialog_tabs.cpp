// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file style_dialog_tabs.cpp
/// @brief The window of a style on tabs: General, Font, Indents and Spacing, Breaks and
///        Spelling, with the preview beside them

#include "kalahari/editor/paragraph_format.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/render_context.h"
#include "kalahari/gui/dialogs/detail/style_dialog_internal.h"
#include "kalahari/gui/dialogs/font_dialog.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/dialogs/style_dialog.h"
#include "kalahari/gui/style_draft.h"
#include "kalahari/gui/widgets/length_spin_box.h"
#include "kalahari/gui/widgets/wrapping_label.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDoubleValidator>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>

namespace kalahari::gui::dialogs {

namespace {

using style_dialog::alignmentText;
using style_dialog::ALIGNMENTS;
using style_dialog::COLUMN_SPACING;
using style_dialog::FIELD_SPACING;
using style_dialog::LINE_MULTIPLES;
using style_dialog::lineSpacingRow;
using style_dialog::MAX_SIZE;
using style_dialog::MIN_SIZE;
using style_dialog::pointsOf;
using style_dialog::pointsText;
using style_dialog::SAME_NUMBER;
using style_dialog::sameNumber;
using style_dialog::systemFamilies;

/// The rows the lists of the tab Font show
constexpr int LIST_ROWS = 6;

/// The widths of the lists of the tab Font: of the fonts, of their styles and of the sizes
constexpr int FAMILY_LIST_WIDTH = 150;
constexpr int TYPEFACE_LIST_WIDTH = 110;
constexpr int SIZE_LIST_WIDTH = 56;

/// The size of the preview beside the tabs
constexpr int TABS_PREVIEW_WIDTH = 200;
constexpr int TABS_PREVIEW_HEIGHT = 240;

/// The steps of the space before and after, in points, and of a multiple line spacing
constexpr double SPACING_STEP = 6.0;
constexpr double LINE_MULTIPLE_STEP = 0.25;

/// What a choice starts with: Multiple, a first line or a hanging indent (1.27 cm, as in Word)
constexpr double FIRST_LINE_MULTIPLE = 1.15;
constexpr double FIRST_INDENT_POINTS = 1.27 * editor::POINTS_PER_CENTIMETRE;

/// A label in the color of hints, wrapped where it does not fit
WrappingLabel* hintLabel(QWidget* parent) {
    auto* label = new WrappingLabel(QString(), parent);
    label->setWordWrap(true);
    label->setForegroundRole(QPalette::PlaceholderText);
    return label;
}

/// A field of points: the space before and after
QDoubleSpinBox* pointsField(QWidget* parent) {
    auto* field = new QDoubleSpinBox(parent);
    field->setDecimals(1);
    field->setRange(0.0, editor::MAX_PARAGRAPH_SPACING);
    field->setSingleStep(SPACING_STEP);
    //: The unit of the spacing of paragraphs, points. In Polish: pt
    field->setSuffix(StyleDialog::tr(" pt"));
    return field;
}

/// The rows the key @p key moves in a list of the tab Font: Up and Down by one, Page Up and
/// Page Down by what it shows; none for another key
int listStep(int key) {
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

/// The row @p step rows from the current one of @p list, in the list; without a current row
/// its first row going down, its last one going up
int rowAfterStep(const QListWidget& list, int step) {
    if (list.currentRow() < 0) {
        return step > 0 ? 0 : list.count() - 1;
    }
    return std::clamp(list.currentRow() + step, 0, list.count() - 1);
}

/// The row of the list of special indents for the first line's indent @p firstLine
int specialRowOf(double firstLine) {
    if (firstLine > SAME_NUMBER) {
        return StyleDialog::FirstLine;
    }
    if (firstLine < -SAME_NUMBER) {
        return StyleDialog::Hanging;
    }
    return StyleDialog::NoSpecial;
}

}  // namespace

// -----------------------------------------------------------------------------
// The tabs
// -----------------------------------------------------------------------------

QWidget* StyleDialog::createTabsPage() {
    auto* page = new QWidget(this);
    auto* columns = new QHBoxLayout(page);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(COLUMN_SPACING);

    m_tabs = new QTabWidget(page);
    //: A tab of the window of a style. In Polish: &Ogólne
    m_tabs->addTab(createGeneralTab(), tr("&General"));
    //: In Polish: &Czcionka
    m_tabs->addTab(createFontTab(), tr("&Font"));
    //: In Polish: &Wcięcia i odstępy
    m_tabs->addTab(createIndentsTab(), tr("&Indents and Spacing"));
    //: In Polish: Po&działy i pisownia
    m_tabs->addTab(createBreaksTab(), tr("&Breaks and Spelling"));
    columns->addWidget(m_tabs, 1);

    // The preview beside every tab
    auto* previewColumn = new QVBoxLayout();
    previewColumn->setSpacing(FIELD_SPACING);
    //: In Polish: Podgląd
    previewColumn->addWidget(new QLabel(tr("Preview"), page));
    m_parts[0].preview = new StylePreview(page);
    m_parts[0].preview->setMinimumSize(TABS_PREVIEW_WIDTH, TABS_PREVIEW_HEIGHT);
    m_parts[0].preview->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    previewColumn->addWidget(m_parts[0].preview, 1);
    columns->addLayout(previewColumn);
    return page;
}

QWidget* StyleDialog::createGeneralTab() {
    Common& parts = m_parts[0];
    auto* tab = new QWidget();
    auto* box = new QVBoxLayout(tab);
    box->setSpacing(FIELD_SPACING);
    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(FIELD_SPACING * 2);
    grid->setVerticalSpacing(FIELD_SPACING);
    createNameFields(parts, tab, grid, false);
    box->addLayout(grid);

    // What the style is, in one sentence, with Reset
    //: In Polish: Styl zawiera
    auto* has = new QGroupBox(tr("The Style Has"), tab);
    auto* hasBox = new QVBoxLayout(has);
    hasBox->setSpacing(FIELD_SPACING);
    hasBox->addWidget(createSummary(parts, has));
    auto* resetRow = new QHBoxLayout();
    resetRow->addWidget(parts.reset);
    resetRow->addStretch(1);
    hasBox->addLayout(resetRow);
    box->addWidget(has);

    m_ownHint = hintLabel(tab);
    box->addWidget(m_ownHint);
    box->addStretch(1);
    return tab;
}

QWidget* StyleDialog::createFontTab() {
    auto* tab = new QWidget();
    auto* box = new QVBoxLayout(tab);
    box->setSpacing(FIELD_SPACING);
    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(FIELD_SPACING * 2);
    grid->setVerticalSpacing(FIELD_SPACING);

    //: In Polish: Czcio&nka
    markOwn(addListField(tab, grid, tr("Fo&nt"), 0, m_familyField, m_familyList),
            {QStringLiteral("fontFamily")});
    //: The style of the letters: regular, italic, bold. In Polish: St&yl
    markOwn(addListField(tab, grid, tr("St&yle"), 1, m_typefaceField, m_typefaceList),
            {QStringLiteral("bold"), QStringLiteral("italic")});
    //: In Polish: &Rozmiar
    markOwn(addListField(tab, grid, tr("&Size"), 2, m_sizeField, m_sizeList),
            {QStringLiteral("fontSize")});
    grid->setColumnStretch(0, 3);
    grid->setColumnStretch(1, 2);
    grid->setColumnStretch(2, 1);

    m_familyList->addItems(systemFamilies());
    //: The styles of the letters, as in Format > Font. In Polish: Normalny, Kursywa,
    //: Pogrubiony, Pogrubiona kursywa
    m_typefaceList->addItems({tr("Regular"), tr("Italic"), tr("Bold"), tr("Bold Italic")});
    for (const qreal size : FontDialog::offeredSizes()) {
        m_sizeList->addItem(pointsText(size));
    }
    auto* sizeValidator = new QDoubleValidator(MIN_SIZE, MAX_SIZE, 1, m_sizeField);
    sizeValidator->setNotation(QDoubleValidator::StandardNotation);
    m_sizeField->setValidator(sizeValidator);
    for (QListWidget* list : {m_familyList, m_typefaceList, m_sizeList}) {
        list->setFixedHeight((list->sizeHintForRow(0) * LIST_ROWS) + (list->frameWidth() * 2));
        list->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }
    m_familyList->setMinimumWidth(FAMILY_LIST_WIDTH);
    m_typefaceList->setMinimumWidth(TYPEFACE_LIST_WIDTH);
    m_sizeList->setMinimumWidth(SIZE_LIST_WIDTH);
    box->addLayout(grid);

    //: In Polish: Po&dkreślenie
    m_underline = new QCheckBox(tr("Un&derline"), tab);
    markOwn(m_underline, {QStringLiteral("underline")});
    box->addWidget(m_underline);

    m_screenNote = hintLabel(tab);
    //: The note about Normal on the tab Font of its window. In Polish: Na ekranie tekst w
    //: stylu „%1” ma czcionkę i rozmiar ustawione w Ustawieniach (Edytor › Ogólne); pozostałe
    //: style zachowują wobec niego te same proporcje.
    m_screenNote->setText(tr("On the screen the text in the style \"%1\" has the font and size "
                             "set in Settings (Editor > General); the other styles keep the same "
                             "proportions to it.")
                              .arg(m_draft.name()));
    m_screenNote->setVisible(m_draft.kind() == StyleDraft::Kind::Normal);
    box->addWidget(m_screenNote);
    box->addStretch(1);
    connectFontFields();
    return tab;
}

QLabel* StyleDialog::addListField(QWidget* tab, QGridLayout* grid, const QString& text,
                                  int column, QLineEdit*& field, QListWidget*& list) {
    // A field over its list, as in Format > Font
    auto* label = new QLabel(text, tab);
    field = new QLineEdit(tab);
    list = new QListWidget(tab);
    label->setBuddy(field);
    list->setFocusPolicy(Qt::ClickFocus);
    auto* stack = new QVBoxLayout();
    stack->setSpacing(0);
    stack->addWidget(field);
    stack->addWidget(list);
    grid->addWidget(label, 0, column);
    grid->addLayout(stack, 1, column);
    field->installEventFilter(this);
    connect(field, &QLineEdit::textEdited, this,
            [this, list](const QString& typed) { findInList(list, typed); });
    return label;
}

void StyleDialog::connectFontFields() {
    // A row of a list, or what is typed in its field
    connect(m_familyList, &QListWidget::currentTextChanged, this, [this](const QString& family) {
        if (!m_updating && !family.isEmpty()) {
            setValue(QStringLiteral("fontFamily"), family);
        }
    });
    connect(m_familyField, &QLineEdit::textEdited, this, &StyleDialog::typeFamily);
    connect(m_typefaceList, &QListWidget::currentRowChanged, this, &StyleDialog::chooseTypeface);
    connect(m_typefaceField, &QLineEdit::textEdited, this, [this](const QString& typed) {
        const QList<QListWidgetItem*> same =
            m_typefaceList->findItems(typed.trimmed(), Qt::MatchFixedString);
        if (!same.isEmpty()) {
            chooseTypeface(m_typefaceList->row(same.first()));
        }
    });
    connect(m_sizeList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (!m_updating && row >= 0) {
            setValue(QStringLiteral("fontSize"), FontDialog::offeredSizes().at(row));
        }
    });
    connect(m_sizeField, &QLineEdit::textEdited, this, [this](const QString& typed) {
        if (const std::optional<double> size = pointsOf(typed)) {
            setValue(QStringLiteral("fontSize"), *size);
        }
    });
    connect(m_underline, &QCheckBox::toggled, this,
            [this](bool on) { setValue(QStringLiteral("underline"), on); });
}

void StyleDialog::typeFamily(const QString& typed) {
    const QString family = typed.trimmed();
    const QList<QListWidgetItem*> same = m_familyList->findItems(family, Qt::MatchFixedString);
    if (!family.isEmpty()) {
        setValue(QStringLiteral("fontFamily"), same.isEmpty() ? family : same.first()->text());
    }
}

void StyleDialog::chooseTypeface(int row) {
    if (!m_updating && row >= 0) {
        setValues({{QStringLiteral("bold"), row >= 2}, {QStringLiteral("italic"), row % 2 == 1}});
    }
}

QWidget* StyleDialog::createIndentsTab() {
    auto* tab = new QWidget();
    auto* fields = new QVBoxLayout(tab);
    fields->setSpacing(FIELD_SPACING);

    auto* alignmentRow = new QHBoxLayout();
    //: In Polish: Wyrówna&nie
    auto* alignmentLabel = new QLabel(tr("Align&ment"), tab);
    m_alignmentBox = new QComboBox(tab);
    for (size_t i = 0; i < ALIGNMENTS.size(); ++i) {
        m_alignmentBox->addItem(alignmentText(i), QString::fromLatin1(ALIGNMENTS.at(i).name));
    }
    alignmentLabel->setBuddy(m_alignmentBox);
    markOwn(alignmentLabel, {QStringLiteral("alignment")});
    alignmentRow->addWidget(alignmentLabel);
    alignmentRow->addWidget(m_alignmentBox);
    alignmentRow->addStretch(1);
    fields->addLayout(alignmentRow);
    connect(m_alignmentBox, &QComboBox::activated, this, [this](int row) {
        setValue(QStringLiteral("alignment"), m_alignmentBox->itemData(row));
    });

    fields->addWidget(createIndentGroup(tab));
    fields->addWidget(createSpacingGroup(tab));
    fields->addStretch(1);
    return tab;
}

QGroupBox* StyleDialog::createIndentGroup(QWidget* tab) {
    // The indents, as in Format > Paragraph
    //: In Polish: Wcięcia
    auto* indents = new QGroupBox(tr("Indentation"), tab);
    auto* indentGrid = new QGridLayout(indents);
    indentGrid->setHorizontalSpacing(FIELD_SPACING * 2);
    indentGrid->setVerticalSpacing(FIELD_SPACING);
    m_left = new LengthSpinBox(LengthUnit::Points, -editor::MAX_PARAGRAPH_INDENT,
                               editor::MAX_PARAGRAPH_INDENT, indents);
    m_right = new LengthSpinBox(LengthUnit::Points, -editor::MAX_PARAGRAPH_INDENT,
                                editor::MAX_PARAGRAPH_INDENT, indents);
    m_specialBox = new QComboBox(indents);
    //: The special indent: none, first line, hanging. In Polish: (brak), Pierwszy wiersz,
    //: Wysunięcie
    m_specialBox->addItems({tr("(none)"), tr("First line"), tr("Hanging")});
    m_special = new LengthSpinBox(LengthUnit::Points, 0.0, editor::MAX_PARAGRAPH_INDENT, indents);
    //: In Polish: &Lewe
    auto* leftLabel = new QLabel(tr("&Left"), indents);
    //: In Polish: P&rawe
    auto* rightLabel = new QLabel(tr("&Right"), indents);
    //: In Polish: &Specjalne
    auto* specialLabel = new QLabel(tr("S&pecial"), indents);
    //: A special indent "by" 1.27 cm. In Polish: &o
    auto* byLabel = new QLabel(tr("B&y"), indents);
    leftLabel->setBuddy(m_left);
    rightLabel->setBuddy(m_right);
    specialLabel->setBuddy(m_specialBox);
    byLabel->setBuddy(m_special);
    markOwn(leftLabel, {QStringLiteral("leftMargin")});
    markOwn(rightLabel, {QStringLiteral("rightMargin")});
    markOwn(specialLabel, {QStringLiteral("firstLineIndent")});
    markOwn(byLabel, {QStringLiteral("firstLineIndent")});
    indentGrid->addWidget(leftLabel, 0, 0);
    indentGrid->addWidget(m_left, 0, 1);
    indentGrid->addWidget(specialLabel, 0, 2);
    indentGrid->addWidget(m_specialBox, 0, 3);
    indentGrid->addWidget(rightLabel, 1, 0);
    indentGrid->addWidget(m_right, 1, 1);
    indentGrid->addWidget(byLabel, 1, 2);
    indentGrid->addWidget(m_special, 1, 3);

    connect(m_left, &QDoubleSpinBox::valueChanged, this, [this]() {
        if (!m_updating) {
            setValue(QStringLiteral("leftMargin"), m_left->storedValue());
        }
    });
    connect(m_right, &QDoubleSpinBox::valueChanged, this, [this]() {
        if (!m_updating) {
            setValue(QStringLiteral("rightMargin"), m_right->storedValue());
        }
    });
    connect(m_specialBox, &QComboBox::activated, this, &StyleDialog::chooseSpecialIndent);
    connect(m_special, &QDoubleSpinBox::valueChanged, this, [this]() {
        if (!m_updating && m_specialBox->currentIndex() != NoSpecial) {
            const double by = m_special->storedValue();
            setValue(QStringLiteral("firstLineIndent"),
                     m_specialBox->currentIndex() == Hanging ? -by : by);
        }
    });
    return indents;
}

void StyleDialog::chooseSpecialIndent(int row) {
    const double by =
        m_special->storedValue() > SAME_NUMBER ? m_special->storedValue() : FIRST_INDENT_POINTS;
    double indent = 0.0;
    if (row == FirstLine) {
        indent = by;
    } else if (row == Hanging) {
        indent = -by;
    }
    setValue(QStringLiteral("firstLineIndent"), indent);
}

QGroupBox* StyleDialog::createSpacingGroup(QWidget* tab) {
    // The space before and after, and the line spacing in lines
    //: In Polish: Odstępy
    auto* spacing = new QGroupBox(tr("Spacing"), tab);
    auto* spacingGrid = new QGridLayout(spacing);
    spacingGrid->setHorizontalSpacing(FIELD_SPACING * 2);
    spacingGrid->setVerticalSpacing(FIELD_SPACING);
    m_before = pointsField(spacing);
    m_after = pointsField(spacing);
    m_lineSpacingBox = new QComboBox(spacing);
    //: The line spacings of a style. In Polish: Pojedyncza, 1,5 wiersza, Podwójna,
    //: Wielokrotna
    m_lineSpacingBox->addItems({tr("Single"), tr("1.5 lines"), tr("Double"), tr("Multiple")});
    m_lineSpacing = new QDoubleSpinBox(spacing);
    m_lineSpacing->setDecimals(2);
    m_lineSpacing->setRange(editor::MIN_LINE_SPACING_MULTIPLE, editor::MAX_LINE_SPACING_MULTIPLE);
    m_lineSpacing->setSingleStep(LINE_MULTIPLE_STEP);
    //: In Polish: Prz&ed
    auto* beforeLabel = new QLabel(tr("Befor&e"), spacing);
    //: In Polish: P&o
    auto* afterLabel = new QLabel(tr("&After"), spacing);
    //: In Polish: &Interlinia
    auto* lineLabel = new QLabel(tr("Li&ne spacing"), spacing);
    //: Line spacing Multiple "at" 1.15. In Polish: &co
    auto* atLabel = new QLabel(tr("A&t"), spacing);
    beforeLabel->setBuddy(m_before);
    afterLabel->setBuddy(m_after);
    lineLabel->setBuddy(m_lineSpacingBox);
    atLabel->setBuddy(m_lineSpacing);
    markOwn(beforeLabel, {QStringLiteral("spaceBefore")});
    markOwn(afterLabel, {QStringLiteral("spaceAfter")});
    markOwn(lineLabel, {QStringLiteral("lineHeight")});
    markOwn(atLabel, {QStringLiteral("lineHeight")});
    spacingGrid->addWidget(beforeLabel, 0, 0);
    spacingGrid->addWidget(m_before, 0, 1);
    spacingGrid->addWidget(lineLabel, 0, 2);
    spacingGrid->addWidget(m_lineSpacingBox, 0, 3);
    spacingGrid->addWidget(afterLabel, 1, 0);
    spacingGrid->addWidget(m_after, 1, 1);
    spacingGrid->addWidget(atLabel, 1, 2);
    spacingGrid->addWidget(m_lineSpacing, 1, 3);

    connect(m_before, &QDoubleSpinBox::valueChanged, this, [this](double points) {
        if (!m_updating) {
            setValue(QStringLiteral("spaceBefore"), points);
        }
    });
    connect(m_after, &QDoubleSpinBox::valueChanged, this, [this](double points) {
        if (!m_updating) {
            setValue(QStringLiteral("spaceAfter"), points);
        }
    });
    connect(m_lineSpacingBox, &QComboBox::activated, this, &StyleDialog::chooseLineSpacing);
    connect(m_lineSpacing, &QDoubleSpinBox::valueChanged, this, [this](double multiple) {
        if (!m_updating && m_lineSpacingBox->currentIndex() == Multiple) {
            setValue(QStringLiteral("lineHeight"), multiple);
        }
    });
    return spacing;
}

void StyleDialog::chooseLineSpacing(int row) {
    const double now = value(QStringLiteral("lineHeight")).toDouble();
    double multiple = FIRST_LINE_MULTIPLE;
    if (row != Multiple) {
        multiple = LINE_MULTIPLES.at(static_cast<size_t>(std::clamp(row, 0, 2)));
    } else if (lineSpacingRow(now) == Multiple) {
        multiple = now;
    }
    setValue(QStringLiteral("lineHeight"), multiple);
}

QWidget* StyleDialog::createBreaksTab() {
    auto* tab = new QWidget();
    auto* fields = new QVBoxLayout(tab);
    fields->setSpacing(FIELD_SPACING);

    //: In Polish: Podział na strony
    auto* pagination = new QGroupBox(tr("Pagination"), tab);
    auto* boxes = new QVBoxLayout(pagination);
    boxes->setSpacing(FIELD_SPACING);
    //: In Polish: Kontrola &bękartów i wdów
    m_widowControl = new QCheckBox(tr("&Widow/Orphan control"), pagination);
    //: In Polish: Ra&zem z następnym
    m_keepWithNext = new QCheckBox(tr("Keep with ne&xt"), pagination);
    //: In Polish: Zachowaj wiersze &razem
    m_keepTogether = new QCheckBox(tr("&Keep lines together"), pagination);
    //: In Polish: Podział strony prz&ed
    m_pageBreakBefore = new QCheckBox(tr("Page break bef&ore"), pagination);
    const std::array<std::pair<QCheckBox*, const char*>, 4> flags = {
        {{m_widowControl, "widowControl"},
         {m_keepWithNext, "keepWithNext"},
         {m_keepTogether, "keepTogether"},
         {m_pageBreakBefore, "pageBreakBefore"}}};
    for (const auto& [box, name] : flags) {
        boxes->addWidget(box);
        markOwn(box, {QString::fromLatin1(name)});
        connect(box, &QCheckBox::toggled, this,
                [this, property = QString::fromLatin1(name)](bool on) { setValue(property, on); });
    }
    fields->addWidget(pagination);

    //: In Polish: Pisownia
    auto* spelling = new QGroupBox(tr("Spelling"), tab);
    auto* spellingBox = new QVBoxLayout(spelling);
    spellingBox->setSpacing(FIELD_SPACING);
    //: In Polish: S&prawdzaj pisownię
    m_parts[0].spellCheck = new QCheckBox(tr("Check s&pelling"), spelling);
    markOwn(m_parts[0].spellCheck, {QStringLiteral("spellCheck")});
    spellingBox->addWidget(m_parts[0].spellCheck);
    WrappingLabel* note = hintLabel(spelling);
    //: In Polish: Bez sprawdzania są np. akapity kodu.
    note->setText(tr("The paragraphs of code, for example, are not checked."));
    spellingBox->addWidget(note);
    fields->addWidget(spelling);
    fields->addStretch(1);
    return tab;
}

// -----------------------------------------------------------------------------
// The fields over the lists
// -----------------------------------------------------------------------------

void StyleDialog::findInList(QListWidget* list, const QString& text) {
    const QString typed = text.trimmed();
    if (typed.isEmpty()) {
        return;
    }
    for (int row = 0; row < list->count(); ++row) {
        if (list->item(row)->text().startsWith(typed, Qt::CaseInsensitive)) {
            const bool updating = m_updating;
            m_updating = true;
            list->setCurrentRow(row);
            list->scrollToItem(list->item(row), QAbstractItemView::PositionAtTop);
            m_updating = updating;
            return;
        }
    }
}

bool StyleDialog::eventFilter(QObject* watched, QEvent* event) {
    // Up and Down in a field move in its list, Page Up and Page Down by its page
    if (event->type() == QEvent::KeyPress &&
        moveInList(watched, *static_cast<QKeyEvent*>(event))) {
        return true;
    }
    return KalahariDialog::eventFilter(watched, event);
}

QListWidget* StyleDialog::listOfField(const QObject* field) const {
    if (field == m_familyField) {
        return m_familyList;
    }
    if (field == m_typefaceField) {
        return m_typefaceList;
    }
    if (field == m_sizeField) {
        return m_sizeList;
    }
    return nullptr;
}

bool StyleDialog::moveInList(QObject* field, const QKeyEvent& key) {
    QListWidget* list = listOfField(field);
    const int step = listStep(key.key());
    if (list == nullptr || list->count() <= 0 || key.modifiers() != Qt::NoModifier ||
        step == 0) {
        return false;
    }
    list->setCurrentRow(rowAfterStep(*list, step));
    if (auto* edit = qobject_cast<QLineEdit*>(field)) {
        edit->selectAll();
    }
    return true;
}

// -----------------------------------------------------------------------------
// Showing the draft
// -----------------------------------------------------------------------------

void StyleDialog::refreshTabs() {
    refreshFontTab();
    refreshIndentsTab();

    // The breaks
    m_widowControl->setChecked(value(QStringLiteral("widowControl")).toBool());
    m_keepWithNext->setChecked(value(QStringLiteral("keepWithNext")).toBool());
    m_keepTogether->setChecked(value(QStringLiteral("keepTogether")).toBool());
    m_pageBreakBefore->setChecked(value(QStringLiteral("pageBreakBefore")).toBool());

    showOwnHint();
}

void StyleDialog::refreshFontTab() {
    // The font: its field and list
    const QString family = value(QStringLiteral("fontFamily")).toString();
    if (m_familyField->text().trimmed() != family) {
        m_familyField->setText(family);
    }
    const QList<QListWidgetItem*> familyItems =
        m_familyList->findItems(family, Qt::MatchFixedString);
    if (!familyItems.isEmpty() && m_familyList->currentItem() != familyItems.first()) {
        m_familyList->setCurrentItem(familyItems.first());
        m_familyList->scrollToItem(familyItems.first(), QAbstractItemView::PositionAtTop);
    }
    const int typeface = (value(QStringLiteral("bold")).toBool() ? 2 : 0) +
                         (value(QStringLiteral("italic")).toBool() ? 1 : 0);
    if (m_typefaceList->currentRow() != typeface) {
        m_typefaceList->setCurrentRow(typeface);
    }
    if (m_typefaceField->text() != m_typefaceList->item(typeface)->text() &&
        !m_typefaceField->hasFocus()) {
        m_typefaceField->setText(m_typefaceList->item(typeface)->text());
    }
    refreshSizeFields();
    m_underline->setChecked(value(QStringLiteral("underline")).toBool());
}

void StyleDialog::refreshSizeFields() {
    const double size = value(QStringLiteral("fontSize")).toDouble();
    const std::optional<double> typed = pointsOf(m_sizeField->text());
    if (!typed || !sameNumber(*typed, size)) {
        m_sizeField->setText(pointsText(size));
    }
    const QList<qreal>& sizes = FontDialog::offeredSizes();
    const auto offered =
        std::ranges::find_if(sizes, [size](qreal each) { return sameNumber(each, size); });
    const int sizeRow = offered != sizes.cend() ? static_cast<int>(offered - sizes.cbegin()) : -1;
    if (m_sizeList->currentRow() != sizeRow) {
        m_sizeList->setCurrentRow(sizeRow);
    }
}

void StyleDialog::refreshIndentsTab() {
    // The indents and the spacing
    const int alignment = m_alignmentBox->findData(value(QStringLiteral("alignment")).toString());
    m_alignmentBox->setCurrentIndex(std::max(alignment, 0));
    const auto showLength = [](LengthSpinBox* field, double points) {
        if (!sameNumber(field->storedValue(), points)) {
            field->setStoredValue(points);
        }
    };
    showLength(m_left, value(QStringLiteral("leftMargin")).toDouble());
    showLength(m_right, value(QStringLiteral("rightMargin")).toDouble());
    const double firstLine = value(QStringLiteral("firstLineIndent")).toDouble();
    const int special = specialRowOf(firstLine);
    m_specialBox->setCurrentIndex(special);
    showLength(m_special, std::abs(firstLine));
    m_special->setEnabled(special != NoSpecial);
    const auto showPoints = [](QDoubleSpinBox* field, double points) {
        if (!sameNumber(field->value(), points)) {
            field->setValue(points);
        }
    };
    showPoints(m_before, value(QStringLiteral("spaceBefore")).toDouble());
    showPoints(m_after, value(QStringLiteral("spaceAfter")).toDouble());
    const double multiple = value(QStringLiteral("lineHeight")).toDouble();
    m_lineSpacingBox->setCurrentIndex(lineSpacingRow(multiple));
    showPoints(m_lineSpacing, multiple);
    m_lineSpacing->setEnabled(lineSpacingRow(multiple) == Multiple);
}

void StyleDialog::showOwnHint() {
    // What a bold label means
    if (m_draft.kind() == StyleDraft::Kind::Normal) {
        //: In Polish: Styl podstawowy ustawia wszystko sam: na kartach nic nie pochodzi z
        //: innego stylu.
        m_ownHint->setText(tr("The base style sets everything itself: nothing on the tabs comes "
                              "from another style."));
    } else if (m_draft.baseStyle().isEmpty()) {
        //: In Polish: Na kartach pogrubiona etykieta oznacza własne ustawienie stylu; pozostałe
        //: pola pokazują ustawienia programu.
        m_ownHint->setText(tr("On the tabs a bold label marks a setting of the style's own; the "
                              "other fields show the program's settings."));
    } else {
        const editor::ParagraphStyle* base = m_draft.styles().find(m_draft.baseStyle());
        //: In Polish: Na kartach pogrubiona etykieta oznacza własne ustawienie stylu; pozostałe
        //: pola pokazują wartości stylu „%1”. Wpisanie wartości stylu bazowego usuwa własne
        //: ustawienie.
        m_ownHint->setText(tr("On the tabs a bold label marks a setting of the style's own; the "
                              "other fields show the values of the style \"%1\". A value of the "
                              "base style typed in a field is no longer the style's own.")
                               .arg(base != nullptr ? base->name : m_draft.baseStyle()));
    }
}

}  // namespace kalahari::gui::dialogs
