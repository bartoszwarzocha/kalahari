// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file style_dialog.cpp
/// @brief New Style... and Modify Style...: the window, its two variants, the tabs, the short
/// variant and the draft it shows

#include "kalahari/gui/dialogs/style_dialog.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/character_format.h"
#include "kalahari/editor/paragraph_format.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/gui/dialogs/detail/style_dialog_internal.h"
#include "kalahari/gui/dialogs/font_dialog.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/dialogs/paragraph_dialog.h"
#include "kalahari/gui/style_draft.h"
#include "kalahari/gui/widgets/wrapping_label.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDoubleValidator>
#include <QFontDatabase>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QShortcut>
#include <QStackedWidget>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>

namespace kalahari::gui::dialogs {

namespace style_dialog {

QString alignmentText(size_t index) {
    switch (index) {
        case 0:
            return StyleDialog::tr("Align Left");
        case 1:
            return StyleDialog::tr("Align Center");
        case 2:
            return StyleDialog::tr("Align Right");
        default:
            return StyleDialog::tr("Justify");
    }
}

bool sameNumber(double a, double b) {
    return std::abs(a - b) < SAME_NUMBER;
}

QString pointsText(double points) {
    return QLocale().toString(points, 'g', 4);
}

std::optional<double> pointsOf(const QString& text) {
    bool ok = false;
    const double points = QLocale().toDouble(text.trimmed(), &ok);
    return ok && points >= MIN_SIZE && points <= MAX_SIZE ? std::optional<double>(points)
                                                          : std::nullopt;
}

int lineSpacingRow(double multiple) {
    for (size_t row = 0; row < LINE_MULTIPLES.size(); ++row) {
        if (sameNumber(multiple, LINE_MULTIPLES.at(row))) {
            return static_cast<int>(row);
        }
    }
    return StyleDialog::Multiple;
}

QStringList systemFamilies() {
    QStringList families = QFontDatabase::families();
    families.erase(std::remove_if(families.begin(), families.end(),
                                  [](const QString& family) {
                                      return QFontDatabase::isPrivateFamily(family);
                                  }),
                   families.end());
    return families;
}

}  // namespace style_dialog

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
using style_dialog::sameNumber;
using style_dialog::systemFamilies;

/// The font and its size in the short window
constexpr int SHORT_FONT_WIDTH = 172;
constexpr int SHORT_SIZE_WIDTH = 64;

/// The setting of the way the window shows a style, and its values
constexpr const char* VARIANT_SETTING = "ui.styleWindow";
constexpr const char* TABS_VALUE = "tabs";
constexpr const char* SHORT_VALUE = "short";

QString normalId() {
    return QString::fromLatin1(editor::NORMAL_STYLE_ID);
}

}  // namespace

// =============================================================================
// StyleDialog
// =============================================================================

StyleDialog::StyleDialog(const StyleDraft& draft, const QString& typeName, bool offerApply,
                         QWidget* parent)
    : KalahariDialog(parent)
    , m_draft(draft)
    , m_typeName(typeName)
    , m_offerApply(offerApply && draft.kind() == StyleDraft::Kind::New)
    , m_variant(savedVariant()) {
    const bool isNew = m_draft.kind() == StyleDraft::Kind::New;
    //: In Polish: Styl akapitów tej książki. Czego nie ustawia sam, bierze ze stylu bazowego.
    QString description = tr("A paragraph style of this book. What it does not set itself, it "
                             "takes from its base style.");
    if (m_draft.kind() == StyleDraft::Kind::Type) {
        //: In Polish: Styl typu „%1”. Zmiany obowiązują tylko w tej książce; „Przywróć styl
        //: typu” je cofa.
        description = tr("A style of the type \"%1\". The changes are only for this book; Reset "
                         "to the Type's Style undoes them.")
                          .arg(m_typeName);
    } else if (m_draft.kind() == StyleDraft::Kind::Normal) {
        //: In Polish: Podstawowy styl książki: pozostałe style biorą z niego to, czego nie
        //: ustawiają same.
        description = tr("The base style of the book: the other styles take from it what they "
                         "do not set themselves.");
    }
    //: The window of a new paragraph style. In Polish: Nowy styl
    setHeading(isNew ? tr("New Style")
                     //: In Polish: Zmień styl „%1”
                     : tr("Modify the Style \"%1\"").arg(m_draft.name()),
               description);
    setHeadingIcon(isNew ? QStringLiteral("format.style.new")
                         : QStringLiteral("format.style.modify"));
    setCompactHeading(true);
    setAcceptText(tr("OK"));

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(createTabsPage());
    m_stack->addWidget(createShortPage());
    contentLayout()->addWidget(m_stack, 1);

    // Under the window: the other way of showing it, and whether the new style goes to the
    // paragraph at the cursor
    m_variantButton = addSideButton(QString());
    connect(m_variantButton, &QPushButton::clicked, this, [this]() {
        setVariant(m_variant == Variant::Tabs ? Variant::Short : Variant::Tabs);
    });
    //: In Polish: Nadaj styl akapitowi z kursorem
    m_applyBox = new QCheckBox(tr("Apply to the paragraph at the c&ursor"), this);
    m_applyBox->setChecked(true);
    m_applyBox->setVisible(m_offerApply);
    addSideWidget(m_applyBox);

    for (Common& parts : m_parts) {
        connectCommon(parts);
    }
    addShortcuts();
    refresh();
    showVariant();

    // The name first; a style of the type keeps it
    if (!m_draft.isFixed()) {
        nameField()->setFocus();
        nameField()->selectAll();
    } else if (m_variant == Variant::Tabs) {
        m_tabs->setFocus();
    } else {
        m_shortFont->setFocus();
    }
}

// -----------------------------------------------------------------------------
// The variants
// -----------------------------------------------------------------------------

StyleDialog::Variant StyleDialog::savedVariant() {
    const std::string saved = core::SettingsManager::getInstance().get<std::string>(
        VARIANT_SETTING, TABS_VALUE);
    return saved == SHORT_VALUE ? Variant::Short : Variant::Tabs;
}

void StyleDialog::setVariant(Variant variant) {
    m_variant = variant;
    core::SettingsManager::getInstance().set<std::string>(
        VARIANT_SETTING, variant == Variant::Short ? SHORT_VALUE : TABS_VALUE);
    showVariant();
}

void StyleDialog::showVariant() {
    const int index = m_variant == Variant::Short ? 1 : 0;
    // The page not shown takes no room: the window has the size of the one shown
    for (int page = 0; page < m_stack->count(); ++page) {
        const QSizePolicy::Policy policy = page == index ? QSizePolicy::Preferred
                                                         : QSizePolicy::Ignored;
        m_stack->widget(page)->setSizePolicy(policy, policy);
    }
    m_stack->setCurrentIndex(index);
    if (m_variant == Variant::Tabs) {
        //: Switches the window of a style to its short variant. In Polish: Krótsze okno
        m_variantButton->setText(tr("S&horter Window"));
        //: In Polish: Czcionka, rozmiar, wyrównanie i interlinia na wierzchu, szeroki podgląd;
        //: reszta w oknach Czcionka i Akapit. Okno zapamiętuje wybór.
        m_variantButton->setToolTip(
            tr("The font, size, alignment and line spacing on top with a wide preview; the rest "
               "in the windows Font and Paragraph. The window remembers the choice."));
    } else {
        //: Switches the window of a style to its variant with tabs. In Polish: Okno z kartami
        m_variantButton->setText(tr("Window with &Tabs"));
        //: In Polish: Wszystkie ustawienia stylu na czterech kartach. Okno zapamiętuje wybór.
        m_variantButton->setToolTip(
            tr("All the settings of the style on four tabs. The window remembers the choice."));
    }
    m_stack->updateGeometry();
    if (isVisible()) {
        fitToScreen(sizeHint());
    }
}

const StyleDialog::Common& StyleDialog::partsOf(std::optional<Variant> variant) const {
    return m_parts.at(variant.value_or(m_variant) == Variant::Short ? 1 : 0);
}

QLineEdit* StyleDialog::nameField(std::optional<Variant> variant) const {
    return partsOf(variant).name;
}

QComboBox* StyleDialog::baseBox(std::optional<Variant> variant) const {
    return partsOf(variant).base;
}

QComboBox* StyleDialog::nextBox(std::optional<Variant> variant) const {
    return partsOf(variant).next;
}

QLabel* StyleDialog::problemLabel(std::optional<Variant> variant) const {
    return partsOf(variant).problem;
}

WrappingLabel* StyleDialog::summaryLabel(std::optional<Variant> variant) const {
    return partsOf(variant).summary;
}

QPushButton* StyleDialog::resetButton(std::optional<Variant> variant) const {
    return partsOf(variant).reset;
}

QCheckBox* StyleDialog::spellCheckBox(std::optional<Variant> variant) const {
    return partsOf(variant).spellCheck;
}

StylePreview* StyleDialog::preview(std::optional<Variant> variant) const {
    return partsOf(variant).preview;
}

QToolButton* StyleDialog::alignmentButton(Qt::Alignment alignment) const {
    for (size_t i = 0; i < ALIGNMENTS.size(); ++i) {
        if (ALIGNMENTS.at(i).flag == (alignment & Qt::AlignHorizontal_Mask)) {
            return qobject_cast<QToolButton*>(m_alignments->button(static_cast<int>(i)));
        }
    }
    return nullptr;
}

bool StyleDialog::applyToText() const {
    return m_offerApply && m_applyBox->isChecked();
}

bool StyleDialog::isMarkedOwn(const QString& property) const {
    for (const auto& [label, properties] : m_ownMarks) {
        if (properties.contains(property)) {
            return label->font().bold();
        }
    }
    return false;
}

// -----------------------------------------------------------------------------
// The keys of both variants
// -----------------------------------------------------------------------------

void StyleDialog::addShortcuts() {
    const auto add = [this](const QKeySequence& keys, std::function<void()> action) {
        auto* shortcut = new QShortcut(keys, this);
        connect(shortcut, &QShortcut::activated, this, std::move(action));
    };
    add(QKeySequence(Qt::CTRL | Qt::Key_B), [this]() {
        setValue(QStringLiteral("bold"), !value(QStringLiteral("bold")).toBool());
    });
    add(QKeySequence(Qt::CTRL | Qt::Key_I), [this]() {
        setValue(QStringLiteral("italic"), !value(QStringLiteral("italic")).toBool());
    });
    const std::array<Qt::Key, 4> keys = {Qt::Key_L, Qt::Key_E, Qt::Key_R, Qt::Key_J};
    for (size_t i = 0; i < ALIGNMENTS.size(); ++i) {
        add(QKeySequence(Qt::CTRL | keys.at(i)), [this, i]() {
            setValue(QStringLiteral("alignment"), QString::fromLatin1(ALIGNMENTS.at(i).name));
        });
    }
}

// -----------------------------------------------------------------------------
// Short
// -----------------------------------------------------------------------------

QWidget* StyleDialog::createShortPage() {
    Common& parts = m_parts[1];
    auto* page = new QWidget(this);
    auto* box = new QVBoxLayout(page);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(FIELD_SPACING);
    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(FIELD_SPACING * 2);
    grid->setVerticalSpacing(FIELD_SPACING);
    createNameFields(parts, page, grid, true);
    box->addLayout(grid);

    // What changes most often; the rest in Format > Font and Format > Paragraph
    //: In Polish: Formatowanie
    auto* formatting = new QGroupBox(tr("Formatting"), page);
    auto* rows = new QVBoxLayout(formatting);
    rows->setSpacing(FIELD_SPACING);
    const int iconSide = core::ArtProvider::getInstance().getIconSize(core::IconContext::Menu);
    const auto toolButton = [formatting, iconSide](const QString& iconId, const QString& text) {
        auto* button = new QToolButton(formatting);
        button->setIcon(core::ArtProvider::getInstance().getIcon(iconId, core::IconContext::Menu));
        button->setIconSize(QSize(iconSide, iconSide));
        button->setCheckable(true);
        button->setAutoRaise(false);
        button->setFocusPolicy(Qt::StrongFocus);
        button->setToolTip(text);
        button->setAccessibleName(text);
        return button;
    };

    auto* fontRow = new QHBoxLayout();
    m_shortFont = new QComboBox(formatting);
    m_shortFont->setEditable(true);
    m_shortFont->setInsertPolicy(QComboBox::NoInsert);
    m_shortFont->addItems(systemFamilies());
    m_shortFont->setFixedWidth(SHORT_FONT_WIDTH);
    //: In Polish: Czcionka
    m_shortFont->setAccessibleName(tr("Font"));
    m_shortFont->setToolTip(tr("Font"));
    m_shortSize = new QComboBox(formatting);
    m_shortSize->setEditable(true);
    m_shortSize->setInsertPolicy(QComboBox::NoInsert);
    for (const qreal size : FontDialog::offeredSizes()) {
        m_shortSize->addItem(pointsText(size), size);
    }
    auto* sizeValidator = new QDoubleValidator(MIN_SIZE, MAX_SIZE, 1, m_shortSize);
    sizeValidator->setNotation(QDoubleValidator::StandardNotation);
    m_shortSize->setValidator(sizeValidator);
    m_shortSize->setFixedWidth(SHORT_SIZE_WIDTH);
    //: In Polish: Rozmiar
    m_shortSize->setAccessibleName(tr("Size"));
    m_shortSize->setToolTip(tr("Size"));
    if (m_draft.kind() == StyleDraft::Kind::Normal) {
        //: The note about Normal in the short window of a style. In Polish: Na ekranie tekst
        //: w stylu „%1” ma czcionkę i rozmiar z Ustawień (Edytor › Ogólne).
        const QString note = tr("On the screen the text in the style \"%1\" has the font and "
                                "size set in Settings (Editor > General).")
                                 .arg(m_draft.name());
        m_shortFont->setToolTip(note);
        m_shortSize->setToolTip(note);
    }
    //: In Polish: Pogrubienie (Ctrl+B)
    m_bold = toolButton(QStringLiteral("format.bold"), tr("Bold (Ctrl+B)"));
    //: In Polish: Kursywa (Ctrl+I)
    m_italic = toolButton(QStringLiteral("format.italic"), tr("Italic (Ctrl+I)"));
    //: Opens Format > Font for the style. In Polish: &Czcionka...
    m_fontButton = new QPushButton(tr("&Font..."), formatting);
    m_fontButton->setAutoDefault(false);
    fontRow->addWidget(m_shortFont);
    fontRow->addWidget(m_shortSize);
    fontRow->addWidget(m_bold);
    fontRow->addWidget(m_italic);
    fontRow->addStretch(1);
    fontRow->addWidget(m_fontButton);
    rows->addLayout(fontRow);

    auto* paragraphRow = new QHBoxLayout();
    m_alignments = new QButtonGroup(formatting);
    m_alignments->setExclusive(true);
    const std::array<const char*, 4> keys = {"Ctrl+L", "Ctrl+E", "Ctrl+R", "Ctrl+J"};
    for (size_t i = 0; i < ALIGNMENTS.size(); ++i) {
        const QString key =
            QKeySequence(QString::fromLatin1(keys.at(i))).toString(QKeySequence::NativeText);
        QToolButton* button = toolButton(QString::fromLatin1(ALIGNMENTS.at(i).iconId),
                                         //: An alignment with its key: Align Left (Ctrl+L). In
                                         //: Polish: %1 (%2)
                                         tr("%1 (%2)").arg(alignmentText(i), key));
        m_alignments->addButton(button, static_cast<int>(i));
        paragraphRow->addWidget(button);
    }
    auto* separator = new QFrame(formatting);
    separator->setFrameShape(QFrame::VLine);
    separator->setFrameShadow(QFrame::Sunken);
    paragraphRow->addWidget(separator);
    //: In Polish: &Interlinia
    auto* lineLabel = new QLabel(tr("Line spac&ing"), formatting);
    m_shortLineSpacing = new QComboBox(formatting);
    lineLabel->setBuddy(m_shortLineSpacing);
    paragraphRow->addWidget(lineLabel);
    paragraphRow->addWidget(m_shortLineSpacing);
    paragraphRow->addStretch(1);
    //: In Polish: Sprawdzaj pisownię
    parts.spellCheck = new QCheckBox(tr("Chec&k spelling"), formatting);
    markOwn(parts.spellCheck, {QStringLiteral("spellCheck")});
    paragraphRow->addWidget(parts.spellCheck);
    //: Opens Format > Paragraph for the style. In Polish: &Akapit...
    m_paragraphButton = new QPushButton(tr("&Paragraph..."), formatting);
    m_paragraphButton->setAutoDefault(false);
    paragraphRow->addWidget(m_paragraphButton);
    rows->addLayout(paragraphRow);
    box->addWidget(formatting);

    parts.preview = new StylePreview(page);
    parts.preview->setMinimumHeight(StylePreview::SHORT_HEIGHT);
    box->addWidget(parts.preview, 1);

    auto* summaryRow = new QHBoxLayout();
    summaryRow->setSpacing(COLUMN_SPACING);
    summaryRow->addWidget(createSummary(parts, page), 1);
    summaryRow->addWidget(parts.reset, 0, Qt::AlignTop);
    box->addLayout(summaryRow);

    connect(m_shortFont, &QComboBox::activated, this, [this](int row) {
        setValue(QStringLiteral("fontFamily"), m_shortFont->itemText(row));
    });
    connect(m_shortFont->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        const QString family = m_shortFont->currentText().trimmed();
        if (!m_updating && !family.isEmpty()) {
            setValue(QStringLiteral("fontFamily"), family);
        }
    });
    connect(m_shortSize, &QComboBox::activated, this, [this](int row) {
        setValue(QStringLiteral("fontSize"), m_shortSize->itemData(row));
    });
    connect(m_shortSize->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        if (const std::optional<double> size = pointsOf(m_shortSize->currentText());
            size && !m_updating) {
            setValue(QStringLiteral("fontSize"), *size);
        }
    });
    connect(m_bold, &QToolButton::toggled, this,
            [this](bool on) { setValue(QStringLiteral("bold"), on); });
    connect(m_italic, &QToolButton::toggled, this,
            [this](bool on) { setValue(QStringLiteral("italic"), on); });
    connect(m_alignments, &QButtonGroup::idClicked, this, [this](int id) {
        setValue(QStringLiteral("alignment"),
                 QString::fromLatin1(ALIGNMENTS.at(static_cast<size_t>(id)).name));
    });
    connect(m_shortLineSpacing, &QComboBox::activated, this, [this](int row) {
        setValue(QStringLiteral("lineHeight"), m_shortLineSpacing->itemData(row));
    });
    connect(m_fontButton, &QPushButton::clicked, this, &StyleDialog::editFont);
    connect(m_paragraphButton, &QPushButton::clicked, this, &StyleDialog::editParagraph);
    return page;
}

void StyleDialog::editFont() {
    // The parts a style does not set as the text has them without a format of its own
    editor::CharacterFormat shown;
    shown.family = value(QStringLiteral("fontFamily")).toString();
    shown.size = value(QStringLiteral("fontSize")).toDouble();
    shown.bold = value(QStringLiteral("bold")).toBool();
    shown.italic = value(QStringLiteral("italic")).toBool();
    shown.underline = value(QStringLiteral("underline")).toBool();
    shown.strikethrough = false;
    shown.position = QTextCharFormat::AlignNormal;
    shown.capitals = QFont::MixedCase;
    shown.letterSpacing = 0.0;
    shown.color = QColor();
    shown.highlight = QColor();
    FontDialog dialog(shown, QString(), this);
    dialog.showForStyle(m_draft.name());
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const editor::CharacterFormat changes = dialog.changes();
    QVariantMap values;
    if (changes.family) {
        values.insert(QStringLiteral("fontFamily"), *changes.family);
    }
    if (changes.size) {
        values.insert(QStringLiteral("fontSize"), *changes.size);
    }
    if (changes.bold) {
        values.insert(QStringLiteral("bold"), *changes.bold);
    }
    if (changes.italic) {
        values.insert(QStringLiteral("italic"), *changes.italic);
    }
    if (changes.underline) {
        values.insert(QStringLiteral("underline"), *changes.underline);
    }
    setValues(values);
}

void StyleDialog::editParagraph() {
    const auto number = [this](const char* name) {
        return value(QLatin1String(name)).toDouble();
    };
    const auto flag = [this](const char* name) { return value(QLatin1String(name)).toBool(); };
    editor::ParagraphFormat shown;
    shown.leftIndent = number("leftMargin");
    shown.rightIndent = number("rightMargin");
    shown.firstLineIndent = number("firstLineIndent");
    shown.spaceBefore = number("spaceBefore");
    shown.spaceAfter = number("spaceAfter");
    shown.lineSpacing = editor::LineSpacing{.rule = editor::LineSpacingRule::Multiple,
                                            .value = number("lineHeight")};
    shown.widowControl = flag("widowControl");
    shown.keepWithNext = flag("keepWithNext");
    shown.keepTogether = flag("keepTogether");
    shown.pageBreakBefore = flag("pageBreakBefore");
    ParagraphDialog dialog(shown,
                           editor::styleAlignmentOf(value(QStringLiteral("alignment")).toString()),
                           false, this);
    dialog.showForStyle(m_draft.name());
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const editor::ParagraphFormat changes = dialog.changes();
    QVariantMap values;
    const auto take = [&values](const char* name, const auto& part) {
        if (part) {
            values.insert(QLatin1String(name), *part);
        }
    };
    take("leftMargin", changes.leftIndent);
    take("rightMargin", changes.rightIndent);
    take("firstLineIndent", changes.firstLineIndent);
    take("spaceBefore", changes.spaceBefore);
    take("spaceAfter", changes.spaceAfter);
    take("widowControl", changes.widowControl);
    take("keepWithNext", changes.keepWithNext);
    take("keepTogether", changes.keepTogether);
    take("pageBreakBefore", changes.pageBreakBefore);
    if (changes.lineSpacing && changes.lineSpacing->rule == editor::LineSpacingRule::Multiple) {
        values.insert(QStringLiteral("lineHeight"), changes.lineSpacing->value);
    }
    if (const std::optional<Qt::Alignment> alignment = dialog.alignmentChange()) {
        values.insert(QStringLiteral("alignment"), editor::styleAlignmentName(*alignment));
    }
    setValues(values);
}

// -----------------------------------------------------------------------------
// The draft and its parts
// -----------------------------------------------------------------------------

void StyleDialog::setValue(const QString& name, const QVariant& value) {
    if (m_updating) {
        return;
    }
    m_draft.setValue(name, value);
    refresh();
}

void StyleDialog::setValues(const QVariantMap& values) {
    if (m_updating) {
        return;
    }
    m_draft.setValues(values);
    refresh();
}

QVariant StyleDialog::value(const QString& name) const {
    return m_draft.value(name);
}

QVariantMap StyleDialog::lookOf(const QString& id) const {
    if (id.isEmpty() || id == m_draft.id()) {
        return m_draft.look();
    }
    const editor::ParagraphStyle* style = m_draft.styles().find(id);
    QVariantMap look;
    for (const QString& name : StyleDraft::propertyNames()) {
        const QVariant own = style != nullptr ? style->properties.value(name) : QVariant();
        look.insert(name, own.isValid() ? own : StyleDraft::defaultValue(name));
    }
    return look;
}

void StyleDialog::markOwn(QWidget* label, const QStringList& properties) {
    m_ownMarks.append({label, properties});
}

// -----------------------------------------------------------------------------
// Showing the draft
// -----------------------------------------------------------------------------

void StyleDialog::refresh() {
    const bool updating = m_updating;
    m_updating = true;
    for (const Common& parts : m_parts) {
        refreshCommon(parts);
    }
    refreshTabs();
    refreshShort();
    for (const auto& [label, properties] : m_ownMarks) {
        const bool own = std::any_of(properties.cbegin(), properties.cend(),
                                     [this](const QString& name) { return m_draft.isOwn(name); });
        if (label->font().bold() != own) {
            QFont font = label->font();
            font.setBold(own);
            label->setFont(font);
        }
    }
    acceptButton()->setEnabled(m_draft.problem().isEmpty());
    m_updating = updating;
}

void StyleDialog::refreshCommon(const Common& parts) {
    if (parts.name->text() != m_draft.name()) {
        parts.name->setText(m_draft.name());
    }
    const auto choose = [](QComboBox* box, const QString& id) {
        const int row = box->findData(id);
        if (row >= 0 && row != box->currentIndex()) {
            box->setCurrentIndex(row);
        }
    };
    choose(parts.base, m_draft.baseStyle());
    choose(parts.next, m_draft.nextStyle());

    const QString problem = m_draft.problem();
    if (parts.problem->text() != problem) {
        parts.problem->setText(problem);
        const bool shown = !problem.isEmpty();
        if (parts.problem->isVisibleTo(this) != shown) {
            parts.problem->setVisible(shown);
            if (shown && isVisible()) {
                growForContent();
            }
        }
    }
    parts.summary->setText(m_draft.summary());
    parts.reset->setEnabled(m_draft.canReset());
    parts.spellCheck->setChecked(value(QStringLiteral("spellCheck")).toBool());
    parts.preview->showStyle(lookOf(normalId()), m_draft.look(), lookOf(m_draft.nextStyle()));
}

void StyleDialog::refreshShort() {
    const QString family = value(QStringLiteral("fontFamily")).toString();
    if (m_shortFont->currentText() != family) {
        const int row = m_shortFont->findText(family, Qt::MatchFixedString);
        if (row >= 0) {
            m_shortFont->setCurrentIndex(row);
        } else {
            m_shortFont->setEditText(family);
        }
    }
    const double size = value(QStringLiteral("fontSize")).toDouble();
    const std::optional<double> shownSize = pointsOf(m_shortSize->currentText());
    if (!shownSize || !sameNumber(*shownSize, size)) {
        const int row = m_shortSize->findText(pointsText(size));
        if (row >= 0) {
            m_shortSize->setCurrentIndex(row);
        } else {
            m_shortSize->setEditText(pointsText(size));
        }
    }
    m_bold->setChecked(value(QStringLiteral("bold")).toBool());
    m_italic->setChecked(value(QStringLiteral("italic")).toBool());
    if (QToolButton* button = alignmentButton(
            editor::styleAlignmentOf(value(QStringLiteral("alignment")).toString()))) {
        button->setChecked(true);
    }
    refreshShortLineSpacing();
}

void StyleDialog::refreshShortLineSpacing() {
    // Single, 1.5 lines, double, and the multiple of the style when it is another
    const double multiple = value(QStringLiteral("lineHeight")).toDouble();
    const bool other = lineSpacingRow(multiple) == Multiple;
    const int wanted = static_cast<int>(LINE_MULTIPLES.size()) + (other ? 1 : 0);
    if (m_shortLineSpacing->count() != wanted ||
        (other && !sameNumber(m_shortLineSpacing->itemData(Multiple).toDouble(), multiple))) {
        m_shortLineSpacing->clear();
        m_shortLineSpacing->addItem(tr("Single"), LINE_MULTIPLES.at(0));
        m_shortLineSpacing->addItem(tr("1.5 lines"), LINE_MULTIPLES.at(1));
        m_shortLineSpacing->addItem(tr("Double"), LINE_MULTIPLES.at(2));
        if (other) {
            //: Line spacing of so many lines. In Polish: Wielokrotna %1
            m_shortLineSpacing->addItem(tr("Multiple %1").arg(QLocale().toString(multiple, 'g', 3)),
                                        multiple);
        }
    }
    m_shortLineSpacing->setCurrentIndex(lineSpacingRow(multiple));
}

}  // namespace kalahari::gui::dialogs
