// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_type_package.h
/// @brief Book type packages: element kinds, structure and styles of a book type, as data
///
/// A book type (novel, screenplay, poetry collection...) is a package: a folder with a
/// manifest, booktype.json, and optional files next to it (styles, templates). The program
/// knows only three forms of elements and four places in a project; the names of types and
/// kinds and their rules come from packages. Built-in packages and add-ons have one format.
///
/// booktype.json:
/// @code{.json}
/// {
///   "format": 1,
///   "id": "kalahari.novel",
///   "version": "1.0",
///   "role": "type",
///   "name": { "pl": "Powieść", "en": "Novel" },
///   "description": { "pl": "...", "en": "..." },
///   "icon": "template.novel",
///   "uses": ["kalahari.base"],
///   "kinds": {
///     "prologue": { "form": "text", "places": ["main"], "limit": 1,
///                   "name": { "pl": "Prolog", "en": "Prologue" },
///                   "plural": { "pl": "Prologi", "en": "Prologues" },
///                   "words": {
///                     "pl": { "gender": "masculine", "singular": "prolog",
///                             "plural": "prologi", "genitive": "prologu",
///                             "accusative": "prolog", "locative": "prologu",
///                             "genitivePlural": "prologów" },
///                     "en": { "singular": "prologue", "plural": "prologues",
///                             "indefinite": "a prologue" } } }
///   },
///   "front":    ["title_page", "copyright", "dedication", "motto", "toc", "preface"],
///   "main":     ["prologue", "part", "chapter", "epilogue"],
///   "back":     ["afterword", "acknowledgments", "glossary", "about_author", "toc"],
///   "workshop": ["mindmap", "timeline", "character", "location", "item", "work_note", "quote"],
///   "primary":  "chapter",
///   "start":    ["title_page", "chapter"],
///   "styles":   "styles.json",
///   "publishingTemplates": [ { "id": "one_page", "part": "synopsis", ... } ]
/// }
/// @endcode
///
/// - "publishingTemplates": the templates of the texts for publishers that books of the type
///   offer: of a synopsis with its points, of a sentence about the book with its pattern
///   (PublishingTemplate, publishing_texts.h).
/// - "role": "type" is a book type of the New Book window; "shared" is a package of kinds and
///   styles that types use ("kalahari.base").
/// - "uses": packages whose kinds and styles this package uses. A kind or style of the package
///   itself replaces one with the same id from a package it uses.
/// - "front", "main", "back", "workshop": kinds offered in the front, main and back part of the
///   book and in the Workshop, in this order.
/// - "primary": the main text kind (chapter, story, poem), "start": kinds a new book starts with.
/// - "partsLayer" (types only, true when missing): whether a new book of the type shows its
///   front, main and back parts; without them, the elements of all three are right in the book.
/// - The lists, "primary" and "start" can name a kind of another package without using it:
///   "kalahari.nonfiction:bibliography". Such a reference takes the kind alone; the styles of
///   its package do not become styles of this package.
///
/// A kind (rodzaj): "form" ("text", "group" or "window"), "name" and "plural", "words" (the
/// forms of the name in the program's sentences, by language: the singular and the plural as
/// in the middle of a sentence, the cases that the language has, "indefinite" with an
/// indefinite article and "gender": "masculine", "feminine", "neuter" or "plural" for a name
/// plural in form; see kind_words.h),
/// "icon", "places" (front, main, back, workshop or ids of group kinds it can be inside; in a
/// part of the book whose list in its package does not name it, an element of the kind is
/// moved, not added: a chapter goes to the front section, but is added to the main one), "limit"
/// (most elements of the kind in a book), "title" (default title, "%n" is the number) with
/// "numbering" ("arabic" or "roman"), "template" (text kinds: a .kchapter file whose text a
/// new element starts with; "{title}" and "{author}" in it become the book's title and
/// author), "position" (kinds of the main part: "start" for a kind that opens the story, like
/// a prologue, "end" for one that closes it, like an epilogue), "first" (true for a kind that
/// opens its section, like the title page: nothing is moved or added before its element),
/// "firstPage" (the page of a printed book its elements start on, "right", "left" or "next";
/// without it, as Settings say: page_start.h),
/// "editor", "generated" and "settings" (window kinds; a text kind can have the editor
/// "card": its elements are cards, such as of characters, whose text is the long
/// description), "fields" (kinds of cards: the fields of their cards, see below),
/// "chapterRoles" (kinds of cards: how their cards are in a chapter, among "pov" (the point of
/// view), "appears", "mentioned" and "setting" (where the chapter takes place); without it,
/// "appears" and "mentioned"), "workshopGroup" (kinds of the
/// Workshop: "libraries", the group they go to when the Workshop is grouped, or "resources",
/// the Materials of the Workshop, where they always are), "retired" (true for a kind of earlier
/// versions: the elements of books saved with it are read, but it is offered nowhere).
///
/// The fields of the cards of a kind, in the order of the card:
/// @code{.json}
/// "fields": [
///   { "id": "role", "type": "choice", "name": { "pl": "Rola", "en": "Role" },
///     "show": ["card", "properties", "list"], "subtitle": true,
///     "choices": [ { "id": "main", "name": { "pl": "główna", "en": "main" } } ] },
///   { "id": "origin", "type": "card", "card": "location",
///     "name": { "pl": "Pochodzenie", "en": "Origin" } }
/// ]
/// @endcode
/// "type" is "text" (when missing), "longText", "choice" (with "choices") or "card" (with
/// "card", the id of a kind of cards of the package); "show" lists where the field is shown:
/// "card" (the full card), "properties" (the short card of the Properties panel) and "list"
/// (a column of the list of cards); without "show" the field is hidden until the writer shows
/// it. "subtitle" (one field at most): its value stands beside the kind under the name.
///
/// styles.json has the fields of the paragraph_styles and character_styles tables of
/// project.db, with names in several languages and the style of the next paragraph:
/// @code{.json}
/// {
///   "paragraph_styles": [
///     { "id": "heading_1", "name": { "pl": "Nagłówek 1", "en": "Heading 1" },
///       "base_style": "normal", "next_style": "normal", "properties": { "fontSize": 20 } }
///   ],
///   "character_styles": [
///     { "id": "emphasis", "name": { "pl": "Wyróżnienie", "en": "Emphasis" },
///       "properties": { "italic": true } }
///   ]
/// }
/// @endcode

#ifndef KALAHARI_CORE_BOOK_TYPE_PACKAGE_H
#define KALAHARI_CORE_BOOK_TYPE_PACKAGE_H

#include <kalahari/core/kind_words.h>
#include <kalahari/core/localized_text.h>
#include <kalahari/core/page_start.h>
#include <kalahari/core/publishing_texts.h>

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <array>
#include <optional>

namespace kalahari::core {

/// @brief Place of an element in a book project
enum class BookPlace {
    Front,    ///< Front part of the book (title page, dedication...)
    Main,     ///< Main part of the book (chapters, parts...)
    Back,     ///< Back part of the book (afterword, acknowledgments...)
    Workshop  ///< Workshop: files that go with the book but not into it (notes, mind maps...)
};

/// @brief The front, main and back section of a book, in reading order
inline constexpr std::array<BookPlace, 3> BOOK_SECTIONS{BookPlace::Front, BookPlace::Main,
                                                        BookPlace::Back};

/// @brief All the places of a book project: its sections in reading order, then the workshop
inline constexpr std::array<BookPlace, 4> BOOK_PLACES{BookPlace::Front, BookPlace::Main,
                                                      BookPlace::Back, BookPlace::Workshop};

/// @brief Name of @p place in packages: "front", "main", "back" or "workshop"
QString bookPlaceName(BookPlace place);

/// @brief Place named @p name in packages, or nullopt when it is not a place
std::optional<BookPlace> bookPlaceFromName(const QString& name);

/// @brief Form of an element: what the program does with it
enum class ElementForm {
    Text,   ///< A .kchapter file opened in the text editor (chapter, poem, working note)
    Group,  ///< Elements grouped without a file of their own (part, cycle, episode)
    Window  ///< A file or settings opened in a window of its own (mind map, card, contents)
};

/// @brief Format of the number "%n" in a default title
enum class TitleNumbering {
    Arabic,  ///< "Chapter 3"
    Roman    ///< "Act III"
};

/// @brief Where the elements of a kind stand in the main part of the book
enum class KindPosition {
    Any,    ///< Where the writer puts them (chapters, parts)
    Start,  ///< At the start, before the other elements: a prologue
    End     ///< At the end, after the other elements: an epilogue
};

/// @brief Group of the Workshop that a kind goes to: Libraries when the Workshop is grouped,
/// Resources always
enum class WorkshopGroup {
    None,       ///< First level of the Workshop: mind maps, timelines, drafts...
    Libraries,  ///< Cards: characters, locations, items, sources
    Resources   ///< Materials, with the working notes: the node "Materials" of the Workshop
};

/// @brief Name of @p group in packages: "libraries" or "resources"; empty for None
QString workshopGroupName(WorkshopGroup group);

/// @brief Group named @p name in packages, or nullopt when it is not a group of the Workshop
std::optional<WorkshopGroup> workshopGroupFromName(const QString& name);

/// @brief Kind named in a package: by its id ("chapter"), or with the package whose kind it
/// is ("kalahari.nonfiction:bibliography")
struct KindReference {
    QString packageId;  ///< Empty for a kind named by its id alone
    QString kindId;     ///< Id of the kind, e.g. "bibliography"

    /// @brief Reference written as @p text, or nullopt when @p text is not one
    static std::optional<KindReference> parse(const QString& text);

    /// @brief "kalahari.nonfiction:bibliography", or the kind id alone without a package
    [[nodiscard]] QString toString() const;

    bool operator==(const KindReference&) const = default;
};

/// @brief What a field of the cards holds
enum class CardFieldType {
    Text,      ///< A line of text: age, job
    LongText,  ///< Several lines: appearance, character
    Choice,    ///< One of a list: role, gender
    Card       ///< The name of another card, of a kind given: the place of origin, the owner
};

/// @brief One of the values of a field of the cards with a list: "main" ("główna")
struct CardFieldChoice {
    QString id;          ///< Saved in the cards: "main"
    LocalizedText name;  ///< Shown: "Main", "Główna"

    bool operator==(const CardFieldChoice&) const = default;
};

/// @brief A field of the cards of a kind (character, location, item): its name, what it holds
/// and where it is shown
///
/// The cards keep the values by the field's id (ProjectElement::values).
struct CardField {
    QString id;                      ///< Unique among the fields of its kind: "role"
    LocalizedText name;              ///< "Role", "Rola"
    /// @brief What it holds
    CardFieldType type = CardFieldType::Text;
    QList<CardFieldChoice> choices;  ///< Choice: the values to choose from, in order
    QString cardKind;                ///< Card: the id of the kind of the cards it names
    QString relation;                ///< Card: the relation (CardRelation) the card it names
                                     ///< has with the card; empty: none
    bool onCard = false;             ///< Shown on the full card
    bool inProperties = false;       ///< Shown on the short card of the Properties panel
    bool inList = false;             ///< A column of the list of cards
    bool subtitle = false;           ///< Its value stands beside the kind under the name:
                                     ///< "Character · main"

    /// @brief The choice with id @p choiceId; nullptr when it has none
    [[nodiscard]] const CardFieldChoice* choice(const QString& choiceId) const;

    /// @brief Name of the type in packages: "text", "longText", "choice" or "card"
    static QString typeName(CardFieldType type);

    /// @brief Type named @p name in packages, or nullopt when it is not one
    static std::optional<CardFieldType> typeFromName(const QString& name);
};

/// @brief A relation between two cards that a package offers: "sibling", "owner"
///
/// A card linked with another card (ElementLink) with the id of a relation as the role says
/// what the other card is to it: "brother"; the other card shows the inverse relation of the
/// link: "sister". The link is saved once, with the card it was added to.
struct CardRelation {
    /// @brief The field of a kind of cards whose choice is the gender of a card, which names
    /// the forms of the relations: "woman", "man"
    static constexpr const char* GENDER_FIELD = "gender";

    QString id;                          ///< Unique among the relations of its package
    KindReference kind;                  ///< The kind of the card that has it
    KindReference otherKind;             ///< The kind of the other card
    QString inverse;                     ///< The relation of the other card with the card; its
                                         ///< own id when it is the same both ways
    LocalizedText group;                 ///< Its group in the window Relation: "family"; empty:
                                         ///< none
    LocalizedText choice;                ///< How the window Relation offers it: "siblings";
                                         ///< empty: its name
    LocalizedText name;                  ///< What the other card is to the card: "sibling"
    QMap<QString, LocalizedText> forms;  ///< The name by the gender of the other card
                                         ///< (GENDER_FIELD): "woman" -> "sister"

    /// @brief The name in @p language for another card of gender @p gender (a choice of
    /// GENDER_FIELD; empty: not said)
    [[nodiscard]] QString nameFor(const QString& gender, const QString& language) const;

    /// @brief How the window Relation offers it in @p language: its choice, else its name
    [[nodiscard]] QString choiceText(const QString& language) const;
};

/// @brief Kind of element (rodzaj): chapter, dedication, act, poem, mind map...
struct ElementKind {
    /// Editor of the kinds of materials: files of any type that the Workshop keeps (pictures,
    /// PDF files), which open in the program the system has for them
    static constexpr const char* MATERIAL_EDITOR = "material";

    /// Editor of the kinds of cards: characters, locations, items. A text kind with it is a
    /// card whose text is its long description; the card shows its fields beside the text.
    static constexpr const char* CARD_EDITOR = "card";

    QString id;                          ///< Unique in its package, e.g. "chapter"
    /// @brief What the program does with it
    ElementForm form = ElementForm::Text;
    LocalizedText name;                  ///< Singular name: "Chapter"
    LocalizedText plural;                ///< Plural name: "Chapters"
    QMap<QString, KindWords> words;      ///< Language code -> forms of the name in sentences
    QString icon;                        ///< Icon id of ArtProvider; may be empty
    QStringList places;                  ///< "front", "main", "back", "workshop" or group kind ids
    int limit = 0;                       ///< Most elements of this kind in a book; 0: no limit
    LocalizedText title;                 ///< Default title, "%n" is the number; empty: the name
    /// @brief How the number "%n" of the default title is written
    TitleNumbering numbering = TitleNumbering::Arabic;
    QString templateFile;                ///< Text kinds: starting .kchapter, in the package
    KindPosition position = KindPosition::Any;  ///< Where its elements stand in the main part
    bool first = false;                  ///< Its element opens its section: the title page
    PageStart firstPage = PageStart::Auto;  ///< The page its elements start on; Auto: as the
                                            ///< settings say (page_start.h)
    QString editor;                      ///< Window kinds: id of the window that opens the
                                         ///< element; text kinds: CARD_EDITOR or empty
    bool generated = false;              ///< Window kinds: content made by a tool of the type
    QJsonObject settings;                ///< Window kinds: settings of the window
    WorkshopGroup workshopGroup = WorkshopGroup::None;  ///< Workshop kinds: their group
    bool retired = false;                ///< A kind of earlier versions, offered nowhere
    QList<CardField> fields;             ///< Kinds of cards: the fields of their cards, in
                                         ///< the order of the card
    QStringList chapterRoles;            ///< Kinds of cards: the roles of their links with the
                                         ///< chapters (LinkRoles::ofCard()); empty: those
                                         ///< of every card

    /// @brief Whether its elements are materials: a window kind with MATERIAL_EDITOR
    [[nodiscard]] bool isMaterial() const {
        return form == ElementForm::Window && editor == QLatin1String(MATERIAL_EDITOR);
    }

    /// @brief Whether its elements are cards: a text kind with CARD_EDITOR
    [[nodiscard]] bool isCard() const {
        return form == ElementForm::Text && editor == QLatin1String(CARD_EDITOR);
    }

    /// @brief Its field with id @p fieldId; nullptr when it has none
    [[nodiscard]] const CardField* field(const QString& fieldId) const;

    /// @brief The field whose value stands beside the kind under the card's name; nullptr
    /// when it has none
    [[nodiscard]] const CardField* subtitleField() const;

    /// @brief Whether an element of this kind can be in @p place, outside groups
    [[nodiscard]] bool allows(BookPlace place) const;

    /// @brief Whether an element of this kind can be inside a group of kind @p groupKindId
    [[nodiscard]] bool allowsInside(const QString& groupKindId) const;

    /// @brief Default title of the @p number-th element of this kind in @p language
    [[nodiscard]] QString defaultTitle(const QString& language, int number) const;

    /// @brief Forms of the name in @p language for the program's sentences
    ///
    /// Those of "words" for the language (its exact code, "pl_PL", then the language alone,
    /// "pl"). The singular and the plural that "words" does not give are the name and the
    /// plural name with a small first letter ("Story" -> "story", but "TV episode" stays as
    /// it is); a package without the gender of the name gives a masculine one.
    [[nodiscard]] KindWords wordsIn(const QString& language) const;
};

/// @brief Paragraph style of a package (a row of the paragraph_styles table of project.db)
struct PackageParagraphStyle {
    QString id;              ///< Unique among the package's paragraph styles
    LocalizedText name;      ///< Display name
    QString baseStyle;       ///< Paragraph style it inherits from; may be empty
    QString nextStyle;       ///< Style of the paragraph after it; empty: the same style
    QVariantMap properties;  ///< Properties of StyleResolver: fontSize, alignment...
};

/// @brief Character style of a package (a row of the character_styles table of project.db)
struct PackageCharacterStyle {
    QString id;              ///< Unique among the package's character styles
    LocalizedText name;      ///< Display name
    QVariantMap properties;  ///< Properties of StyleResolver: bold, italic...
};

/// @brief What a package is for
enum class PackageRole {
    Type,   ///< A book type, offered in the New Book window
    Shared  ///< Kinds and styles that types use; not a type itself
};

/// @brief Book type package read from its folder
///
/// read() checks everything that does not depend on other packages; BookTypeRegistry checks
/// the rest (kinds and styles of used packages).
struct BookTypePackage {
    static constexpr int FORMAT = 1;  ///< Version of the package format this program reads
    /// @brief The file of its description, in its folder
    static constexpr const char* MANIFEST_FILE = "booktype.json";

    QString id;                       ///< Unique id, e.g. "kalahari.novel"
    QString version;                  ///< Version of the package, e.g. "1.0"
    /// @brief What it is for
    PackageRole role = PackageRole::Type;
    LocalizedText name;               ///< Name, e.g. "Novel"
    LocalizedText description;        ///< One sentence about the type
    QString icon;                     ///< Icon id of ArtProvider; may be empty
    QStringList uses;                 ///< Ids of packages whose kinds and styles it uses
    QList<ElementKind> kinds;         ///< Kinds defined by this package, ordered by id
    QList<CardRelation> relations;    ///< Relations between its kinds of cards, in order
    QStringList frontKinds;           ///< Kinds offered in the front part, in order
    QStringList mainKinds;            ///< Kinds offered in the main part, in order
    QStringList backKinds;            ///< Kinds offered in the back part, in order
    QStringList workshopKinds;        ///< Kinds offered in the Workshop, in order
    QString primaryKind;              ///< Main text kind; required for a type
    QStringList startKinds;           ///< Kinds a new book of the type starts with
    bool partsLayer = true;           ///< Whether a new book shows its front, main and back parts
    QString stylesFile;               ///< Styles file, relative to the package folder
    QList<PackageParagraphStyle> paragraphStyles;  ///< Paragraph styles of the styles file
    QList<PackageCharacterStyle> characterStyles;  ///< Character styles of the styles file
    QList<PublishingTemplate> publishingTemplates;  ///< Templates of the texts for publishers
    QString directory;                ///< Absolute path of the package folder

    /// @brief Kind defined by this package (not by the packages it uses), or nullptr
    [[nodiscard]] const ElementKind* ownKind(const QString& kindId) const;

    /// @brief Its relation between cards with id @p relationId; nullptr when it has none
    [[nodiscard]] const CardRelation* relation(const QString& relationId) const;

    /// @brief Kinds offered in @p place
    [[nodiscard]] const QStringList& kindsIn(BookPlace place) const;

    /// @brief Ids of the packages this package needs: those it uses, then those whose kinds
    /// it names in its lists, "primary" and "start", each once
    [[nodiscard]] QStringList requiredPackages() const;

    /// @brief Read the package in folder @p directory
    /// @param problems Gets one line per problem: "<field>: <what is wrong>"
    /// @return The package, or nullopt when it has problems
    static std::optional<BookTypePackage> read(const QString& directory, QStringList& problems);

    /// @brief Whether @p text can be the id of a package: lowercase words joined by dots
    static bool isId(const QString& text);
};

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_BOOK_TYPE_PACKAGE_H
