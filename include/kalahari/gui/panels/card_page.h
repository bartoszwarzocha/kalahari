// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file card_page.h
/// @brief The card of a character, a location or an item of the Workshop: short in the
/// Properties panel, full on a tab beside the chapters (CardPanel)

#ifndef KALAHARI_GUI_PANELS_CARD_PAGE_H
#define KALAHARI_GUI_PANELS_CARD_PAGE_H

#include "kalahari/gui/material_source.h"

#include <QHash>
#include <QList>
#include <QPixmap>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <string>

class QDragEnterEvent;
class QDropEvent;
class QFormLayout;
class QGroupBox;
class QImage;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class QToolButton;
class QVBoxLayout;

namespace kalahari::core {
class ProjectManager;
struct CardData;
struct NewMaterial;
struct CardField;
struct ElementKind;
struct ProjectElement;
}  // namespace kalahari::core

namespace kalahari::gui {

class CardChaptersBox;
class CardNameBox;
class LinkedMaterialsBox;
class OwnFieldsBox;
class RelationsBox;

/// @brief The card of a character, a location or an item (core::ElementKind::isCard()): short
/// in the Properties panel, what the writer checks and changes while writing; full on a tab of
/// its own, the place to work on it
///
/// - Its portrait: the first of its portraits (core::CardData::portraits), a picture of the
///   materials of the book or a portrait put together from parts (Avatar), else its initials
///   on its color. A click, Space, Enter or the menu key opens the menu of the portrait: a
///   character's portrait put together in the window Portrait (composePortrait()), a picture
///   of the materials, a picture from a file (it becomes a material linked with the card), the
///   portraits of the card (the main one, a new one), the portrait put together saved as a
///   picture in the materials, or no portrait (the picture stays in the materials). The full
///   card shows the other portraits with the arrows under its portrait.
/// - Its name (the title of the element) and its short description ("In short", the
///   description of the element).
/// - The fields of its kind (core::ElementKind::fields): those shown on the card on the full
///   card, those shown in the Properties panel on the short one, the field that stands beside
///   the kind (core::CardField::subtitle) right under the name. A text has a line, a longer
///   text a few lines, a list its values, a card the names of the cards of its kind suggested:
///   the name of a card makes the relation of the field with it (CardField::relation).
/// - Its relations with the other cards (RelationsBox): Enter shows the other card, on the
///   short card in the Navigator (requestSelectCard()), on the full card as its full card.
/// - The declension of its name and its other names, as the book's dictionary has them
///   (CardNameBox): the window "Name" opens for them (requestNameWindow()), and the full card
///   adds other names (requestOtherName()).
/// - The full card has a bar with Find in Book (the name of the card, all its forms and its
///   other names in the Search panel), Relation..., Fields... (the window Card Fields of its
///   kind) and the gear (Settings > Cards) over its
///   data, which scroll: the kind with that field and the color of the card (a click opens
///   the color window), the fields, the declension, the writer's own fields (OwnFieldsBox)
///   and, beside them, the long description, the text of
///   the card (setDescriptionWidget()), the relations, the chapters the card is in
///   (CardChaptersBox) and the materials linked with it (LinkedMaterialsBox), where a picture
///   has Set as Portrait in its menu.
/// - The short card has the gear at the title of its group, the relations under it, and Open
///   Card, which opens the full card.
/// - Files, web addresses and pictures dropped on the card are new materials linked with it
///   (requestAddMaterials()); a picture dropped on the portrait is the portrait too.
///
/// Every change is saved at once in the .klh file: a line when it loses the keys or Enter is
/// pressed, a list when a value is chosen. The card shows a change made elsewhere at once
/// (core::ProjectManager::cardChanged(), elementRenamed()); the field with the keys keeps
/// what is typed in it. A book open read-only shows it all and changes nothing.
class CardPage : public QWidget {
    Q_OBJECT
    Q_MOC_INCLUDE("kalahari/gui/widgets/relations_box.h")

public:
    /// @brief Side of the portrait of the short card
    static constexpr int SHORT_PORTRAIT = 96;
    /// @brief Side of the portrait of the full card
    static constexpr int FULL_PORTRAIT = 128;

    /// @brief The setting of the layout of the full card: LAYOUT_COLUMNS (the default), the
    /// data beside the description, relations, chapters and materials; LAYOUT_TABS, each of
    /// them on a tab under the header
    static constexpr const char* LAYOUT_SETTING = "cards.fullCardLayout";
    static constexpr const char* LAYOUT_COLUMNS = "columns";  ///< In columns (the default)
    static constexpr const char* LAYOUT_TABS = "tabs";        ///< Each on a tab

    /// @brief The setting of the shape of the portraits: SHAPE_SQUARE (the default) or
    /// SHAPE_CIRCLE
    static constexpr const char* SHAPE_SETTING = "cards.portraitShape";
    static constexpr const char* SHAPE_SQUARE = "square";  ///< Square (the default)
    static constexpr const char* SHAPE_CIRCLE = "circle";  ///< Round

    /// @brief The setting of what a portrait without a picture shows: NO_PICTURE_INITIALS (the
    /// default), the initials on the color of the card; NO_PICTURE_ICON, the icon of its kind
    static constexpr const char* NO_PICTURE_SETTING = "cards.portraitWithoutPicture";
    static constexpr const char* NO_PICTURE_INITIALS = "initials";  ///< The initials (the default)
    static constexpr const char* NO_PICTURE_ICON = "icon";          ///< The icon of its kind

    /// @brief Whether the full cards have tabs (LAYOUT_SETTING)
    [[nodiscard]] static bool hasTabs();

    /// @brief Whether the portraits are circles (SHAPE_SETTING)
    [[nodiscard]] static bool roundPortraits();

    /// @brief Whether a portrait without a picture shows the icon of the kind
    /// (NO_PICTURE_SETTING)
    [[nodiscard]] static bool kindIconWithoutPicture();

    /// @brief Whether setting @p key changes how the portraits are drawn (SHAPE_SETTING,
    /// NO_PICTURE_SETTING)
    [[nodiscard]] static bool isPortraitSetting(const std::string& key);

    /// @brief The card; @p full: the full card, else the short one
    /// @param book The book of its window
    /// @param full Whether it is the full card
    /// @param parent Parent widget
    CardPage(core::ProjectManager& book, bool full, QWidget* parent = nullptr);
    /// @note What a field does while the card is destroyed (a line losing the keys) does not
    /// reach the card
    ~CardPage() override;

    CardPage(const CardPage&) = delete;
    CardPage& operator=(const CardPage&) = delete;
    CardPage(CardPage&&) = delete;
    CardPage& operator=(CardPage&&) = delete;

    /// @brief Whether it is the full card
    [[nodiscard]] bool isFull() const { return m_full; }

    /// @brief Show card @p elementId of the open book
    void showCard(const QString& elementId);

    /// @brief The card it shows
    [[nodiscard]] QString elementId() const { return m_elementId; }

    /// @brief Show the card again as the book has it; the field with the keys keeps what is
    /// typed in it
    void refresh();

    /// @brief Give the keys to the name, selected
    void focusName();

    /// @brief Full card: put @p description, the editor of the long description, beside the
    /// data; the card owns it then
    void setDescriptionWidget(QWidget* description);

    /// @brief The portrait of @p element at @p side pixels: its picture, cut to a square, the
    /// portrait put together from parts, or its initials on its color
    /// @param index Which of the portraits of the card; the main one when it has no such one
    [[nodiscard]] static QPixmap portraitOf(const core::ProjectManager& book,
                                            const core::ProjectElement& element, int side,
                                            qreal pixelRatio, qsizetype index = 0);

    /// @brief The initials of @p title: the first letters of its first two words, in capitals
    [[nodiscard]] static QString initialsOf(const QString& title);

    /// @brief The kind of card @p element of @p book with the value of the field beside it
    /// ("Character · main"), or the kind alone ("Character")
    [[nodiscard]] static QString subtitleOf(const core::ProjectManager& book,
                                            const core::ProjectElement& element);

    /// @brief The portrait, a button with its menu
    [[nodiscard]] QToolButton* portraitButton() const { return m_portrait; }
    /// @brief The portrait shown, of the portraits of the card (the main one, 0, at first)
    [[nodiscard]] qsizetype shownPortrait() const { return m_shownPortrait; }
    /// @brief The arrow to the portrait before, under the portrait of a full card with more than
    /// one; nullptr on the short card
    [[nodiscard]] QToolButton* previousPortraitButton() const { return m_previousPortrait; }
    /// @brief The arrow to the portrait after; nullptr on the short card
    [[nodiscard]] QToolButton* nextPortraitButton() const { return m_nextPortrait; }
    /// @brief The name of the portrait shown, between the arrows; nullptr on the short card
    [[nodiscard]] QLabel* portraitLabel() const { return m_portraitLabel; }
    /// @brief The name
    [[nodiscard]] QLineEdit* nameEdit() const { return m_nameEdit; }
    /// @brief In short
    [[nodiscard]] QPlainTextEdit* shortEdit() const { return m_shortEdit; }
    /// @brief The kind with the value of the field beside it: "Character · main"; full card
    [[nodiscard]] QLabel* subtitleLabel() const { return m_subtitleLabel; }
    /// @brief The color of the card; full card
    [[nodiscard]] QToolButton* colorButton() const { return m_colorButton; }
    /// @brief The gear: Settings > Cards
    [[nodiscard]] QToolButton* settingsButton() const { return m_settingsButton; }
    /// @brief Open Card; short card
    [[nodiscard]] QPushButton* openButton() const { return m_openButton; }
    /// @brief The writer's own fields; full card
    [[nodiscard]] OwnFieldsBox* ownFields() const { return m_ownFields; }
    /// @brief The group of the long description; full card
    [[nodiscard]] QGroupBox* descriptionGroup() const { return m_descriptionGroup; }
    /// @brief The group of the short card, "Character Information"; short card
    [[nodiscard]] QGroupBox* infoGroup() const { return m_infoGroup; }
    /// @brief The control of field @p fieldId; nullptr when the card does not show it
    [[nodiscard]] QWidget* fieldEditor(const QString& fieldId) const {
        return m_editors.value(fieldId);
    }
    /// @brief The menu of the portrait, filled when it opens
    [[nodiscard]] QMenu* portraitMenu() const { return m_portraitMenu; }
    /// @brief The relations with the other cards
    [[nodiscard]] RelationsBox* relationsBox() const { return m_relations; }
    /// @brief Relation... of the bar: a new relation; full card
    [[nodiscard]] QToolButton* relationButton() const { return m_relationButton; }
    /// @brief Fields... of the bar: the window Card Fields of the kind of the card; full card
    [[nodiscard]] QToolButton* fieldsButton() const { return m_fieldsButton; }
    /// @brief The tabs of the full card with LAYOUT_TABS: General, Description, Relations,
    /// Chapters and Materials; nullptr with the columns or on the short card
    [[nodiscard]] QTabWidget* tabs() const { return m_tabs; }
    /// @brief Find in Book of the bar: the name of the card in the Search panel; full card
    [[nodiscard]] QToolButton* findButton() const { return m_findButton; }
    /// @brief The chapters the card is in; full card
    [[nodiscard]] CardChaptersBox* chaptersBox() const { return m_chapters; }
    /// @brief The materials linked with the card; full card
    [[nodiscard]] LinkedMaterialsBox* materialsBox() const { return m_materials; }
    /// @brief The declension of the name of the card and its other names
    [[nodiscard]] CardNameBox* nameBox() const { return m_nameBox; }

public slots:
    /// @brief Make picture material @p imageId the portrait of the card, first of its portraits,
    /// and link it with the card
    void setPortrait(const QString& imageId);

    /// @brief Add the picture of file @p path to the materials, linked with the card, and make
    /// it the portrait
    void addPortraitFile(const QString& path);

    /// @brief What was dropped on the card at @p at (in its coordinates): a picture on the
    /// portrait is the portrait (addPortraitFile()); else each of them is a new material linked
    /// with the card (requestAddMaterials())
    /// @return Whether it took them: the card is open in a book that can change
    bool dropMaterials(const IncomingMaterials& incoming, const QPoint& at);

    /// @brief Take out the portrait shown; its picture stays in the materials
    void removePortrait();

    /// @brief Put a portrait of the card together in the window Portrait
    /// @param index The portrait put together from parts to change; another one: a new one
    void composePortrait(qsizetype index);

    /// @brief Show the portrait @p step portraits after the one shown (before for a negative
    /// one), around the end
    void showOtherPortrait(int step);

    /// @brief Make the portrait shown the main one of the card, first of its portraits
    void setMainPortrait();

    /// @brief Save the portrait shown, put together from parts, as a picture in the materials,
    /// linked with the card
    void savePortraitPicture();

    /// @brief Open the color window for the color of the card
    void chooseColor();

    /// @brief Open the window Card Fields at the kind of the card, which saves the fields
    /// (dialogs::editCardFields())
    void editFields();

signals:
    /// @brief Open the full card of @p elementId
    void requestOpenCard(const QString& elementId);

    /// @brief Show card @p elementId in the Navigator, and its short card: the other card of a
    /// relation of the short card
    void requestSelectCard(const QString& elementId);

    /// @brief Card @p elementId was made with a relation: the Navigator shows it
    void cardAdded(const QString& elementId);

    /// @brief A relation was added on the card (RelationsBox::relationAdded())
    void relationAdded(kalahari::gui::RelationsBox* box, const QString& cardId,
                       const QString& otherId, const QString& relationId);

    /// @brief Open Settings > Cards
    void requestSettings();

    /// @brief The name of card @p elementId changed: the Navigator and the tabs show it
    void titleChanged(const QString& elementId);

    /// @brief Material @p materialId was added for the card (its portrait from a file): the
    /// Navigator shows it
    void materialAdded(const QString& materialId);

    /// @brief Add the materials @p incoming, dropped on the card, linked with card @p link
    void requestAddMaterials(const kalahari::gui::IncomingMaterials& incoming,
                             const QString& link);

    /// @brief Open chapter @p elementId: a chapter the card is in
    void requestOpenChapter(const QString& elementId);

    /// @brief Open material @p elementId, linked with the card
    void requestOpenMaterial(const QString& elementId);

    /// @brief Search the texts of the book for the name of card @p elementId: all its forms
    /// and its other names
    void requestFindInBook(const QString& elementId);

    /// @brief The window "Name" of the book's dictionary for the name of card @p elementId
    void requestNameWindow(const QString& elementId);

    /// @brief Another name for card @p elementId
    void requestOtherName(const QString& elementId);

protected:
    /// @brief The keys of the portrait, the gear at the title of the group, the lines saved
    /// when they lose the keys, the names suggested when a line gets them
    bool eventFilter(QObject* watched, QEvent* event) override;
    /// @brief Another font: the name of the full card follows it
    void changeEvent(QEvent* event) override;
    /// @brief Files, web addresses and pictures can be dropped on the card
    void dragEnterEvent(QDragEnterEvent* event) override;
    /// @brief What is dropped: dropMaterials()
    void dropEvent(QDropEvent* event) override;

private:
    /// @brief The header of the full card: the portrait, the name, the kind and the color, In
    /// short; the bar with the gear over the data, which scroll
    void createFullLayout();

    /// @brief The group of the short card: the portrait, the name and the field beside the
    /// kind, In short, the fields; the gear at its title, Open Card under it
    void createShortLayout();

    /// @brief The parts of the full card under its header, as LAYOUT_SETTING has them: the
    /// data beside the description, relations, chapters and materials, or on tabs
    void placeBody();

    /// @brief The parts of the full card on the tabs General, Description, Relations,
    /// Chapters and Materials, in m_body
    void placeOnTabs();

    /// @brief The data of the full card beside its description, the relations, the chapters
    /// and the materials, in m_body
    void placeInColumns();

    /// @brief A setting of the cards changed (@p key): the layout, the portrait
    void takeSetting(const std::string& key);

    /// @brief The name, In short, the kind and the color of @p element, or the title of the
    /// group of the short card
    void showHeader(const core::ProjectElement& element);

    /// @brief The icon of the kind of @p element, beside the kind; full card
    void showKindIcon(const core::ProjectElement& element);

    /// @brief The fields of the cards of @p kind in the book (core::ProjectManager::
    /// cardFields()) in the form, those that this card shows
    void buildFields(const core::KindRef& kind);

    /// @brief No fields: those of another kind go
    void clearFields();

    /// @brief The keys go through the card as it reads: the gear, the portrait, the name, the
    /// color or @p besides (the field beside the kind), In short, @p fields, the own fields
    void orderKeys(const QList<QWidget*>& besides, const QList<QWidget*>& fields);

    /// @brief The control of @p field, which saves its value
    QWidget* createEditor(const core::CardField& field);

    /// @brief Show the values of @p element in the controls of the fields; the one with the
    /// keys keeps what is typed in it
    void fillFields(const core::ProjectElement& element);

    /// @brief Show the portrait of @p element; read again only when it changed
    void showPortrait(const core::ProjectElement& element);

    /// @brief Show the color of @p element on its button
    void showColor(const core::ProjectElement& element);

    /// @brief Fill the menu of the portrait as it opens
    void fillPortraitMenu();

    /// @brief Fill @p pictures with the pictures of the materials, those of the card first;
    /// @p current, the portrait shown, is checked
    void fillPictures(QMenu* pictures, const QString& current);

    /// @brief Compose Portrait... at the top of the menu of the portrait of @p element, a
    /// character
    void addComposeAction(const core::ProjectElement& element);

    /// @brief The submenu of the portraits of the card of @p element and Save Portrait as a
    /// Picture
    void addPortraitsMenu(const core::ProjectElement& element);

    /// @brief The arrows under the portrait of the full card and the label between them, in
    /// @p parent
    [[nodiscard]] QWidget* portraitArrows(QWidget* parent);

    /// @brief The arrows under the portrait of the full card, for the portraits of @p element
    void showPortraitArrows(const core::ProjectElement& element);

    /// @brief Add picture @p image to the materials, linked with the card, titled @p title
    /// @return Its id; empty when it could not be added (said so)
    QString addPicture(const QImage& image, const QString& title);

    /// @brief Choose the file of a new portrait in the system window
    void choosePortraitFile();

    /// @brief Add picture @p material to the materials, linked with the card, and make it the
    /// portrait
    void addPortrait(core::NewMaterial material);

    /// @brief One picture dropped on the portrait, a file or a picture of the clipboard of a
    /// program, becomes the portrait
    /// @return Whether it did; false for anything else
    bool dropPortrait(const IncomingMaterials& incoming);

    /// @brief Set as Portrait in @p menu, the menu of material @p materialId of the card,
    /// when it is a picture
    void addPortraitAction(QMenu* menu, const QString& materialId);

    /// @brief Link picture material @p imageId with the card, when it is not
    /// @return false when it is no material, or the link could not be saved (said so)
    bool linkWithCard(const QString& imageId);

    /// @brief Save the name from its field
    void saveName();

    /// @brief Save the short description from its field
    void saveShort();

    /// @brief Save @p value as the value of field @p fieldId
    void saveValue(const QString& fieldId, const QString& value);

    /// @brief Save @p text as the text of field @p fieldId of the type "card": the name of a
    /// card is the relation with it (core::ProjectManager::setCardFieldText())
    void saveCardText(const QString& fieldId, const QString& text);

    /// @brief Save what @p watched, which lost the keys, has: In short or a field of lines
    void saveFocused(const QObject* watched);

    /// @brief Give the line @p watched of a field of the type "card", which got the keys, the
    /// names of the cards as they are now
    void fillSuggestions(const QObject* watched);

    /// @brief The list of all the cards under the line @p line of a field of the type "card":
    /// its arrow, a click in it or Alt+Down (test of 22.11); typing narrows it
    void showAllCards(QLineEdit* line);

    /// @brief A click or Alt+Down (@p event) in the line @p line of a field of the type "card"
    /// shows the list of all the cards (showAllCards())
    /// @return Whether @p event is done with: Alt+Down is; the click goes on to the line
    bool openCardList(QLineEdit* line, const QEvent* event);

    /// @brief Give the card the data @p card, saying so when it cannot be saved
    void saveCard(const core::CardData& card);

    /// @brief The names of the cards that the line of field @p fieldId, of the type "card",
    /// suggests: the cards of its kind, without this one
    [[nodiscard]] QStringList suggestedCards(const QString& fieldId) const;

    /// @brief The name of the full card larger than the text, in the font of the card
    void fitNameFont();

    bool m_full = false;
    QString m_elementId;
    QString m_kindKey;          ///< The kind whose fields the form has: "kalahari.base:item"
    QString m_portraitKey;      ///< What the portrait shown was drawn from
    qsizetype m_shownPortrait = 0;  ///< Which of the portraits of the card is shown
    bool m_updating = false;    ///< The fields are being filled: no saving
    QHash<QString, QWidget*> m_editors;  ///< Field id -> its control
    QHash<const QObject*, QString> m_fieldOf;  ///< A control of lines or of a card -> its field

    QGroupBox* m_infoGroup = nullptr;      ///< Short card: its group, "Character Information"
    QToolButton* m_portrait = nullptr;
    QMenu* m_portraitMenu = nullptr;
    QToolButton* m_previousPortrait = nullptr;  ///< Full card: the portrait before
    QToolButton* m_nextPortrait = nullptr;      ///< Full card: the portrait after
    QLabel* m_portraitLabel = nullptr;          ///< Full card: the label of the portrait shown
    QWidget* m_portraitArrows = nullptr;        ///< Full card: the arrows and the label
    QLineEdit* m_nameEdit = nullptr;
    QLabel* m_kindIcon = nullptr;          ///< Full card: the icon of the kind
    QLabel* m_subtitleLabel = nullptr;
    QToolButton* m_colorButton = nullptr;
    QToolButton* m_settingsButton = nullptr;
    QPlainTextEdit* m_shortEdit = nullptr;
    QVBoxLayout* m_subtitleLayout = nullptr;  ///< Short card: the field beside the kind
    QFormLayout* m_form = nullptr;            ///< The fields
    QWidget* m_fieldsBox = nullptr;           ///< What holds the fields: "Data" on the full card
    OwnFieldsBox* m_ownFields = nullptr;
    QPushButton* m_openButton = nullptr;
    QGroupBox* m_descriptionGroup = nullptr;  ///< Full card: where the long description goes
    QWidget* m_description = nullptr;         ///< Full card: the long description, in its group
    RelationsBox* m_relations = nullptr;
    QToolButton* m_relationButton = nullptr;  ///< Full card: Relation... of the bar
    QToolButton* m_fieldsButton = nullptr;    ///< Full card: Fields... of the bar
    QWidget* m_body = nullptr;          ///< Full card: the parts under the header
    QWidget* m_dataColumn = nullptr;    ///< Full card: the data, the declension, own fields
    QTabWidget* m_tabs = nullptr;       ///< Full card with LAYOUT_TABS: the tabs of the parts
    bool m_hasTabs = false;             ///< Full card: the parts are on tabs
    int m_settingsListener = 0;         ///< core::SettingsManager::subscribe() id
    QToolButton* m_findButton = nullptr;      ///< Full card: Find in Book of the bar
    CardChaptersBox* m_chapters = nullptr;    ///< Full card: the chapters of the card
    LinkedMaterialsBox* m_materials = nullptr;  ///< Full card: the materials of the card
    CardNameBox* m_nameBox = nullptr;         ///< The declension of the name
    core::ProjectManager& m_book;             ///< The book of its window
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_CARD_PAGE_H
