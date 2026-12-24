// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_book_project.cpp
/// @brief Book project and its .klh file: every field, kinds of other types and of packages
/// that are not installed, files with problems and the example project

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/page_start.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimeZone>

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::core {

namespace {

QString builtInDirectory() {
    return QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes");
}

std::string joined(const QStringList& list) {
    return list.join(QStringLiteral(", ")).toStdString();
}

/// Kinds with their packages, "?" for a kind that was not found
std::string references(const QList<KindRef>& kinds) {
    QStringList list;
    for (const KindRef& ref : kinds) {
        list << (ref ? ref.reference() : QStringLiteral("?"));
    }
    return joined(list);
}

void loadBuiltIn(BookTypeRegistry& registry) {
    registry.load({builtInDirectory()});
    REQUIRE(registry.problems().isEmpty());
}

QJsonObject jsonOf(const QByteArray& text) {
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(text, &error);
    INFO(error.errorString().toStdString());
    REQUIRE(document.isObject());
    return document.object();
}

/// Project of @p text, which must have no problems
BookProject projectOf(const QByteArray& text) {
    QStringList problems;
    std::optional<BookProject> project = BookProject::fromJson(jsonOf(text), problems);
    INFO(joined(problems));
    REQUIRE(project.has_value());
    REQUIRE(problems.isEmpty());
    return *project;
}

QDateTime utc(int day, int hour, int minute, int second = 0) {
    return QDateTime(QDate(2026, 10, day), QTime(hour, minute, second), QTimeZone::utc());
}

/// A novel with a kind of literature non-fiction, with every field the program knows
const char* const NOVEL = R"({
  "format": 2,
  "id": "5f0c3a52-8d1e-4f7a-9b20-6c1d2e3f4a5b",
  "created": "2026-10-09T10:00:00Z",
  "modified": "2026-10-09T12:30:00Z",
  "type": { "id": "kalahari.novel", "version": "1.0" },
  "kinds": ["kalahari.nonfiction:bibliography"],
  "books": [
    {
      "id": "c2a1", "title": "My Novel", "author": "Anna Nowak", "language": "pl",
      "genre": "saga", "name": "Text", "partsLayer": false, "sections": "matter",
      "folder": "book",
      "front": [
        { "id": "e1", "kind": "kalahari.base:title_page", "title": "Title page",
          "file": "book/title_page_001.kchapter", "status": "draft" }
      ],
      "main": [
        { "id": "e2", "kind": "kalahari.base:part", "title": "Part One",
          "elements": [
            { "id": "e3", "kind": "kalahari.base:chapter", "title": "Chapter 1",
              "file": "book/chapter_001.kchapter", "status": "revision",
              "firstPage": "left" }
          ] }
      ],
      "back": [
        { "id": "e5", "kind": "kalahari.nonfiction:bibliography", "title": "Bibliography",
          "file": "book/bibliography_001.json", "status": "final" }
      ]
    }
  ],
  "workshop": {
    "name": "Notebook", "grouped": true,
    "elements": [
      { "id": "e4", "kind": "kalahari.base:character", "title": "Anna",
        "file": "workshop/character_001.json" }
    ]
  }
})";

ProjectElement element(const char* id, const char* packageId, const char* kindId,
                       const char* title) {
    ProjectElement result;
    result.id = QString::fromLatin1(id);
    result.kind = {.packageId = QString::fromLatin1(packageId),
                   .kindId = QString::fromLatin1(kindId)};
    result.title = QString::fromLatin1(title);
    return result;
}

/// A series of two books with every field set, also fields the program does not know
BookProject fullProject() {
    ProjectElement titlePage = element("e1", "kalahari.base", "title_page", "Title page");
    titlePage.file = QStringLiteral("book/title_page_001.kchapter");
    titlePage.status = QStringLiteral("final");

    ProjectElement motto = element("e2", "kalahari.base", "motto", "Motto");
    motto.file = QStringLiteral("book/motto_001.kchapter");
    motto.status = QStringLiteral("draft");
    ProjectElement chapter = element("e3", "kalahari.base", "chapter", "Chapter 1");
    chapter.file = QStringLiteral("book/chapter_001.kchapter");
    chapter.status = QStringLiteral("revision");
    chapter.firstPage = PageStart::Left;
    chapter.extra.insert(QStringLiteral("pov"), QStringLiteral("Anna"));
    ProjectElement part = element("e4", "kalahari.base", "part", "Part One");
    part.elements = {motto, chapter};

    ProjectElement bibliography =
        element("e5", "kalahari.nonfiction", "bibliography", "Bibliography");
    bibliography.file = QStringLiteral("book/bibliography_001.json");

    ProjectBook first;
    first.id = QStringLiteral("b1");
    first.title = QStringLiteral("My Novel");
    first.author = QStringLiteral("Anna Nowak");
    first.language = QStringLiteral("pl");
    first.genre = QStringLiteral("saga");
    first.name = QStringLiteral("Text");
    first.partsLayer = false;
    first.sectionSet = QString::fromLatin1(ProjectBook::CUSTOM_SECTIONS);
    first.sectionNames = {QStringLiteral("Przedmowa i wstęp"), QStringLiteral("Opowieść"),
                          QStringLiteral("Dodatki")};
    first.sectionNamesExtra.insert(QStringLiteral("workshop"), QStringLiteral("Notatki"));
    first.folder = QStringLiteral("book");
    first.frontElements = {titlePage};
    first.mainElements = {part};
    first.backElements = {bibliography};
    ProjectElement notes;
    notes.id = QStringLiteral("e9");
    notes.title = QStringLiteral("Notatki");
    notes.file = QStringLiteral("book/file_001.kchapter");
    notes.extra.insert(QStringLiteral("pinned"), true);
    first.files = {notes};
    first.extra.insert(QStringLiteral("cover"), QStringLiteral("cover.jpg"));

    ProjectElement nextChapter = element("e6", "kalahari.base", "chapter", "Chapter 1");
    nextChapter.file = QStringLiteral("book2/chapter_001.kchapter");
    nextChapter.status = QStringLiteral("draft");

    ProjectBook second;
    second.id = QStringLiteral("b2");
    second.title = QStringLiteral("My Novel II");
    second.author = QStringLiteral("Anna Nowak");
    second.language = QStringLiteral("en");
    second.sectionSet = QStringLiteral("arc");
    second.folder = QStringLiteral("book2");
    second.mainElements = {nextChapter};

    ProjectElement character = element("e7", "kalahari.base", "character", "Anna");
    character.file = QStringLiteral("workshop/character_001.json");
    character.description = QStringLiteral("The heroine.\nShe leads the caravan.");
    character.fields = {{.name = QStringLiteral("Age"), .value = QStringLiteral("32"), .extra = {}},
                        {.name = QStringLiteral("Eyes"), .value = QString(), .extra = {}}};
    character.fields[1].extra.insert(QStringLiteral("hidden"), true);
    character.links = {{.to = QStringLiteral("e3"),
                        .role = QStringLiteral("inspiration"),
                        .paragraph = 2,
                        .excerpt = QStringLiteral("The storm came from the west."),
                        .note = QStringLiteral("Her fear of water"),
                        .extra = {}},
                       {.to = QStringLiteral("b1/main"),
                        .role = {},
                        .paragraph = 0,
                        .excerpt = {},
                        .note = {},
                        .extra = {}}};
    character.links[0].extra.insert(QStringLiteral("colour"), QStringLiteral("red"));
    character.rotation = 270;
    character.viewExtra.insert(QStringLiteral("zoom"), 2);
    ProjectElement note = element("e8", "kalahari.base", "work_note", "Ideas");
    note.file = QStringLiteral("workshop/work_note_001.kchapter");
    note.status = QStringLiteral("draft");

    BookProject project;
    project.id = QStringLiteral("5f0c3a52-8d1e-4f7a-9b20-6c1d2e3f4a5b");
    project.created = utc(9, 10, 0);
    project.modified = utc(9, 12, 30, 15);
    project.type = ProjectType{.id = QStringLiteral("kalahari.novel"),
                               .version = QStringLiteral("1.0"),
                               .extra = {}};
    project.type->extra.insert(QStringLiteral("channel"), QStringLiteral("beta"));
    project.kinds = {{.packageId = QStringLiteral("kalahari.nonfiction"),
                      .kindId = QStringLiteral("bibliography")},
                     {.packageId = QStringLiteral("kalahari.screenplay"),
                      .kindId = QStringLiteral("logline")}};
    project.books = {first, second};
    project.workshop.name = QStringLiteral("Notebook");
    project.workshop.grouped = true;
    project.workshop.elements = {character, note};
    project.workshop.extra.insert(QStringLiteral("sort"), QStringLiteral("title"));
    project.series = QStringLiteral("Saga");
    project.extra.insert(QStringLiteral("shelf"),
                         QJsonObject{{QStringLiteral("name"), QStringLiteral("Fiction")}});
    return project;
}

/// Problems of @p text, one per line
std::string problemsOf(const QByteArray& text) {
    QStringList problems;
    const std::optional<BookProject> project = BookProject::fromJson(jsonOf(text), problems);
    CHECK_FALSE(project.has_value());
    return problems.join(QLatin1Char('\n')).toStdString();
}

/// A project whose only book has @p element in its main part
QByteArray withElement(const char* element) {
    return QStringLiteral(R"({ "format": 2, "id": "p", "books": [
                                 { "id": "b", "folder": "book", "main": [ %1 ] } ] })")
        .arg(QString::fromUtf8(element))
        .toUtf8();
}

}  // namespace

// =============================================================================
// Fields
// =============================================================================

TEST_CASE("Book project: a .klh file with every field", "[core][bookproject]") {
    const BookProject project = projectOf(NOVEL);

    CHECK(project.id == QStringLiteral("5f0c3a52-8d1e-4f7a-9b20-6c1d2e3f4a5b"));
    CHECK(project.created == utc(9, 10, 0));
    CHECK(project.modified == utc(9, 12, 30));
    REQUIRE(project.type.has_value());
    CHECK_FALSE(project.isUserProject());
    CHECK(project.type->id == QStringLiteral("kalahari.novel"));
    CHECK(project.type->version == QStringLiteral("1.0"));
    REQUIRE(project.kinds.size() == 1);
    CHECK(project.kinds.at(0).toString() == QStringLiteral("kalahari.nonfiction:bibliography"));

    REQUIRE(project.books.size() == 1);
    const ProjectBook& book = project.books.at(0);
    CHECK(book.id == QStringLiteral("c2a1"));
    CHECK(book.title == QStringLiteral("My Novel"));
    CHECK(book.author == QStringLiteral("Anna Nowak"));
    CHECK(book.language == QStringLiteral("pl"));
    CHECK(book.genre == QStringLiteral("saga"));
    CHECK(book.name == QStringLiteral("Text"));
    CHECK_FALSE(book.partsLayer);
    CHECK(book.sectionSet == QStringLiteral("matter"));
    CHECK(book.sectionNames.isEmpty());
    CHECK(book.sectionName(BookPlace::Main) == QStringLiteral("Tekst główny"));
    CHECK(book.folder == QStringLiteral("book"));

    REQUIRE(book.frontElements.size() == 1);
    const ProjectElement& titlePage = book.frontElements.at(0);
    CHECK(titlePage.id == QStringLiteral("e1"));
    CHECK(titlePage.kind.packageId == QStringLiteral("kalahari.base"));
    CHECK(titlePage.kind.kindId == QStringLiteral("title_page"));
    CHECK(titlePage.title == QStringLiteral("Title page"));
    CHECK(titlePage.file == QStringLiteral("book/title_page_001.kchapter"));
    CHECK(titlePage.status == QStringLiteral("draft"));
    CHECK(titlePage.firstPage == PageStart::Auto);  // As its kind says: no field
    CHECK(titlePage.elements.isEmpty());
    CHECK(titlePage.extra.isEmpty());

    REQUIRE(book.mainElements.size() == 1);
    const ProjectElement& part = book.mainElements.at(0);
    CHECK(part.kind.toString() == QStringLiteral("kalahari.base:part"));
    CHECK(part.file.isEmpty());
    CHECK(part.status.isEmpty());
    REQUIRE(part.elements.size() == 1);
    CHECK(part.elements.at(0).id == QStringLiteral("e3"));
    CHECK(part.elements.at(0).status == QStringLiteral("revision"));
    CHECK(part.elements.at(0).firstPage == PageStart::Left);

    REQUIRE(book.backElements.size() == 1);
    CHECK(book.backElements.at(0).kind.toString() ==
          QStringLiteral("kalahari.nonfiction:bibliography"));
    CHECK(book.backElements.at(0).status == QStringLiteral("final"));

    CHECK(project.workshop.name == QStringLiteral("Notebook"));
    CHECK(project.workshop.grouped);
    REQUIRE(project.workshop.elements.size() == 1);
    CHECK(project.workshop.elements.at(0).file == QStringLiteral("workshop/character_001.json"));
    CHECK(project.workshop.elements.at(0).status.isEmpty());

    // Written back, the file has the same fields
    CHECK(project.toJson() == jsonOf(NOVEL));
}

TEST_CASE("Book project: a project is saved and read back unchanged", "[core][bookproject]") {
    const BookProject project = fullProject();

    QStringList problems;
    const std::optional<BookProject> fromJson = BookProject::fromJson(project.toJson(), problems);
    INFO(joined(problems));
    REQUIRE(fromJson.has_value());
    CHECK(*fromJson == project);

    const QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("My Novel.klh"));
    REQUIRE(project.save(path));
    const std::optional<BookProject> loaded = BookProject::load(path, problems);
    INFO(joined(problems));
    REQUIRE(loaded.has_value());
    CHECK(*loaded == project);

    // A field that changes makes another project
    BookProject changed = project;
    changed.books[0].mainElements[0].elements[1].status = QStringLiteral("final");
    CHECK_FALSE(changed == project);
    changed = project;
    changed.books[0].mainElements[0].elements[1].firstPage = PageStart::Next;
    CHECK_FALSE(changed == project);
    changed = project;
    changed.books[0].sectionNames[1] = QStringLiteral("Historia");
    CHECK_FALSE(changed == project);
    changed = project;
    changed.books[0].files[0].title = QStringLiteral("Wycinki");
    CHECK_FALSE(changed == project);
    changed = project;
    changed.workshop.elements[0].description = QStringLiteral("The guide.");
    CHECK_FALSE(changed == project);
    changed = project;
    changed.workshop.elements[0].fields[0].value = QStringLiteral("33");
    CHECK_FALSE(changed == project);
    changed = project;
    changed.workshop.elements[0].links.removeLast();
    CHECK_FALSE(changed == project);
    changed = project;
    changed.workshop.elements[0].links[0].paragraph = 3;
    CHECK_FALSE(changed == project);
    changed = project;
    changed.workshop.elements[0].rotation = 0;
    CHECK_FALSE(changed == project);
    changed = project;
    changed.workshop.elements[0].viewExtra.remove(QStringLiteral("zoom"));
    CHECK_FALSE(changed == project);
}

TEST_CASE("Book project: the fields of a series and the values each book gives them",
          "[core][bookproject]") {
    BookProject project = fullProject();
    BookCustomField publisher;
    publisher.id = QStringLiteral("f1");
    publisher.name = QStringLiteral("Publisher");
    project.seriesFields = {publisher};
    project.books[0].seriesFieldValues.insert(QStringLiteral("f1"), QStringLiteral("Iskry"));

    QStringList problems;
    CHECK(BookProject::fromJson(project.toJson(), problems) == project);
    CHECK(problems.isEmpty());
}

TEST_CASE("Book project: the description, own fields, links and turn of a material",
          "[core][bookproject]") {
    const char* const text = R"({
      "format": 2, "id": "p",
      "books": [
        { "id": "c2a1", "folder": "book", "main": [
            { "id": "e3", "kind": "kalahari.base:chapter", "title": "Chapter 1" } ] }
      ],
      "workshop": { "grouped": false, "elements": [
        { "id": "e7", "kind": "kalahari.base:material", "title": "map",
          "file": "workshop/map.png", "description": "The oasis and the road.",
          "fields": [ { "name": "Scale", "value": "1 : 50 000" },
                      { "name": "Source", "value": "", "page": 4 } ],
          "links": ["e3", "c2a1/main"], "view": { "rotation": 90, "zoom": 2 } },
        { "id": "e8", "kind": "kalahari.base:material", "title": "photo",
          "file": "workshop/photo.jpg" },
        { "id": "e9", "kind": "kalahari.base:material", "title": "Kalahari",
          "url": "https://pl.wikipedia.org/wiki/Kalahari" },
        { "id": "e10", "kind": "kalahari.base:material", "title": "camel",
          "file": "workshop/camel.jpg", "url": "https://example.org/camel.jpg" },
        { "id": "e11", "kind": "kalahari.base:material", "title": "Caravan Trails" }
      ] }
    })";
    const BookProject project = projectOf(text);

    // A file, a web address, both (the copy of a picture on the web) or neither
    CHECK(project.workshop.elements.at(0).url.isEmpty());
    CHECK(project.workshop.elements.at(2).url ==
          QStringLiteral("https://pl.wikipedia.org/wiki/Kalahari"));
    CHECK(project.workshop.elements.at(2).file.isEmpty());
    CHECK(project.workshop.elements.at(3).url == QStringLiteral("https://example.org/camel.jpg"));
    CHECK(project.workshop.elements.at(3).file == QStringLiteral("workshop/camel.jpg"));
    CHECK(project.workshop.elements.at(4).url.isEmpty());
    CHECK(project.workshop.elements.at(4).file.isEmpty());
    BookProject moved = project;
    moved.workshop.elements[2].url = QStringLiteral("https://example.org/");
    CHECK_FALSE(moved == project);

    const ProjectElement& map = project.workshop.elements.at(0);
    CHECK(map.description == QStringLiteral("The oasis and the road."));
    REQUIRE(map.fields.size() == 2);
    CHECK(map.fields.at(0).name == QStringLiteral("Scale"));
    CHECK(map.fields.at(0).value == QStringLiteral("1 : 50 000"));
    CHECK(map.fields.at(1).value.isEmpty());
    CHECK(map.fields.at(1).extra.value(QStringLiteral("page")).toInt() == 4);
    CHECK(map.linkTargets() == QStringList{QStringLiteral("e3"), QStringLiteral("c2a1/main")});
    CHECK(map.rotation == 90);
    CHECK(map.viewExtra.keys() == QStringList{QStringLiteral("zoom")});
    CHECK(map.extra.isEmpty());

    // An element without them has none, and saves none
    const ProjectElement& photo = project.workshop.elements.at(1);
    CHECK(photo.description.isEmpty());
    CHECK(photo.fields.isEmpty());
    CHECK(photo.links.isEmpty());
    CHECK(photo.rotation == 0);
    CHECK(project.toJson()[QStringLiteral("workshop")] ==
          jsonOf(text)[QStringLiteral("workshop")]);

    // The links name elements and the sections of the book
    CHECK(project.sectionLink(BookPlace::Front) == QStringLiteral("c2a1/front"));
    CHECK(project.sectionLink(BookPlace::Main) == QStringLiteral("c2a1/main"));
    CHECK(project.sectionLink(BookPlace::Back) == QStringLiteral("c2a1/back"));
    CHECK(project.sectionLink(BookPlace::Workshop).isEmpty());
    CHECK(project.sectionLink(BookPlace::Main, 1).isEmpty());
    CHECK(project.linkedSection(QStringLiteral("c2a1/back")) == BookPlace::Back);
    CHECK_FALSE(project.linkedSection(QStringLiteral("e3")).has_value());
    CHECK_FALSE(project.linkedSection(QStringLiteral("other/main")).has_value());
    CHECK(project.hasLinkTarget(QStringLiteral("e3")));
    CHECK(project.hasLinkTarget(QStringLiteral("e8")));
    CHECK(project.hasLinkTarget(QStringLiteral("c2a1/front")));
    CHECK_FALSE(project.hasLinkTarget(QStringLiteral("e99")));
    CHECK_FALSE(project.hasLinkTarget(QStringLiteral("c2a1/workshop")));
    CHECK_FALSE(project.hasLinkTarget(QString()));

    // A turn back to 0 leaves no "view" when it has nothing else
    BookProject turned = project;
    turned.workshop.elements[0].rotation = 0;
    turned.workshop.elements[0].viewExtra = {};
    const QJsonObject written =
        turned.toJson()[QStringLiteral("workshop")][QStringLiteral("elements")][0].toObject();
    CHECK_FALSE(written.contains(QStringLiteral("view")));

    // A link given twice is kept once
    const BookProject twice = projectOf(R"({ "format": 2, "id": "p",
        "books": [ { "id": "b", "folder": "book", "main": [
          { "id": "e1", "kind": "kalahari.base:chapter" },
          { "id": "e2", "kind": "kalahari.base:chapter", "links": ["e1", "e1"] } ] } ] })");
    CHECK(twice.books.at(0).mainElements.at(1).linkTargets() == QStringList{QStringLiteral("e1")});
}

TEST_CASE("Book project: the scenes in the plan of a text", "[core][bookproject][plot]") {
    const char* const text = R"({
      "format": 2, "id": "p",
      "books": [
        { "id": "b", "folder": "book", "main": [
            { "id": "e1", "kind": "kalahari.base:chapter", "title": "Chapter 1",
              "plot": { "pov": "Amara", "planned": [
                { "title": "The Well", "description": "They find it dry.", "pov": "Amara",
                  "color": "rose", "after": 2, "mood": "dry" },
                { "title": "Night", "after": 0 } ] } } ] }
      ]
    })";
    const BookProject project = projectOf(text);
    const ProjectElement* chapter = project.findElement(QStringLiteral("e1"));
    REQUIRE(chapter != nullptr);
    REQUIRE(chapter->plot.planned.size() == 2);
    const PlannedScene& well = chapter->plot.planned.at(0);
    CHECK(well.after == 2);
    CHECK(well.plot.title == QStringLiteral("The Well"));
    CHECK(well.plot.description == QStringLiteral("They find it dry."));
    CHECK(well.plot.pov == QStringLiteral("Amara"));
    CHECK(well.plot.color == QStringLiteral("rose"));
    // A scene in the plan has no state; a field this version does not know is kept
    CHECK(well.plot.status.isEmpty());
    CHECK(well.plot.extra.keys() == QStringList{QStringLiteral("mood")});
    CHECK(chapter->plot.planned.at(1).after == 0);
    CHECK(chapter->plot.planned.at(1).plot.title == QStringLiteral("Night"));
    // Written back, the text has the same plan
    const auto chapterOf = [](const QJsonObject& json) {
        return json[QStringLiteral("books")][0][QStringLiteral("main")][0].toObject();
    };
    CHECK(chapterOf(project.toJson()) == chapterOf(jsonOf(text)));

    // A plan alone is a plot; without it, a plot that says nothing more leaves no "plot"
    BookProject planOnly = project;
    planOnly.findElement(QStringLiteral("e1"))->plot.pov.clear();
    CHECK_FALSE(planOnly.findElement(QStringLiteral("e1"))->plot.isEmpty());
    planOnly.findElement(QStringLiteral("e1"))->plot.planned.clear();
    CHECK(planOnly.findElement(QStringLiteral("e1"))->plot.isEmpty());
    CHECK_FALSE(chapterOf(planOnly.toJson()).contains(QStringLiteral("plot")));
}

TEST_CASE("Book project: the description and the plot of a text on the plot board",
          "[core][bookproject][plot]") {
    const char* const text = R"({
      "format": 2, "id": "p",
      "books": [
        { "id": "c2a1", "folder": "book", "main": [
            { "id": "e2", "kind": "kalahari.base:part", "title": "Part One", "elements": [
              { "id": "e3", "kind": "kalahari.base:chapter", "title": "Chapter 1",
                "description": "Amara joins the caravan.",
                "plot": { "pov": "Amara", "place": "Dakhla", "time": "Day 1", "color": "teal",
                          "arc": "A",
                          "opening": { "title": "The Market", "description": "She pays too much.",
                                       "status": "final", "mood": "loud" } } } ] },
            { "id": "e4", "kind": "kalahari.base:chapter", "title": "Chapter 2" } ] }
      ]
    })";
    const BookProject project = projectOf(text);
    const ProjectElement* chapter = project.findElement(QStringLiteral("e3"));
    REQUIRE(chapter != nullptr);
    CHECK(chapter->description == QStringLiteral("Amara joins the caravan."));
    CHECK(chapter->plot.pov == QStringLiteral("Amara"));
    CHECK(chapter->plot.place == QStringLiteral("Dakhla"));
    CHECK(chapter->plot.time == QStringLiteral("Day 1"));
    CHECK(chapter->plot.color == QStringLiteral("teal"));
    // A field of the plot this version does not know is kept
    CHECK(chapter->plot.extra.keys() == QStringList{QStringLiteral("arc")});
    // The first scene of the text, before any scene break, with its own fields
    CHECK(chapter->plot.opening.title == QStringLiteral("The Market"));
    CHECK(chapter->plot.opening.description == QStringLiteral("She pays too much."));
    CHECK(chapter->plot.opening.status == QStringLiteral("final"));
    CHECK(chapter->plot.opening.pov.isEmpty());
    CHECK(chapter->plot.opening.extra.keys() == QStringList{QStringLiteral("mood")});
    CHECK_FALSE(chapter->plot.isEmpty());
    // Written back, the text has the same fields
    const auto chapterOf = [](const QJsonObject& json) {
        return json[QStringLiteral("books")][0][QStringLiteral("main")][0]
                   [QStringLiteral("elements")][0]
                       .toObject();
    };
    CHECK(chapterOf(project.toJson()) == chapterOf(jsonOf(text)));

    // A text without a plot has none and saves none
    const ProjectElement* other = project.findElement(QStringLiteral("e4"));
    REQUIRE(other != nullptr);
    CHECK(other->plot.isEmpty());
    CHECK(other->description.isEmpty());

    // A plot that says nothing more leaves no "plot"
    BookProject cleared = project;
    cleared.findElement(QStringLiteral("e3"))->plot = {};
    CHECK_FALSE(cleared == project);
    const QJsonObject written = cleared.toJson()[QStringLiteral("books")][0][QStringLiteral(
        "main")][0][QStringLiteral("elements")][0].toObject();
    CHECK_FALSE(written.contains(QStringLiteral("plot")));
    CHECK(written[QStringLiteral("description")].toString() ==
          QStringLiteral("Amara joins the caravan."));

    // Only the color changed is another project
    BookProject recolored = project;
    recolored.findElement(QStringLiteral("e3"))->plot.color = QStringLiteral("rose");
    CHECK_FALSE(recolored == project);
}

TEST_CASE("Book project: a link with its role, paragraph, excerpt and note",
          "[core][bookproject][links]") {
    const char* const text = R"({
      "format": 2, "id": "p",
      "books": [
        { "id": "c2a1", "folder": "book", "main": [
            { "id": "e3", "kind": "kalahari.base:chapter", "title": "Chapter 1" } ] }
      ],
      "workshop": { "grouped": false, "elements": [
        { "id": "e7", "kind": "kalahari.base:quote", "title": "Desert",
          "links": [
            { "to": "e3", "role": "quoted", "paragraph": 4,
              "excerpt": "- And the water? - asked Nadia.", "note": "Nadia's line",
              "colour": "red" },
            "c2a1/main",
            { "to": "c2a1/back" },
            { "to": "e3", "role": "source" } ] }
      ] }
    })";
    const BookProject project = projectOf(text);
    const ProjectElement& quote = project.workshop.elements.at(0);

    // The ids and the objects are links alike; a link given twice is kept once, the first one
    CHECK(quote.linkTargets() == (QStringList{QStringLiteral("e3"), QStringLiteral("c2a1/main"),
                                              QStringLiteral("c2a1/back")}));
    const ElementLink* inText = quote.linkTo(QStringLiteral("e3"));
    REQUIRE(inText != nullptr);
    CHECK(inText->role == QStringLiteral("quoted"));
    CHECK(inText->paragraph == 4);
    CHECK(inText->excerpt == QStringLiteral("- And the water? - asked Nadia."));
    CHECK(inText->note == QStringLiteral("Nadia's line"));
    CHECK(inText->extra.keys() == QStringList{QStringLiteral("colour")});
    CHECK(inText->hasDetails());
    REQUIRE(quote.linkTo(QStringLiteral("c2a1/main")) != nullptr);
    CHECK_FALSE(quote.linkTo(QStringLiteral("c2a1/main"))->hasDetails());
    CHECK_FALSE(quote.linkTo(QStringLiteral("c2a1/back"))->hasDetails());
    CHECK(quote.linkTo(QStringLiteral("e99")) == nullptr);

    // Saved, a link with details is an object with them and what it does not know; a link
    // without them is its id
    const QJsonArray written = project.toJson()[QStringLiteral("workshop")]
                                   [QStringLiteral("elements")][0][QStringLiteral("links")]
                                       .toArray();
    REQUIRE(written.size() == 3);
    CHECK(written.at(0).toObject() ==
          QJsonObject{{QStringLiteral("to"), QStringLiteral("e3")},
                      {QStringLiteral("role"), QStringLiteral("quoted")},
                      {QStringLiteral("paragraph"), 4},
                      {QStringLiteral("excerpt"),
                       QStringLiteral("- And the water? - asked Nadia.")},
                      {QStringLiteral("note"), QStringLiteral("Nadia's line")},
                      {QStringLiteral("colour"), QStringLiteral("red")}});
    CHECK(written.at(1) == QJsonValue(QStringLiteral("c2a1/main")));
    CHECK(written.at(2) == QJsonValue(QStringLiteral("c2a1/back")));

    // Only the details it has: a role alone
    BookProject roleOnly = project;
    roleOnly.workshop.elements[0].links[0] = ElementLink{.to = QStringLiteral("e3"),
                                                         .role = QStringLiteral("source"),
                                                         .paragraph = 0,
                                                         .excerpt = {},
                                                         .note = {},
                                                         .extra = {}};
    CHECK(roleOnly.toJson()[QStringLiteral("workshop")][QStringLiteral("elements")][0]
                           [QStringLiteral("links")][0]
                               .toObject() ==
          QJsonObject{{QStringLiteral("to"), QStringLiteral("e3")},
                      {QStringLiteral("role"), QStringLiteral("source")}});

    // Read again, it is the same
    const QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("project.kalahari"));
    REQUIRE(project.save(path));
    QStringList problems;
    const std::optional<BookProject> loaded = BookProject::load(path, problems);
    INFO(joined(problems));
    REQUIRE(loaded.has_value());
    CHECK(*loaded == project);
}

TEST_CASE("Book project: fields this version does not know are kept", "[core][bookproject]") {
    const char* const text = R"({
      "format": 2, "id": "p", "shelf": { "name": "Fiction" },
      "type": { "id": "kalahari.novel", "version": "1.0", "channel": "beta" },
      "kinds": [],
      "books": [
        { "id": "b", "title": "", "author": "", "language": "", "genre": "", "partsLayer": true,
          "sections": { "front": "Przedmowa", "main": "Opowieść", "back": "Dodatki",
                        "workshop": "Notatki" },
          "folder": "book", "cover": "cover.jpg", "front": [], "back": [],
          "main": [
            { "id": "e1", "kind": "kalahari.base:part", "title": "Part One", "pov": "Anna",
              "elements": [
                { "id": "e2", "kind": "kalahari.base:chapter", "title": "Chapter 1",
                  "words": 1200 }
              ] }
          ] }
      ],
      "workshop": { "grouped": false, "elements": [], "sort": "title" }
    })";
    const BookProject project = projectOf(text);

    const auto textOf = [](const QJsonObject& object, const char* key) {
        return object.value(QLatin1String(key)).toString();
    };
    CHECK(project.extra.keys() == QStringList{QStringLiteral("shelf")});
    CHECK(textOf(project.extra.value(QStringLiteral("shelf")).toObject(), "name") ==
          QStringLiteral("Fiction"));
    CHECK(textOf(project.type->extra, "channel") == QStringLiteral("beta"));
    CHECK(textOf(project.books.at(0).extra, "cover") == QStringLiteral("cover.jpg"));
    CHECK(project.books.at(0).sectionNames ==
          QStringList{QStringLiteral("Przedmowa"), QStringLiteral("Opowieść"),
                      QStringLiteral("Dodatki")});
    CHECK(textOf(project.books.at(0).sectionNamesExtra, "workshop") == QStringLiteral("Notatki"));
    const ProjectElement& part = project.books.at(0).mainElements.at(0);
    CHECK(textOf(part.extra, "pov") == QStringLiteral("Anna"));
    CHECK(part.elements.at(0).extra.value(QStringLiteral("words")).toInt() == 1200);
    CHECK(textOf(project.workshop.extra, "sort") == QStringLiteral("title"));

    CHECK(project.toJson() == jsonOf(text));
}

// =============================================================================
// Elements
// =============================================================================

TEST_CASE("Book project: elements are found, added, moved and taken out",
          "[core][bookproject]") {
    BookProject project = projectOf(NOVEL);
    const auto order = [&project]() {
        QStringList ids;
        for (const ProjectElement* element : project.readingOrder()) {
            ids << element->id;
        }
        return joined(ids);
    };

    // The front, main and back parts with the elements inside groups; not the Workshop
    CHECK(order() == "e1, e2, e3, e5");
    CHECK(project.elementsIn(BookPlace::Front).at(0).id == QStringLiteral("e1"));
    CHECK(project.elementsIn(BookPlace::Back).at(0).id == QStringLiteral("e5"));
    CHECK(project.elementsIn(BookPlace::Workshop).at(0).id == QStringLiteral("e4"));

    REQUIRE(project.findElement(QStringLiteral("e3")) != nullptr);
    CHECK(project.findElement(QStringLiteral("e3"))->title == QStringLiteral("Chapter 1"));
    REQUIRE(project.findElement(QStringLiteral("e4")) != nullptr);
    CHECK(project.findElement(QStringLiteral("e4"))->kind.kindId == QStringLiteral("character"));
    CHECK(project.findElement(QStringLiteral("e9")) == nullptr);
    const BookProject& constProject = project;
    REQUIRE(constProject.findElement(QStringLiteral("e5")) != nullptr);
    CHECK(constProject.findElement(QStringLiteral("e5"))->status == QStringLiteral("final"));

    qsizetype index = -1;
    QList<ProjectElement>* list = project.listOf(QStringLiteral("e3"), &index);
    REQUIRE(list != nullptr);
    CHECK(list == &project.findElement(QStringLiteral("e2"))->elements);
    CHECK(index == 0);
    CHECK(project.listOf(QStringLiteral("e9")) == nullptr);

    // Added to a group and to a part
    project.findElement(QStringLiteral("e2"))
        ->elements.append(element("e6", "kalahari.base", "chapter", "Chapter 2"));
    project.elementsIn(BookPlace::Main)
        .append(element("e7", "kalahari.novel", "epilogue", "Epilogue"));
    CHECK(order() == "e1, e2, e3, e6, e7, e5");

    // Moved within their lists
    CHECK(project.moveElement(QStringLiteral("e6"), 0));
    CHECK(order() == "e1, e2, e6, e3, e7, e5");
    CHECK(project.moveElement(QStringLiteral("e7"), 0));
    CHECK(order() == "e1, e7, e2, e6, e3, e5");
    CHECK_FALSE(project.moveElement(QStringLiteral("e7"), 2));
    CHECK_FALSE(project.moveElement(QStringLiteral("e7"), -1));
    CHECK_FALSE(project.moveElement(QStringLiteral("e9"), 0));
    CHECK(order() == "e1, e7, e2, e6, e3, e5");

    // A group is taken out with the elements inside it
    const std::optional<ProjectElement> part = project.takeElement(QStringLiteral("e2"));
    REQUIRE(part.has_value());
    CHECK(part->elements.size() == 2);
    CHECK(order() == "e1, e7, e5");
    CHECK(project.findElement(QStringLiteral("e3")) == nullptr);
    CHECK_FALSE(project.takeElement(QStringLiteral("e2")).has_value());
    CHECK(project.takeElement(QStringLiteral("e4")).has_value());
    CHECK(project.workshop.elements.isEmpty());
}

TEST_CASE("Book project: files of a book outside its text", "[core][bookproject]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);
    const QByteArray text = R"({
      "format": 2, "id": "p", "type": { "id": "kalahari.novel", "version": "1.0" },
      "books": [ { "id": "b", "folder": "book",
        "main": [ { "id": "c1", "kind": "kalahari.base:chapter", "title": "Chapter 1",
                    "file": "book/chapter_001.kchapter", "status": "draft" } ],
        "files": [
          { "id": "f1", "title": "Notes", "file": "book/file_001.kchapter" },
          { "id": "f2", "title": "From the web", "file": "book/file_002.kchapter",
            "pinned": true }
        ] } ]
    })";
    BookProject project = projectOf(text);

    // Read with their ids, titles and files, without a kind and a status
    const ProjectBook& book = project.books.at(0);
    REQUIRE(book.files.size() == 2);
    CHECK(book.files.at(0).id == QStringLiteral("f1"));
    CHECK(book.files.at(0).title == QStringLiteral("Notes"));
    CHECK(book.files.at(0).file == QStringLiteral("book/file_001.kchapter"));
    CHECK(book.files.at(0).kind.toString().isEmpty());
    CHECK(book.files.at(0).status.isEmpty());
    CHECK(book.files.at(1).extra.value(QStringLiteral("pinned")).toBool());
    // Written back as they were read, with the fields the program does not know
    const auto filesOf = [](const QJsonObject& json) {
        return json.value(QStringLiteral("books"))
            .toArray()
            .at(0)
            .toObject()
            .value(QStringLiteral("files"));
    };
    CHECK(filesOf(project.toJson()) == filesOf(jsonOf(text)));

    // Found as elements of the project, but not elements of the text of the book
    REQUIRE(project.findElement(QStringLiteral("f1")) != nullptr);
    CHECK(project.findElement(QStringLiteral("f1"))->title == QStringLiteral("Notes"));
    CHECK(project.isBookFile(QStringLiteral("f1")));
    CHECK_FALSE(project.isBookFile(QStringLiteral("c1")));
    CHECK_FALSE(project.isBookFile(QString()));
    CHECK(project.readingOrder().size() == 1);
    CHECK_FALSE(project.placeOf(QStringLiteral("f2")).has_value());
    CHECK(project.movePlacesOf(registry, QStringLiteral("f2")).isEmpty());
    CHECK_FALSE(project.moveElementTo(registry, QStringLiteral("f2"),
                                      {BookPlace::Main, QString(), 0}));
    CHECK(BookProject::formOf(registry, book.files.at(0)) == ElementForm::Text);
    CHECK(project.hasFile(QStringLiteral("book/file_002.kchapter")));
    qsizetype index = -1;
    CHECK(project.listOf(QStringLiteral("f2"), &index) == &project.books[0].files);
    CHECK(index == 1);

    // Taken out, the book has no files: the .klh file has no "files"
    CHECK(project.takeElement(QStringLiteral("f1")).has_value());
    CHECK(project.takeElement(QStringLiteral("f2")).has_value());
    CHECK(project.books.at(0).files.isEmpty());
    CHECK_FALSE(project.toJson()
                    .value(QStringLiteral("books"))
                    .toArray()
                    .at(0)
                    .toObject()
                    .contains(QStringLiteral("files")));
}

TEST_CASE("Book project: places of elements, and the elements that open and close a part",
          "[core][bookproject]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);
    BookProject project = projectOf(R"({
      "format": 2, "id": "p", "type": { "id": "kalahari.novel", "version": "1.0" },
      "books": [ { "id": "b", "folder": "book",
        "front": [ { "id": "t", "kind": "kalahari.base:title_page", "title": "Title page" } ],
        "main": [
          { "id": "pro", "kind": "kalahari.novel:prologue", "title": "Prologue" },
          { "id": "p1", "kind": "kalahari.base:part", "title": "Part One", "elements": [
            { "id": "c1", "kind": "kalahari.base:chapter", "title": "Chapter 1" },
            { "id": "epi", "kind": "kalahari.novel:epilogue", "title": "Epilogue" } ] },
          { "id": "p2", "kind": "kalahari.base:part", "title": "Part Two" }
        ] } ],
      "workshop": { "elements": [
        { "id": "n", "kind": "kalahari.base:work_note", "title": "Ideas" } ] }
    })");
    const QList<ProjectElement>& body = project.elementsIn(BookPlace::Main);
    const auto ids = [](const QList<const ProjectElement*>& elements) {
        QStringList list;
        for (const ProjectElement* element : elements) {
            list << element->id;
        }
        return joined(list);
    };

    // In the part of the book or the Workshop, in the list of a group or of the part
    CHECK(project.placeOf(QStringLiteral("t")) == ElementPlace{BookPlace::Front, QString(), 0});
    CHECK(project.placeOf(QStringLiteral("p2")) == ElementPlace{BookPlace::Main, QString(), 2});
    CHECK(project.placeOf(QStringLiteral("epi")) ==
          ElementPlace{BookPlace::Main, QStringLiteral("p1"), 1});
    CHECK(project.placeOf(QStringLiteral("n")) ==
          ElementPlace{BookPlace::Workshop, QString(), 0});
    CHECK_FALSE(project.placeOf(QStringLiteral("x")).has_value());

    // The content of the body as the reader meets it, without the parts: the prologue opens
    // it and the epilogue at the end of Part One closes it, Part Two being empty
    CHECK(ids(BookProject::contentOf(registry, body)) == "pro, c1, epi");
    CHECK(ids(BookProject::openingElementsOf(registry, body)) == "pro");
    CHECK(ids(BookProject::closingElementsOf(registry, body)) == "epi");

    // Elements of the start and of the end inside groups, and at the end of the body
    project.findElement(QStringLiteral("p1"))
        ->elements.prepend(element("pro2", "kalahari.novel", "prologue", "Prologue II"));
    project.elementsIn(BookPlace::Main)
        .append(element("epi2", "kalahari.novel", "epilogue", "Epilogue II"));
    CHECK(ids(BookProject::openingElementsOf(registry, body)) == "pro, pro2");
    CHECK(ids(BookProject::closingElementsOf(registry, body)) == "epi, epi2");

    // A chapter after them: nothing closes the body; before them: nothing opens it
    project.findElement(QStringLiteral("p2"))
        ->elements.append(element("c2", "kalahari.base", "chapter", "Chapter 2"));
    CHECK(ids(BookProject::closingElementsOf(registry, body)) == "epi2");
    project.findElement(QStringLiteral("p2"))
        ->elements.append(element("c3", "kalahari.base", "chapter", "Chapter 3"));
    project.elementsIn(BookPlace::Main).removeLast();
    CHECK(ids(BookProject::closingElementsOf(registry, body)).empty());
    project.elementsIn(BookPlace::Main)
        .prepend(element("c0", "kalahari.base", "chapter", "Chapter 0"));
    CHECK(ids(BookProject::openingElementsOf(registry, body)).empty());

    // A text element of a kind that is not installed stands anywhere, like a chapter
    project.elementsIn(BookPlace::Main).removeFirst();
    ProjectElement prophecy = element("x", "addon.fantasy", "prophecy", "The Prophecy");
    prophecy.file = QStringLiteral("book/prophecy_001.kchapter");
    project.elementsIn(BookPlace::Main).prepend(prophecy);
    CHECK(ids(BookProject::contentOf(registry, body)) == "x, pro, pro2, c1, epi, c2, c3");
    CHECK(ids(BookProject::openingElementsOf(registry, body)).empty());

    // Lists without content
    CHECK(BookProject::contentOf(registry, {}).isEmpty());
    CHECK(BookProject::openingElementsOf(registry, {}).isEmpty());
    CHECK(BookProject::closingElementsOf(registry, {}).isEmpty());
}

TEST_CASE("Book project: an element moves wherever its kind can be, with the elements inside it",
          "[core][bookproject]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);
    BookProject project = projectOf(R"({
      "format": 2, "id": "p", "type": { "id": "kalahari.novel", "version": "1.0" },
      "books": [ { "id": "b", "folder": "book",
        "front": [ { "id": "t", "kind": "kalahari.base:title_page", "title": "Title page" } ],
        "main": [
          { "id": "pro", "kind": "kalahari.novel:prologue", "title": "Prologue" },
          { "id": "c1", "kind": "kalahari.base:chapter", "title": "Chapter 1" },
          { "id": "p1", "kind": "kalahari.base:part", "title": "Part One", "elements": [
            { "id": "c2", "kind": "kalahari.base:chapter", "title": "Chapter 2" } ] },
          { "id": "epi", "kind": "kalahari.novel:epilogue", "title": "Epilogue" }
        ],
        "back": [ { "id": "a", "kind": "kalahari.base:afterword", "title": "Afterword" } ] } ],
      "workshop": { "elements": [
        { "id": "n1", "kind": "kalahari.base:work_note", "title": "Ideas" },
        { "id": "n2", "kind": "kalahari.base:work_note", "title": "Plan" } ] }
    })");
    // The front, main and back part and the Workshop, each group with its elements
    const std::function<QString(const QList<ProjectElement>&)> listed =
        [&listed](const QList<ProjectElement>& elements) {
            QStringList ids;
            for (const ProjectElement& element : elements) {
                ids << (element.elements.isEmpty()
                            ? element.id
                            : element.id + QLatin1Char('[') + listed(element.elements) +
                                  QLatin1Char(']'));
            }
            return ids.join(QStringLiteral(", "));
        };
    const auto layout = [&project, &listed]() {
        return QStringLiteral("%1 | %2 | %3 | %4")
            .arg(listed(project.elementsIn(BookPlace::Front)),
                 listed(project.elementsIn(BookPlace::Main)),
                 listed(project.elementsIn(BookPlace::Back)),
                 listed(project.elementsIn(BookPlace::Workshop)))
            .toStdString();
    };
    const auto main = [](const char* groupId, qsizetype index) {
        return ElementPlace{.place = BookPlace::Main,
                            .groupId = QString::fromLatin1(groupId),
                            .index = index};
    };
    REQUIRE(layout() == "t | pro, c1, p1[c2], epi | a | n1, n2");

    // The places are in the book without the element, in reading order: the epilogue anywhere
    // in the body and in its part; the place it has is the end of the body
    CHECK(project.movePlacesOf(registry, QStringLiteral("epi")) ==
          QList<ElementPlace>{main("", 0), main("", 1), main("", 2), main("p1", 0),
                              main("p1", 1), main("", 3)});

    // A chapter also in the front and the back section, where it is not added (test report
    // of 19 October, part 3), but not before the title page
    const QList<ElementPlace> chapterPlaces =
        project.movePlacesOf(registry, QStringLiteral("c1"));
    CHECK(chapterPlaces.contains(ElementPlace{BookPlace::Front, QString(), 1}));
    CHECK_FALSE(chapterPlaces.contains(ElementPlace{BookPlace::Front, QString(), 0}));
    CHECK(chapterPlaces.contains(ElementPlace{BookPlace::Back, QString(), 1}));

    // A part only in the body, neither in a part nor in itself; a title page only in the front
    CHECK(project.movePlacesOf(registry, QStringLiteral("p1")) ==
          QList<ElementPlace>{main("", 0), main("", 1), main("", 2), main("", 3)});
    CHECK(project.movePlacesOf(registry, QStringLiteral("t")) ==
          QList<ElementPlace>{{BookPlace::Front, QString(), 0}});

    // A note of the Workshop stays in the Workshop; an element the project does not have has
    // no places
    CHECK(project.movePlacesOf(registry, QStringLiteral("n1")) ==
          QList<ElementPlace>{{BookPlace::Workshop, QString(), 0},
                              {BookPlace::Workshop, QString(), 1}});
    CHECK(project.movePlacesOf(registry, QStringLiteral("x")).isEmpty());

    // The epilogue into the part and back, the part with its chapter to the start of the body,
    // the chapter out of the part, a note within the Workshop
    CHECK(project.moveElementTo(registry, QStringLiteral("epi"), main("p1", 1)));
    CHECK(layout() == "t | pro, c1, p1[c2, epi] | a | n1, n2");
    CHECK(project.moveElementTo(registry, QStringLiteral("epi"), main("", 3)));
    CHECK(layout() == "t | pro, c1, p1[c2], epi | a | n1, n2");
    CHECK(project.moveElementTo(registry, QStringLiteral("p1"), main("", 0)));
    CHECK(layout() == "t | p1[c2], pro, c1, epi | a | n1, n2");
    CHECK(project.moveElementTo(registry, QStringLiteral("c2"), main("", 3)));
    CHECK(layout() == "t | p1, pro, c1, c2, epi | a | n1, n2");
    CHECK(project.moveElementTo(registry, QStringLiteral("n1"),
                                {BookPlace::Workshop, QString(), 1}));
    CHECK(layout() == "t | p1, pro, c1, c2, epi | a | n2, n1");

    // Where the kind cannot be, or a place that is not in the book: the project stays as it
    // was. A part goes neither into a part nor into itself.
    project.findElement(QStringLiteral("p1"))
        ->elements.append(element("c3", "kalahari.base", "chapter", "Chapter 3"));
    project.elementsIn(BookPlace::Main).append(element("p2", "kalahari.base", "part", "Part Two"));
    const BookProject before = project;
    CHECK_FALSE(project.moveElementTo(registry, QStringLiteral("p2"),
                                      {BookPlace::Front, QString(), 0}));
    CHECK_FALSE(project.moveElementTo(registry, QStringLiteral("a"), main("", 0)));
    CHECK_FALSE(project.moveElementTo(registry, QStringLiteral("c1"), main("", 9)));
    CHECK_FALSE(project.moveElementTo(registry, QStringLiteral("c1"), main("p9", 0)));
    CHECK_FALSE(project.moveElementTo(registry, QStringLiteral("p2"), main("p1", 0)));
    CHECK_FALSE(project.moveElementTo(registry, QStringLiteral("p1"), main("p1", 0)));
    CHECK_FALSE(project.moveElementTo(registry, QStringLiteral("n1"), main("", 0)));
    CHECK_FALSE(project.moveElementTo(registry, QStringLiteral("x"), main("", 0)));
    CHECK(project == before);

    // An element of a package that is not installed moves only within its list
    ProjectElement prophecy = element("x2", "addon.fantasy", "prophecy", "The Prophecy");
    prophecy.file = QStringLiteral("book/prophecy_001.kchapter");
    project.findElement(QStringLiteral("p1"))->elements.prepend(prophecy);
    CHECK(project.movePlacesOf(registry, QStringLiteral("x2")) ==
          QList<ElementPlace>{main("p1", 0), main("p1", 1)});
    CHECK(project.moveElementTo(registry, QStringLiteral("x2"), main("p1", 1)));
    CHECK(listed(project.findElement(QStringLiteral("p1"))->elements).toStdString() ==
          "c3, x2");
    CHECK_FALSE(project.moveElementTo(registry, QStringLiteral("x2"), main("", 0)));
}

TEST_CASE("Book project: nothing is moved or added before the title page",
          "[core][bookproject]") {
    // Test report of 19 October, part 1: a chapter could be moved before the title page,
    // which opens the book
    BookTypeRegistry registry;
    loadBuiltIn(registry);
    BookProject project = projectOf(R"({
      "format": 2, "id": "p", "type": { "id": "kalahari.novel", "version": "1.0" },
      "books": [ { "id": "b", "folder": "book",
        "front": [ { "id": "t", "kind": "kalahari.base:title_page", "title": "Title page" },
                   { "id": "d", "kind": "kalahari.base:dedication", "title": "For Anna" } ],
        "main": [ { "id": "c1", "kind": "kalahari.base:chapter", "title": "Chapter 1" } ],
        "back": [] } ]
    })");
    const auto front = [](qsizetype index) {
        return ElementPlace{.place = BookPlace::Front, .groupId = QString(), .index = index};
    };
    const auto frontPlaces = [&project, &registry](const char* elementId) {
        QList<qsizetype> indexes;
        for (const ElementPlace& place :
             project.movePlacesOf(registry, QString::fromLatin1(elementId))) {
            if (place.place == BookPlace::Front) {
                indexes << place.index;
            }
        }
        return indexes;
    };
    const KindRef titlePage =
        registry.findKind(QStringLiteral("kalahari.base"), QStringLiteral("title_page"));
    const KindRef chapter =
        registry.findKind(QStringLiteral("kalahari.base"), QStringLiteral("chapter"));
    const KindRef dedication =
        registry.findKind(QStringLiteral("kalahari.base"), QStringLiteral("dedication"));
    REQUIRE(titlePage);
    REQUIRE(chapter);
    REQUIRE(dedication);
    CHECK(titlePage.kind->first);
    CHECK_FALSE(chapter.kind->first);

    // The title page is first; anything else, also of a kind the program does not have,
    // after it
    const QList<ProjectElement>& frontElements = project.elementsIn(BookPlace::Front);
    CHECK(BookProject::afterOpeningOf(registry, frontElements) == 1);
    CHECK(BookProject::afterOpeningOf(registry, project.elementsIn(BookPlace::Main)) == 0);
    CHECK_FALSE(BookProject::canBeAt(registry, frontElements, chapter, 0));
    CHECK(BookProject::canBeAt(registry, frontElements, chapter, 1));
    CHECK(BookProject::canBeAt(registry, frontElements, chapter, 2));
    CHECK_FALSE(BookProject::canBeAt(registry, frontElements, chapter, 3));
    CHECK_FALSE(BookProject::canBeAt(registry, frontElements, KindRef{}, 0));
    CHECK(BookProject::canBeAt(registry, frontElements, KindRef{}, 1));
    CHECK(BookProject::canBeAt(registry, {}, titlePage, 0));
    CHECK_FALSE(BookProject::canBeAt(registry, frontElements.mid(1), titlePage, 1));
    CHECK(BookProject::newIndexIn(registry, {}, titlePage) == 0);
    CHECK(BookProject::newIndexIn(registry, frontElements.mid(1), titlePage) == 0);
    CHECK(BookProject::newIndexIn(registry, frontElements, dedication) == 2);

    // A chapter goes to the front section after the title page; the dedication has no other
    // place, and neither has the title page
    CHECK(frontPlaces("c1") == QList<qsizetype>{1, 2});
    CHECK(frontPlaces("d") == QList<qsizetype>{1});
    CHECK(frontPlaces("t") == QList<qsizetype>{0});
    const BookProject before = project;
    CHECK_FALSE(project.moveElementTo(registry, QStringLiteral("c1"), front(0)));
    CHECK(project == before);
    CHECK(project.moveElementTo(registry, QStringLiteral("c1"), front(1)));
    CHECK(project.elementsIn(BookPlace::Front).at(1).id == QStringLiteral("c1"));

    // A book where something stands before the title page: everything else goes after it,
    // and the title page back to the start
    project = projectOf(R"({
      "format": 2, "id": "p", "type": { "id": "kalahari.novel", "version": "1.0" },
      "books": [ { "id": "b", "folder": "book",
        "front": [ { "id": "d", "kind": "kalahari.base:dedication", "title": "For Anna" },
                   { "id": "t", "kind": "kalahari.base:title_page", "title": "Title page" } ],
        "main": [ { "id": "c1", "kind": "kalahari.base:chapter", "title": "Chapter 1" } ],
        "back": [] } ]
    })");
    CHECK(frontPlaces("c1") == QList<qsizetype>{2});
    CHECK(frontPlaces("d") == QList<qsizetype>{1});
    CHECK(frontPlaces("t") == QList<qsizetype>{0});
}

TEST_CASE("Book project: names of the front, main and back part", "[core][bookproject]") {
    QStringList sets;
    for (const SectionNameSet& set : ProjectBook::sectionNameSets()) {
        sets << set.id;
    }
    CHECK(joined(sets) == "sections, matter, fragments, arc");

    ProjectBook book;
    const auto names = [&book]() {
        return joined({book.sectionName(BookPlace::Front), book.sectionName(BookPlace::Main),
                       book.sectionName(BookPlace::Back)});
    };

    // Without a set, the first one, in the language of the book; a language without names of
    // its own gets the English ones
    book.language = QStringLiteral("pl");
    CHECK(names() == "Sekcja początkowa, Sekcja główna, Sekcja końcowa");
    book.language = QStringLiteral("pl_PL");
    CHECK(names() == "Sekcja początkowa, Sekcja główna, Sekcja końcowa");
    book.language = QStringLiteral("en");
    CHECK(names() == "Front Section, Main Section, Back Section");
    book.language = QStringLiteral("de");
    CHECK(names() == "Front Section, Main Section, Back Section");

    struct Set {
        const char* id;
        const char* polish;
        const char* english;
    };
    const std::vector<Set> all = {
        {.id = "sections",
         .polish = "Sekcja początkowa, Sekcja główna, Sekcja końcowa",
         .english = "Front Section, Main Section, Back Section"},
        {.id = "matter",
         .polish = "Strony początkowe, Tekst główny, Strony końcowe",
         .english = "Front Matter, Body, Back Matter"},
        {.id = "fragments",
         .polish = "Fragment początkowy, Fragment główny, Fragment końcowy",
         .english = "Opening Fragment, Main Fragment, Closing Fragment"},
        {.id = "arc",
         .polish = "Otwarcie, Rozwinięcie, Zamknięcie",
         .english = "Opening, Development, Closing"},
    };
    for (const Set& set : all) {
        INFO(set.id);
        book.sectionSet = QString::fromLatin1(set.id);
        CHECK(book.sectionNameSet().id == book.sectionSet);
        book.language = QStringLiteral("pl");
        CHECK(names() == set.polish);
        book.language = QStringLiteral("en");
        CHECK(names() == set.english);
    }

    // A set this version does not know gives the first one
    book.sectionSet = QStringLiteral("acts");
    CHECK(book.sectionNameSet().id == QStringLiteral("sections"));
    CHECK(names() == "Front Section, Main Section, Back Section");

    // The writer's own names are the same in every language
    book.sectionSet = QString::fromLatin1(ProjectBook::CUSTOM_SECTIONS);
    book.sectionNames = {QStringLiteral("Przedmowa i wstęp"), QStringLiteral("Opowieść"),
                         QStringLiteral("Dodatki")};
    CHECK(names() == "Przedmowa i wstęp, Opowieść, Dodatki");
    book.language = QStringLiteral("pl");
    CHECK(names() == "Przedmowa i wstęp, Opowieść, Dodatki");
    CHECK(book.sectionNameSet().id == QStringLiteral("sections"));

    // The Workshop is no part of the book
    CHECK(book.sectionName(BookPlace::Workshop).isEmpty());
    book.sectionSet.clear();
    CHECK(book.sectionName(BookPlace::Workshop).isEmpty());
}

TEST_CASE("Book project: the names of the parts are saved and read back",
          "[core][bookproject]") {
    // The project of a book with "sections": @p sections, and the field as it is saved back
    const auto withSections = [](const char* sections) {
        return projectOf(QStringLiteral(R"({ "format": 2, "id": "p", "books": [
                                               { "id": "b", "folder": "book",
                                                 "sections": %1 } ] })")
                             .arg(QString::fromUtf8(sections))
                             .toUtf8());
    };
    const auto saved = [](const BookProject& project) {
        return project.toJson()
            .value(QStringLiteral("books"))
            .toArray()
            .at(0)
            .toObject()
            .value(QStringLiteral("sections"));
    };

    // A set
    const BookProject matter = withSections(R"("matter")");
    CHECK(matter.books.at(0).sectionSet == QStringLiteral("matter"));
    CHECK(saved(matter) == QJsonValue(QStringLiteral("matter")));

    // A set this version does not know gives the first one and is saved back
    const BookProject acts = withSections(R"("acts")");
    CHECK(acts.books.at(0).sectionSet == QStringLiteral("acts"));
    CHECK(acts.books.at(0).sectionNameSet().id == QStringLiteral("sections"));
    CHECK(saved(acts) == QJsonValue(QStringLiteral("acts")));

    // The writer's own names
    const char* const names =
        R"({ "front": "Przedmowa i wstęp", "main": "Opowieść", "back": "Dodatki" })";
    const BookProject own = withSections(names);
    const ProjectBook& book = own.books.at(0);
    CHECK(book.sectionSet == QStringLiteral("custom"));
    CHECK(book.sectionNames == QStringList{QStringLiteral("Przedmowa i wstęp"),
                                           QStringLiteral("Opowieść"),
                                           QStringLiteral("Dodatki")});
    CHECK(book.sectionNamesExtra.isEmpty());
    CHECK(book.sectionName(BookPlace::Front) == QStringLiteral("Przedmowa i wstęp"));
    CHECK(book.sectionName(BookPlace::Back) == QStringLiteral("Dodatki"));
    CHECK(saved(own) == QJsonValue(jsonOf(names)));

    // With a set, the writer's names are not saved
    BookProject changed = own;
    changed.books[0].sectionSet = QStringLiteral("arc");
    CHECK(saved(changed) == QJsonValue(QStringLiteral("arc")));

    // None: the first set, and no field in the file
    const BookProject none =
        projectOf(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book" } ] })");
    CHECK(none.books.at(0).sectionSet.isEmpty());
    CHECK(none.books.at(0).sectionNameSet().id == QStringLiteral("sections"));
    CHECK(saved(none).isUndefined());
}

TEST_CASE("Book project: the sections are shown or hidden, and named", "[core][bookproject]") {
    ProjectBook book;
    book.language = QStringLiteral("pl");
    ProjectElement dedication;
    dedication.id = QStringLiteral("e1");
    dedication.title = QStringLiteral("Dedykacja");
    book.frontElements << dedication;
    const auto names = [&book]() {
        return joined({book.sectionName(BookPlace::Front), book.sectionName(BookPlace::Main),
                       book.sectionName(BookPlace::Back)});
    };
    const QString custom = QString::fromLatin1(ProjectBook::CUSTOM_SECTIONS);

    // A set of names
    book.setSections({.shown = true, .set = QStringLiteral("matter"), .names = {}});
    CHECK(book.partsLayer);
    CHECK(book.sectionSet == QStringLiteral("matter"));
    CHECK(book.sectionNames.isEmpty());
    CHECK(book.sections() == BookSections{true, QStringLiteral("matter"), {}});
    CHECK(names() == "Strony początkowe, Tekst główny, Strony końcowe");

    // Hidden sections keep their names, and each element stays in its section
    book.setSections({.shown = false, .set = QStringLiteral("matter"), .names = {}});
    CHECK_FALSE(book.partsLayer);
    CHECK(book.sections() == BookSections{false, QStringLiteral("matter"), {}});
    CHECK(names() == "Strony początkowe, Tekst główny, Strony końcowe");
    CHECK(book.frontElements.size() == 1);
    CHECK(book.mainElements.isEmpty());

    // The writer's own names lose the spaces at their ends; an empty or missing name is the
    // name of the first set in the language of the book
    book.setSections({.shown = true,
                      .set = custom,
                      .names = {QStringLiteral("  Przedmowa  "), QStringLiteral(" ")}});
    CHECK(book.sectionSet == custom);
    CHECK(names() == "Przedmowa, Sekcja główna, Sekcja końcowa");
    CHECK(book.sections() ==
          BookSections{true, custom,
                       {QStringLiteral("Przedmowa"), QStringLiteral("Sekcja główna"),
                        QStringLiteral("Sekcja końcowa")}});
    book.language = QStringLiteral("en");
    book.setSections({.shown = true, .set = custom, .names = {}});
    CHECK(names() == "Front Section, Main Section, Back Section");

    // Fields of the writer's names that this version does not know stay with the writer's
    // names, and go with them
    book.sectionNamesExtra.insert(QStringLiteral("workshop"), QStringLiteral("Notatki"));
    book.setSections({.shown = true, .set = custom,
                      .names = {QStringLiteral("Wstęp"), QStringLiteral("Opowieść"),
                       QStringLiteral("Dodatki")}});
    CHECK(book.sectionNamesExtra.value(QStringLiteral("workshop")).toString() ==
          QStringLiteral("Notatki"));
    book.setSections({.shown = true, .set = QStringLiteral("arc"),
                      .names = {QStringLiteral("Wstęp"), QStringLiteral("Opowieść"),
                       QStringLiteral("Dodatki")}});
    CHECK(book.sectionNames.isEmpty());  // names only with the writer's names
    CHECK(book.sectionNamesExtra.isEmpty());
    CHECK(book.sections() == BookSections{true, QStringLiteral("arc"), {}});
    CHECK(names() == "Opening, Development, Closing");

    // No set: the first one
    book.setSections({.shown = true, .set = QString(), .names = {}});
    CHECK(book.sectionNameSet().id == QStringLiteral("sections"));
    CHECK(book.frontElements.size() == 1);
}

TEST_CASE("Book project: changing an element of a copy leaves the project as it was",
          "[core][bookproject]") {
    const BookProject project = projectOf(NOVEL);
    BookProject copy = project;

    ProjectElement* chapter = copy.findElement(QStringLiteral("e3"));
    REQUIRE(chapter != nullptr);
    chapter->title = QStringLiteral("Chapter One");
    REQUIRE(copy.moveElement(QStringLiteral("e1"), 0));
    REQUIRE(copy.takeElement(QStringLiteral("e4")).has_value());

    CHECK(project.findElement(QStringLiteral("e3"))->title == QStringLiteral("Chapter 1"));
    CHECK(project.workshop.elements.size() == 1);
    CHECK(project.toJson() == jsonOf(NOVEL));
}

TEST_CASE("Book project: files of the elements and new ids", "[core][bookproject]") {
    const BookProject project = projectOf(NOVEL);

    CHECK(project.hasFile(QStringLiteral("book/chapter_001.kchapter")));
    CHECK(project.hasFile(QStringLiteral("workshop/character_001.json")));
    CHECK_FALSE(project.hasFile(QStringLiteral("book/chapter_002.kchapter")));
    CHECK_FALSE(project.hasFile(QString()));

    const QString id = project.newElementId();
    CHECK_FALSE(id.isEmpty());
    CHECK(project.findElement(id) == nullptr);
    CHECK(project.newElementId() != id);
}

// =============================================================================
// Kinds
// =============================================================================

TEST_CASE("Book project: a user project has no type and offers the kinds it took",
          "[core][bookproject]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    const char* const text = R"({
      "format": 2, "id": "p",
      "kinds": ["kalahari.base:title_page", "kalahari.base:part", "kalahari.base:chapter",
                "kalahari.poetry:poem", "kalahari.base:work_note", "kalahari.base:toc"],
      "books": [ { "id": "b", "folder": "book", "partsLayer": false } ]
    })";
    const BookProject project = projectOf(text);

    CHECK(project.isUserProject());
    CHECK_FALSE(project.toJson().contains(QStringLiteral("type")));
    CHECK(references(project.kindsIn(registry, BookPlace::Front)) ==
          "kalahari.base:title_page, kalahari.base:toc");
    CHECK(references(project.kindsIn(registry, BookPlace::Main)) ==
          "kalahari.base:part, kalahari.base:chapter, kalahari.poetry:poem");
    CHECK(references(project.kindsIn(registry, BookPlace::Back)) == "kalahari.base:toc");
    CHECK(references(project.kindsIn(registry, BookPlace::Workshop)) ==
          "kalahari.base:work_note");
    CHECK(references(project.kindsInside(registry, QStringLiteral("part"))) ==
          "kalahari.base:chapter");
    CHECK(references(project.kindsInside(registry, QStringLiteral("cycle"))) ==
          "kalahari.poetry:poem");
    CHECK(project.missingPackages(registry).isEmpty());
}

TEST_CASE("Book project: a book takes kinds of other types", "[core][bookproject]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    BookProject project = projectOf(NOVEL);
    project.kinds = {
        {.packageId = QStringLiteral("kalahari.nonfiction"),
         .kindId = QStringLiteral("bibliography")},
        {.packageId = QStringLiteral("kalahari.screenplay"), .kindId = QStringLiteral("logline")},
        {.packageId = QStringLiteral("kalahari.nonfiction"), .kindId = QStringLiteral("glossary")}};

    // The kinds of the type first, then the kinds taken; the glossary of literature
    // non-fiction is the glossary of Base, which the novel already has
    CHECK(references(project.kindsIn(registry, BookPlace::Back)) ==
          "kalahari.base:afterword, kalahari.base:acknowledgments, kalahari.base:glossary, "
          "kalahari.base:about_author, kalahari.base:spread, kalahari.base:toc, "
          "kalahari.nonfiction:bibliography");
    CHECK(references(project.kindsIn(registry, BookPlace::Workshop)) ==
          "kalahari.base:mindmap, kalahari.base:timeline, kalahari.base:character, "
          "kalahari.base:location, kalahari.base:item, kalahari.base:work_note, "
          "kalahari.base:clipping, kalahari.base:cover, kalahari.base:publishing, "
          "kalahari.base:quote, kalahari.base:web_page, "
          "kalahari.base:picture, kalahari.base:document, kalahari.base:publication, "
          "kalahari.base:recording, kalahari.base:other_file, kalahari.screenplay:logline");
    CHECK(references(project.kindsIn(registry, BookPlace::Main)) ==
          "kalahari.novel:prologue, kalahari.base:part, kalahari.base:chapter, "
          "kalahari.novel:epilogue, kalahari.base:spread");
    CHECK(references(project.kindsInside(registry, QStringLiteral("part"))) ==
          "kalahari.novel:prologue, kalahari.base:chapter, kalahari.novel:epilogue, "
          "kalahari.base:spread, kalahari.base:motto");

    const KindRef bibliography =
        BookProject::kindOf(registry, project.books.at(0).backElements.at(0));
    REQUIRE(bibliography);
    CHECK(bibliography.reference() == QStringLiteral("kalahari.nonfiction:bibliography"));
    CHECK(bibliography.kind->form == ElementForm::Window);
    CHECK(project.missingPackages(registry).isEmpty());
}

TEST_CASE("Book project: a kind taken out of the project stays with its elements",
          "[core][bookproject]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    BookProject project = projectOf(NOVEL);
    project.kinds.clear();

    // No new bibliography...
    CHECK(references(project.kindsIn(registry, BookPlace::Back)) ==
          "kalahari.base:afterword, kalahari.base:acknowledgments, kalahari.base:glossary, "
          "kalahari.base:about_author, kalahari.base:spread, kalahari.base:toc");

    // ...but the one in the book keeps its kind, and the file keeps the element
    const ProjectElement& element = project.books.at(0).backElements.at(0);
    const KindRef kind = BookProject::kindOf(registry, element);
    REQUIRE(kind);
    CHECK(kind.reference() == QStringLiteral("kalahari.nonfiction:bibliography"));
    CHECK(project.missingPackages(registry).isEmpty());

    QStringList problems;
    const std::optional<BookProject> again = BookProject::fromJson(project.toJson(), problems);
    REQUIRE(again.has_value());
    CHECK(again->kinds.isEmpty());
    CHECK(again->books.at(0).backElements == project.books.at(0).backElements);
}

TEST_CASE("Book project: kinds of packages that are not installed", "[core][bookproject]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    const char* const text = R"({
      "format": 2, "id": "p",
      "type": { "id": "addon.fantasy", "version": "2.1" },
      "kinds": ["addon.fantasy:spell_book", "kalahari.base:chapter", "addon.maps:map"],
      "books": [
        { "id": "b", "title": "Dragons", "author": "", "language": "en", "genre": "",
          "partsLayer": true, "folder": "book", "front": [], "back": [],
          "main": [
            { "id": "e1", "kind": "addon.fantasy:prophecy", "title": "The Prophecy",
              "file": "book/prophecy_001.kchapter", "status": "draft" },
            { "id": "e2", "kind": "kalahari.base:chapter", "title": "Chapter 1",
              "file": "book/chapter_001.kchapter", "status": "draft" }
          ] }
      ],
      "workshop": { "grouped": false, "elements": [
        { "id": "e3", "kind": "addon.maps:map", "title": "The North",
          "file": "workshop/map_001.kmap" } ] }
    })";

    // Packages that are not installed are no problem of the file...
    const BookProject project = projectOf(text);
    CHECK(joined(project.missingPackages(registry)) == "addon.fantasy, addon.maps");

    // ...the project offers only the kinds it has...
    CHECK(references(project.kindsIn(registry, BookPlace::Main)) == "kalahari.base:chapter");
    CHECK(project.kindsIn(registry, BookPlace::Workshop).isEmpty());

    // ...the elements of the missing kinds stay, without a kind, in the form of their file...
    const QList<ProjectElement>& main = project.books.at(0).mainElements;
    CHECK_FALSE(BookProject::kindOf(registry, main.at(0)));
    CHECK(BookProject::kindOf(registry, main.at(1)));
    CHECK_FALSE(BookProject::kindOf(registry, project.workshop.elements.at(0)));
    CHECK(BookProject::formOf(registry, main.at(0)) == ElementForm::Text);
    CHECK(BookProject::formOf(registry, project.workshop.elements.at(0)) == ElementForm::Window);

    // ...and saving keeps them
    CHECK(project.toJson() == jsonOf(text));
}

// =============================================================================
// Problems
// =============================================================================

TEST_CASE("Book project: a .klh file with problems", "[core][bookproject]") {
    struct Broken {
        Broken(const char* name, QByteArray text, const char* message)
            : what(name), json(std::move(text)), problem(message) {}

        const char* what;
        QByteArray json;
        const char* problem;
    };
    const auto project = [](const char* text) { return QByteArray(text); };

    const std::vector<Broken> cases = {
        {"no format", project(R"({ "id": "p", "books": [ { "id": "b", "folder": "book" } ] })"),
         "format: must be 2, the format this version of Kalahari reads"},
        {"the file of an older version",
         project(R"({ "kalahari": { "version": "1.0" }, "document": { "title": "Old" } })"),
         "format: must be 2"},
        {"a newer format",
         project(R"({ "format": 3, "id": "p", "books": [ { "id": "b", "folder": "b" } ] })"),
         "format: must be 2"},
        {"no id", project(R"({ "format": 2, "books": [ { "id": "b", "folder": "book" } ] })"),
         "id: must be a text that is not empty"},
        {"a date that is not a date",
         project(R"({ "format": 2, "id": "p", "created": "yesterday",
                      "books": [ { "id": "b", "folder": "book" } ] })"),
         "created: must be a date and time"},
        {"a type that is not an object",
         project(R"({ "format": 2, "id": "p", "type": "kalahari.novel",
                      "books": [ { "id": "b", "folder": "book" } ] })"),
         "type: must be an object with the id and version of the type"},
        {"a type without an id",
         project(R"({ "format": 2, "id": "p", "type": { "version": "1.0" },
                      "books": [ { "id": "b", "folder": "book" } ] })"),
         "type.id: must be a text that is not empty"},
        {"a type that is not a package id",
         project(R"({ "format": 2, "id": "p", "type": { "id": "Novel" },
                      "books": [ { "id": "b", "folder": "book" } ] })"),
         "type.id: must be the id of a package"},
        {"a kind without its package",
         project(R"({ "format": 2, "id": "p", "kinds": ["chapter"],
                      "books": [ { "id": "b", "folder": "book" } ] })"),
         "kinds[0]: must be a kind with its package"},
        {"a kind twice",
         project(R"({ "format": 2, "id": "p",
                      "kinds": ["kalahari.base:chapter", "kalahari.base:chapter"],
                      "books": [ { "id": "b", "folder": "book" } ] })"),
         "kinds[1]: 'kalahari.base:chapter' is already in the list"},
        {"kinds that are not a list",
         project(R"({ "format": 2, "id": "p", "kinds": "kalahari.base:chapter",
                      "books": [ { "id": "b", "folder": "book" } ] })"),
         "kinds: must be a list"},
        {"no books", project(R"({ "format": 2, "id": "p" })"),
         "books: must be a list of at least one book"},
        {"an empty list of books", project(R"({ "format": 2, "id": "p", "books": [] })"),
         "books: must be a list of at least one book"},
        {"a book that is not an object",
         project(R"({ "format": 2, "id": "p", "books": ["My Novel"] })"),
         "books[0]: must be an object"},
        {"two books with one id",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book" },
                                                        { "id": "b", "folder": "book2" } ] })"),
         "books[1].id: 'b' is already the id of books[0]"},
        {"values of the fields of a series that are not an object",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book",
                                                         "seriesFieldValues": 3 } ] })"),
         "books[0].seriesFieldValues: must be an object of texts"},
        {"a value of a field of a series that is not a text",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book",
                      "seriesFieldValues": { "f1": "Iskry", "f2": 3 } } ] })"),
         "books[0].seriesFieldValues: must be an object of texts"},
        {"two books with one folder",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b1", "folder": "book" },
                                                        { "id": "b2", "folder": "book" } ] })"),
         "books[1].folder: 'book' is already the folder of books[0]"},
        {"a book without a folder",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b" } ] })"),
         "books[0].folder: must be a folder inside the project folder"},
        {"a book folder outside the project",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "../b" } ] })"),
         "books[0].folder: must be a folder inside the project folder"},
        {"a parts layer that is not true or false",
         project(R"({ "format": 2, "id": "p",
                      "books": [ { "id": "b", "folder": "book", "partsLayer": "yes" } ] })"),
         "books[0].partsLayer: must be true or false"},
        {"names of the parts that are a number",
         project(R"({ "format": 2, "id": "p",
                      "books": [ { "id": "b", "folder": "book", "sections": 3 } ] })"),
         "books[0].sections: must be the id of a set of names, e.g. \"matter\", or the names "
         "of the front, main and back part"},
        {"the writer's names without the names",
         project(R"({ "format": 2, "id": "p",
                      "books": [ { "id": "b", "folder": "book", "sections": "custom" } ] })"),
         "books[0].sections: must be the id of a set of names"},
        {"the writer's names without the back part",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book",
                      "sections": { "front": "Wstęp", "main": "Opowieść" } } ] })"),
         "books[0].sections.back: must be a text that is not empty"},
        {"an empty name of a part",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book",
                      "sections": { "front": "", "main": "Opowieść", "back": "Dodatki" } } ] })"),
         "books[0].sections.front: must be a text that is not empty"},
        {"a name of a part that is not a text",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book",
                      "sections": { "front": "Wstęp", "main": 2, "back": "Dodatki" } } ] })"),
         "books[0].sections.main: must be a text that is not empty"},
        {"a title that is not a text",
         project(R"({ "format": 2, "id": "p",
                      "books": [ { "id": "b", "folder": "book", "title": 7 } ] })"),
         "books[0].title: must be a text"},
        {"a part that is not a list",
         project(R"({ "format": 2, "id": "p",
                      "books": [ { "id": "b", "folder": "book", "front": {} } ] })"),
         "books[0].front: must be a list"},
        {"a Workshop that is not an object",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book" } ],
                      "workshop": [] })"),
         "workshop: must be an object"},
        {"a grouping that is not true or false",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book" } ],
                      "workshop": { "grouped": "no" } })"),
         "workshop.grouped: must be true or false"},
        {"an element that is not an object", withElement(R"("Chapter 1")"),
         "books[0].main[0]: must be an object"},
        {"an element without an id", withElement(R"({ "kind": "kalahari.base:chapter" })"),
         "books[0].main[0].id: must be a text that is not empty"},
        {"an element without a kind", withElement(R"({ "id": "e1" })"),
         "books[0].main[0].kind: must be a kind with its package"},
        {"an element kind without its package",
         withElement(R"({ "id": "e1", "kind": "chapter" })"),
         "books[0].main[0].kind: must be a kind with its package"},
        {"a file outside the project",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "file": "../chapter_001.kchapter" })"),
         "books[0].main[0].file: must be a path inside the project folder"},
        {"a file with its whole path",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "file": "/home/anna/chapter_001.kchapter" })"),
         "books[0].main[0].file: must be a path inside the project folder"},
        {"a file on a drive",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "file": "C:/Books/chapter_001.kchapter" })"),
         "books[0].main[0].file: must be a path inside the project folder"},
        {"a file with backslashes",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "file": "book\\chapter_001.kchapter" })"),
         "books[0].main[0].file: must be a path inside the project folder"},
        {"a status that is not a text",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter", "status": 1 })"),
         "books[0].main[0].status: must be a text"},
        {"a first page neither right, left nor next",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter", "firstPage": "top" })"),
         R"(books[0].main[0].firstPage: must be "right", "left" or "next")"},
        {"elements inside that are not a list",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:part", "elements": {} })"),
         "books[0].main[0].elements: must be a list"},
        {"two elements with one id",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter" },
                        { "id": "e2", "kind": "kalahari.base:part", "elements": [
                          { "id": "e1", "kind": "kalahari.base:chapter" } ] })"),
         "books[0].main[1].elements[0].id: 'e1' is already the id of books[0].main[0]"},
        {"an element of the Workshop with the id of one in the book",
         project(R"({ "format": 2, "id": "p",
                      "books": [ { "id": "b", "folder": "book", "main": [
                        { "id": "e1", "kind": "kalahari.base:chapter" } ] } ],
                      "workshop": { "elements": [
                        { "id": "e1", "kind": "kalahari.base:work_note" } ] } })"),
         "workshop.elements[0].id: 'e1' is already the id of books[0].main[0]"},
        {"two elements with one file",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "file": "book/chapter_001.kchapter" },
                        { "id": "e2", "kind": "kalahari.base:chapter",
                          "file": "book/chapter_001.kchapter" })"),
         "books[0].main[1].file: 'book/chapter_001.kchapter' is already the file of "
         "books[0].main[0]"},
        {"a description that is not a text",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter", "description": [] })"),
         "books[0].main[0].description: must be a text"},
        {"own fields that are not a list",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter", "fields": {} })"),
         "books[0].main[0].fields: must be a list"},
        {"an own field that is not an object",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter", "fields": ["Age"] })"),
         "books[0].main[0].fields[0]: must be an object with a name and a value"},
        {"an own field whose value is not a text",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "fields": [ { "name": "Age", "value": 32 } ] })"),
         "books[0].main[0].fields[0].value: must be a text"},
        {"links that are not a list",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter", "links": "e2" })"),
         "books[0].main[0].links: must be a list"},
        {"a link that is not an id",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter", "links": ["e2", 3] })"),
         "books[0].main[0].links: must be a list of ids of elements and sections, or of links "
         "with \"to\""},
        {"an empty link",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter", "links": [""] })"),
         "books[0].main[0].links: must be a list of ids of elements and sections, or of links "
         "with \"to\""},
        {"a link without what it links",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:material",
                          "links": ["e2", { "role": "source" }] })"),
         "books[0].main[0].links[1].to: must be a text that is not empty"},
        {"a role of a link that is not a text",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:material",
                          "links": [ { "to": "e2", "role": 1 } ] })"),
         "books[0].main[0].links[0].role: must be a text"},
        {"a paragraph of a link that is not a whole number",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:material",
                          "links": [ { "to": "e2", "paragraph": 2.5 } ] })"),
         "books[0].main[0].links[0].paragraph: must be a whole number, 0 or more"},
        {"a paragraph of a link below 0",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:material",
                          "links": [ { "to": "e2", "paragraph": -1 } ] })"),
         "books[0].main[0].links[0].paragraph: must be a whole number, 0 or more"},
        {"a view that is not an object",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter", "view": 90 })"),
         "books[0].main[0].view: must be an object"},
        {"a plot that is not an object",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter", "plot": "Amara" })"),
         "books[0].main[0].plot: must be an object"},
        {"a point of view that is not a text",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "plot": { "pov": 3 } })"),
         "books[0].main[0].plot.pov: must be a text"},
        {"a first scene that is not an object",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "plot": { "opening": "The Market" } })"),
         "books[0].main[0].plot.opening: must be an object"},
        {"a title of the first scene that is not a text",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "plot": { "opening": { "title": 1 } } })"),
         "books[0].main[0].plot.opening.title: must be a text"},
        {"a plan that is not a list",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "plot": { "planned": { "title": "The Well" } } })"),
         "books[0].main[0].plot.planned: must be a list"},
        {"a scene in the plan that is not an object",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "plot": { "planned": ["The Well"] } })"),
         "books[0].main[0].plot.planned[0]: must be an object"},
        {"a place of a scene in the plan below 0",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "plot": { "planned": [ { "title": "The Well", "after": -1 } ] } })"),
         "books[0].main[0].plot.planned[0].after: must be a whole number, 0 or more"},
        {"a place of a scene in the plan that is not a whole number",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "plot": { "planned": [ { "after": 1.5 } ] } })"),
         "books[0].main[0].plot.planned[0].after: must be a whole number, 0 or more"},
        {"a title of a scene in the plan that is not a text",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "plot": { "planned": [ { "title": 1 } ] } })"),
         "books[0].main[0].plot.planned[0].title: must be a text"},
        {"a web address that is not a text",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:material", "url": 7 })"),
         "books[0].main[0].url: must be a web address"},
        {"a web address without its scheme",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:material",
                          "url": "pl.wikipedia.org/wiki/Kalahari" })"),
         "books[0].main[0].url: must be a web address"},
        {"a turn that is not a right angle",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "view": { "rotation": 45 } })"),
         "books[0].main[0].view.rotation: must be 0, 90, 180 or 270"},
        {"a turn that is not a number",
         withElement(R"({ "id": "e1", "kind": "kalahari.base:chapter",
                          "view": { "rotation": "90" } })"),
         "books[0].main[0].view.rotation: must be 0, 90, 180 or 270"},
        {"files of a book that are not a list",
         project(R"({ "format": 2, "id": "p",
                      "books": [ { "id": "b", "folder": "book", "files": {} } ] })"),
         "books[0].files: must be a list"},
        {"a file of a book that is not an object",
         project(R"({ "format": 2, "id": "p",
                      "books": [ { "id": "b", "folder": "book", "files": ["Notes"] } ] })"),
         "books[0].files[0]: must be an object"},
        {"a file of a book without its file",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book",
                      "files": [ { "id": "f1", "title": "Notes" } ] } ] })"),
         "books[0].files[0].file: must be a path inside the project folder"},
        {"a file of a book with the id of an element",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book",
                      "main": [ { "id": "e1", "kind": "kalahari.base:chapter" } ],
                      "files": [ { "id": "e1", "file": "book/file_001.kchapter" } ] } ] })"),
         "books[0].files[0].id: 'e1' is already the id of books[0].main[0]"},
        {"a file of a book with the file of an element",
         project(R"({ "format": 2, "id": "p", "books": [ { "id": "b", "folder": "book",
                      "main": [ { "id": "e1", "kind": "kalahari.base:chapter",
                                  "file": "book/chapter_001.kchapter" } ],
                      "files": [ { "id": "f1", "file": "book/chapter_001.kchapter" } ] } ] })"),
         "books[0].files[0].file: 'book/chapter_001.kchapter' is already the file of "
         "books[0].main[0]"},
    };

    for (const Broken& broken : cases) {
        INFO(broken.what);
        const std::string problems = problemsOf(broken.json);
        INFO(problems);
        CHECK(problems.find(broken.problem) != std::string::npos);
    }
}

TEST_CASE("Book project: every problem of a file is reported", "[core][bookproject]") {
    const std::string problems = problemsOf(R"({
      "format": 2, "id": "p", "kinds": ["chapter"],
      "books": [ { "id": "b", "folder": "book", "partsLayer": 1, "main": [
        { "id": "e1", "kind": "chapter" } ] } ]
    })");
    CHECK(problems == "kinds[0]: must be a kind with its package, e.g. \"kalahari.base:chapter\"\n"
                      "books[0].partsLayer: must be true or false\n"
                      "books[0].main[0].kind: must be a kind with its package, e.g. "
                      "\"kalahari.base:chapter\"");
}

TEST_CASE("Book project: a .klh file that cannot be read", "[core][bookproject]") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto write = [&directory](const char* name, const QByteArray& content) {
        const QString path = directory.filePath(QString::fromLatin1(name));
        QFile file(path);
        REQUIRE(file.open(QIODevice::WriteOnly));
        REQUIRE(file.write(content) == content.size());
        return path;
    };
    const auto problemsOfFile = [](const QString& path) {
        QStringList problems;
        CHECK_FALSE(BookProject::load(path, problems).has_value());
        return joined(problems);
    };

    CHECK(problemsOfFile(directory.filePath(QStringLiteral("Missing.klh"))) ==
          "Missing.klh: cannot be read");
    CHECK(problemsOfFile(write("Broken.klh", "{ \"format\": 2, "))
              .starts_with("Broken.klh: not valid JSON"));
    CHECK(problemsOfFile(write("List.klh", "[]")) == "List.klh: must be a JSON object");
}

TEST_CASE("Book project: a file of a newer version of Kalahari is told apart from a damaged one",
          "[core][bookproject]") {
    const auto data = [](const char* text) { return QByteArray(text); };
    const QByteArray newer = data(R"({ "format": )") +
                             QByteArray::number(BookProject::FORMAT + 1) +
                             data(R"(, "id": "p", "chapters": [] })");

    // A newer format: a whole number above the format of this version
    CHECK(BookProject::isNewerFormat(newer));
    CHECK(BookProject::isNewerFormat(jsonOf(newer)));
    CHECK(BookProject::isNewerFormat(data(R"({ "format": 1e20 })")));

    // The format of this version, an earlier one, and files without a format of a book
    const std::vector<QByteArray> others = {
        data(R"({ "format": )") + QByteArray::number(BookProject::FORMAT) + data(" }"),
        data(R"({ "format": 1 })"),
        data(R"({ "kalahari": { "version": "1.0" }, "document": { "title": "Old" } })"),
        data(R"({ "format": "3" })"),
        data(R"({ "format": 3.5 })"),
        data(R"({ "format": 3, )"),
        data(R"([ { "format": 3 } ])"),
        QByteArray(),
    };
    for (const QByteArray& other : others) {
        INFO(other.toStdString());
        CHECK_FALSE(BookProject::isNewerFormat(other));
    }

    // A file of a newer version, and a file that cannot be read
    const QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("Future.klh"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write(newer) == newer.size());
    file.close();
    CHECK(BookProject::isNewerFormatFile(path));
    CHECK_FALSE(BookProject::isNewerFormatFile(directory.filePath(QStringLiteral("Missing.klh"))));
}

TEST_CASE("Book project: saving to a folder that does not exist fails", "[core][bookproject]") {
    const QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("missing/My Novel.klh"));
    CHECK_FALSE(fullProject().save(path));
    CHECK_FALSE(QFile::exists(path));
}

// =============================================================================
// The example project
// =============================================================================

TEST_CASE("Book project: the example project is in the format of this version",
          "[core][bookproject][examples]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    const QDir folder(QStringLiteral(KALAHARI_SOURCE_DIR "/examples/ExampleNovel"));
    QStringList problems;
    const std::optional<BookProject> project =
        BookProject::load(folder.filePath(QStringLiteral("ExampleNovel.klh")), problems);
    INFO(joined(problems));
    REQUIRE(project.has_value());
    CHECK(project->missingPackages(registry).isEmpty());

    // Every element has its kind, and every text element a chapter file with its title and
    // status
    int texts = 0;
    for (const ProjectElement* element : project->readingOrder()) {
        INFO(element->id.toStdString());
        CHECK(BookProject::kindOf(registry, *element));
        if (BookProject::formOf(registry, *element) == ElementForm::Text) {
            ++texts;
            const std::optional<ChapterDocument> chapter =
                ChapterDocument::load(folder.filePath(element->file));
            REQUIRE(chapter.has_value());
            CHECK(chapter->title() == element->title);
            CHECK(chapter->status() == element->status);
        }
    }
    CHECK(texts == 4);
}

TEST_CASE("Book project: the paragraph styles of the books", "[core][bookproject][styles]") {
    BookProject project = fullProject();
    REQUIRE(project.paragraphStyles.isEmpty());

    // A project without styles of its own has no field: its file stays as it was
    CHECK_FALSE(project.toJson().contains(QStringLiteral("paragraphStyles")));

    // A style of the type changed in the book, and the writer's own style
    BookParagraphStyle quote;
    quote.id = QStringLiteral("quote");
    quote.properties = {{QStringLiteral("italic"), true}, {QStringLiteral("spaceBefore"), 12}};
    BookParagraphStyle memory;
    memory.id = QStringLiteral("wspomnienie");
    memory.name = QStringLiteral("Wspomnienie");
    memory.baseStyle = QStringLiteral("quote");
    memory.nextStyle = QStringLiteral("normal");
    memory.properties = {{QStringLiteral("leftMargin"), 18}};
    project.paragraphStyles = {quote, memory};

    const QJsonObject json = project.toJson();
    const QJsonArray list = json.value(QStringLiteral("paragraphStyles")).toArray();
    REQUIRE(list.size() == 2);
    CHECK(list.at(0).toObject() ==
          QJsonObject{{QStringLiteral("id"), QStringLiteral("quote")},
                      {QStringLiteral("next"), QString()},
                      {QStringLiteral("properties"),
                       QJsonObject{{QStringLiteral("italic"), true},
                                   {QStringLiteral("spaceBefore"), 12}}}});
    CHECK(list.at(1).toObject().value(QStringLiteral("name")).toString() == QStringLiteral("Wspomnienie"));
    CHECK(list.at(1).toObject().value(QStringLiteral("base")).toString() == QStringLiteral("quote"));
    CHECK(list.at(1).toObject().value(QStringLiteral("next")).toString() == QStringLiteral("normal"));

    // Read back unchanged, with the fields of a later version kept
    QJsonObject withExtra = json;
    QJsonArray styles = list;
    QJsonObject first = styles.at(0).toObject();
    first.insert(QStringLiteral("shortcut"), QStringLiteral("Ctrl+Alt+Q"));
    styles[0] = first;
    withExtra.insert(QStringLiteral("paragraphStyles"), styles);
    QStringList problems;
    const std::optional<BookProject> read = BookProject::fromJson(withExtra, problems);
    INFO(joined(problems));
    REQUIRE(read.has_value());
    CHECK(read->paragraphStyles.size() == 2);
    CHECK(read->paragraphStyles.at(1) == memory);
    CHECK(read->paragraphStyles.at(0).extra.value(QStringLiteral("shortcut")).toString() ==
          QStringLiteral("Ctrl+Alt+Q"));
    CHECK(read->toJson() == withExtra);

    // Found by its id
    REQUIRE(project.findParagraphStyle(QStringLiteral("wspomnienie")) != nullptr);
    CHECK(project.findParagraphStyle(QStringLiteral("wspomnienie"))->name == QStringLiteral("Wspomnienie"));
    CHECK(project.findParagraphStyle(QStringLiteral("dialogue")) == nullptr);

    // A changed style makes another project
    BookProject changed = project;
    changed.paragraphStyles[1].properties.insert(QStringLiteral("leftMargin"), 24);
    CHECK_FALSE(changed == project);

    // Problems
    const auto styleProblems = [&json](const QJsonValue& value) {
        QJsonObject broken = json;
        broken.insert(QStringLiteral("paragraphStyles"), value);
        QStringList found;
        CHECK_FALSE(BookProject::fromJson(broken, found).has_value());
        return found.join(QLatin1Char('\n'));
    };
    CHECK(styleProblems(QStringLiteral("quote")) == QStringLiteral("paragraphStyles: must be a list"));
    CHECK(styleProblems(QJsonArray{QStringLiteral("quote")}) ==
          QStringLiteral("paragraphStyles[0]: must be an object"));
    CHECK(styleProblems(QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("Sen")}}}) ==
          QStringLiteral("paragraphStyles[0].id: must be a text that is not empty"));
    CHECK(styleProblems(QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("sen")}},
                                QJsonObject{{QStringLiteral("id"), QStringLiteral("sen")}}}) ==
          QStringLiteral("paragraphStyles[1].id: 'sen' is already the id of paragraphStyles[0]"));
    CHECK(styleProblems(QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("sen")},
                                            {QStringLiteral("base"), QStringLiteral("sen")}}}) ==
          QStringLiteral("paragraphStyles[0].base: a style cannot inherit from itself"));
    CHECK(styleProblems(QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("sen")},
                                            {QStringLiteral("properties"), 12}}}) ==
          QStringLiteral("paragraphStyles[0].properties: must be an object"));
}

TEST_CASE("Book project: the labels and numbering of a book's captions",
          "[core][bookproject][captions]") {
    BookProject project = fullProject();
    REQUIRE_FALSE(project.books.first().captions.has_value());

    // A book without captions of its own has no field: its file stays as it was
    CHECK_FALSE(project.toJson().value(QStringLiteral("books")).toArray().at(0).toObject().contains(
        QStringLiteral("captions")));

    // Its labels, the numbering of one, what a cross-reference shows
    BookCaptions captions;
    captions.labels = {QStringLiteral("Rysunek"), QStringLiteral("Mapa")};
    CaptionLabelNumbering maps;
    maps.label = QStringLiteral("Mapa");
    maps.format = QStringLiteral("I");
    maps.perChapter = true;
    maps.withChapter = true;
    maps.separator = QStringLiteral("–");
    captions.numbering = {maps};
    captions.reference = QStringLiteral("label");
    project.books.first().captions = captions;

    const QJsonObject json = project.toJson();
    const QJsonObject saved =
        json.value(QStringLiteral("books")).toArray().at(0).toObject().value(QStringLiteral("captions")).toObject();
    CHECK(saved.value(QStringLiteral("labels")).toArray() ==
          QJsonArray{QStringLiteral("Rysunek"), QStringLiteral("Mapa")});
    CHECK(saved.value(QStringLiteral("numbering")).toArray().at(0).toObject() ==
          QJsonObject{{QStringLiteral("label"), QStringLiteral("Mapa")},
                      {QStringLiteral("format"), QStringLiteral("I")},
                      {QStringLiteral("perChapter"), true},
                      {QStringLiteral("withChapter"), true},
                      {QStringLiteral("separator"), QStringLiteral("–")}});
    CHECK(saved.value(QStringLiteral("reference")).toString() == QStringLiteral("label"));

    // Read back unchanged, with the fields of a later version kept
    QJsonObject withExtra = json;
    QJsonArray books = json.value(QStringLiteral("books")).toArray();
    QJsonObject book = books.at(0).toObject();
    QJsonObject ownCaptions = saved;
    ownCaptions.insert(QStringLiteral("style"), QStringLiteral("caption"));
    book.insert(QStringLiteral("captions"), ownCaptions);
    books[0] = book;
    withExtra.insert(QStringLiteral("books"), books);
    QStringList problems;
    const std::optional<BookProject> read = BookProject::fromJson(withExtra, problems);
    INFO(joined(problems));
    REQUIRE(read.has_value());
    REQUIRE(read->books.first().captions.has_value());
    CHECK(read->books.first().captions->labels == captions.labels);
    CHECK(read->books.first().captions->numbering == captions.numbering);
    CHECK(read->books.first().captions->extra.value(QStringLiteral("style")).toString() ==
          QStringLiteral("caption"));
    CHECK(read->toJson() == withExtra);

    // The numbering of a label, the default one without its own
    CHECK(captions.numberingOf(QStringLiteral("Mapa")) == maps);
    const CaptionLabelNumbering figures = captions.numberingOf(QStringLiteral("Rysunek"));
    CHECK(figures.label == QStringLiteral("Rysunek"));
    CHECK(figures.format == QStringLiteral("1"));
    CHECK_FALSE(figures.perChapter);

    // Problems
    const auto captionProblems = [&json](const QJsonValue& value) {
        QJsonObject broken = json;
        QJsonArray list = broken.value(QStringLiteral("books")).toArray();
        QJsonObject first = list.at(0).toObject();
        first.insert(QStringLiteral("captions"), value);
        list[0] = first;
        broken.insert(QStringLiteral("books"), list);
        QStringList found;
        CHECK_FALSE(BookProject::fromJson(broken, found).has_value());
        return found.join(QLatin1Char('\n'));
    };
    CHECK(captionProblems(12) == QStringLiteral("books[0].captions: must be an object"));
    CHECK(captionProblems(QJsonObject{{QStringLiteral("labels"),
                                       QJsonArray{QStringLiteral("Mapa"), QStringLiteral(" Mapa "), 4}}}) ==
          QStringLiteral("books[0].captions.labels[1]: 'Mapa' is already in the list\n"
                         "books[0].captions.labels[2]: must be a text that is not empty"));
    CHECK(captionProblems(QJsonObject{
              {QStringLiteral("numbering"),
               QJsonArray{QJsonObject{{QStringLiteral("label"), QStringLiteral("Mapa")},
                                      {QStringLiteral("format"), QStringLiteral("x")},
                                      {QStringLiteral("separator"), QStringLiteral("/")}},
                          QJsonObject{{QStringLiteral("label"), QStringLiteral("Mapa")}},
                          QJsonObject{}}}}) ==
          QStringLiteral("books[0].captions.numbering[0].format: must be \"1\", \"a\", \"A\", \"i\" or \"I\"\n"
                         "books[0].captions.numbering[0].separator: must be \".\", \"–\" or \":\"\n"
                         "books[0].captions.numbering[1].label: 'Mapa' already has its numbering\n"
                         "books[0].captions.numbering[2].label: must be a text that is not empty"));
    CHECK(captionProblems(QJsonObject{{QStringLiteral("reference"), QStringLiteral("page")}}) ==
          QStringLiteral("books[0].captions.reference: must be \"number\", \"label\", \"caption\" or "
                         "\"position\""));
}

TEST_CASE("Book project: the numbering of a book's notes and the place of its endnotes",
          "[core][bookproject][footnotes]") {
    BookProject project = fullProject();
    REQUIRE_FALSE(project.books.first().footnotes.has_value());

    // A book without its own has no field: its file stays as it was
    CHECK_FALSE(project.toJson().value(QStringLiteral("books")).toArray().at(0).toObject().contains(
        QStringLiteral("footnotes")));

    // The defaults: 1, 2, 3 and i, ii, iii anew in each chapter, the endnotes after each text
    const BookFootnotes defaults;
    CHECK(defaults.footnotes.format == QStringLiteral("1"));
    CHECK(defaults.footnotes.perChapter);
    CHECK(defaults.endnotes.format == QStringLiteral("i"));
    CHECK(defaults.endnotes.perChapter);
    CHECK_FALSE(defaults.endnotesAtBookEnd);

    BookFootnotes footnotes;
    footnotes.footnotes.format = QStringLiteral("*");
    footnotes.endnotes.format = QStringLiteral("A");
    footnotes.endnotes.perChapter = false;
    footnotes.endnotesAtBookEnd = true;
    project.books.first().footnotes = footnotes;
    const QJsonObject json = project.toJson();
    const QJsonObject saved = json.value(QStringLiteral("books"))
                                  .toArray()
                                  .at(0)
                                  .toObject()
                                  .value(QStringLiteral("footnotes"))
                                  .toObject();
    CHECK(saved == QJsonObject{{QStringLiteral("footnotes"),
                                QJsonObject{{QStringLiteral("format"), QStringLiteral("*")},
                                            {QStringLiteral("perChapter"), true}}},
                               {QStringLiteral("endnotes"),
                                QJsonObject{{QStringLiteral("format"), QStringLiteral("A")},
                                            {QStringLiteral("perChapter"), false},
                                            {QStringLiteral("place"), QStringLiteral("book")}}}});

    // Read back unchanged, with the fields of a later version kept
    QJsonObject withExtra = json;
    QJsonArray books = json.value(QStringLiteral("books")).toArray();
    QJsonObject book = books.at(0).toObject();
    QJsonObject own = saved;
    own.insert(QStringLiteral("separator"), QStringLiteral("short"));
    QJsonObject endnotes = own.value(QStringLiteral("endnotes")).toObject();
    endnotes.insert(QStringLiteral("heading"), QStringLiteral("Notes"));
    own.insert(QStringLiteral("endnotes"), endnotes);
    book.insert(QStringLiteral("footnotes"), own);
    books[0] = book;
    withExtra.insert(QStringLiteral("books"), books);
    QStringList problems;
    const std::optional<BookProject> read = BookProject::fromJson(withExtra, problems);
    INFO(joined(problems));
    REQUIRE(read.has_value());
    REQUIRE(read->books.first().footnotes.has_value());
    const BookFootnotes& back = *read->books.first().footnotes;
    CHECK(back.footnotes.format == QStringLiteral("*"));
    CHECK(back.endnotes.format == QStringLiteral("A"));
    CHECK_FALSE(back.endnotes.perChapter);
    CHECK(back.endnotesAtBookEnd);
    CHECK(back.extra.value(QStringLiteral("separator")).toString() == QStringLiteral("short"));
    CHECK(back.endnotes.extra == QJsonObject{{QStringLiteral("heading"), QStringLiteral("Notes")}});
    CHECK(read->toJson() == withExtra);

    // Fields left out keep the defaults
    {
        QJsonObject partial = json;
        QJsonArray list = partial.value(QStringLiteral("books")).toArray();
        QJsonObject first = list.at(0).toObject();
        first.insert(QStringLiteral("footnotes"),
                     QJsonObject{{QStringLiteral("endnotes"),
                                  QJsonObject{{QStringLiteral("format"), QStringLiteral("I")}}}});
        list[0] = first;
        partial.insert(QStringLiteral("books"), list);
        QStringList none;
        const std::optional<BookProject> partialRead = BookProject::fromJson(partial, none);
        REQUIRE(partialRead.has_value());
        const BookFootnotes& notes = *partialRead->books.first().footnotes;
        CHECK(notes.footnotes == defaults.footnotes);
        CHECK(notes.endnotes.format == QStringLiteral("I"));
        CHECK(notes.endnotes.perChapter);
        CHECK_FALSE(notes.endnotesAtBookEnd);
    }

    // Problems
    const auto noteProblems = [&json](const QJsonValue& value) {
        QJsonObject broken = json;
        QJsonArray list = broken.value(QStringLiteral("books")).toArray();
        QJsonObject first = list.at(0).toObject();
        first.insert(QStringLiteral("footnotes"), value);
        list[0] = first;
        broken.insert(QStringLiteral("books"), list);
        QStringList found;
        CHECK_FALSE(BookProject::fromJson(broken, found).has_value());
        return found.join(QLatin1Char('\n'));
    };
    CHECK(noteProblems(12) == QStringLiteral("books[0].footnotes: must be an object"));
    CHECK(noteProblems(QJsonObject{{QStringLiteral("footnotes"), 3}}) ==
          QStringLiteral("books[0].footnotes.footnotes: must be an object"));
    CHECK(noteProblems(QJsonObject{
              {QStringLiteral("footnotes"),
               QJsonObject{{QStringLiteral("format"), QStringLiteral("x")}}}}) ==
          QStringLiteral(
              "books[0].footnotes.footnotes.format: must be \"1\", \"a\", \"A\", \"i\", \"I\" or \"*\""));
    CHECK(noteProblems(QJsonObject{
              {QStringLiteral("endnotes"),
               QJsonObject{{QStringLiteral("place"), QStringLiteral("part")}}}}) ==
          QStringLiteral("books[0].footnotes.endnotes.place: must be \"chapter\" or \"book\""));
    CHECK(noteProblems(QJsonObject{
              {QStringLiteral("endnotes"), QJsonObject{{QStringLiteral("perChapter"), 1}}}}) ==
          QStringLiteral("books[0].footnotes.endnotes.perChapter: must be true or false"));
}

}  // namespace kalahari::core
