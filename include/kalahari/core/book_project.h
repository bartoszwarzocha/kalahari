// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_project.h
/// @brief Book project as its .klh file saves it: type, kinds, books and the Workshop
///
/// A project has a book type or, in a user project, no type and the kinds chosen from the
/// palette. It can take kinds of other types. It has a list of books and one Workshop that the
/// books share; a series has more than one book, the volumes in their order, and the name of
/// the series ("series", left out when empty). An element names its kind with the package that
/// defines it, so it keeps its kind when the kind is taken out of the project or its package is
/// not installed.
///
/// <title>.klh:
/// @code{.json}
/// {
///   "format": 2,
///   "id": "5f0c3a52-8d1e-4f7a-9b20-6c1d2e3f4a5b",
///   "created": "2026-10-09T10:00:00Z",
///   "modified": "2026-10-09T12:30:00Z",
///   "type": { "id": "kalahari.novel", "version": "1.0" },
///   "kinds": ["kalahari.nonfiction:bibliography"],
///   "books": [
///     {
///       "id": "c2a1", "title": "Moja powieść", "author": "Anna Nowak", "language": "pl",
///       "genre": "", "partsLayer": true, "sections": "matter", "folder": "book",
///       "front": [
///         { "id": "e1", "kind": "kalahari.base:title_page", "title": "Strona tytułowa",
///           "file": "book/title_page_001.kchapter", "status": "draft" }
///       ],
///       "main": [
///         { "id": "e2", "kind": "kalahari.base:part", "title": "Część pierwsza",
///           "elements": [
///             { "id": "e3", "kind": "kalahari.base:chapter", "title": "Rozdział 1",
///               "file": "book/chapter_001.kchapter", "status": "revision" }
///           ] }
///       ],
///       "back": [],
///       "files": [
///         { "id": "e5", "title": "Notatki", "file": "book/file_001.kchapter" }
///       ]
///     }
///   ],
///   "paragraphStyles": [
///     { "id": "quote", "next": "", "properties": { "italic": true, "spaceBefore": 12 } },
///     { "id": "wspomnienie", "name": "Wspomnienie", "base": "quote",
///       "properties": { "leftMargin": 18 } }
///   ],
///   "workshop": {
///     "grouped": false,
///     "elements": [
///       { "id": "e4", "kind": "kalahari.base:character", "title": "Anna Wolska",
///         "file": "workshop/character_001.kchapter", "status": "draft",
///         "description": "Kartografka z Warszawy.",
///         "card": { "values": { "role": "main", "age": "29" }, "color": "#c0504d",
///                   "portraits": [{ "image": "e9" }] } },
///       { "id": "e7", "kind": "kalahari.base:material", "title": "mapa",
///         "file": "workshop/mapa.png", "description": "Mapa okolic oazy.",
///         "fields": [{ "name": "Skala", "value": "1 : 50 000" }],
///         "links": ["e3", "c2a1/main"], "view": { "rotation": 90 } },
///       { "id": "e8", "kind": "kalahari.base:material", "title": "Pustynia Kalahari",
///         "url": "https://pl.wikipedia.org/wiki/Kalahari" }
///     ]
///   }
/// }
/// @endcode
///
/// - "type": the book type and the version of its package; a user project has none.
/// - "kinds": kinds taken from other types; in a user project, all its kinds.
/// - A book has its data (title, author, language, genre), the name of its node ("name";
///   none: "Book" in the user's language), whether the Navigator shows its front, main and back
///   parts ("partsLayer"), the names of these parts ("sections"), the folder of its files, the
///   elements of each part, its files outside its text ("files") and its captions
///   ("captions").
/// - "captions" has the labels of the book's captions in the order Insert Caption offers them
///   ("labels"), how each label is numbered ("numbering": "label", "format" "1", "a", "A", "i"
///   or "I", "perChapter", "withChapter", "separator" ".", "–" or ":") and what a new
///   cross-reference shows ("reference": "number", "label", "caption" or "position"):
///   { "labels": ["Rysunek", "Mapa"], "numbering": [{ "label": "Rysunek", "format": "1",
///   "perChapter": true, "withChapter": true, "separator": "." }], "reference": "number" }.
///   A book without its first caption has none: the Settings give them.
/// - "publishingSet" has the set of texts for publishers of the book: its parts in the
///   writer's order, those left out and the versions picked for the set alone
///   (PublishingSet). A book without it has the set of the Settings.
/// - "footnotes" has how the book numbers its footnotes and its endnotes ("format" "1", "a",
///   "A", "i", "I" or "*", "perChapter") and where its endnotes are ("place": "chapter", after
///   each text, or "book", at the end of the book): { "footnotes": { "format": "1",
///   "perChapter": true }, "endnotes": { "format": "i", "perChapter": false, "place": "book" } }.
///   A book without it numbers 1, 2, 3 and i, ii, iii anew in each chapter, the endnotes after
///   each text.
/// - "isbn" and "publisher" are the ISBN and the publisher of the book's e-book, as File >
///   Export > EPUB was given them last: "isbn": "978-83-01-00000-1", "publisher": "Wydmy".
///   A book without them has none.
/// - "sections" is the id of a set of names in the language of the book ("sections": Front
///   Section, Main Section, Back Section; "matter": Front Matter, Body, Back Matter;
///   "fragments"; "arc"), or the writer's own names:
///   { "front": "Przedmowa i wstęp", "main": "Opowieść", "back": "Dodatki" }. None: the
///   first set. An id this version does not know is saved back and gives the first set.
/// - The Workshop has the name of its node ("name"), whether it is grouped and its elements,
///   the relations between cards that the writer named ("relations", OwnRelation) and the
///   fields of the cards of the kinds the writer changed them in ("cardFields",
///   BookCardField); a kind without them has the fields of its package.
/// - An element has an id unique in the project, its kind, a title, a file relative to the
///   project folder (if it has one), a status ("draft", "revision" or "final"; groups have
///   none) and the elements inside it (groups). The order and nesting of elements are saved
///   only here, not in folders.
/// - A text element of a book can have a short description for the plot board ("description")
///   and what the board says of its plot ("plot", ElementPlot): its point of view, place and
///   time of the action, and the color of its card:
///   { "pov": "Amara", "place": "Oaza Al-Ma", "time": "Dzień 3", "color": "teal" }.
/// - An element of the Workshop can have a description ("description"), the writer's own fields
///   ("fields": a name and a value each, in the writer's order) and what it is about ("links":
///   the ids of elements, and of sections as "<book id>/front", "/main" or "/back"). A link is
///   saved once, with the element that has it; an element deleted from the project leaves the
///   links. "view" has how its picture is shown: "rotation", 0, 90, 180 or 270 degrees
///   clockwise. A material of the cover has what it is and where it goes in "cover"
///   (CoverData), a clipping where it was cut from and where it was inserted in "clipping"
///   (ClippingData). A material that is a source has its bibliographic description in "source"
///   (SourceDescription), a material with a file its bookmarks ("bookmarks": a page and a
///   note each), the text marked in its PDF file ("highlights", PdfHighlight) and the page
///   shown last ("lastPage"), a quote its source and page in "quote" (QuoteSource), a text for
///   publishers what it is, its template and its state in "publishing" (PublishingData). A
///   card (a character, a location, an item: a text element of a kind of cards) has its short
///   description ("In short") as its description and in "card" the values of the fields of
///   its kind, its color and its portraits, pictures of the materials (CardData); its text is
///   its long description. None of these: the element has none.
/// - A material is a copy of a file in the Workshop's folder ("file"), a web address ("url":
///   a page, or a picture on the web, whose copy in the book is then its file), or neither of
///   them: a paper book, a talk or a quotation that its description and fields tell of.
/// - A file of a book outside its text, such as notes or a text pasted from elsewhere, has an
///   id unique in the project, a title and a chapter file, but no kind and no status; the
///   finished book does not have it. A book without such files has no "files".
/// - "paragraphStyles": the paragraph styles of the books (BookParagraphStyle): the writer's
///   own styles and the styles of the type that the project changes. A project without them
///   has none.
/// - "listSets": the writer's own sets of list formats (BookListSet: "id", "name",
///   "definition"); a project without them has none.
/// - "customFields" of a book and "seriesFields" of the project: the writer's own fields
///   (BookCustomField: "id", "name", "value", "description"), of the book alone and of all the
///   volumes of the series; "seriesFieldValues" of a book: the values it gives the fields of
///   the series, by their ids ({ "f2": "Tau" }). None: no such fields.
/// - Fields this version of Kalahari does not know are kept and saved back.

#ifndef KALAHARI_CORE_BOOK_PROJECT_H
#define KALAHARI_CORE_BOOK_PROJECT_H

#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_data.h>
#include <kalahari/core/card_field_set.h>
#include <kalahari/core/clipping.h>
#include <kalahari/core/cover_material.h>
#include <kalahari/core/page_start.h>
#include <kalahari/core/publishing_texts.h>
#include <kalahari/core/source_description.h>
#include <kalahari/core/spread.h>

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <optional>

namespace kalahari::core {

/// @brief A field of an element that the writer names and fills: "Scale": "1 : 50 000"
struct ElementField {
    QString name;       ///< Name of the field
    QString value;      ///< Its value; may be empty
    QJsonObject extra;  ///< Fields this version does not know, saved back

    bool operator==(const ElementField&) const = default;
};

/// @brief What an element is about, and how: a material quoted in a chapter, a picture of
/// a place...
///
/// Saved as the id alone while it says nothing more (hasDetails()), as books of earlier
/// versions have it; else as an object with "to" and the details.
struct ElementLink {
    QString to;         ///< Id of an element or of a section (BookProject::sectionLink())
    QString role;       ///< How (LinkRoles): "quoted", "source"...; empty: not said
    int paragraph = 0;  ///< Paragraph of the text of the element, from 1; 0: the whole element
    QString excerpt;    ///< The first words of that paragraph, which find it when the
                        ///< paragraphs before it change (LinkRoles::paragraphOf())
    QString note;       ///< The writer's note; empty: none
    QJsonObject extra;  ///< Fields this version does not know, saved back

    /// @brief Whether it says more than what it links (saved as an object)
    [[nodiscard]] bool hasDetails() const {
        return !role.isEmpty() || paragraph > 0 || !excerpt.isEmpty() || !note.isEmpty() ||
               !extra.isEmpty();
    }

    bool operator==(const ElementLink&) const = default;
};

/// @brief What the plot board says of a scene of a text: the card of the scene
///
/// A scene is the text of a chapter from its start or from a scene break to the next break. A
/// break keeps what it says of the scene after it as its attributes in the KML of the text
/// (toAttributes()), so it goes with its text; the first scene, before any break, has it in the
/// .klh file (ElementPlot::opening).
struct ScenePlot {
    QString title;        ///< Its title; empty: none ("Scene 2" on its card)
    QString description;  ///< Its short description
    QString pov;          ///< Point of view
    QString place;        ///< Place of the action
    QString time;         ///< Time of the action
    QString color;        ///< Own color of its card, a name of PlotColors ("blue")
    QString status;       ///< "draft", "revision" or "final"; empty: as its text
    QJsonObject extra;    ///< Fields of "opening" (or of a scene in the plan) this version
                          ///< does not know, saved back

    /// @brief Whether it says nothing
    [[nodiscard]] bool isEmpty() const {
        return title.isEmpty() && description.isEmpty() && pov.isEmpty() && place.isEmpty() &&
               time.isEmpty() && color.isEmpty() && status.isEmpty() && extra.isEmpty();
    }

    /// @brief Its fields with text by their names: "title", "description", "pov", "place",
    /// "time", "color", "status" (the attributes of a scene break, the fields of "opening")
    [[nodiscard]] QMap<QString, QString> toAttributes() const;

    /// @brief The plot of a scene from its fields by their names (toAttributes())
    static ScenePlot fromAttributes(const QMap<QString, QString>& attributes);

    /// @brief The names of its fields in the order they are written
    static const QStringList& fieldNames();

    bool operator==(const ScenePlot&) const = default;
};

/// @brief A scene in the plan of a text: what the writer means to write there, before the text
/// has it
///
/// The plot board shows it among the scenes of the text; once it is written, a scene break
/// with what it says takes its place in the text.
struct PlannedScene {
    ScenePlot plot;  ///< What it says; it has no state ("In the Plan") until it is written
    int after = 0;   ///< How many scenes of the text come before it: 0 before the first one

    bool operator==(const PlannedScene&) const = default;
};

/// @brief What the plot board says of a text element of a book: whose eyes the reader sees it
/// with, where and when it happens, and the color of its card
///
/// The texts are the writer's own words: a name of a character or a place of the Workshop, or
/// anything else ("Dzień 3", "Marzec 1931").
struct ElementPlot {
    QString pov;        ///< Point of view; empty: not said
    QString place;      ///< Place of the action; empty: not said
    QString time;       ///< Time of the action; empty: not said
    QString color;      ///< Own color of its card, a name of PlotColors ("blue"); empty: none
    ScenePlot opening;  ///< Of the first scene of its text, before any scene break ("opening")
    QList<PlannedScene> planned;  ///< The scenes in its plan ("planned"), in their order
    QJsonObject extra;  ///< Fields this version does not know, saved back

    /// @brief Whether it says nothing: the file has no "plot"
    [[nodiscard]] bool isEmpty() const {
        return pov.isEmpty() && place.isEmpty() && time.isEmpty() && color.isEmpty() &&
               opening.isEmpty() && planned.isEmpty() && extra.isEmpty();
    }

    bool operator==(const ElementPlot&) const = default;
};

/// @brief Element of a book or of the Workshop: a chapter, a part, a character card...
struct ProjectElement {
    QString id;                      ///< Unique in the project
    KindReference kind;              ///< Kind, with the package that defines it
    QString title;                   ///< Title
    QString file;                    ///< File, relative to the project folder; empty: none
    QString url;                     ///< Web address of a material: a page, or a picture
                                     ///< whose copy in the book is its file when it has one;
                                     ///< empty: none
    QString status;                  ///< "draft", "revision" or "final"; empty: none (groups)
    PageStart firstPage = PageStart::Auto;  ///< The page its text starts on (page_start.h);
                                            ///< in the file "firstPage": "right", "left" or
                                            ///< "next", without it as its kind says
    QList<ProjectElement> elements;  ///< Elements inside it (groups), in order
    QString description;             ///< Description of an element of the Workshop without a
                                     ///< text of its own (a material), the short one of a card
                                     ///< ("In short"), or the short description of a text of a
                                     ///< book on the plot board; empty: none
    QList<ElementField> fields;      ///< The writer's own fields, in the writer's order
    QList<ElementLink> links;        ///< What it is about: elements and sections, each
                                     ///< once, in the order linked
    int rotation = 0;                ///< Turn of its picture in the preview, clockwise: 0,
                                     ///< 90, 180 or 270 degrees
    CoverData cover;                 ///< Of a material of the cover: what it is and where
                                     ///< it goes; empty: none
    ClippingData clipping;           ///< Of a clipping: where it was cut from and where it
                                     ///< was inserted; empty: none
    CardData card;                   ///< Of a card (a character, a location, an item): the
                                     ///< values of its fields, its color and its portraits;
                                     ///< empty: none
    ElementPlot plot;                ///< Of a text of a book: its plot on the plot board;
                                     ///< empty: none
    SourceDescription source;        ///< Of a material that is a source: its bibliographic
                                     ///< description; empty: none
    QList<PageBookmark> bookmarks;   ///< Places in its file, by page, in the writer's order
    QList<PdfHighlight> highlights;  ///< Text marked in its PDF file, in the order marked
    int lastPage = 0;                ///< Page of its file shown last, from 1; 0: none
    QuoteSource quote;               ///< Of a quote: the source and the page it comes from;
                                     ///< empty: not said
    PublishingData publishing;       ///< Of a text for publishers: what it is, its
                                     ///< template and its state; empty: none
    std::optional<SpreadData> spread;  ///< Of a spread: its picture and how it lies on the
                                       ///< two pages (spread.h); std::nullopt: none
    QString bookId;                  ///< Of a material of the cover or a text for
                                     ///< publishers of a series: the id of the volume it is
                                     ///< for (VolumeMaterials); empty: the whole series
    QJsonObject viewExtra;           ///< Fields of its "view" this version does not know
    QJsonObject extra;               ///< Fields this version does not know, saved back

    /// @brief Whether it has a kind: every element of a book and of the Workshop has one, a
    /// file of a book outside its text (ProjectBook::files) has none
    [[nodiscard]] bool hasKind() const { return !kind.kindId.isEmpty(); }

    /// @brief What it is linked with (ElementLink::to), in the order linked
    [[nodiscard]] QStringList linkTargets() const;

    /// @brief Its link with @p target; nullptr when it has none
    [[nodiscard]] const ElementLink* linkTo(const QString& target) const;

    /// @brief Whether @p degrees is a turn of a picture that an element keeps (rotation): 0,
    /// 90, 180 or 270
    [[nodiscard]] static bool isRotation(int degrees);

    /// Not defaulted: a defaulted == would depend on the == of QList<ProjectElement>, which
    /// depends on it, so the compiler would delete it. Compares the elements inside too, at
    /// any depth
    bool operator==(const ProjectElement& other) const;
};

/// @brief A place in a book project: in the list of a part of a book (or of the Workshop) or of
/// a group in it, before one of its elements or at its end
struct ElementPlace {
    BookPlace place = BookPlace::Main;  ///< Part of the book, or the Workshop
    QString groupId;                    ///< Group whose list it is; empty: the list of the part
    qsizetype index = 0;                ///< Place in the list; its size: the end

    bool operator==(const ElementPlace&) const = default;
};

/// @brief A set of names of the front, main and back part of a book, in several languages
struct SectionNameSet {
    QString id;               ///< Id in the .klh file, e.g. "matter"
    LocalizedText front;      ///< Name of the front part: "Front Matter"
    LocalizedText main;       ///< Name of the main part: "Body"
    LocalizedText back;       ///< Name of the back part: "Back Matter"

    /// @brief Name of @p place (Front, Main or Back) in @p language; empty for the Workshop
    [[nodiscard]] QString name(BookPlace place, const QString& language) const;
};

/// @brief Whether the Navigator shows the front, main and back section of a book, and their
/// names
struct BookSections {
    bool shown = true;  ///< Whether the Navigator shows the sections (ProjectBook::partsLayer)
    QString set;        ///< Their names: the id of a set (ProjectBook::sectionNameSets()) or
                        ///< ProjectBook::CUSTOM_SECTIONS for names; empty: the first set
    QStringList names;  ///< The writer's names of the front, main and back section
                        ///< (CUSTOM_SECTIONS)

    bool operator==(const BookSections&) const = default;
};

/// @brief How a book numbers the captions of one label (Insert Caption > Numbering...)
struct CaptionLabelNumbering {
    QString label;                             ///< The label: "Figure", "Map"
    QString format = QStringLiteral("1");      ///< Of the number: "1", "a", "A", "i" or "I"
    bool perChapter = false;                   ///< Anew in each chapter; false: through the book
    bool withChapter = false;                  ///< With the chapter's number first (perChapter)
    QString separator = QStringLiteral(".");   ///< After the chapter's number: ".", "–" or ":"
    QJsonObject extra;                         ///< Fields this version does not know, saved back

    bool operator==(const CaptionLabelNumbering&) const = default;
};

/// @brief The captions of a book: its labels, how it numbers each of them and what a new
/// cross-reference shows
///
/// A book gets them from the Settings (Editor > Images, captions in new books) once it has
/// its first caption; from then on they are its own and the Settings no longer change them.
struct BookCaptions {
    QStringList labels;                       ///< In the order Insert Caption offers them
    QList<CaptionLabelNumbering> numbering;   ///< Of the labels, each label once
    QString reference = QStringLiteral("number");  ///< What a new cross-reference shows:
                                                   ///< "number", "label", "caption", "position"
    QJsonObject extra;                        ///< Fields this version does not know, saved back

    bool operator==(const BookCaptions&) const = default;

    /// @brief The numbering of @p label; the default one (1, 2, 3 through the book) without one
    [[nodiscard]] CaptionLabelNumbering numberingOf(const QString& label) const;
};

/// @brief How a book numbers its footnotes or its endnotes (Format > Footnote Layout...)
struct NoteNumbering {
    QString format;           ///< Of the number: "1", "a", "A", "i", "I" or "*" (*, †, ‡, §)
    bool perChapter = true;   ///< Anew in each chapter; false: through the book
    QJsonObject extra;        ///< Fields this version does not know, saved back

    bool operator==(const NoteNumbering&) const = default;
};

/// @brief The notes of a book: how it numbers its footnotes and endnotes and where its
///        endnotes are
struct BookFootnotes {
    /// @brief How it numbers its footnotes
    NoteNumbering footnotes{.format = QStringLiteral("1"), .perChapter = true, .extra = {}};
    /// @brief How it numbers its endnotes
    NoteNumbering endnotes{.format = QStringLiteral("i"), .perChapter = true, .extra = {}};
    /// The endnotes of every text at the end of the book (the editor shows them after the
    /// last text); false: each text's after its last paragraph
    bool endnotesAtBookEnd = false;
    QJsonObject extra;  ///< Fields this version does not know, saved back

    bool operator==(const BookFootnotes&) const = default;
};

/// @brief A field of the writer's own (Insert > Field..., the tab Own): a name and a value that
///        the fields of the texts show
///
/// A field in a text names it by its id, so a new name or value shows in every text at once.
struct BookCustomField {
    QString id;           ///< Unique among the fields of the project; the texts' fields name it
    QString name;         ///< Its name: "Narrator's Name"
    QString value;        ///< Its value; may be empty (the fields show the name in brackets)
    QString description;  ///< A short description for the tip; may be empty
    QJsonObject extra;    ///< Fields this version does not know, saved back

    bool operator==(const BookCustomField&) const = default;
};

/// @brief A set of list formats that the writer saved in the project (Format > Bullets and
///        Numbering..., Save as Set...): its name and the formats of the nine levels
struct BookListSet {
    QString id;          ///< Unique among the sets of the project
    QString name;        ///< The writer's name of it
    QString definition;  ///< The formats of the levels, as editor::ListDefinition::toString()
                         ///< writes them
    QJsonObject extra;   ///< Fields this version does not know, saved back

    bool operator==(const BookListSet&) const = default;
};

/// @brief Book of a project: its data, settings and elements
struct ProjectBook {
    static constexpr const char* CUSTOM_SECTIONS = "custom";  ///< Set of the writer's own names

    QString id;                           ///< Unique among the books of the project
    QString title;                        ///< Title of the book
    QString author;                       ///< Author of the book
    QString language;                     ///< Language code of the text: "pl", "en"
    QString genre;                        ///< Genre; may be empty
    QString name;                         ///< Name of the book's node; empty: "Book"
    bool partsLayer = true;               ///< Whether the Navigator shows the three parts
    QString sectionSet;                   ///< Names of the three parts: the id of a set
                                          ///< (sectionNameSets()) or CUSTOM_SECTIONS for
                                          ///< sectionNames; empty: the first set
    QStringList sectionNames;             ///< The writer's names of the front, main and back
                                          ///< part (CUSTOM_SECTIONS)
    QJsonObject sectionNamesExtra;        ///< Fields of the writer's names this version does
                                          ///< not know, saved back
    QString folder;                       ///< Folder of the book's files, e.g. "book"
    QList<ProjectElement> frontElements;  ///< Elements of the front part, in reading order
    QList<ProjectElement> mainElements;   ///< Elements of the main part, in reading order
    QList<ProjectElement> backElements;   ///< Elements of the back part, in reading order
    /// Files of the book outside its text, in the order they were added: empty text files
    /// that the writer keeps with the book. They have no kind and no status.
    QList<ProjectElement> files;
    /// Its labels of captions and their numbering; none: the Settings' ones for new books,
    /// until the book has its first caption
    std::optional<BookCaptions> captions;
    /// How it numbers its notes and where its endnotes are; none: 1, 2, 3 and i, ii, iii anew
    /// in each chapter, the endnotes after each text
    std::optional<BookFootnotes> footnotes;
    /// The style of its bibliography (Bibliography::PN_ISO_690...); empty: the Settings' one
    QString bibliographyStyle;
    /// Its set of texts for publishers: which texts, in which order and which version of
    /// each; none: the Settings' set for new books (PublishingSet::defaults())
    std::optional<PublishingSet> publishingSet;
    /// The parts of its cover besides the cover itself (its flaps, a jacket, endpapers) and
    /// how its endpapers are filled; none: the flaps of the cover only
    std::optional<CoverParts> coverParts;
    QString isbn;       ///< The ISBN of its e-book (File > Export > EPUB); empty: none
    QString publisher;  ///< Its publisher; empty: none
    QList<BookCustomField> customFields;  ///< The writer's own fields of the book
    /// The values the book gives the fields of its series (BookProject::seriesFields), by the
    /// id of the field; a field without one has the series' value
    QMap<QString, QString> seriesFieldValues;
    QJsonObject extra;                    ///< Fields this version does not know, saved back

    bool operator==(const ProjectBook&) const = default;

    /// @brief Name of @p place (Front, Main or Back) in the Navigator: the writer's own name, or
    /// the name of the book's set in the language of the book; empty for the Workshop
    [[nodiscard]] QString sectionName(BookPlace place) const;

    /// @brief The book's set of names, the first one when it has the writer's own names or a
    /// set this version does not know
    [[nodiscard]] const SectionNameSet& sectionNameSet() const;

    /// @brief Whether the Navigator shows the book's sections, and their names
    [[nodiscard]] BookSections sections() const;

    /// @brief Show the sections in the Navigator or not, and name them
    ///
    /// The writer's names lose the spaces at their ends; a name that is empty, or missing, is
    /// the name of the first set in the language of the book. Showing or hiding the sections
    /// moves no element: each one stays in its section.
    void setSections(const BookSections& sections);

    /// @brief Sets of names of the three parts, in the order the program offers them
    static const QList<SectionNameSet>& sectionNameSets();
};

/// @brief Workshop of a project: files that go with its books but not into them
struct ProjectWorkshop {
    QString name;                    ///< Name of the Workshop's node; empty: "Workshop"
    bool grouped = false;            ///< Whether cards go to Libraries
    QList<ProjectElement> elements;  ///< Elements, in the order they were added
    QList<OwnRelation> relations;    ///< Relations between cards that the writer named
    CardFieldSets cardFields;        ///< The fields of the cards of the kinds the writer
                                     ///< changed them in (BookCardField)
    QJsonObject extra;               ///< Fields this version does not know, saved back

    bool operator==(const ProjectWorkshop&) const = default;
};

/// @brief Book type of a project
struct ProjectType {
    QString id;         ///< Id of the type package, e.g. "kalahari.novel"
    QString version;    ///< Version of the package
    QJsonObject extra;  ///< Fields this version does not know, saved back

    bool operator==(const ProjectType&) const = default;
};

/// @brief A paragraph style of the books of a project: the writer's own, or a style of the book
///        type that the project changes
///
/// An entry with the id of a style of the type replaces that style's own properties and the
/// style Enter starts after it; its name and base style stay the type's, and taking the entry
/// out restores the type's style. Any other id is the writer's own style, with its own name and
/// base style. The properties are named as in the packages (book_type_package.h), sizes in
/// points.
struct BookParagraphStyle {
    QString id;              ///< The id paragraphs name (<p style="...">); unique in the project
    QString name;            ///< Name of the writer's own style; empty for a style of the type
    QString baseStyle;       ///< Style an own style inherits from; empty: none
    QString nextStyle;       ///< Style Enter starts after a paragraph of it; empty: the same
    QVariantMap properties;  ///< Its own properties: fontSize, alignment, leftMargin...
    QJsonObject extra;       ///< Fields this version does not know, saved back

    bool operator==(const BookParagraphStyle&) const = default;
};

/// @brief Book project as its .klh file saves it
///
/// The kinds of the project come from the packages of a BookTypeRegistry. ProjectManager opens,
/// changes and saves the project open in the program.
struct BookProject {
    static constexpr int FORMAT = 2;  ///< Version of the .klh format this program reads
    /// @brief The extension of its file
    static constexpr const char* FILE_EXTENSION = ".klh";
    static constexpr const char* BOOK_FOLDER = "book";          ///< Folder of the first book
    static constexpr const char* WORKSHOP_FOLDER = "workshop";  ///< Folder of the Workshop
    static constexpr const char* TYPES_FOLDER = "types";        ///< Copies of the packages

    QString id;                       ///< Unique id of the project
    QDateTime created;                ///< When the project was made
    QDateTime modified;               ///< When the project was last saved
    std::optional<ProjectType> type;  ///< Book type; none in a user project
    QList<KindReference> kinds;       ///< Kinds taken from other types; in a user project, all
    QList<ProjectBook> books;         ///< Books: one, or the volumes of a series in their order
    QString series;                   ///< Name of the series of its books; empty: none given
    ProjectWorkshop workshop;         ///< Workshop shared by the books
    QList<BookParagraphStyle> paragraphStyles;  ///< Own styles and changed styles of the type
    QList<BookListSet> listSets;      ///< The writer's own sets of list formats
    QList<BookCustomField> seriesFields;  ///< The writer's own fields of all the volumes
    QJsonObject extra;                ///< Fields this version does not know, saved back

    bool operator==(const BookProject&) const = default;

    /// @brief The project's entry for paragraph style @p styleId, or nullptr
    [[nodiscard]] const BookParagraphStyle* findParagraphStyle(const QString& styleId) const;

    /// @brief Whether the project has no type: the author chose its kinds from the palette
    [[nodiscard]] bool isUserProject() const { return !type.has_value(); }

    // Elements. Pointers to elements and lists stay valid until the project changes.

    /// @brief Elements of @p place: of a part of book @p book, or of the Workshop
    QList<ProjectElement>& elementsIn(BookPlace place, qsizetype book = 0);
    /// @copydoc elementsIn(BookPlace, qsizetype)
    [[nodiscard]] const QList<ProjectElement>& elementsIn(BookPlace place,
                                                          qsizetype book = 0) const;

    /// @brief Elements of book @p book in reading order, each group before the elements inside it
    [[nodiscard]] QList<const ProjectElement*> readingOrder(qsizetype book = 0) const;

    /// @brief Element @p elementId of a book or of the Workshop, or a file of a book outside
    /// its text, or nullptr
    ProjectElement* findElement(const QString& elementId);
    /// @copydoc findElement(const QString&)
    [[nodiscard]] const ProjectElement* findElement(const QString& elementId) const;

    /// @brief Whether @p elementId is a file of a book outside its text (ProjectBook::files)
    [[nodiscard]] bool isBookFile(const QString& elementId) const;

    /// @brief Id of section @p place (Front, Main or Back) of book @p book in the links of an
    /// element (ProjectElement::links): "c2a1/main"; empty for the Workshop or a book the
    /// project does not have
    [[nodiscard]] QString sectionLink(BookPlace place, qsizetype book = 0) const;

    /// @brief Section of book @p book that link @p link names (sectionLink()); nullopt when it
    /// names none of them
    [[nodiscard]] std::optional<BookPlace> linkedSection(const QString& link,
                                                         qsizetype book = 0) const;

    /// @brief Whether link @p link names an element of the project or a section of its book
    [[nodiscard]] bool hasLinkTarget(const QString& link) const;

    /// @brief List that holds element @p elementId: a part of a book, a group, the Workshop or
    /// the files of a book outside its text
    /// @param index Gets the index of the element in the list
    /// @return The list, or nullptr when the project has no element @p elementId
    QList<ProjectElement>* listOf(const QString& elementId, qsizetype* index = nullptr);
    /// @copydoc listOf(const QString&, qsizetype*)
    const QList<ProjectElement>* listOf(const QString& elementId,
                                        qsizetype* index = nullptr) const;

    /// @brief Place of element @p elementId in its book or in the Workshop, or nullopt when the
    /// project has no such element; a file of a book outside its text has none
    [[nodiscard]] std::optional<ElementPlace> placeOf(const QString& elementId) const;

    /// @brief Take element @p elementId, with the elements inside it, out of the project
    std::optional<ProjectElement> takeElement(const QString& elementId);

    /// @brief Move element @p elementId to place @p index of its list
    /// @return false when the project has no element @p elementId or its list no place @p index
    bool moveElement(const QString& elementId, qsizetype index);

    /// @brief Places that element @p elementId can be moved to, in reading order
    ///
    /// In a book, the places of its kind: in the sections of the book that allow the kind, and
    /// in the groups that can have it, but not inside the element itself nor before the
    /// title page (canBeAt()); in the Workshop, the places of the Workshop. A place is in the
    /// project without the element: its index is the one the element gets in its new list, so
    /// the place the element has now is one of them, if its kind can be there. An element
    /// whose kind @p registry does not have moves only within its list.
    /// @return The places; empty when the project has no element @p elementId, and for a file
    ///         of a book outside its text
    [[nodiscard]] QList<ElementPlace> movePlacesOf(const BookTypeRegistry& registry,
                                                   const QString& elementId) const;

    /// @brief Places in book @p bookId of a series that element @p elementId of another book
    /// can be moved to, in reading order: the places of its kind in the sections of that book
    /// and in its groups that can have it; for the element's own book, the places of
    /// movePlacesOf()
    /// @return The places; empty for an element of the Workshop, a file of a book outside its
    ///         text, an element whose kind @p registry does not have, or a book the project
    ///         does not have
    [[nodiscard]] QList<ElementPlace> movePlacesIn(const BookTypeRegistry& registry,
                                                   const QString& elementId,
                                                   const QString& bookId) const;

    /// @brief Move element @p elementId, with the elements inside it, to @p to, one of
    /// movePlacesOf(), or to @p to in book @p bookId of a series, one of movePlacesIn()
    /// @param bookId Id of the book of @p to; empty: the element's own book
    /// @return false when the element cannot go there; the project does not change then
    bool moveElementTo(const BookTypeRegistry& registry, const QString& elementId,
                       const ElementPlace& to, const QString& bookId = QString());

    /// @brief Index of book @p bookId in the list of books; -1 when the project has none
    [[nodiscard]] qsizetype bookIndex(const QString& bookId) const;

    /// @brief Index of the book that has element @p elementId in one of its sections; -1 for
    /// an element of the Workshop, a file of a book outside its text, or no such element
    [[nodiscard]] qsizetype bookIndexOf(const QString& elementId) const;

    /// @brief Whether an element of the project, or a file of a book outside its text, has the
    /// file @p file
    [[nodiscard]] bool hasFile(const QString& file) const;

    /// @brief A new id that no element of the project, and no file of a book outside its text,
    /// has
    [[nodiscard]] QString newElementId() const;

    /// @brief A new element of @p kind titled @p title, with a new id (newElementId()); the
    /// project does not have it yet
    [[nodiscard]] ProjectElement newElement(const KindRef& kind, const QString& title) const;

    /// @brief Kinds the project offers in @p place: those of its type, then those it took
    ///
    /// Kinds that @p registry does not have are left out: their elements stay in the book,
    /// but no new ones can be added.
    [[nodiscard]] QList<KindRef> kindsIn(const BookTypeRegistry& registry, BookPlace place) const;

    /// @brief Kinds the project offers inside a group of kind @p groupKindId
    [[nodiscard]] QList<KindRef> kindsInside(const BookTypeRegistry& registry,
                                             const QString& groupKindId) const;

    /// @brief Kind of @p element, also when the project no longer offers it; none when
    /// @p registry does not have it
    static KindRef kindOf(const BookTypeRegistry& registry, const ProjectElement& element);

    /// @brief Form of @p element: of its kind, or, when @p registry does not have its kind, a
    /// text element for a chapter file, a group for no file and a window element for other files
    static ElementForm formOf(const BookTypeRegistry& registry, const ProjectElement& element);

    /// @brief Place in @p elements that a new element of @p kind takes when the writer does
    /// not choose it: the start for a kind of the start (a prologue), the end for a kind of the
    /// end (an epilogue), and before the elements of the end at the end of the list for the
    /// other kinds (a chapter goes before the epilogue); never before the element that opens
    /// the list (the title page)
    static qsizetype newIndexIn(const BookTypeRegistry& registry,
                                const QList<ProjectElement>& elements, const KindRef& kind);

    /// @brief Whether a new or moved element of @p kind can be at place @p index of
    /// @p elements, a list without it
    ///
    /// An element of a kind that opens its section (ElementKind::first, the title page) is
    /// only first, and any other element only after the elements of such kinds: nothing goes
    /// before the title page. A kind that @p registry does not have counts as any other.
    static bool canBeAt(const BookTypeRegistry& registry, const QList<ProjectElement>& elements,
                        const KindRef& kind, qsizetype index);

    /// @brief First place of @p elements after the elements of the kinds that open their
    /// section (the title page); 0 when it has none
    static qsizetype afterOpeningOf(const BookTypeRegistry& registry,
                                    const QList<ProjectElement>& elements);

    /// @brief The elements of @p elements and of the groups in them, without the groups, in
    /// reading order: the content of a list as the reader meets it
    static QList<const ProjectElement*> contentOf(const BookTypeRegistry& registry,
                                                  const QList<ProjectElement>& elements);

    /// @brief The elements that open @p elements: those of the kinds of the start (a prologue)
    /// before the rest of its content, also inside groups
    static QList<const ProjectElement*> openingElementsOf(const BookTypeRegistry& registry,
                                                          const QList<ProjectElement>& elements);

    /// @brief The elements that close @p elements: those of the kinds of the end (an epilogue)
    /// after the rest of its content, also inside groups
    static QList<const ProjectElement*> closingElementsOf(const BookTypeRegistry& registry,
                                                          const QList<ProjectElement>& elements);

    /// @brief Ids of the packages the project names: of its type, of the kinds it took and of
    /// the kinds of its elements, each once, in this order
    [[nodiscard]] QStringList packageIds() const;

    /// @brief Packages of the type, the kinds and the elements that @p registry does not have,
    /// or has without a kind the project names (another version of the package), sorted
    [[nodiscard]] QStringList missingPackages(const BookTypeRegistry& registry) const;

    /// @brief The project as the JSON object of its .klh file
    [[nodiscard]] QJsonObject toJson() const;

    /// @brief Project of the JSON object of a .klh file
    /// @param problems Gets one line per problem: "<field>: <what is wrong>"
    /// @return The project, or nullopt when it has problems
    static std::optional<BookProject> fromJson(const QJsonObject& json, QStringList& problems);

    /// @brief Whether @p json is a project file of a format newer than FORMAT: saved by a newer
    /// version of Kalahari, which this version cannot read
    static bool isNewerFormat(const QJsonObject& json);

    /// @brief Whether @p data, the contents of a .klh file, is a project file of a newer format;
    /// false when it is not an object of JSON
    static bool isNewerFormat(const QByteArray& data);

    /// @brief Whether the .klh file @p path is a project file of a newer format; false when it
    /// cannot be read as an object of JSON
    static bool isNewerFormatFile(const QString& path);

    /// @brief Whether @p json is a project file of a format older than FORMAT, or without a
    /// format: saved by an older version of Kalahari, which this version cannot read
    static bool isOlderFormat(const QJsonObject& json);

    /// @brief Whether the .klh file @p path is a project file of an older format; false when it
    /// cannot be read as an object of JSON
    static bool isOlderFormatFile(const QString& path);

    /// @brief Save the project to the .klh file @p path, replacing it in one step
    /// @return false, with the reason in the log, when the file cannot be written
    [[nodiscard]] bool save(const QString& path) const;

    /// @brief Read the project of the .klh file @p path
    /// @param problems Gets one line per problem: "<field>: <what is wrong>"
    /// @return The project, or nullopt when the file cannot be read or has problems
    static std::optional<BookProject> load(const QString& path, QStringList& problems);

    /// @brief Read the project of @p data, the contents of a .klh file (e.g. in an archive)
    /// @param name Name of the file, for the problems of its JSON
    /// @param problems Gets one line per problem: "<field>: <what is wrong>"
    /// @return The project, or nullopt when the contents have problems
    static std::optional<BookProject> read(const QByteArray& data, const QString& name,
                                           QStringList& problems);
};

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_BOOK_PROJECT_H
