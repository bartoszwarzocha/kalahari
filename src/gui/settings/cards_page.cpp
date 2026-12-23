// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file cards_page.cpp
/// @brief Settings page: Cards
///
/// The full card: the data beside the description, the relations, the chapters and the
/// materials, or each of them on a tab under the header. The portraits: square or round, and
/// without a picture the initials on the color of the card or the icon of its kind. The colors
/// of the cards of characters, locations and items: whether the Navigator shows
/// the color of a card beside its name, and the palette that new cards take their colors from,
/// the color that the fewest cards of the book have first. A changed palette does not change
/// the colors the cards have. The locations in the Navigator: in a tree, each under the one it
/// is part of, or in alphabetical order. What the Properties panel shows of the cards at the
/// cursor of a text: the card whose name it is in and the cards linked with the paragraph, only
/// those, or none. The fields of the cards that new books start with, in the window Card
/// Fields. The portraits put together from parts: the style of new ones, what the window
/// Portrait shows when it opens and the palettes it chooses the colors from.

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/card_data.h"
#include "kalahari/core/card_field_set.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/avatar.h"
#include "kalahari/gui/avatar_art.h"
#include "kalahari/gui/dialogs/card_fields_dialog.h"
#include "kalahari/gui/dialogs/portrait_palettes_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/cursor_card_box.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/paragraph_marks_coordinator.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/settings/settings_pages.h"
#include "kalahari/gui/widgets/palette_edit.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <optional>
#include <string>
#include <utility>

namespace kalahari::gui {

namespace {

using json = nlohmann::json;

/// The values of NavigatorPanel::CARDS_TREE_SETTING
constexpr const char* TREE = "tree";
constexpr const char* LIST = "list";

/// The fewest characters a list of choices shows
constexpr int MIN_CHOICE_CHARACTERS = 14;

/// @p list without the width of its longest choice: the page fits a narrow window
QComboBox* narrow(QComboBox* list) {
    list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    list->setMinimumContentsLength(MIN_CHOICE_CHARACTERS);
    return list;
}

/// @p colors as the setting keeps them, a list of "#rrggbb"
json jsonOf(const QStringList& colors) {
    json list = json::array();
    for (const QString& color : colors) {
        list.push_back(color.toStdString());
    }
    return list;
}

/// The colors of the setting @p value; none when it is no list
QStringList colorsOf(const json& value) {
    QStringList colors;
    if (!value.is_array()) {
        return colors;
    }
    for (const json& each : value) {
        if (each.is_string()) {
            colors << QString::fromStdString(each.get<std::string>());
        }
    }
    return colors;
}

}  // namespace

CardsPage::CardsPage(QWidget* parent) : SettingsPage(parent) {
    addFullCardGroup();
    addPortraitGroup();
    addComposedGroup();
    addColorsGroup();
    addTextGroup();
    addNavigatorGroup();
    addFieldsGroup();
}

void CardsPage::addFullCardGroup() {
    //: Settings > Cards: the group of the full card of a character, a location or an item. In
    //: Polish: Pełna karta
    QFormLayout* full = addGroup(tr("Full Card"));
    m_cardLayout = narrow(addChoice(
        full,
        //: The label of the choice of the layout of the full card. In Polish: Układ:
        tr("Layout:"),
        //: The data of the full card beside its description. In Polish: Dwie kolumny
        {{.text = tr("Two columns"),
          .value = QLatin1String(CardPage::LAYOUT_COLUMNS),
          //: In Polish: Dane, odmiana i własne pola po lewej; opis, relacje, rozdziały
          //: i materiały po prawej.
          .note = tr(
              "The data, the declension and the own fields at the left; the description, the "
              "relations, the chapters and the materials at the right.")},
         //: In Polish: Zakładki
         {.text = tr("Tabs"),
          .value = QLatin1String(CardPage::LAYOUT_TABS),
          //: In Polish: Ogólne, Opis, Relacje, Rozdziały i materiały – pod wspólnym
          //: nagłówkiem; Alt i podkreślona litera wybiera zakładkę.
          .note = tr(
              "General, Description, Relations, Chapters and Materials – under the header; Alt "
              "and the underlined letter choose a tab.")}},
        std::string()));
    m_cardLayout->setObjectName(QStringLiteral("cardsLayout"));
    bindChoice(m_cardLayout, CardPage::LAYOUT_SETTING, CardPage::LAYOUT_COLUMNS);
}

void CardsPage::addPortraitGroup() {
    //: Settings > Cards: the group of the portraits of the cards. In Polish: Portret
    QFormLayout* portrait = addGroup(tr("Portrait"));
    m_shape = narrow(
        addChoice(portrait,
                  //: In Polish: Kształt:
                  tr("Shape:"),
                  //: The shape of the portraits. In Polish: Kwadrat
                  {{.text = tr("Square"), .value = QLatin1String(CardPage::SHAPE_SQUARE)},
                   //: In Polish: Koło
                   {.text = tr("Circle"), .value = QLatin1String(CardPage::SHAPE_CIRCLE)}},
                  std::string()));
    m_shape->setObjectName(QStringLiteral("cardsPortraitShape"));
    bindChoice(m_shape, CardPage::SHAPE_SETTING, CardPage::SHAPE_SQUARE);

    m_noPicture = narrow(addChoice(
        portrait,
        //: In Polish: Bez obrazu:
        tr("Without a picture:"),
        //: What a portrait without a picture shows. In Polish: Inicjały na kolorze karty
        {{.text = tr("Initials on the color of the card"),
          .value = QLatin1String(CardPage::NO_PICTURE_INITIALS)},
         //: In Polish: Ikona rodzaju
         {.text = tr("Icon of the kind"), .value = QLatin1String(CardPage::NO_PICTURE_ICON)}},
        std::string()));
    m_noPicture->setObjectName(QStringLiteral("cardsPortraitNoPicture"));
    bindChoice(m_noPicture, CardPage::NO_PICTURE_SETTING, CardPage::NO_PICTURE_INITIALS);
}

void CardsPage::addComposedGroup() {
    //: Settings > Cards: the group of the portraits put together from ready parts in the
    //: window Portrait (Compose Portrait... on the card). In Polish: Portrety z części
    QFormLayout* composed = addGroup(tr("Portraits of Parts"));
    m_composedStyle = narrow(addChoice(
        composed,
        //: In Polish: Styl nowych portretów:
        tr("Style of new portraits:"),
        //: The style of the drawing of a new portrait of parts: colored shapes. In Polish:
        //: Płaski
        {{.text = tr("Flat"), .value = QLatin1String(AvatarLook::FLAT),
          //: In Polish: Kształty w pełnych kolorach.
          .note = tr("Shapes in full colors.")},
         //: A drawing in ink with light colors. In Polish: Kreskowy
         {.text = tr("Line"), .value = QLatin1String(AvatarLook::LINE),
          //: In Polish: Rysunek tuszem w jasnych kolorach.
          .note = tr("A drawing in ink with light colors.")}},
        std::string()));
    m_composedStyle->setObjectName(QStringLiteral("cardsPortraitStyle"));
    bindChoice(m_composedStyle, Avatar::STYLE_SETTING, AvatarLook::FLAT);

    m_composedFrame = narrow(
        addChoice(composed,
                  //: The frame the window Portrait opens with. In Polish: Kadr okna „Portret”:
                  tr("Frame of the window Portrait:"),
                  //: What the window Portrait shows when it opens: the head and the shoulders. In
                  //: Polish: Popiersie
                  {{.text = tr("Bust"), .value = QLatin1String(Avatar::FRAME_BUST)},
                   //: In Polish: Cała postać
                   {.text = tr("Whole figure"), .value = QLatin1String(Avatar::FRAME_FULL)}},
                  std::string()));
    m_composedFrame->setObjectName(QStringLiteral("cardsPortraitFrame"));
    bindChoice(m_composedFrame, Avatar::FRAME_SETTING, Avatar::FRAME_BUST);

    //: Opens the window of the palettes the window Portrait chooses the colors from. In
    //: Polish: Palety portretów...
    m_palettesButton = new QPushButton(tr("Portrait Palettes..."));
    m_palettesButton->setObjectName(QStringLiteral("cardsPortraitPalettes"));
    connect(m_palettesButton, &QPushButton::clicked, this, &CardsPage::editPortraitPalettes);
    auto* row = new QHBoxLayout();
    row->addWidget(m_palettesButton);
    row->addStretch(1);
    composed->addRow(row);
    //: In Polish: Kolory skóry, oczu, włosów i stroju, naturalne i spoza natury. Styl i kolory
    //: jednego portretu zmienia okno „Portret”.
    addNote(composed, tr("The colors of the skin, the eyes, the hair and the clothes, natural "
                         "and not. The window Portrait changes the style and the colors of one "
                         "portrait."));

    Binding palettes;
    palettes.key = []() { return std::string(AvatarPalettes::SETTING); };
    palettes.stored = []() { return AvatarPalettes::current().toSetting(); };
    palettes.shown = [this]() { return m_portraitPalettes; };
    palettes.show = [this](const json& value) {
        m_portraitPalettes = AvatarPalettes::fromSetting(value).toSetting();
    };
    palettes.store = [](const json& value) {
        AvatarPalettes::fromSetting(value).save();
    };
    bindCustom(std::move(palettes));
}

void CardsPage::editPortraitPalettes() {
    const std::optional<AvatarPalettes> changed = dialogs::editPortraitPalettes(
        AvatarPalettes::fromSetting(m_portraitPalettes), window());
    if (changed) {
        m_portraitPalettes = changed->toSetting();
    }
}

void CardsPage::addColorsGroup() {
    //: Settings > Cards: the group of the colors of the cards of characters, locations and
    //: items. In Polish: Kolory
    QFormLayout* colors = addGroup(tr("Colors"));
    //: The dot of the color of a card beside its name in the Navigator. In Polish: Kropki
    //: kolorów kart w Nawigatorze
    addCheckBox(colors, tr("Color dots of the cards in the Navigator"),
                core::CardColors::NAVIGATOR_DOT_SETTING);

    //: What the color window chooses from the palette of the cards. In Polish: Kolor palety
    //: nowych kart
    m_palette = new PaletteEdit(tr("A color of the palette of new cards"));
    m_palette->setObjectName(QStringLiteral("cardsPalette"));
    //: In Polish: Przywróć domyślne
    m_restorePalette = new QPushButton(tr("Restore Defaults"));
    m_restorePalette->setObjectName(QStringLiteral("cardsPaletteRestore"));
    connect(m_restorePalette, &QPushButton::clicked, this,
            [this]() { m_palette->setColors(core::CardColors::defaultPalette()); });
    auto* paletteBox = new QWidget();
    auto* paletteLayout = new QVBoxLayout(paletteBox);
    paletteLayout->setContentsMargins(0, 0, 0, 0);
    paletteLayout->addWidget(m_palette);
    auto* restoreRow = new QHBoxLayout();
    restoreRow->addWidget(m_restorePalette);
    restoreRow->addStretch(1);
    paletteLayout->addLayout(restoreRow);
    //: The palette that new cards of characters, locations and items take their colors from.
    //: In Polish: Paleta nowych kart:
    colors->addRow(new QLabel(tr("Palette of new cards:")), paletteBox);
    addFieldNote(colors,
                 //: In Polish: Nowa karta dostaje ten kolor palety, który ma najmniej kart
                 //: książki. Kliknięcie próbki zmienia kolor, Delete go usuwa, a „+” albo Insert
                 //: dodaje nowy. Kolor jednej karty zmienia się na jej pełnej karcie.
                 tr("A new card gets the color of the palette that the fewest cards of the book "
                    "have. A click on a swatch changes the color, Delete takes it out, \"+\" or "
                    "Insert adds one. The color of one card is changed on its full card."));

    Binding palette;
    palette.key = []() { return std::string(core::CardColors::PALETTE_SETTING); };
    palette.stored = []() { return jsonOf(core::CardColors::palette()); };
    palette.shown = [this]() { return jsonOf(m_palette->colors()); };
    palette.show = [this](const json& value) { m_palette->setColors(colorsOf(value)); };
    palette.store = [](const json& value) {
        core::SettingsManager::getInstance().set<json>(core::CardColors::PALETTE_SETTING, value);
    };
    bindCustom(std::move(palette));
}

void CardsPage::addNavigatorGroup() {
    //: Settings > Cards: the group of how the cards are in the Navigator. In Polish: Nawigator
    QFormLayout* navigator = addGroup(tr("Navigator"));
    //: The locations in the Navigator, each under the location it is part of. In Polish:
    //: Drzewo według miejsca nadrzędnego
    m_locations = addChoice(
        navigator,
        //: The label of the choice between a tree and a list of the locations. In Polish:
        //: Miejsca w Nawigatorze:
        tr("Locations in the Navigator:"),
        //: The locations in the Navigator, each under the location it is part of. In Polish:
        //: Drzewo według miejsca nadrzędnego
        {{.text = tr("A tree by parent location"),
          .value = QLatin1String(TREE),
          //: In Polish: Na przykład Żoliborz pod Warszawą. Tak samo są ułożone karty innych
          //: rodzajów, których pole wskazuje kartę tego samego rodzaju.
          .note = tr("For example, a district under its city. The cards of other kinds whose field "
                     "names a card of the same kind are in trees as well.")},
         //: In Polish: Lista alfabetyczna
         {.text = tr("An alphabetical list"), .value = QLatin1String(LIST)}},
        std::string());
    m_locations->setObjectName(QStringLiteral("cardsNavigatorLocations"));
    bindChoice(m_locations, NavigatorPanel::CARDS_TREE_SETTING, TREE);
}

void CardsPage::addTextGroup() {
    //: Settings > Cards: the group of the cards in the texts of the book. In Polish: W tekście
    QFormLayout* text = addGroup(tr("In the Text"));
    m_atCursor = narrow(addChoice(
        text,
        //: The label of the choice of what the Properties panel shows of the cards at the
        //: cursor. In Polish: Karta przy kursorze:
        tr("Card at the cursor:"),
        //: The Properties panel shows the card whose name the cursor is in and the cards linked
        //: with the paragraph. In Polish: Imiona i nazwy z kart oraz powiązane akapity
        {{.text = tr("Names of the cards and linked paragraphs"),
          .value = QLatin1String(CursorCardBox::NAMES),
          //: In Polish: Gdy kursor jest w imieniu lub nazwie z karty, w dowolnej formie, panel
          //: „Właściwości” pokazuje tę kartę pod danymi tekstu. Formy zna słownik książki.
          .note = tr(
              "When the cursor is in the name of a card, in any of its forms, the Properties "
              "panel shows the card under the data of the text. The book's dictionary knows the "
              "forms.")},
         //: In Polish: Tylko powiązane akapity
         {.text = tr("Only linked paragraphs"), .value = QLatin1String(CursorCardBox::PARAGRAPHS)},
         //: In Polish: Nie pokazuj
         {.text = tr("Do not show"), .value = QLatin1String(CursorCardBox::NONE)}},
        std::string()));
    m_atCursor->setObjectName(QStringLiteral("cardsAtCursor"));
    bindChoice(m_atCursor, CursorCardBox::SETTING, CursorCardBox::NAMES);

    //: The signs of the kinds of the cards beside a paragraph linked with them, like the
    //: paperclip of a material; keep it short, as the narrowest window of the settings has
    //: room for about 38 characters. In Polish: Znaki kart przy powiązanych akapitach
    QCheckBox* marks = addCheckBox(text, tr("Card signs beside linked paragraphs"),
                                   ParagraphMarksCoordinator::CARD_MARKS_SETTING);
    marks->setObjectName(QStringLiteral("cardsParagraphMarks"));
    //: In Polish: Kliknięcie znaku otwiera kartę. Bez znaków panel „Właściwości” nadal wymienia
    //: karty akapitu.
    addOptionNote(text, marks,
                  tr("A click on a sign opens the card. Without the signs, the Properties panel "
                     "still names the cards of the paragraph."));
}

void CardsPage::addFieldsGroup() {
    //: Settings > Cards: the group of the fields of the cards. In Polish: Pola kart
    QFormLayout* fields = addGroup(tr("Card Fields"));
    //: Opens the window Card Fields for the fields that new books start with. In Polish:
    //: Domyślne pola nowych książek...
    m_defaultFieldsButton = new QPushButton(tr("Default Fields of New Books..."));
    m_defaultFieldsButton->setObjectName(QStringLiteral("cardsDefaultFields"));
    m_defaultFieldsButton->setIcon(core::ArtProvider::getInstance().getIcon(
        QStringLiteral("card.fields"), core::IconContext::Button));
    connect(m_defaultFieldsButton, &QPushButton::clicked, this, &CardsPage::editDefaultFields);
    auto* row = new QHBoxLayout();
    row->addWidget(m_defaultFieldsButton);
    row->addStretch(1);
    fields->addRow(row);
    m_defaultFieldsLabel = addNote(fields, QString());
    m_defaultFieldsLabel->setObjectName(QStringLiteral("cardsDefaultFieldsNote"));

    Binding defaults;
    defaults.key = []() { return std::string(core::card_fields::DEFAULTS_SETTING); };
    defaults.stored = []() {
        return core::SettingsManager::getInstance().get<json>(
            core::card_fields::DEFAULTS_SETTING, json::object());
    };
    defaults.shown = [this]() { return m_defaultFields; };
    defaults.show = [this](const json& value) {
        m_defaultFields = value;
        showDefaultFields();
    };
    defaults.store = [](const json& value) {
        core::SettingsManager::getInstance().set<json>(core::card_fields::DEFAULTS_SETTING,
                                                       value);
    };
    bindCustom(std::move(defaults));
}

void CardsPage::editDefaultFields() {
    const std::optional<core::CardFieldSets> changed = dialogs::editDefaultCardFields(
        core::card_fields::fromSetting(m_defaultFields), window());
    if (changed) {
        m_defaultFields = core::card_fields::toSetting(*changed);
        showDefaultFields();
    }
}

void CardsPage::showDefaultFields() {
    QStringList kinds;
    const core::CardFieldSets sets = core::card_fields::fromSetting(m_defaultFields);
    const core::BookTypeRegistry& registry = core::ProjectManager::installedBookTypes();
    for (auto it = sets.cbegin(); it != sets.cend(); ++it) {
        const std::optional<core::KindReference> reference = core::KindReference::parse(it.key());
        const core::KindRef kind =
            reference ? registry.findKind(reference->packageId, reference->kindId)
                      : core::KindRef{};
        if (kind) {
            kinds << kind.kind->plural.text(programLanguage());
        }
    }
    if (kinds.isEmpty()) {
        //: In Polish: Nowe książki mają pola z typów książek. Przycisk „Pola...” na pełnej
        //: karcie zmienia pola jednej książki.
        m_defaultFieldsLabel->setText(tr("New books have the fields of the book types. "
                                         "Fields... on the full card changes the fields of one "
                                         "book."));
        return;
    }
    //: %1: the kinds with fields of their own, such as "Postacie, Przedmioty". In Polish:
    //: Własne pola w nowych książkach: %1. Przycisk „Pola...” na pełnej karcie zmienia pola
    //: jednej książki.
    m_defaultFieldsLabel->setText(tr("Fields of their own in new books: %1. Fields... on the "
                                     "full card changes the fields of one book.")
                                      .arg(kinds.join(QStringLiteral(", "))));
}

}  // namespace kalahari::gui
