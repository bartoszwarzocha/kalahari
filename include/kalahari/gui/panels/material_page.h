// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_page.h
/// @brief The card of a material, short in the Properties panel and full on a tab of its own

#ifndef KALAHARI_GUI_PANELS_MATERIAL_PAGE_H
#define KALAHARI_GUI_PANELS_MATERIAL_PAGE_H

#include "kalahari/core/book_project.h"
#include "kalahari/gui/material_source.h"

#include <QGroupBox>
#include <QImage>
#include <QPixmap>
#include <QScrollArea>
#include <QSet>
#include <QString>
#include <QWidget>

#include <functional>
#include <string>

class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QToolButton;
class QTreeWidget;
class QVBoxLayout;

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

namespace kalahari::gui {

class OwnFieldsBox;
class BibliographyEntryBox;
class BookmarksBox;
class QuoteSourceBox;
class SourceDescriptionBox;
class SourceQuotesBox;
struct MaterialFile;

/// @brief The card of a material: short in the Properties panel, what the writer checks and
/// changes while writing; full on a tab beside the chapters (MaterialCardPanel), the place to
/// work on it
///
/// - What it comes from (materialSourceOf()):
///   - a file: its picture across the card (a click opens its preview), or the icon of its
///     kind for a file that is no picture, and a sentence when the program cannot show the
///     picture; under it the file's name, format, size in pixels and on the disk; Preview and
///     System Program open the material in the two ways, whatever the setting;
///   - a web page: its icon and host; Open in Browser and Copy Address;
///   - a picture on the web: the picture of its copy in the book, as of a file, with Preview;
///     without a copy a sentence, and Save Copy unless the setting of the downloads says
///     never (MaterialDownloader); Open in Browser either way;
///   - neither a file nor an address: a sentence, as its description and own fields tell
///     where it comes from.
/// - Its title, its file (the copy of a picture on the web) and its address.
/// - Its description, saved when the field loses the keys.
/// - The writer's own fields: a name and a value each, in the writer's order. "+" or Insert
///   adds one with the keys in its name, Tab goes to its value, F2 edits a cell, "-" or Delete
///   takes it out (asking when it has a value). The names of the fields of the other
///   elements are suggested.
/// - Its links: the elements and sections it is about. "+" or Insert opens Link, a node of the
///   Navigator dropped on the list links it, "-" or Delete takes a link out without asking
///   (nothing is deleted), and a double-click or Enter opens the element linked.
///
/// Every change is saved at once in the .klh file, and changed() tells the other cards of the
/// material. A book open read-only shows it all and changes nothing.
///
/// A material of the cover (CoverNames::isCoverMaterial()) has more: a text (a description,
/// a tagline, an opinion, a note) is written in the field of the description, named Text, with
/// its characters and words under it and, but for a note, a bar of its target length
/// (core::CoverMaterial::targetOf()), which takes the warning color of the theme past the
/// target. The group of the data of the cover chooses its part (among the texts or among the
/// pictures), its place on the cover and its state, and has the fields of its part: of an
/// opinion its author, who the author is, its source, date and the consent to print it; of a
/// design its author and date; of a reference picture its author or source, license and what
/// it is about. On the full card the text has its own target, and an opinion shows how the
/// cover prints it.
///
/// A material that can be a source (SourceNames::canDescribe(): a publication, a document, a
/// web page, a recording) has on the full card its bibliographic description and its entry in
/// the bibliography (SourceDescriptionBox, BibliographyEntryBox), and once it is a source the
/// quotes from it (SourceQuotesBox); the short card shows its entry in the style of the book.
/// A PDF has its bookmarks (BookmarksBox). The description of a quote is its words, and the
/// group under them says where it comes from (QuoteSourceBox).
///
/// The full card has the same parts: its picture larger, the description beside the data of
/// the cover and the own fields, higher, and the links under them.
class MaterialPage : public QWidget {
    Q_OBJECT

public:
    /// @brief Height of the picture at most
    static constexpr int MAXIMUM_THUMBNAIL_HEIGHT = 220;

    /// @brief Height of the picture of the full card at most
    static constexpr int MAXIMUM_FULL_THUMBNAIL_HEIGHT = 360;

    /// @brief The card; @p full: the full card, else the short one
    explicit MaterialPage(core::ProjectManager& book, QWidget* parent = nullptr, bool full = false);
    /// @note What a field does while the card is destroyed (a title losing the keys) does not
    /// reach the card
    ~MaterialPage() override;

    MaterialPage(const MaterialPage&) = delete;
    MaterialPage& operator=(const MaterialPage&) = delete;
    MaterialPage(MaterialPage&&) = delete;
    MaterialPage& operator=(MaterialPage&&) = delete;

    /// @brief Whether it is the full card
    [[nodiscard]] bool isFull() const { return m_full; }

    /// @brief Show material @p elementId of the open book
    void showMaterial(const QString& elementId);

    /// @brief The material it shows
    [[nodiscard]] QString elementId() const { return m_elementId; }

    /// @brief Show the material again as the book has it; the field with the keys keeps what
    /// is typed in it
    void refresh();

    /// @brief Give the keys to the title
    void focusFirstField();

    /// @brief The picture of the material, which opens its preview
    [[nodiscard]] QToolButton* thumbnail() const { return m_thumbnail; }
    /// @brief Why the material shows no picture; hidden when it does
    [[nodiscard]] QLabel* thumbnailProblem() const { return m_thumbnailProblem; }
    /// @brief The line under the picture: the file's name, the page's host, or the cover's part
    [[nodiscard]] QLabel* fileLabel() const { return m_fileLabel; }
    /// @brief The button Preview
    [[nodiscard]] QPushButton* previewButton() const { return m_previewButton; }
    /// @brief The button System Program
    [[nodiscard]] QPushButton* systemButton() const { return m_systemButton; }
    /// @brief The button Open in Browser
    [[nodiscard]] QPushButton* browserButton() const { return m_browserButton; }
    /// @brief The button Copy Address
    [[nodiscard]] QPushButton* copyAddressButton() const { return m_copyAddressButton; }
    /// @brief The button Save Copy, which downloads a picture from the web into the book
    [[nodiscard]] QPushButton* saveCopyButton() const { return m_saveCopyButton; }
    /// @brief The field Title
    [[nodiscard]] QLineEdit* titleEdit() const { return m_titleEdit; }
    /// @brief The file of the material in the folder of the book (File)
    [[nodiscard]] QLabel* pathLabel() const { return m_pathLabel; }
    /// @brief The web address of the material (Address)
    [[nodiscard]] QLabel* addressLabel() const { return m_addressLabel; }

    /// @brief Something for material @p elementId is being downloaded from its address, or no
    /// longer: Save Copy of its card waits for it
    void setDownloading(const QString& elementId, bool downloading);

    /// @brief Give the keys to the description
    void focusDescription();
    /// @brief The field of the description
    [[nodiscard]] QPlainTextEdit* descriptionEdit() const { return m_descriptionEdit; }
    /// @brief The table of the material's own fields
    [[nodiscard]] QTableWidget* fieldsTable() const;
    /// @brief The button that adds an own field
    [[nodiscard]] QToolButton* addFieldButton() const;
    /// @brief The button that removes the own field chosen
    [[nodiscard]] QToolButton* removeFieldButton() const;
    /// @brief The list of the material's links
    [[nodiscard]] QTreeWidget* linksList() const { return m_linksList; }
    /// @brief The button Link... (Insert)
    [[nodiscard]] QToolButton* addLinkButton() const { return m_addLinkButton; }
    /// @brief The button Remove Link (Delete)
    [[nodiscard]] QToolButton* removeLinkButton() const { return m_removeLinkButton; }

    /// @brief The group of the description, named Text for a text of the cover
    [[nodiscard]] QGroupBox* descriptionGroup() const { return m_descriptionGroup; }
    /// @brief The characters and words of a text of the cover
    [[nodiscard]] QLabel* countsLabel() const { return m_countsLabel; }
    /// @brief The target of a text of the cover, or how much it is past it
    [[nodiscard]] QLabel* targetLabel() const { return m_targetLabel; }
    /// @brief The length of a text of the cover against its target
    [[nodiscard]] QProgressBar* targetBar() const { return m_targetBar; }
    /// @brief The own target of a text of the cover; nullptr on the short card
    [[nodiscard]] QSpinBox* targetSpin() const { return m_targetSpin; }
    /// @brief How the cover prints an opinion; nullptr on the short card
    [[nodiscard]] QLabel* printedLabel() const { return m_printedLabel; }
    /// @brief The data of a material of the cover; hidden for other materials
    [[nodiscard]] QGroupBox* coverGroup() const { return m_coverGroup; }
    /// @brief The volume of a series it is for, or the whole series; hidden in a book that
    /// is no series
    [[nodiscard]] QComboBox* coverVolumeBox() const { return m_coverVolumeBox; }
    /// @brief The kind of a material of the cover (Kind)
    [[nodiscard]] QComboBox* coverPartBox() const { return m_coverPartBox; }
    /// @brief Its place on the cover (Place on the cover)
    [[nodiscard]] QComboBox* coverPlaceBox() const { return m_coverPlaceBox; }
    /// @brief Its state: a draft, chosen or rejected (State)
    [[nodiscard]] QComboBox* coverStateBox() const { return m_coverStateBox; }
    /// @brief The consent to print an opinion (Consent to print)
    [[nodiscard]] QComboBox* coverConsentBox() const { return m_coverConsentBox; }
    /// @brief Who wrote the opinion, made the design or the picture (Author)
    [[nodiscard]] QLineEdit* coverAuthorEdit() const { return m_coverAuthorEdit; }
    /// @brief Who the author of an opinion is (Who they are)
    [[nodiscard]] QLineEdit* coverRoleEdit() const { return m_coverRoleEdit; }
    /// @brief Where an opinion comes from, or the source of a picture (Source)
    [[nodiscard]] QLineEdit* coverSourceEdit() const { return m_coverSourceEdit; }
    /// @brief When an opinion or a design was made (Date)
    [[nodiscard]] QLineEdit* coverDateEdit() const { return m_coverDateEdit; }
    /// @brief The license of a reference picture (License)
    [[nodiscard]] QLineEdit* coverLicenseEdit() const { return m_coverLicenseEdit; }
    /// @brief What a reference picture shows for the cover (About)
    [[nodiscard]] QLineEdit* coverAboutEdit() const { return m_coverAboutEdit; }
    /// @brief Of a note about the author: takes the text of the note About the Author of the
    /// back part of the book
    [[nodiscard]] QPushButton* bioButton() const { return m_bioButton; }

    /// @brief The bibliographic description; nullptr on the short card
    [[nodiscard]] SourceDescriptionBox* sourceBox() const { return m_sourceBox; }
    /// @brief The entry in the bibliography: in every style on the full card, in that of the
    /// book on the short one
    [[nodiscard]] BibliographyEntryBox* entryBox() const { return m_entryBox; }
    /// @brief The bookmarks of a PDF
    [[nodiscard]] BookmarksBox* bookmarksBox() const { return m_bookmarksBox; }
    /// @brief The quotes from a source; nullptr on the short card
    [[nodiscard]] SourceQuotesBox* quotesBox() const { return m_quotesBox; }
    /// @brief Where a quote comes from
    [[nodiscard]] QuoteSourceBox* quoteBox() const { return m_quoteBox; }

public slots:
    /// @brief Add a field at the end, with the keys in its name
    void addField();

    /// @brief Take out the current field, asking when it has a value
    void removeField();

    /// @brief Open Link on the current link and link what is checked there, as it is set
    /// there
    void editLinks();

    /// @brief Link the elements and sections @p links too, after the links it has; each new
    /// one gets the role its kind suggests (core::ProjectManager::newLink())
    void addLinks(const QStringList& links);

    /// @brief Take out the current link
    void removeLink();

signals:
    /// @brief Open the material's preview
    void requestPreview(const QString& elementId);

    /// @brief Open the material in the program the system gives its file
    void requestOpenWithSystem(const QString& elementId);

    /// @brief Open what link @p link names: an element, or the section in the Navigator
    void requestOpenLink(const QString& link);

    /// @brief The title of material @p elementId changed: the Navigator shows it
    void titleChanged(const QString& elementId);

    /// @brief Open the address of the material in the system's browser
    void requestOpenInBrowser(const QString& elementId);

    /// @brief Download the picture of the material's address for its copy in the book
    void requestSaveCopy(const QString& elementId);

    /// @brief Material @p elementId changed on this card: its title, description, fields or
    /// links; its other cards show it
    void changed(const QString& elementId);

    /// @brief A sentence for the status bar, such as that the address was copied
    void message(const QString& text);

    /// @brief Open the full card of material @p elementId: the source of a quote, a quote
    void requestOpenCard(const QString& elementId);

    /// @brief Make a new quote from source @p sourceId
    void requestNewQuote(const QString& sourceId);

    /// @brief Open the settings of the sources (Settings > Materials)
    void requestSourceSettings();

    /// @brief Show page @p page of the file of material @p elementId in its preview
    void requestShowPage(const QString& elementId, const QString& page);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    /// @brief The group of where the material comes from: its picture, the ways of opening it,
    /// its title, file and address
    void createInfoGroup();

    /// @brief The buttons that open the material in its ways, in @p layout of the info group
    void createOpenButtons(QVBoxLayout* layout);

    /// @brief The rows of the title, the file and the address, in @p layout of the info group
    void createSourceRows(QVBoxLayout* layout);

    /// @brief The group of the description, with the counter and the note About the Author of
    /// a text of the cover
    void createDescriptionGroup();

    /// @brief The characters, words and target of a text of the cover, in @p layout
    void createCounter(QVBoxLayout* layout);

    /// @brief The own target of a text of the cover and how the cover prints an opinion, in
    /// @p layout of the counter; full card only
    void createTargetRow(QVBoxLayout* layout);

    /// @brief The button that takes the note About the Author of the book, in @p layout
    void createBioRow(QVBoxLayout* layout);

    /// @brief The group of the links
    QGroupBox* createLinksGroup();

    /// @brief Put the groups on the card: two columns under the info group on the full card,
    /// one column on the short one; the group of the links @p links under them all
    void layOutGroups(QGroupBox* links);

    /// @brief The card follows the icons, the links changed elsewhere and the settings
    void connectChanges();

    /// @brief Show what setting @p key changed: the unit and targets of the texts of the
    /// cover, the style of the bibliography, the paragraphs of the links
    void applySetting(const std::string& key);

    /// @brief The picture at the width of the panel, or the icon of the file's kind
    /// @return Why the picture cannot be read; empty when it was read or is no picture. The
    /// program does not show a picture it cannot read.
    QString updateThumbnail();

    /// @brief The picture of the material fitted to the width of the card, read once for each
    /// file, turn and change of it; null when it cannot be read (m_thumbnailError says why)
    QPixmap fittedThumbnail();

    /// @brief The links of the material in the list
    void fillLinks(const core::ProjectElement& element);

    /// @brief Enter, Insert and Delete of the list of the links: @p event, a key of the list
    /// @return Whether the list took the key
    bool handleLinksKey(QEvent* event);

    /// @brief Save the title from its field
    void saveTitle();

    /// @brief Save the description from its field
    void saveDescription();

    /// @brief Save @p links as the links of the material
    void saveLinks(const QList<core::ElementLink>& links);

    /// @brief The buttons follow the rows and a book open read-only
    void updateButtons();

    /// @brief Show the source of @p element: its picture or icon, the sentence and the line
    /// under it, the buttons and the rows of the file and the address
    void showSource(const core::ProjectElement& element);

    /// @brief The sentence under the picture or the icon of @p element, with file @p file, and
    /// the line under it
    /// @return The sentence; empty when there is none
    QString showSourceLines(const core::ProjectElement& element, const MaterialFile& file);

    /// @brief The buttons that open @p element, with file @p file, in its ways; @p problem: the
    /// sentence under its picture
    void showOpenButtons(const core::ProjectElement& element, const MaterialFile& file,
                         const QString& problem);

    /// @brief The rows of the file and the address of @p element
    void showSourceRows(const core::ProjectElement& element);

    /// @brief The title, the name and the placeholder of the description: the text of a text
    /// of the cover, the words of quote @p element, else its description
    void showDescriptionTitle(const core::ProjectElement& element);

    /// @brief Copy the address of the material to the clipboard
    void copyAddress();

    /// @brief The group of the data of a material of the cover, with its fields
    void createCoverGroup();

    /// @brief The text, the data of the cover and their rows of @p element, a material of the
    /// cover or not
    void showCover(const core::ProjectElement& element);

    /// @brief The parts the part @p part of the material can change to, in their box
    void fillParts(const QString& part);

    /// @brief The fields of the data of the cover, as saved; read-only in a book open so
    void showCoverFields();

    /// @brief The rows of the data of the cover of part @p part
    void showCoverRows(const QString& part);

    /// @brief The own target of a text of part @p part in its box; full card only
    void showTarget(const QString& part);

    /// @brief The characters, words and target of the text being typed
    void updateCounter();

    /// @brief Save the data of the cover changed by @p change
    void saveCover(const std::function<void(core::CoverData&)>& change);

    /// @brief Save the part chosen in its box: a text that leaves the cover has no place and
    /// state, one that comes on it the place of its part
    void savePart();

    /// @brief Save the state chosen in its box (core::ProjectManager::setCoverState())
    void saveState();

    /// @brief Fill the box of the place with the places of the parts of the cover the book has
    /// for a material of @p part at @p place: the places of a part turned off greyed out, but
    /// the one it has
    void fillPlaces(const QString& part, const QString& place);
    /// @brief The places of the cover (or of the jacket: @p jacket) under the name of their part
    ///        in the box of the place, for a material of @p part at @p place (fillPlaces())
    void addPlaceGroup(bool jacket, const QString& part, const QString& place,
                       const core::CoverParts& parts);
    /// @brief Place @p each in the box of the place: greyed out on a part turned off (@p on
    ///        false) but for the material's own @p place, said so unless its part is (@p off)
    void addPlaceItem(const QString& each, const QString& place, bool on, bool off);

    /// @brief Put the text of the note About the Author of the back part of the book into the
    /// text of a note about the author of the cover
    void takeAboutAuthor();
    /// @brief Whether the book has a note About the Author to take, on the button of a bio
    void updateBioButton();

    /// @brief The volume of material @p element in its box, shown in a series
    void showVolume(const core::ProjectElement& element);

    /// @brief Save the volume chosen in its box (core::ProjectManager::setMaterialBook())
    void saveVolume();

    /// @brief Save the own target of the text from its box; 0: the target of its part
    void saveTarget();

    /// @brief The groups of a source and of a quote tell the card's changes and requests
    void connectSourceParts();

    /// @brief The groups of a source, of the bookmarks and of a quote that @p element has
    void showSourceParts(const core::ProjectElement& element);

    bool m_full = false;         ///< The full card
    QString m_elementId;
    MaterialSource m_source = MaterialSource::None;  ///< Where it comes from
    QString m_url;               ///< Its web address
    QSet<QString> m_downloading;  ///< The materials with a download on its way
    QString m_path;              ///< The file of the material
    int m_rotation = 0;          ///< The turn of its picture
    bool m_picture = false;      ///< Whether the program shows its picture
    QImage m_thumbnailPicture;   ///< The picture as read for the card, before it is fitted
    QString m_thumbnailKey;      ///< The file, turn and time of change it was read for
    QString m_thumbnailError;    ///< Why it could not be read
    bool m_updating = false;     ///< The fields are being filled: no saving

    QGroupBox* m_infoGroup = nullptr;
    QToolButton* m_thumbnail = nullptr;
    QLabel* m_thumbnailProblem = nullptr;
    QLabel* m_fileLabel = nullptr;
    QPushButton* m_previewButton = nullptr;
    QPushButton* m_systemButton = nullptr;
    QPushButton* m_browserButton = nullptr;
    QPushButton* m_copyAddressButton = nullptr;
    QPushButton* m_saveCopyButton = nullptr;
    QFormLayout* m_form = nullptr;
    QLineEdit* m_titleEdit = nullptr;
    QLabel* m_pathLabel = nullptr;
    QLabel* m_addressLabel = nullptr;
    QPlainTextEdit* m_descriptionEdit = nullptr;
    OwnFieldsBox* m_fieldsBox = nullptr;
    QTreeWidget* m_linksList = nullptr;
    QLabel* m_noLinksLabel = nullptr;
    QToolButton* m_addLinkButton = nullptr;
    QToolButton* m_removeLinkButton = nullptr;
    int m_settingsListener = 0;  ///< core::SettingsManager::subscribe() id

    // A material of the cover
    bool m_cover = false;        ///< It is a material of the cover
    core::CoverData m_coverData; ///< Its data, as saved
    QGroupBox* m_descriptionGroup = nullptr;
    QWidget* m_counter = nullptr;  ///< The counts, the target and the bar
    QLabel* m_countsLabel = nullptr;
    QLabel* m_targetLabel = nullptr;
    QProgressBar* m_targetBar = nullptr;
    QWidget* m_targetRow = nullptr;  ///< The own target, with its note; full card only
    QSpinBox* m_targetSpin = nullptr;
    QLabel* m_targetUnit = nullptr;
    QLabel* m_printedLabel = nullptr;
    QWidget* m_bioRow = nullptr;        ///< Of a note about the author: the text of the book's
    QPushButton* m_bioButton = nullptr; ///< note About the Author, taken once
    QGroupBox* m_coverGroup = nullptr;
    QFormLayout* m_coverForm = nullptr;
    QComboBox* m_coverVolumeBox = nullptr;
    QComboBox* m_coverPartBox = nullptr;
    QComboBox* m_coverPlaceBox = nullptr;
    QComboBox* m_coverStateBox = nullptr;
    QLineEdit* m_coverAuthorEdit = nullptr;
    QLineEdit* m_coverRoleEdit = nullptr;
    QLineEdit* m_coverSourceEdit = nullptr;
    QLineEdit* m_coverDateEdit = nullptr;
    QComboBox* m_coverConsentBox = nullptr;
    QLineEdit* m_coverLicenseEdit = nullptr;
    QLineEdit* m_coverAboutEdit = nullptr;

    // A source, a PDF, a quote
    SourceDescriptionBox* m_sourceBox = nullptr;  ///< Full card only
    BibliographyEntryBox* m_entryBox = nullptr;
    BookmarksBox* m_bookmarksBox = nullptr;
    SourceQuotesBox* m_quotesBox = nullptr;       ///< Full card only
    QuoteSourceBox* m_quoteBox = nullptr;
    core::ProjectManager& m_book;  ///< The book of its window
};

/// @brief The full card of a material on a tab beside the chapters (MaterialPage): the place to
/// work on a material, such as a quotation copied out or the notes of a talk
///
/// The card fills the whole width of the tab. The tab has the material's id in its "elementId"
/// property and the id of its icon in "tabIconId", as the other tabs of the book's elements.
class MaterialCardPanel : public QScrollArea {
    Q_OBJECT

public:
    /// @brief The card of material @p elementId of the open book
    explicit MaterialCardPanel(core::ProjectManager& book, const QString& elementId,
                               QWidget* parent = nullptr);

    /// @brief The material it shows
    [[nodiscard]] QString elementId() const;

    /// @brief The card
    [[nodiscard]] MaterialPage* page() const { return m_page; }

    /// @brief Show the material again as the book has it, and its icon in "tabIconId"
    void refresh();

private:
    MaterialPage* m_page = nullptr;
    core::ProjectManager& m_book;  ///< The book of its window
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_MATERIAL_PAGE_H
