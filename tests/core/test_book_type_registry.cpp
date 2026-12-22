// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_book_type_registry.cpp
/// @brief Book type packages: the built-in Base and five types, and packages with problems

#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/icon_registry.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/gui/icon_registrar.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

using namespace kalahari::core;

namespace {

QString builtInDirectory() {
    return QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes");
}

std::string joined(const QStringList& list) {
    return list.join(QStringLiteral(", ")).toStdString();
}

/// Ids of kinds, "?" for a kind that was not found
std::string kindIds(const QList<KindRef>& kinds) {
    QStringList ids;
    for (const KindRef& ref : kinds) {
        ids << (ref ? ref.kind->id : QStringLiteral("?"));
    }
    return joined(ids);
}

template <typename Style>
std::string styleIds(const QList<Style>& styles) {
    QStringList ids;
    for (const Style& style : styles) {
        ids << style.id;
    }
    return joined(ids);
}

/// Problems of the last load, one per line, with the folder of each package
std::string problemsOf(const BookTypeRegistry& registry) {
    QStringList lines;
    for (const BookTypeProblem& problem : registry.problems()) {
        lines << QFileInfo(problem.directory).fileName() + QStringLiteral(": ") + problem.message;
    }
    return lines.join(QLatin1Char('\n')).toStdString();
}

bool hasProblem(const BookTypeRegistry& registry, const QString& folder, const QString& text) {
    return std::any_of(registry.problems().cbegin(), registry.problems().cend(),
                       [&](const BookTypeProblem& problem) {
                           return QFileInfo(problem.directory).fileName() == folder &&
                                  problem.message.contains(text);
                       });
}

void loadBuiltIn(BookTypeRegistry& registry) {
    registry.load({builtInDirectory()});
    INFO(problemsOf(registry));
    REQUIRE(registry.problems().isEmpty());
}

const PackageParagraphStyle* findStyle(const QList<PackageParagraphStyle>& styles,
                                       const QString& id) {
    const auto it = std::find_if(styles.cbegin(), styles.cend(),
                                 [&id](const PackageParagraphStyle& style) {
                                     return style.id == id;
                                 });
    return it == styles.cend() ? nullptr : &*it;
}

// -----------------------------------------------------------------------------
// Test packages: a shared "test.base" and a type "test.type" that uses it
// -----------------------------------------------------------------------------

QJsonObject jsonOf(const char* text) {
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(QByteArray(text), &error);
    INFO(error.errorString().toStdString());
    REQUIRE(document.isObject());
    return document.object();
}

QJsonObject testBase() {
    return jsonOf(R"({
      "format": 1, "id": "test.base", "version": "1.0", "role": "shared",
      "name": { "en": "Test base" },
      "kinds": {
        "title_page": { "form": "text", "places": ["front"], "limit": 1,
                        "name": { "en": "Title page" }, "plural": { "en": "Title pages" } },
        "chapter": { "form": "text", "places": ["main", "part"],
                     "name": { "en": "Chapter" }, "plural": { "en": "Chapters" },
                     "title": { "en": "Chapter %n" } },
        "part": { "form": "group", "places": ["main"],
                  "name": { "en": "Part" }, "plural": { "en": "Parts" } },
        "note": { "form": "text", "places": ["workshop"],
                  "name": { "en": "Note" }, "plural": { "en": "Notes" } },
        "mindmap": { "form": "window", "editor": "mindmap", "places": ["workshop"],
                     "name": { "en": "Mind map" }, "plural": { "en": "Mind maps" } }
      },
      "front": ["title_page"], "main": ["chapter", "part"], "workshop": ["note", "mindmap"],
      "primary": "chapter", "styles": "styles.json"
    })");
}

QJsonObject testBaseStyles() {
    return jsonOf(R"({
      "paragraph_styles": [
        { "id": "normal", "name": { "en": "Normal" }, "properties": { "fontSize": 12 } },
        { "id": "heading", "name": { "en": "Heading" }, "base_style": "normal",
          "next_style": "normal", "properties": { "bold": true } }
      ],
      "character_styles": [
        { "id": "emphasis", "name": { "en": "Emphasis" }, "properties": { "italic": true } }
      ]
    })");
}

QJsonObject testType() {
    return jsonOf(R"({
      "format": 1, "id": "test.type", "version": "1.0", "role": "type",
      "name": { "en": "Test type", "pl": "Typ testowy" },
      "uses": ["test.base"],
      "kinds": {
        "prologue": { "form": "text", "places": ["main"], "limit": 1,
                      "name": { "en": "Prologue" }, "plural": { "en": "Prologues" } }
      },
      "front": ["title_page"], "main": ["prologue", "part", "chapter"], "workshop": ["note"],
      "primary": "chapter", "start": ["title_page", "chapter"]
    })");
}

/// A type "test.other" with an appendix and a style of its own
QJsonObject otherType() {
    return jsonOf(R"({
      "format": 1, "id": "test.other", "version": "1.0", "role": "type",
      "name": { "en": "Other type" },
      "uses": ["test.base"],
      "kinds": {
        "appendix": { "form": "text", "places": ["back"],
                      "name": { "en": "Appendix" }, "plural": { "en": "Appendices" } }
      },
      "main": ["chapter"], "back": ["appendix"], "primary": "chapter", "styles": "styles.json"
    })");
}

QJsonObject otherTypeStyles() {
    return jsonOf(R"({
      "paragraph_styles": [
        { "id": "appendix_title", "name": { "en": "Appendix title" }, "base_style": "heading" }
      ]
    })");
}

/// Set the value at a path such as "kinds.prologue.places"; an undefined value removes it
void setAt(QJsonObject& object, const QString& path, const QJsonValue& value) {
    const QStringList keys = path.split(QLatin1Char('.'));
    // The objects on the way, from @p object down to the one that holds the value: copies,
    // each put back into the one above it
    QList<QJsonObject> objects{object};
    for (qsizetype i = 0; i + 1 < keys.size(); ++i) {
        objects.append(objects.constLast().value(keys.at(i)).toObject());
    }
    if (value.isUndefined()) {
        objects.last().remove(keys.constLast());
    } else {
        objects.last().insert(keys.constLast(), value);
    }
    for (qsizetype i = objects.size() - 1; i > 0; --i) {
        objects[i - 1].insert(keys.at(i - 1), objects.at(i));
    }
    object = objects.constFirst();
}

/// The fields of the test kind of cards "person": a gender, a woman or a man
constexpr const char* PERSON_FIELDS =
    R"([{ "id": "gender", "type": "choice", "name": { "en": "Gender" },
          "choices": [ { "id": "woman", "name": { "en": "Woman" } },
                       { "id": "man", "name": { "en": "Man" } } ] }])";

/// The test kind of cards "place", without a gender
constexpr const char* PLACE_KIND =
    R"({ "form": "text", "editor": "card", "places": ["workshop"],
         "name": { "en": "Place" }, "plural": { "en": "Places" },
         "fields": [ { "id": "climate", "name": { "en": "Climate" } } ] })";

/// A folder of package folders
class PackageFolder {
public:
    PackageFolder() { REQUIRE(m_directory.isValid()); }

    [[nodiscard]] QString path() const { return m_directory.path(); }

    void write(const QString& package, const QString& file, const QByteArray& content) {
        const QString filePath = m_directory.filePath(package + QLatin1Char('/') + file);
        REQUIRE(QDir().mkpath(QFileInfo(filePath).absolutePath()));
        QFile output(filePath);
        REQUIRE(output.open(QIODevice::WriteOnly));
        REQUIRE(output.write(content) == content.size());
    }

    void write(const QString& package, const QString& file, const QJsonObject& object) {
        write(package, file, QJsonDocument(object).toJson());
    }

    /// The test base with its styles and the test type
    void writeTestPackages(const QJsonObject& type = testType()) {
        write(QStringLiteral("test.base"), QStringLiteral("booktype.json"), testBase());
        write(QStringLiteral("test.base"), QStringLiteral("styles.json"), testBaseStyles());
        write(QStringLiteral("test.type"), QStringLiteral("booktype.json"), type);
    }

    /// The other test type with its styles
    void writeOtherType(const QJsonObject& other = otherType()) {
        write(QStringLiteral("test.other"), QStringLiteral("booktype.json"), other);
        write(QStringLiteral("test.other"), QStringLiteral("styles.json"), otherTypeStyles());
    }

private:
    QTemporaryDir m_directory;
};

}  // namespace

// =============================================================================
// Built-in packages
// =============================================================================

TEST_CASE("Built-in book types: Base and five types load without problems",
          "[core][booktypes]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    QStringList packages;
    for (const BookTypePackage* package : registry.packages()) {
        packages << package->id;
    }
    CHECK(joined(packages) ==
          "kalahari.base, kalahari.nonfiction, kalahari.novel, kalahari.poetry, "
          "kalahari.screenplay, kalahari.short_stories");

    QStringList types;
    for (const BookTypePackage* type : registry.bookTypes()) {
        types << type->id;
    }
    CHECK(joined(types) ==
          "kalahari.nonfiction, kalahari.novel, kalahari.poetry, kalahari.screenplay, "
          "kalahari.short_stories");

    const BookTypePackage* base = registry.package(QStringLiteral("kalahari.base"));
    REQUIRE(base != nullptr);
    CHECK(base->role == PackageRole::Shared);
    CHECK(base->startKinds.isEmpty());
    CHECK(base->name.text(QStringLiteral("pl")) == QStringLiteral("Podstawa"));
}

TEST_CASE("Built-in book types: kinds in each place, main kind and start", "[core][booktypes]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    // Kinds of a type in the front, main and back part and in the Workshop
    const auto places = [&registry](const char* type) {
        const QString id = QString::fromLatin1(type);
        return std::vector<std::string>{kindIds(registry.kindsIn(id, BookPlace::Front)),
                                        kindIds(registry.kindsIn(id, BookPlace::Main)),
                                        kindIds(registry.kindsIn(id, BookPlace::Back)),
                                        kindIds(registry.kindsIn(id, BookPlace::Workshop))};
    };
    // Kinds of the start structure with their places
    const auto start = [&registry](const char* type) {
        QStringList elements;
        for (const StartElement& element : registry.startElements(QString::fromLatin1(type))) {
            elements << (element.kind ? element.kind.kind->id : QStringLiteral("?")) +
                            QLatin1Char('/') + bookPlaceName(element.place);
        }
        return joined(elements);
    };
    const auto primary = [&registry](const char* type) {
        return registry.package(QString::fromLatin1(type))->primaryKind.toStdString();
    };

    SECTION("Base: what a user project without configuration offers, in its order") {
        CHECK(places("kalahari.base") ==
              std::vector<std::string>{
                  "title_page, copyright, dedication, motto, toc, preface, introduction, spread",
                  "chapter, part, spread",
                  "afterword, acknowledgments, glossary, about_author, spread, toc",
                  "mindmap, timeline, character, location, item, work_note, clipping, cover, "
                  "publishing, quote, web_page, picture, document, publication, recording, "
                  "other_file"});
        CHECK(primary("kalahari.base") == "chapter");
    }

    SECTION("Novel") {
        CHECK(places("kalahari.novel") ==
              std::vector<std::string>{
                  "title_page, copyright, dedication, motto, toc, preface, spread",
                  "prologue, part, chapter, epilogue, spread",
                  "afterword, acknowledgments, glossary, about_author, spread, toc",
                  "mindmap, timeline, character, location, item, work_note, clipping, cover, "
                  "publishing, quote, web_page, picture, document, publication, recording, "
                  "other_file"});
        CHECK(primary("kalahari.novel") == "chapter");
        CHECK(start("kalahari.novel") == "title_page/front, chapter/main");
    }

    SECTION("Short story collection") {
        CHECK(places("kalahari.short_stories") ==
              std::vector<std::string>{
                  "title_page, copyright, dedication, motto, toc, introduction, spread",
                  "story, section, spread",
                  "contributors, first_publications, acknowledgments, about_author, spread, toc",
                  "mindmap, character, location, work_note, clipping, cover, publishing, quote, "
                  "web_page, picture, document, publication, recording, other_file"});
        CHECK(primary("kalahari.short_stories") == "story");
        CHECK(start("kalahari.short_stories") == "title_page/front, story/main");
    }

    SECTION("Non-fiction") {
        CHECK(places("kalahari.nonfiction") ==
              std::vector<std::string>{
                  "title_page, copyright, dedication, motto, toc, preface, introduction, "
                  "abbreviations, spread",
                  "part, chapter, conclusion, spread",
                  "annex, endnotes, bibliography, glossary, index, illustrations, "
                  "acknowledgments, about_author, spread, toc",
                  "timeline, mindmap, work_note, clipping, cover, publishing, quote, web_page, "
                  "picture, document, publication, recording, other_file"});
        CHECK(primary("kalahari.nonfiction") == "chapter");
        CHECK(start("kalahari.nonfiction") ==
              "title_page/front, introduction/front, chapter/main");
    }

    SECTION("Screenplay: no back part") {
        CHECK(places("kalahari.screenplay") ==
              std::vector<std::string>{"title_page, spread", "act, episode, spread", "",
                                       "logline, synopsis, treatment, step_outline, character, "
                                       "location, work_note, clipping, quote, web_page, picture, document, publication, recording, other_file"});
        CHECK(primary("kalahari.screenplay") == "act");
        CHECK(start("kalahari.screenplay") == "title_page/front, act/main");
    }

    SECTION("Poetry collection") {
        CHECK(places("kalahari.poetry") ==
              std::vector<std::string>{
                  "title_page, copyright, dedication, motto, toc, introduction, spread",
                  "cycle, poem, spread",
                  "explanatory_notes, about_author, first_lines, publisher_note, spread, toc",
                  "draft, mindmap, work_note, clipping, cover, publishing, quote, web_page, "
                  "picture, document, publication, recording, other_file"});
        CHECK(primary("kalahari.poetry") == "poem");
        CHECK(start("kalahari.poetry") == "title_page/front, poem/main");
    }
}

TEST_CASE("Built-in book types: groups hold the kinds their type allows inside them",
          "[core][booktypes]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    CHECK(kindIds(registry.kindsInside(QStringLiteral("kalahari.novel"), QStringLiteral("part"))) ==
          "prologue, chapter, epilogue, spread, motto");
    CHECK(kindIds(registry.kindsInside(QStringLiteral("kalahari.nonfiction"),
                                       QStringLiteral("part"))) == "chapter, spread, motto");
    CHECK(kindIds(registry.kindsInside(QStringLiteral("kalahari.short_stories"),
                                       QStringLiteral("section"))) == "story");
    CHECK(kindIds(registry.kindsInside(QStringLiteral("kalahari.screenplay"),
                                       QStringLiteral("episode"))) == "act");
    CHECK(kindIds(registry.kindsInside(QStringLiteral("kalahari.poetry"),
                                       QStringLiteral("cycle"))) == "poem");
    // Not a group
    CHECK(registry.kindsInside(QStringLiteral("kalahari.novel"), QStringLiteral("chapter"))
              .isEmpty());
}

TEST_CASE("Built-in book types: a kind comes from the type or from a package it uses",
          "[core][booktypes]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    const KindRef chapter =
        registry.findKind(QStringLiteral("kalahari.novel"), QStringLiteral("chapter"));
    REQUIRE(chapter);
    CHECK(chapter.package->id == QStringLiteral("kalahari.base"));
    CHECK(chapter.kind->form == ElementForm::Text);

    const KindRef prologue =
        registry.findKind(QStringLiteral("kalahari.novel"), QStringLiteral("prologue"));
    REQUIRE(prologue);
    CHECK(prologue.package->id == QStringLiteral("kalahari.novel"));
    CHECK(prologue.kind->limit == 1);
    CHECK(prologue.kind->allows(BookPlace::Main));
    CHECK_FALSE(prologue.kind->allows(BookPlace::Back));

    // A prologue opens the story and an epilogue closes it, in the book or in a part of it
    CHECK(prologue.kind->position == KindPosition::Start);
    CHECK(prologue.kind->allowsInside(QStringLiteral("part")));
    CHECK(chapter.kind->position == KindPosition::Any);

    // Stories use the novel too, for its styles
    const KindRef epilogue =
        registry.findKind(QStringLiteral("kalahari.short_stories"), QStringLiteral("epilogue"));
    REQUIRE(epilogue);
    CHECK(epilogue.package->id == QStringLiteral("kalahari.novel"));
    CHECK(epilogue.kind->position == KindPosition::End);
    CHECK(epilogue.kind->allowsInside(QStringLiteral("part")));
    CHECK(registry.findKind(QStringLiteral("kalahari.nonfiction"), QStringLiteral("conclusion"))
              .kind->position == KindPosition::End);

    CHECK_FALSE(registry.findKind(QStringLiteral("kalahari.novel"), QStringLiteral("act")));
    CHECK_FALSE(registry.findKind(QStringLiteral("no.such.type"), QStringLiteral("chapter")));
    CHECK(registry.kindsIn(QStringLiteral("no.such.type"), BookPlace::Main).isEmpty());
    CHECK(registry.startElements(QStringLiteral("no.such.type")).isEmpty());

    const KindRef toc = registry.findKind(QStringLiteral("kalahari.base"), QStringLiteral("toc"));
    REQUIRE(toc);
    CHECK(toc.kind->form == ElementForm::Window);
    CHECK(toc.kind->generated);
    CHECK(toc.kind->editor == QStringLiteral("toc"));
    CHECK(toc.kind->allows(BookPlace::Front));
    CHECK(toc.kind->allows(BookPlace::Back));
}

TEST_CASE("Built-in book types: the palette offers every kind of every package but the "
          "retired ones",
          "[core][booktypes]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    qsizetype kindCount = 0;
    for (const BookTypePackage* package : registry.packages()) {
        for (const ElementKind& kind : package->kinds) {
            kindCount += kind.retired ? 0 : 1;
        }
    }
    const QList<KindRef> all = registry.allKinds();
    CHECK(all.size() == kindCount);

    QStringList qualified;
    for (const KindRef& ref : all) {
        REQUIRE(ref);
        qualified << ref.package->id + QLatin1Char('/') + ref.kind->id;
    }
    qualified.removeDuplicates();
    CHECK(qualified.size() == kindCount);
    for (const char* kind : {"kalahari.base/chapter", "kalahari.base/quote",
                             "kalahari.novel/prologue", "kalahari.screenplay/act",
                             "kalahari.poetry/poem", "kalahari.nonfiction/bibliography"}) {
        INFO(kind);
        CHECK(qualified.contains(QString::fromLatin1(kind)));
    }
    // The kinds of earlier versions: a material is of a kind of its own, a source a material
    // with a bibliographic description
    CHECK_FALSE(qualified.contains(QStringLiteral("kalahari.base/material")));
    CHECK_FALSE(qualified.contains(QStringLiteral("kalahari.nonfiction/source")));
    // A package's kinds in the order of its lists
    CHECK(qualified.indexOf(QStringLiteral("kalahari.base/title_page")) <
          qualified.indexOf(QStringLiteral("kalahari.base/chapter")));
}

TEST_CASE("Built-in book types: a chapter is added to the main section and moved to the others",
          "[core][booktypes]") {
    // Test report of 19 October, part 3: the only chapter of a book could not be moved
    BookTypeRegistry registry;
    loadBuiltIn(registry);
    const KindRef chapter =
        registry.findKind(QStringLiteral("kalahari.base"), QStringLiteral("chapter"));
    REQUIRE(chapter);
    CHECK(chapter.offeredIn(BookPlace::Main));
    for (const BookPlace place : {BookPlace::Front, BookPlace::Back}) {
        CHECK(chapter.kind->allows(place));
        CHECK_FALSE(chapter.offeredIn(place));
    }
    CHECK_FALSE(chapter.offeredIn(BookPlace::Workshop));

    // Every other kind is offered wherever it can be: a table of contents in the front and
    // the back section
    const KindRef toc = registry.findKind(QStringLiteral("kalahari.base"), QStringLiteral("toc"));
    REQUIRE(toc);
    CHECK(toc.offeredIn(BookPlace::Front));
    CHECK(toc.offeredIn(BookPlace::Back));
    CHECK_FALSE(toc.offeredIn(BookPlace::Main));
    for (const KindRef& kind : registry.allKinds()) {
        for (const BookPlace place :
             {BookPlace::Front, BookPlace::Main, BookPlace::Back, BookPlace::Workshop}) {
            INFO(kind.reference().toStdString());
            if (kind.kind != chapter.kind) {
                CHECK(kind.offeredIn(place) == kind.kind->allows(place));
            }
        }
    }
}

TEST_CASE("Built-in book types: groups of the Workshop and the parts layer",
          "[core][booktypes]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    // Kinds of the Workshop, each with the group it goes to when the Workshop is grouped
    const auto groups = [&registry](const char* type) {
        QStringList kinds;
        for (const KindRef& ref :
             registry.kindsIn(QString::fromLatin1(type), BookPlace::Workshop)) {
            const QString group = workshopGroupName(ref.kind->workshopGroup);
            kinds << (group.isEmpty() ? ref.kind->id : ref.kind->id + QLatin1Char('/') + group);
        }
        return joined(kinds);
    };
    const std::string materials =
        "quote/resources, web_page/resources, picture/resources, "
        "document/resources, publication/resources, recording/resources, other_file/resources";
    CHECK(groups("kalahari.novel") ==
          "mindmap, timeline, character/libraries, location/libraries, item/libraries, "
          "work_note/resources, clipping/resources, cover/resources, publishing/resources, " +
              materials);
    CHECK(groups("kalahari.nonfiction") ==
          "timeline, mindmap, work_note/resources, clipping/resources, cover/resources, "
          "publishing/resources, " +
              materials);
    // The cover only on request (Book Properties)
    CHECK(groups("kalahari.screenplay") ==
          "logline, synopsis, treatment, step_outline, character/libraries, location/libraries, "
          "work_note/resources, clipping/resources, " +
              materials);

    // The one kind of materials of earlier versions is read, but offered nowhere
    const KindRef old = registry.findKind(QStringLiteral("kalahari.novel"),
                                          QStringLiteral("material"));
    REQUIRE(old);
    CHECK(old.kind->retired);
    CHECK(old.kind->isMaterial());
    CHECK_FALSE(old.offeredIn(BookPlace::Workshop));
    const QList<KindRef> all = registry.allKinds();
    CHECK(std::none_of(all.cbegin(), all.cend(),
                       [](const KindRef& kind) { return kind.kind->retired; }));
    CHECK(std::count_if(all.cbegin(), all.cend(), [](const KindRef& kind) {
              return kind.kind->isMaterial();
          }) == 8);
    CHECK(workshopGroupFromName(QStringLiteral("libraries")) == WorkshopGroup::Libraries);
    CHECK_FALSE(workshopGroupFromName(QStringLiteral("archive")));
    CHECK(workshopGroupName(WorkshopGroup::None).isEmpty());

    // A screenplay starts without the front, main and back parts; the other types with them
    QStringList withParts;
    for (const BookTypePackage* type : registry.bookTypes()) {
        if (type->partsLayer) {
            withParts << type->id;
        }
    }
    CHECK(joined(withParts) ==
          "kalahari.nonfiction, kalahari.novel, kalahari.poetry, kalahari.short_stories");
}

TEST_CASE("Built-in book types: default titles", "[core][booktypes]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);
    const auto kind = [&registry](const char* package, const char* id) {
        const KindRef ref =
            registry.findKind(QString::fromLatin1(package), QString::fromLatin1(id));
        REQUIRE(ref);
        return ref.kind;
    };
    const QString pl = QStringLiteral("pl");
    const QString en = QStringLiteral("en");

    CHECK(kind("kalahari.base", "chapter")->defaultTitle(pl, 3) == QStringLiteral("Rozdział 3"));
    CHECK(kind("kalahari.base", "chapter")->defaultTitle(en, 3) == QStringLiteral("Chapter 3"));
    CHECK(kind("kalahari.base", "part")->defaultTitle(pl, 4) == QStringLiteral("Część IV"));
    CHECK(kind("kalahari.base", "part")->defaultTitle(en, 14) == QStringLiteral("Part XIV"));
    CHECK(kind("kalahari.screenplay", "act")->defaultTitle(pl, 1) == QStringLiteral("Akt I"));
    CHECK(kind("kalahari.screenplay", "act")->defaultTitle(en, 1999) ==
          QStringLiteral("Act MCMXCIX"));
    CHECK(kind("kalahari.poetry", "poem")->defaultTitle(pl, 1) == QStringLiteral("Wiersz 1"));
    CHECK(kind("kalahari.short_stories", "story")->defaultTitle(pl, 1) ==
          QStringLiteral("Opowiadanie 1"));
    // A group of stories: in English not "Section", which names the sections of a book
    CHECK(kind("kalahari.short_stories", "section")->name.text(pl) == QStringLiteral("Dział"));
    CHECK(kind("kalahari.short_stories", "section")->name.text(en) == QStringLiteral("Division"));
    CHECK(kind("kalahari.short_stories", "section")->plural.text(en) ==
          QStringLiteral("Divisions"));
    CHECK(kind("kalahari.short_stories", "section")->defaultTitle(pl, 2) ==
          QStringLiteral("Dział II"));
    CHECK(kind("kalahari.short_stories", "section")->defaultTitle(en, 2) ==
          QStringLiteral("Division II"));
    // Roman numerals end at 3999
    CHECK(kind("kalahari.base", "part")->defaultTitle(en, 4000) == QStringLiteral("Part 4000"));
    // Without a title, the name
    CHECK(kind("kalahari.base", "title_page")->defaultTitle(pl, 1) ==
          QStringLiteral("Strona tytułowa"));
    // The language of a region, and a language the package does not have
    CHECK(kind("kalahari.base", "chapter")->defaultTitle(QStringLiteral("pl_PL"), 2) ==
          QStringLiteral("Rozdział 2"));
    CHECK(kind("kalahari.base", "chapter")->defaultTitle(QStringLiteral("de"), 2) ==
          QStringLiteral("Chapter 2"));
}

TEST_CASE("Built-in book types: styles of a type with those of the packages it uses",
          "[core][booktypes]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);
    const auto paragraphs = [&registry](const char* type) {
        return registry.paragraphStyles(QString::fromLatin1(type));
    };

    CHECK(styleIds(paragraphs("kalahari.base")) ==
          "normal, heading_1, heading_2, heading_3, quote, dialogue, code, caption, table_header, "
          "table_row, footnote");
    CHECK(styleIds(registry.characterStyles(QStringLiteral("kalahari.base"))) ==
          "emphasis, strong");

    CHECK(styleIds(paragraphs("kalahari.novel")) ==
          "normal, heading_1, heading_2, heading_3, quote, dialogue, code, caption, table_header, "
          "table_row, footnote, part_title, chapter_title, motto, letter");
    CHECK(styleIds(registry.characterStyles(QStringLiteral("kalahari.novel"))) ==
          "emphasis, strong, thought, proper_name");

    // As in the novel, and the title, subtitle and author of a story
    CHECK(styleIds(paragraphs("kalahari.short_stories")) ==
          "normal, heading_1, heading_2, heading_3, quote, dialogue, code, caption, table_header, "
          "table_row, footnote, part_title, chapter_title, motto, letter, "
          "story_title, story_subtitle, story_author");

    // The screenplay's dialogue replaces the Base one where it stands
    const QList<PackageParagraphStyle> screenplay = paragraphs("kalahari.screenplay");
    CHECK(styleIds(screenplay) ==
          "normal, heading_1, heading_2, heading_3, quote, dialogue, code, caption, table_header, "
          "table_row, footnote, action, scene_heading, character_cue, "
          "parenthetical, transition");
    const PackageParagraphStyle* dialogue = findStyle(screenplay, QStringLiteral("dialogue"));
    REQUIRE(dialogue != nullptr);
    CHECK(dialogue->baseStyle == QStringLiteral("action"));
    CHECK(dialogue->nextStyle == QStringLiteral("action"));
    const PackageParagraphStyle* action = findStyle(screenplay, QStringLiteral("action"));
    REQUIRE(action != nullptr);
    CHECK(action->properties.value(QStringLiteral("fontFamily")).toString() ==
          QStringLiteral("Courier New"));
    CHECK(action->properties.value(QStringLiteral("fontSize")).toInt() == 12);
    // After a character, dialogue; after dialogue, action
    const PackageParagraphStyle* cue = findStyle(screenplay, QStringLiteral("character_cue"));
    REQUIRE(cue != nullptr);
    CHECK(cue->nextStyle == QStringLiteral("dialogue"));

    // A verse is neither justified nor indented
    const QList<PackageParagraphStyle> poetry = paragraphs("kalahari.poetry");
    const PackageParagraphStyle* verse = findStyle(poetry, QStringLiteral("verse"));
    REQUIRE(verse != nullptr);
    CHECK(verse->properties.value(QStringLiteral("alignment")).toString() ==
          QStringLiteral("left"));
    CHECK(verse->properties.value(QStringLiteral("firstLineIndent")).toDouble() == 0.0);
}

TEST_CASE("Built-in book types: every text is in Polish and English", "[core][booktypes]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);

    const auto check = [](const LocalizedText& text, const QString& where) {
        INFO(where.toStdString());
        CHECK_FALSE(text.values.value(QStringLiteral("pl")).isEmpty());
        CHECK_FALSE(text.values.value(QStringLiteral("en")).isEmpty());
    };
    for (const BookTypePackage* package : registry.packages()) {
        check(package->name, package->id + QStringLiteral(" name"));
        check(package->description, package->id + QStringLiteral(" description"));
        for (const ElementKind& kind : package->kinds) {
            check(kind.name, package->id + QStringLiteral(" kind ") + kind.id);
            check(kind.plural, package->id + QStringLiteral(" kind ") + kind.id);
            if (!kind.title.isEmpty()) {
                check(kind.title, package->id + QStringLiteral(" kind ") + kind.id);
            }
        }
        for (const PackageParagraphStyle& style : package->paragraphStyles) {
            check(style.name, package->id + QStringLiteral(" style ") + style.id);
        }
        for (const PackageCharacterStyle& style : package->characterStyles) {
            check(style.name, package->id + QStringLiteral(" style ") + style.id);
        }
        for (const CardRelation& relation : package->relations) {
            const QString where = package->id + QStringLiteral(" relation ") + relation.id;
            check(relation.name, where);
            for (const LocalizedText* text : {&relation.group, &relation.choice}) {
                if (!text->isEmpty()) {
                    check(*text, where);
                }
            }
            for (auto form = relation.forms.cbegin(); form != relation.forms.cend(); ++form) {
                check(*form, where + QLatin1Char(' ') + form.key());
            }
        }
    }
}

TEST_CASE("Built-in book types: the relations between the cards of the Base",
          "[core][booktypes][cards]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);
    const BookTypePackage* base = registry.package(QStringLiteral("kalahari.base"));
    REQUIRE(base != nullptr);
    CHECK(base->relations.size() == 37);
    const auto relationOf = [base](const char* id) {
        const CardRelation* relation = base->relation(QString::fromLatin1(id));
        INFO(id);
        REQUIRE(relation != nullptr);
        return relation;
    };
    const QString pl = QStringLiteral("pl");

    // Of the family: a brother or a sister by the gender of the other card
    const CardRelation* sibling = relationOf("sibling");
    CHECK(sibling->inverse == QStringLiteral("sibling"));
    CHECK(sibling->group.text(pl) == QStringLiteral("rodzina"));
    CHECK(sibling->choiceText(pl) == QStringLiteral("rodzeństwo"));
    CHECK(sibling->nameFor(QStringLiteral("man"), pl) == QStringLiteral("brat"));
    CHECK(sibling->nameFor(QStringLiteral("woman"), pl) == QStringLiteral("siostra"));
    CHECK(sibling->nameFor(QStringLiteral("unknown"), pl) == QStringLiteral("rodzeństwo"));
    CHECK(relationOf("parent")->inverse == QStringLiteral("child"));
    CHECK(relationOf("child")->nameFor(QStringLiteral("woman"), pl) == QStringLiteral("córka"));
    CHECK(relationOf("mentor")->inverse == QStringLiteral("student"));

    // Between a character and a location, and between locations
    CHECK(relationOf("lives_in")->otherKind.toString() == QStringLiteral("location"));
    CHECK(relationOf("lives_in")->inverse == QStringLiteral("resident"));
    CHECK(relationOf("part_of")->inverse == QStringLiteral("contains"));
    CHECK(relationOf("neighbor")->inverse == QStringLiteral("neighbor"));
    CHECK(relationOf("owner")->nameFor(QStringLiteral("woman"), pl) ==
          QStringLiteral("właścicielka"));

    // The fields of the type "card" name their cards by relations
    const auto relationOfField = [base](const char* kindId, const char* fieldId) {
        const ElementKind* kind = base->ownKind(QString::fromLatin1(kindId));
        REQUIRE(kind != nullptr);
        const CardField* field = kind->field(QString::fromLatin1(fieldId));
        REQUIRE(field != nullptr);
        return field->relation;
    };
    CHECK(relationOfField("character", "origin") == QStringLiteral("origin"));
    CHECK(relationOfField("location", "parent") == QStringLiteral("part_of"));
    CHECK(relationOfField("location", "ruler") == QStringLiteral("ruler"));
    CHECK(relationOfField("item", "owner") == QStringLiteral("owner"));
    CHECK(relationOfField("item", "place") == QStringLiteral("kept_in"));
    CHECK(relationOfField("character", "age").isEmpty());
}

TEST_CASE("Built-in book types: the roles of the cards of the Base in the chapters",
          "[core][booktypes][cards]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);
    const BookTypePackage* base = registry.package(QStringLiteral("kalahari.base"));
    REQUIRE(base != nullptr);
    const auto kindOf = [base](const char* id) {
        const ElementKind* kind = base->ownKind(QString::fromLatin1(id));
        REQUIRE(kind != nullptr);
        return kind;
    };
    // A character tells a chapter, appears in it or is mentioned; a location is where it takes
    // place; an item appears or is mentioned
    CHECK(LinkRoles::ofCard(*kindOf("character")) ==
          QStringList{QStringLiteral("pov"), QStringLiteral("appears"),
                      QStringLiteral("mentioned")});
    CHECK(LinkRoles::ofCard(*kindOf("location")) ==
          QStringList{QStringLiteral("setting"), QStringLiteral("mentioned")});
    CHECK(LinkRoles::ofCard(*kindOf("item")) ==
          QStringList{QStringLiteral("appears"), QStringLiteral("mentioned")});
    CHECK(LinkRoles::suggestedForCard(*kindOf("character")) == QStringLiteral("appears"));
    CHECK(LinkRoles::suggestedForCard(*kindOf("location")) == QStringLiteral("setting"));

    // A kind of cards without its roles: those of every card
    ElementKind other;
    other.form = ElementForm::Text;
    other.editor = QString::fromLatin1(ElementKind::CARD_EDITOR);
    CHECK(LinkRoles::ofCard(other) ==
          QStringList{QStringLiteral("appears"), QStringLiteral("mentioned")});
    CHECK(LinkRoles::suggestedForCard(other) == QStringLiteral("appears"));
    CHECK(LinkRoles::ofCards() ==
          QStringList{QStringLiteral("pov"), QStringLiteral("appears"),
                      QStringLiteral("mentioned"), QStringLiteral("setting")});
}

TEST_CASE("Built-in book types: every icon is an icon of the program", "[core][booktypes]") {
    BookTypeRegistry registry;
    loadBuiltIn(registry);
    kalahari::gui::registerAllIcons();
    const IconRegistry& icons = IconRegistry::getInstance();

    for (const BookTypePackage* package : registry.packages()) {
        INFO(package->id.toStdString());
        CHECK(icons.hasIcon(package->icon));
        for (const ElementKind& kind : package->kinds) {
            INFO(kind.id.toStdString() + " icon " + kind.icon.toStdString());
            CHECK(icons.hasIcon(kind.icon));
        }
    }
}

// =============================================================================
// Loading
// =============================================================================

TEST_CASE("Book type packages: test packages load and resolve", "[core][booktypes]") {
    PackageFolder folder;
    folder.writeTestPackages();
    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    REQUIRE(registry.problems().isEmpty());

    REQUIRE(registry.package(QStringLiteral("test.type")) != nullptr);
    CHECK(kindIds(registry.kindsIn(QStringLiteral("test.type"), BookPlace::Main)) ==
          "prologue, part, chapter");
    CHECK(registry.kindsIn(QStringLiteral("test.type"), BookPlace::Back).isEmpty());
    CHECK(styleIds(registry.paragraphStyles(QStringLiteral("test.type"))) == "normal, heading");
    CHECK(registry.package(QStringLiteral("test.type"))->directory ==
          QDir(folder.path()).absoluteFilePath(QStringLiteral("test.type")));
}

TEST_CASE("Book type packages: a folder without booktype.json is not a package",
          "[core][booktypes]") {
    PackageFolder folder;
    folder.writeTestPackages();
    folder.write(QStringLiteral("notes"), QStringLiteral("readme.txt"),
                 QByteArray("Not a package"));
    BookTypeRegistry registry;
    registry.load({folder.path(), folder.path() + QStringLiteral("/no-such-folder")});
    CHECK(registry.problems().isEmpty());
    CHECK(registry.packages().size() == 2);
}

TEST_CASE("Book type packages: a package uses packages from another folder",
          "[core][booktypes]") {
    PackageFolder builtIn;
    PackageFolder addons;
    builtIn.write(QStringLiteral("test.base"), QStringLiteral("booktype.json"), testBase());
    builtIn.write(QStringLiteral("test.base"), QStringLiteral("styles.json"), testBaseStyles());
    addons.write(QStringLiteral("test.type"), QStringLiteral("booktype.json"), testType());

    BookTypeRegistry registry;
    registry.load({builtIn.path(), addons.path()});
    INFO(problemsOf(registry));
    CHECK(registry.problems().isEmpty());
    CHECK(registry.package(QStringLiteral("test.type")) != nullptr);

    // Loading again replaces what was loaded
    registry.load({builtIn.path()});
    CHECK(registry.package(QStringLiteral("test.type")) == nullptr);
    CHECK(registry.package(QStringLiteral("test.base")) != nullptr);
}

TEST_CASE("Book type packages: of two packages with one id, the first is loaded",
          "[core][booktypes]") {
    PackageFolder builtIn;
    PackageFolder addons;
    builtIn.writeTestPackages();
    QJsonObject newer = testBase();
    newer.insert(QStringLiteral("version"), QStringLiteral("2.0"));
    addons.write(QStringLiteral("test.base"), QStringLiteral("booktype.json"), newer);
    addons.write(QStringLiteral("test.base"), QStringLiteral("styles.json"), testBaseStyles());

    BookTypeRegistry registry;
    registry.load({builtIn.path(), addons.path()});
    REQUIRE(registry.package(QStringLiteral("test.base")) != nullptr);
    CHECK(registry.package(QStringLiteral("test.base"))->version == QStringLiteral("1.0"));
    INFO(problemsOf(registry));
    CHECK(hasProblem(registry, QStringLiteral("test.base"),
                     QStringLiteral("id: package 'test.base' is already loaded from")));
}

TEST_CASE("Book type packages: a type replaces a kind of a package it uses",
          "[core][booktypes]") {
    PackageFolder folder;
    QJsonObject type = testType();
    setAt(type, QStringLiteral("kinds.title_page"), jsonOf(R"({
        "form": "text", "places": ["front"], "limit": 1,
        "name": { "en": "Industry title page" }, "plural": { "en": "Title pages" } })"));
    folder.writeTestPackages(type);
    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    REQUIRE(registry.problems().isEmpty());

    const KindRef titlePage =
        registry.findKind(QStringLiteral("test.type"), QStringLiteral("title_page"));
    REQUIRE(titlePage);
    CHECK(titlePage.package->id == QStringLiteral("test.type"));
    CHECK(titlePage.kind->name.text(QStringLiteral("en")) == QStringLiteral("Industry title page"));
    // The palette offers both
    int titlePages = 0;
    for (const KindRef& ref : registry.allKinds()) {
        titlePages += ref.kind->id == QStringLiteral("title_page") ? 1 : 0;
    }
    CHECK(titlePages == 2);
}

TEST_CASE("Book type packages: of two used packages, the later one in \"uses\" comes first",
          "[core][booktypes]") {
    PackageFolder folder;
    folder.writeTestPackages();
    QJsonObject extra = jsonOf(R"({
      "format": 1, "id": "test.extra", "version": "1.0", "role": "shared",
      "name": { "en": "Extra" },
      "kinds": {
        "chapter": { "form": "text", "places": ["main", "part"],
                     "name": { "en": "Extra chapter" }, "plural": { "en": "Extra chapters" } },
        "part": { "form": "group", "places": ["main"],
                  "name": { "en": "Extra part" }, "plural": { "en": "Extra parts" } }
      },
      "main": ["chapter"]
    })");
    folder.write(QStringLiteral("test.extra"), QStringLiteral("booktype.json"), extra);
    QJsonObject type = testType();
    type.insert(QStringLiteral("uses"), QJsonArray{QStringLiteral("test.base"),
                                                   QStringLiteral("test.extra")});
    folder.write(QStringLiteral("test.type"), QStringLiteral("booktype.json"), type);

    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    REQUIRE(registry.problems().isEmpty());
    const KindRef chapter =
        registry.findKind(QStringLiteral("test.type"), QStringLiteral("chapter"));
    REQUIRE(chapter);
    CHECK(chapter.package->id == QStringLiteral("test.extra"));
}

TEST_CASE("Book type packages: a kind named with its package", "[core][booktypes]") {
    // Package and kind, "-" for text that is not a kind name
    const auto parsed = [](const char* text) {
        const std::optional<KindReference> reference =
            KindReference::parse(QString::fromLatin1(text));
        return reference ? (reference->packageId + QLatin1Char('|') + reference->kindId)
                               .toStdString()
                         : std::string("-");
    };
    CHECK(parsed("chapter") == "|chapter");
    CHECK(parsed("kalahari.nonfiction:bibliography") == "kalahari.nonfiction|bibliography");
    for (const char* text : {"", ":", "chapter:", ":chapter", "nonfiction:bibliography",
                             "Kalahari.nonfiction:bibliography", "kalahari.nonfiction:Bibliography",
                             "kalahari.nonfiction:bibliography:index"}) {
        INFO(text);
        CHECK(parsed(text) == "-");
    }
    CHECK(KindReference{QStringLiteral("kalahari.base"), QStringLiteral("chapter")}.toString() ==
          QStringLiteral("kalahari.base:chapter"));
    CHECK(KindReference{QString(), QStringLiteral("chapter")}.toString() ==
          QStringLiteral("chapter"));
    CHECK(KindRef{}.reference().isEmpty());
}

TEST_CASE("Book type packages: a type takes kinds of a package it does not use",
          "[core][booktypes]") {
    PackageFolder folder;
    QJsonObject type = testType();
    type.insert(QStringLiteral("back"), QJsonArray{QStringLiteral("test.other:appendix")});
    type.insert(QStringLiteral("start"),
                QJsonArray{QStringLiteral("title_page"), QStringLiteral("test.base:chapter"),
                           QStringLiteral("test.other:appendix")});
    folder.writeTestPackages(type);
    // Two packages can take each other's kinds
    QJsonObject other = otherType();
    other.insert(QStringLiteral("main"),
                 QJsonArray{QStringLiteral("chapter"), QStringLiteral("test.type:prologue")});
    folder.writeOtherType(other);

    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    REQUIRE(registry.problems().isEmpty());

    const QList<KindRef> back = registry.kindsIn(QStringLiteral("test.type"), BookPlace::Back);
    REQUIRE(back.size() == 1);
    CHECK(back.first().reference() == QStringLiteral("test.other:appendix"));
    CHECK(registry.findKind(QStringLiteral("test.type"), QStringLiteral("test.other:appendix"))
              .reference() == QStringLiteral("test.other:appendix"));
    CHECK(kindIds(registry.kindsIn(QStringLiteral("test.other"), BookPlace::Main)) ==
          "chapter, prologue");
    // A kind as the other package sees it
    CHECK(registry.findKind(QStringLiteral("test.type"), QStringLiteral("test.other:chapter"))
              .reference() == QStringLiteral("test.base:chapter"));
    // The kind alone: neither the other kinds of its package nor its styles
    CHECK_FALSE(registry.findKind(QStringLiteral("test.type"), QStringLiteral("appendix")));
    CHECK(styleIds(registry.paragraphStyles(QStringLiteral("test.type"))) == "normal, heading");
    CHECK(styleIds(registry.paragraphStyles(QStringLiteral("test.other"))) ==
          "normal, heading, appendix_title");

    // Elements to start with, named either way, in the place of the list that has them
    QStringList start;
    for (const StartElement& element : registry.startElements(QStringLiteral("test.type"))) {
        start << element.kind.reference() + QLatin1Char('/') + bookPlaceName(element.place);
    }
    CHECK(joined(start) ==
          "test.base:title_page/front, test.base:chapter/main, test.other:appendix/back");

    // The palette has each kind once, with the package that defines it
    QStringList palette;
    for (const KindRef& ref : registry.allKinds()) {
        palette << ref.reference();
    }
    CHECK(joined(palette) ==
          "test.base:title_page, test.base:chapter, test.base:part, test.base:note, "
          "test.base:mindmap, test.other:appendix, test.type:prologue");
}

TEST_CASE("Book type packages: a template file of the package", "[core][booktypes]") {
    PackageFolder folder;
    QJsonObject type = testType();
    setAt(type, QStringLiteral("kinds.prologue.template"),
          QStringLiteral("templates/prologue.kchapter"));
    folder.writeTestPackages(type);
    folder.write(QStringLiteral("test.type"), QStringLiteral("templates/prologue.kchapter"),
                 QByteArray("{}"));
    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    REQUIRE(registry.problems().isEmpty());
    CHECK(registry.findKind(QStringLiteral("test.type"), QStringLiteral("prologue"))
              .kind->templateFile == QStringLiteral("templates/prologue.kchapter"));
}

TEST_CASE("Book type packages: a kind at the start or at the end of the main part",
          "[core][booktypes]") {
    PackageFolder folder;
    QJsonObject type = testType();
    setAt(type, QStringLiteral("kinds.prologue.position"), QStringLiteral("start"));
    setAt(type, QStringLiteral("kinds.epilogue"), jsonOf(R"({
        "form": "text", "places": ["main", "part"], "position": "end",
        "name": { "en": "Epilogue" }, "plural": { "en": "Epilogues" } })"));
    setAt(type, QStringLiteral("main"),
          QJsonArray{QStringLiteral("prologue"), QStringLiteral("part"),
                     QStringLiteral("chapter"), QStringLiteral("epilogue")});
    folder.writeTestPackages(type);
    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    REQUIRE(registry.problems().isEmpty());

    const auto positionOf = [&registry](const char* kindId) {
        const KindRef ref =
            registry.findKind(QStringLiteral("test.type"), QString::fromLatin1(kindId));
        REQUIRE(ref);
        return ref.kind->position;
    };
    CHECK(positionOf("prologue") == KindPosition::Start);
    CHECK(positionOf("epilogue") == KindPosition::End);
    CHECK(positionOf("chapter") == KindPosition::Any);
    CHECK(positionOf("part") == KindPosition::Any);
}

// =============================================================================
// Packages with problems
// =============================================================================

TEST_CASE("Book type packages: a type with a problem is not loaded", "[core][booktypes]") {
    struct Broken {
        const char* what;
        std::function<void(QJsonObject&)> change;
        const char* problem;
    };
    const auto set = [](const char* path, const QJsonValue& value) {
        return [path, value](QJsonObject& type) { setAt(type, QString::fromLatin1(path), value); };
    };
    const auto jsonValue = [](const char* text) { return QJsonValue(jsonOf(text)); };
    const auto list = [](std::initializer_list<const char*> items) {
        QJsonArray array;
        for (const char* item : items) {
            array.append(QString::fromLatin1(item));
        }
        return QJsonValue(array);
    };
    const QJsonValue removed(QJsonValue::Undefined);
    // A kind of cards of the Workshop with the fields @p fields (JSON)
    const auto cardKind = [](const char* fields) {
        const QByteArray kind =
            QByteArray(R"({ "form": "text", "editor": "card", "places": ["workshop"],
                            "name": { "en": "Person" }, "plural": { "en": "People" },
                            "fields": )") +
            fields + " }";
        return QJsonValue(jsonOf(kind.constData()));
    };
    // Kinds of cards "person", whose fields are @p fields (JSON), and "place", with the
    // relations @p relations (JSON) between them
    const auto relationsOf = [cardKind](const char* relations,
                                        const char* fields = PERSON_FIELDS) {
        return [cardKind, relations, fields](QJsonObject& type) {
            setAt(type, QStringLiteral("kinds.person"), cardKind(fields));
            setAt(type, QStringLiteral("kinds.place"), jsonOf(PLACE_KIND));
            type.insert(QStringLiteral("relations"),
                        QJsonDocument::fromJson(QByteArray(relations)).array());
        };
    };

    const std::vector<Broken> cases = {
        {"a newer format", set("format", 2), "format: must be 1"},
        {"an id that is not lowercase words and dots", set("id", "Test Type"),
         "id: must be lowercase words joined by dots"},
        {"a version that is not numbers", set("version", "one"), "version: must be a version"},
        {"an unknown role", set("role", "book"), "role: must be \"type\""},
        {"a misspelt key", set("primray", "chapter"), "booktype.json: unknown key 'primray'"},
        {"a name without English", set("name", jsonValue(R"({ "pl": "Typ" })")),
         "name: the English text (\"en\") is missing"},
        {"an empty name", set("name.en", " "), "name.en: must be a text that is not empty"},
        {"a name in no language", set("name.Polish", "Typ"),
         "name: 'Polish' is not a language code"},
        {"a kind id with capitals", set("kinds.Prologue", jsonValue(R"({ "form": "text" })")),
         "kinds.Prologue: a kind id has lowercase letters"},
        {"a kind named like a place", set("kinds.front", jsonValue(R"({ "form": "text" })")),
         "kinds.front: is the name of a place"},
        {"a misspelt key of a kind", set("kinds.prologue.palces", list({"main"})),
         "kinds.prologue: unknown key 'palces'"},
        {"an unknown form", set("kinds.prologue.form", "page"),
         "kinds.prologue.form: must be \"text\", \"group\" or \"window\""},
        {"a kind without a plural", set("kinds.prologue.plural", removed),
         "kinds.prologue.plural: is missing"},
        {"words that are not by language", set("kinds.prologue.words", "prolog"),
         "kinds.prologue.words: must be forms of the name by language"},
        {"words in no language",
         set("kinds.prologue.words", jsonValue(R"({ "Polish": { "singular": "prolog" } })")),
         "kinds.prologue.words: 'Polish' is not a language code"},
        {"words of a language that are not forms",
         set("kinds.prologue.words", jsonValue(R"({ "pl": "prolog" })")),
         "kinds.prologue.words.pl: must be forms of the name"},
        {"an unknown gender",
         set("kinds.prologue.words", jsonValue(R"({ "pl": { "gender": "female" } })")),
         "kinds.prologue.words.pl.gender: must be \"masculine\", \"feminine\", \"neuter\" or "
         "\"plural\""},
        {"an unknown form of the name",
         set("kinds.prologue.words", jsonValue(R"({ "pl": { "vocative": "prologu" } })")),
         "kinds.prologue.words.pl: unknown form 'vocative'"},
        {"an empty form of the name",
         set("kinds.prologue.words", jsonValue(R"({ "pl": { "genitive": " " } })")),
         "kinds.prologue.words.pl.genitive: must be a text that is not empty"},
        {"a form of the name with a brace",
         set("kinds.prologue.words", jsonValue(R"({ "pl": { "genitive": "{prologu}" } })")),
         "kinds.prologue.words.pl.genitive: must not have {, } or %"},
        {"a kind without places", set("kinds.prologue.places", list({})),
         "kinds.prologue.places: must list where the kind can be"},
        {"an unknown place", set("kinds.prologue.places", list({"main", "prelude"})),
         "kinds.prologue.places: 'prelude' is neither a place"},
        {"a kind inside a text kind", set("kinds.prologue.places", list({"main", "chapter"})),
         "kinds.prologue.places: 'chapter' is not a group kind"},
        {"a group in the front part",
         set("kinds.volume",
             jsonValue(R"({ "form": "group", "places": ["front"], "name": { "en": "Volume" },
                       "plural": { "en": "Volumes" } })")),
         "kinds.volume.places: a group can only be in the main part"},
        {"a limit of 0", set("kinds.prologue.limit", 0),
         "kinds.prologue.limit: must be a whole number of at least 1"},
        {"a limit that is not whole", set("kinds.prologue.limit", 1.5),
         "kinds.prologue.limit: must be a whole number of at least 1"},
        {"a number in one language only",
         set("kinds.prologue.title", jsonValue(R"({ "en": "Prologue %n", "pl": "Prolog" })")),
         "kinds.prologue.title: \"%n\" must be in the title in every language or in none"},
        {"numbering without a number", set("kinds.prologue.numbering", "roman"),
         "kinds.prologue.numbering: needs \"%n\" in the title"},
        {"a template that is not in the package",
         set("kinds.prologue.template", "templates/prologue.kchapter"),
         "kinds.prologue.template: file 'templates/prologue.kchapter' is not in the package"},
        {"a template outside the package",
         set("kinds.prologue.template", "../test.base/prologue.kchapter"),
         "kinds.prologue.template: must be a path inside the package folder"},
        {"a template that is not a chapter", set("kinds.prologue.template", "booktype.json"),
         "kinds.prologue.template: must be a .kchapter file"},
        {"a window kind without its window",
         set("kinds.map", jsonValue(R"({ "form": "window", "places": ["workshop"],
                                    "name": { "en": "Map" }, "plural": { "en": "Maps" } })")),
         "kinds.map.editor: a window kind needs the id of the window"},
        {"a template of a window kind",
         set("kinds.map", jsonValue(R"({ "form": "window", "editor": "map", "places": ["workshop"],
                                    "template": "map.kchapter",
                                    "name": { "en": "Map" }, "plural": { "en": "Maps" } })")),
         "kinds.map.template: only a text kind has a template"},
        {"an unknown position", set("kinds.prologue.position", "middle"),
         "kinds.prologue.position: must be \"start\" or \"end\""},
        {"a position outside the main part",
         set("kinds.motto", jsonValue(R"({ "form": "text", "places": ["front"], "position": "end",
                                      "name": { "en": "Motto" }, "plural": { "en": "Mottos" } })")),
         "kinds.motto.position: only a kind of the main part has a position"},
        {"an opening that is not true or false", set("kinds.prologue.first", "yes"),
         "kinds.prologue.first: must be true or false"},
        {"a retired kind that is not true or false", set("kinds.prologue.retired", "yes"),
         "kinds.prologue.retired: must be true or false"},
        {"an opening kind with a position",
         [](QJsonObject& type) {
             setAt(type, QStringLiteral("kinds.prologue.position"), QStringLiteral("start"));
             setAt(type, QStringLiteral("kinds.prologue.first"), true);
         },
         "kinds.prologue.first: a kind that opens its section has no position"},
        {"a window of a text kind", set("kinds.prologue.editor", "text"),
         "kinds.prologue.editor: only a window kind has an editor, and a text kind the editor "
         "of cards"},
        {"the editor of cards of a group kind",
         set("kinds.volume", jsonValue(R"({ "form": "group", "editor": "card", "places": ["main"],
                                             "name": { "en": "Volume" },
                                             "plural": { "en": "Volumes" } })")),
         "kinds.volume.editor: only a window kind has an editor"},
        {"fields of a kind that has no cards", set("kinds.prologue.fields", QJsonArray()),
         "kinds.prologue.fields: only a kind of cards (a text kind with the editor \"card\") "
         "has fields"},
        {"roles in the chapters of a kind that has no cards",
         set("kinds.prologue.chapterRoles", list({"appears"})),
         "kinds.prologue.chapterRoles: only a kind of cards (a text kind with the editor "
         "\"card\") has roles in the chapters"},
        {"a role in the chapters the program does not know",
         [cardKind](QJsonObject& type) {
             QJsonObject person = cardKind("[]").toObject();
             person.insert(QStringLiteral("chapterRoles"), QJsonArray{QStringLiteral("hero")});
             setAt(type, QStringLiteral("kinds.person"), person);
         },
         "kinds.person.chapterRoles: 'hero' is not a chapter role"},
        {"a role in the chapters listed twice",
         [cardKind](QJsonObject& type) {
             QJsonObject person = cardKind("[]").toObject();
             person.insert(QStringLiteral("chapterRoles"),
                           QJsonArray{QStringLiteral("pov"), QStringLiteral("pov")});
             setAt(type, QStringLiteral("kinds.person"), person);
         },
         "kinds.person.chapterRoles: 'pov' is listed twice"},
        {"no roles in the chapters",
         [cardKind](QJsonObject& type) {
             QJsonObject person = cardKind("[]").toObject();
             person.insert(QStringLiteral("chapterRoles"), QJsonArray());
             setAt(type, QStringLiteral("kinds.person"), person);
         },
         "kinds.person.chapterRoles: needs a role at least; without it, a card appears or is "
         "mentioned"},
        {"roles in the chapters that are not a list",
         [cardKind](QJsonObject& type) {
             QJsonObject person = cardKind("[]").toObject();
             person.insert(QStringLiteral("chapterRoles"), QStringLiteral("pov"));
             setAt(type, QStringLiteral("kinds.person"), person);
         },
         "kinds.person.chapterRoles: must be a list of chapter roles"},
        {"fields that are not a list", set("kinds.person", cardKind(R"("role")")),
         "kinds.person.fields: must be a list of fields"},
        {"a field without an id",
         set("kinds.person", cardKind(R"([{ "name": { "en": "Role" } }])")),
         "kinds.person.fields[0].id: must be an id"},
        {"a field without a name", set("kinds.person", cardKind(R"([{ "id": "role" }])")),
         "kinds.person.fields[0].name: is missing"},
        {"a misspelt key of a field",
         set("kinds.person", cardKind(R"([{ "id": "role", "name": { "en": "Role" },
                                            "shwo": ["card"] }])")),
         "kinds.person.fields[0]: unknown key 'shwo'"},
        {"an unknown type of a field",
         set("kinds.person", cardKind(R"([{ "id": "role", "type": "number",
                                            "name": { "en": "Role" } }])")),
         R"(kinds.person.fields[0].type: must be "text", "longText", "choice" or "card")"},
        {"an unknown place of a field",
         set("kinds.person", cardKind(R"([{ "id": "role", "name": { "en": "Role" },
                                            "show": ["card", "tooltip"] }])")),
         R"(kinds.person.fields[0].show: 'tooltip' is not "card", "properties" or "list")"},
        {"a field with a list without values",
         set("kinds.person", cardKind(R"([{ "id": "role", "type": "choice",
                                            "name": { "en": "Role" } }])")),
         "kinds.person.fields[0].choices: a field with a list needs the values to choose from"},
        {"a value of a list without a name",
         set("kinds.person", cardKind(R"([{ "id": "role", "type": "choice",
                                            "name": { "en": "Role" },
                                            "choices": [{ "id": "main" }] }])")),
         "kinds.person.fields[0].choices[0].name: is missing"},
        {"a value of a list twice",
         set("kinds.person",
             cardKind(R"([{ "id": "role", "type": "choice", "name": { "en": "Role" },
                            "choices": [{ "id": "main", "name": { "en": "main" } },
                                        { "id": "main", "name": { "en": "lead" } }] }])")),
         "kinds.person.fields[0].choices[1].id: 'main' is listed twice"},
        {"values to choose from of a field of text",
         set("kinds.person", cardKind(R"([{ "id": "age", "name": { "en": "Age" },
                                            "choices": [] }])")),
         "kinds.person.fields[0].choices: only a field of the type \"choice\" has values"},
        {"a field of a card without its kind",
         set("kinds.person", cardKind(R"([{ "id": "home", "type": "card",
                                            "name": { "en": "Home" } }])")),
         "kinds.person.fields[0].card: a field of the type \"card\" needs the id of the kind"},
        {"a kind of cards of a field of text",
         set("kinds.person", cardKind(R"([{ "id": "home", "card": "place",
                                            "name": { "en": "Home" } }])")),
         "kinds.person.fields[0].card: only a field of the type \"card\" names a kind of cards"},
        {"a field twice",
         set("kinds.person", cardKind(R"([{ "id": "age", "name": { "en": "Age" } },
                                          { "id": "age", "name": { "en": "Years" } }])")),
         "kinds.person.fields[1].id: 'age' is listed twice"},
        {"two subtitles",
         set("kinds.person",
             cardKind(R"([{ "id": "age", "name": { "en": "Age" }, "subtitle": true },
                          { "id": "job", "name": { "en": "Job" }, "subtitle": true }])")),
         "kinds.person.fields[1].subtitle: only one field of a kind is the subtitle"},
        {"a subtitle that is not true or false",
         set("kinds.person",
             cardKind(R"([{ "id": "age", "name": { "en": "Age" }, "subtitle": "yes" }])")),
         "kinds.person.fields[0].subtitle: must be true or false"},
        {"relations that are not a list", set("relations", "friend"),
         "relations: must be a list of relations"},
        {"a relation that is not an object", relationsOf(R"(["friend"])"),
         "relations[0]: must be an object"},
        {"a relation without an id",
         relationsOf(R"([{ "kind": "person", "other": "person", "name": { "en": "Friend" } }])"),
         "relations[0].id: must be an id"},
        {"a relation twice",
         relationsOf(R"([{ "id": "friend", "kind": "person", "other": "person",
                           "name": { "en": "Friend" } },
                         { "id": "friend", "kind": "person", "other": "person",
                           "name": { "en": "Pal" } }])"),
         "relations[1].id: 'friend' is listed twice"},
        {"a relation without a name",
         relationsOf(R"([{ "id": "friend", "kind": "person", "other": "person" }])"),
         "relations[0].name: is missing"},
        {"a misspelt key of a relation",
         relationsOf(R"([{ "id": "friend", "kind": "person", "other": "person",
                           "name": { "en": "Friend" }, "invrse": "friend" }])"),
         "relations[0]: unknown key 'invrse'"},
        {"a relation without the kind of its card",
         relationsOf(R"([{ "id": "friend", "other": "person", "name": { "en": "Friend" } }])"),
         "relations[0].kind: must be the id of a kind of cards"},
        {"a relation of a kind that is no kind of cards",
         relationsOf(R"([{ "id": "friend", "kind": "prologue", "other": "person",
                           "name": { "en": "Friend" } }])"),
         "relations[0]: 'prologue' is no kind of cards of the package"},
        {"an inverse the package does not have",
         relationsOf(R"([{ "id": "parent", "kind": "person", "other": "person",
                           "inverse": "child", "name": { "en": "Parent" } }])"),
         "relations[0].inverse: 'child' is no relation of the package"},
        {"an inverse that does not name the relation back",
         relationsOf(R"([{ "id": "parent", "kind": "person", "other": "person",
                           "inverse": "child", "name": { "en": "Parent" } },
                         { "id": "child", "kind": "person", "other": "person",
                           "name": { "en": "Child" } }])"),
         "relations[0].inverse: 'child' must be the relation between the same kinds the other "
         "way round, with 'parent' as its inverse"},
        {"an inverse between the same kinds the same way",
         relationsOf(R"([{ "id": "lives_in", "kind": "person", "other": "place",
                           "inverse": "resident", "name": { "en": "Home" } },
                         { "id": "resident", "kind": "person", "other": "place",
                           "inverse": "lives_in", "name": { "en": "Lives here" } }])"),
         "relations[0].inverse: 'resident' must be the relation between the same kinds the "
         "other way round, with 'lives_in' as its inverse"},
        {"names by gender that are not an object",
         relationsOf(R"([{ "id": "sibling", "kind": "person", "other": "person",
                           "name": { "en": "Sibling" }, "forms": "sister" }])"),
         "relations[0].forms: must be names by the gender of the other card"},
        {"a name for a gender that is not an id",
         relationsOf(R"([{ "id": "sibling", "kind": "person", "other": "person",
                           "name": { "en": "Sibling" },
                           "forms": { "Woman": { "en": "Sister" } } }])"),
         "relations[0].forms.Woman: must be the id of a value of the field \"gender\""},
        {"a name for a gender the other kind does not have",
         relationsOf(R"([{ "id": "sibling", "kind": "person", "other": "person",
                           "name": { "en": "Sibling" },
                           "forms": { "girl": { "en": "Sister" } } }])"),
         "relations[0].forms.girl: 'girl' is no value of the field \"gender\" of kind 'person'"},
        {"names by gender for a kind without a gender",
         relationsOf(R"([{ "id": "road", "kind": "place", "other": "place",
                           "name": { "en": "Road to" },
                           "forms": { "woman": { "en": "Road to" } } }])"),
         "relations[0].forms.woman: 'woman' is no value of the field \"gender\" of kind "
         "'place'"},
        {"a relation of a field of text",
         relationsOf(R"([{ "id": "friend", "kind": "person", "other": "person",
                           "name": { "en": "Friend" } }])",
                     R"([{ "id": "pal", "name": { "en": "Pal" }, "relation": "friend" }])"),
         "kinds.person.fields[0].relation: only a field of the type \"card\" makes a relation"},
        {"a relation of a field that is not an id",
         relationsOf("[]", R"([{ "id": "home", "type": "card", "card": "place",
                                 "name": { "en": "Home" }, "relation": 5 }])"),
         "kinds.person.fields[0].relation: must be the id of a relation of the package"},
        {"a relation of a field between other kinds",
         relationsOf(R"([{ "id": "friend", "kind": "person", "other": "person",
                           "name": { "en": "Friend" } }])",
                     R"([{ "id": "home", "type": "card", "card": "place",
                           "name": { "en": "Home" }, "relation": "friend" }])"),
         "kinds.person.fields[0].relation: 'friend' must be a relation of the package between "
         "the kinds 'person' and 'place'"},
        {"a relation of a field that the package does not have",
         relationsOf("[]", R"([{ "id": "home", "type": "card", "card": "place",
                                 "name": { "en": "Home" }, "relation": "lives_in" }])"),
         "kinds.person.fields[0].relation: 'lives_in' must be a relation of the package between "
         "the kinds 'person' and 'place'"},
        {"a text kind made by a tool", set("kinds.prologue.generated", true),
         "kinds.prologue.generated: only a window kind can be made by a tool"},
        {"settings of a text kind", set("kinds.prologue.settings", QJsonObject()),
         "kinds.prologue.settings: only a window kind has settings"},
        {"an unknown group of the Workshop",
         set("kinds.notebook",
             jsonValue(R"({ "form": "text", "places": ["workshop"], "workshopGroup": "archive",
                       "name": { "en": "Notebook" }, "plural": { "en": "Notebooks" } })")),
         "kinds.notebook.workshopGroup: must be \"libraries\" or \"resources\""},
        {"a group of the Workshop for a kind outside it",
         set("kinds.prologue.workshopGroup", "libraries"),
         "kinds.prologue.workshopGroup: only a kind of the Workshop goes to a group of the "
         "Workshop"},
        {"a parts layer that is not true or false", set("partsLayer", "yes"),
         "partsLayer: must be true or false"},
        {"a kind name that is not one", set("main", list({"prologue", "chapter", "test.base:"})),
         "main: 'test.base:' is not a kind id"},
        {"a kind of a package that is not there", set("back", list({"test.missing:appendix"})),
         "back: kind 'test.missing:appendix' is in package 'test.missing', which is not "
         "installed"},
        {"an unknown kind of another package", set("back", list({"test.base:appendix"})),
         "back: unknown kind 'test.base:appendix'"},
        {"one kind named in two ways",
         set("main", list({"prologue", "chapter", "test.base:chapter"})),
         "main: 'test.base:chapter' is a kind that is already in the list"},
        {"a main text kind of another package outside the main part",
         set("primary", "test.base:note"),
         "primary: 'test.base:note' is not in the list of the main part"},
        {"an unknown kind in a list", set("main", list({"prologue", "chapter", "epilogue"})),
         "main: unknown kind 'epilogue'"},
        {"a kind listed twice", set("main", list({"chapter", "chapter"})),
         "main: 'chapter' is listed twice"},
        {"a kind in a place it does not allow", set("front", list({"title_page", "chapter"})),
         "front: kind 'chapter' cannot be here"},
        {"a group nothing can be inside",
         [](QJsonObject& type) {
             setAt(type, QStringLiteral("kinds.volume"), jsonOf(R"({
                 "form": "group", "places": ["main"],
                 "name": { "en": "Volume" }, "plural": { "en": "Volumes" } })"));
             setAt(type, QStringLiteral("main"),
                   QJsonArray{QStringLiteral("chapter"), QStringLiteral("volume")});
         },
         "main: no kind of this package can be inside group 'volume'"},
        {"a type without its main text kind", set("primary", removed),
         "primary: a book type needs its main text kind"},
        {"a group as the main text kind", set("primary", "part"),
         "primary: 'part' is not a text kind"},
        {"a main text kind outside the main part", set("primary", "title_page"),
         "primary: 'title_page' is not in the list of the main part"},
        {"an unknown main text kind", set("primary", "poem"), "primary: unknown kind 'poem'"},
        {"an unknown kind at the start", set("start", list({"title_page", "poem"})),
         "start: unknown kind 'poem'"},
        {"a kind at the start that the type does not offer",
         set("start", list({"title_page", "mindmap"})),
         "start: kind 'mindmap' is in none of the lists"},
        {"a group at the start", set("start", list({"part"})), "start: 'part' is a group"},
        {"more at the start than the limit",
         set("start", list({"title_page", "title_page", "chapter"})),
         "start: more elements of kind 'title_page' than its limit of 1"},
        {"a missing package in uses", set("uses", list({"test.base", "test.missing"})),
         "uses: package 'test.missing' is not installed"},
        {"a package that uses itself", set("uses", list({"test.base", "test.type"})),
         "uses: a package cannot use itself"},
        {"a styles file that is not there", set("styles", "styles.json"),
         "styles: file 'styles.json' is not in the package"},
    };

    for (const Broken& broken : cases) {
        INFO(broken.what);
        PackageFolder folder;
        QJsonObject type = testType();
        broken.change(type);
        folder.writeTestPackages(type);

        BookTypeRegistry registry;
        registry.load({folder.path()});
        INFO(problemsOf(registry));
        CHECK(registry.package(QStringLiteral("test.type")) == nullptr);
        CHECK(registry.package(QStringLiteral("test.base")) != nullptr);
        CHECK(hasProblem(registry, QStringLiteral("test.type"), QString::fromUtf8(broken.problem)));
    }
}

TEST_CASE("Book type packages: relations between the cards of a type",
          "[core][booktypes][cards]") {
    PackageFolder folder;
    QJsonObject type = testType();
    setAt(type, QStringLiteral("kinds.person"), jsonOf(R"({
        "form": "text", "editor": "card", "places": ["workshop"],
        "name": { "en": "Person" }, "plural": { "en": "People" },
        "fields": [
          { "id": "gender", "type": "choice", "name": { "en": "Gender" },
            "choices": [ { "id": "woman", "name": { "en": "Woman" } },
                         { "id": "man", "name": { "en": "Man" } } ] },
          { "id": "home", "type": "card", "card": "place", "relation": "lives_in",
            "name": { "en": "Home" } } ] })"));
    setAt(type, QStringLiteral("kinds.place"), jsonOf(PLACE_KIND));
    type.insert(QStringLiteral("workshop"), QJsonArray{QStringLiteral("note"),
                                                       QStringLiteral("person"),
                                                       QStringLiteral("place")});
    type.insert(QStringLiteral("relations"), QJsonDocument::fromJson(R"([
        { "id": "sibling", "kind": "person", "other": "person", "group": { "en": "family" },
          "choice": { "en": "siblings" }, "name": { "en": "sibling", "pl": "rodzeństwo" },
          "forms": { "woman": { "en": "sister", "pl": "siostra" },
                     "man": { "en": "brother" } } },
        { "id": "lives_in", "kind": "person", "other": "place", "inverse": "resident",
          "name": { "en": "home" } },
        { "id": "resident", "kind": "test.type:place", "other": "person",
          "inverse": "lives_in", "name": { "en": "lives here" } } ])")
                                                 .array());
    folder.writeTestPackages(type);

    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    REQUIRE(registry.problems().isEmpty());
    const BookTypePackage* package = registry.package(QStringLiteral("test.type"));
    REQUIRE(package != nullptr);
    CHECK(package->relations.size() == 3);
    CHECK(package->relation(QStringLiteral("enemy")) == nullptr);

    // Without an inverse, the same both ways
    const CardRelation* sibling = package->relation(QStringLiteral("sibling"));
    REQUIRE(sibling != nullptr);
    CHECK(sibling->inverse == QStringLiteral("sibling"));
    CHECK(sibling->kind.toString() == QStringLiteral("person"));
    CHECK(sibling->otherKind.toString() == QStringLiteral("person"));
    CHECK(sibling->group.text(QStringLiteral("en")) == QStringLiteral("family"));
    CHECK(sibling->choiceText(QStringLiteral("en")) == QStringLiteral("siblings"));
    // Named by the gender of the other card, in English where the language has no name
    CHECK(sibling->nameFor(QStringLiteral("woman"), QStringLiteral("pl")) ==
          QStringLiteral("siostra"));
    CHECK(sibling->nameFor(QStringLiteral("man"), QStringLiteral("pl")) ==
          QStringLiteral("brother"));
    CHECK(sibling->nameFor(QString(), QStringLiteral("pl")) == QStringLiteral("rodzeństwo"));
    CHECK(sibling->nameFor(QStringLiteral("other"), QStringLiteral("en")) ==
          QStringLiteral("sibling"));

    // Without a text for the window Relation, offered by its name
    const CardRelation* livesIn = package->relation(QStringLiteral("lives_in"));
    REQUIRE(livesIn != nullptr);
    CHECK(livesIn->inverse == QStringLiteral("resident"));
    CHECK(livesIn->choiceText(QStringLiteral("en")) == QStringLiteral("home"));
    CHECK(livesIn->group.isEmpty());
    // A kind named with its package
    const CardRelation* resident = package->relation(QStringLiteral("resident"));
    REQUIRE(resident != nullptr);
    CHECK(resident->kind.toString() == QStringLiteral("test.type:place"));

    // The field names its card by the relation
    const ElementKind* person = package->ownKind(QStringLiteral("person"));
    REQUIRE(person != nullptr);
    REQUIRE(person->field(QStringLiteral("home")) != nullptr);
    CHECK(person->field(QStringLiteral("home"))->relation == QStringLiteral("lives_in"));
    CHECK(person->field(QStringLiteral("gender"))->relation.isEmpty());
}

TEST_CASE("Book type packages: styles with a problem", "[core][booktypes]") {
    struct Broken {
        const char* what;
        const char* styles;
        const char* problem;
    };
    const std::vector<Broken> cases = {
        {.what = "not JSON",
         .styles = R"({ "paragraph_styles": [ )",
         .problem = "styles.json: not valid JSON"},
        {.what = "a misspelt list",
         .styles = R"({ "paragraph_style": [] })",
         .problem = "styles.json: unknown key 'paragraph_style'"},
        {.what = "not an object",
         .styles = R"([ { "id": "title" } ])",
         .problem = "styles.json: must be a JSON object"},
        {.what = "a list that is not a list",
         .styles = R"({ "paragraph_styles": { "id": "title" } })",
         .problem = "paragraph_styles: must be a list of styles"},
        {.what = "a style that is not an object",
         .styles = R"({ "character_styles": [ "mark" ] })",
         .problem = "character_styles[0]: must be an object"},
        {.what = "properties that are not an object",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "properties": [ "bold" ] } ] })",
         .problem = "paragraph_styles.title.properties: must be an object of style properties"},
        {.what = "an empty font",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "properties": { "fontFamily": "" } } ] })",
         .problem = "paragraph_styles.title.properties.fontFamily: "
                    "must be a text that is not empty"},
        {.what = "an indent that is not a number",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "properties": { "firstLineIndent": "1cm" } } ] })",
         .problem = "paragraph_styles.title.properties.firstLineIndent: "
                    "must be a number of points"},
        {.what = "a line height of 0",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "properties": { "lineHeight": 0 } } ] })",
         .problem = "paragraph_styles.title.properties.lineHeight: "
                    "must be a number greater than 0"},
        {.what = "a flag that is not true or false",
         .styles = R"({ "character_styles": [ { "id": "mark", "name": { "en": "Mark" },
                                                "properties": { "bold": "yes" } } ] })",
         .problem = "character_styles.mark.properties.bold: must be true or false"},
        {.what = "a base style that is not an id",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "base_style": 5 } ] })",
         .problem = "paragraph_styles.title.base_style: must be the id of a paragraph style"},
        {.what = "an unknown property",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "properties": { "fontsize": 12 } } ] })",
         .problem = "paragraph_styles.title.properties: unknown property 'fontsize'"},
        {.what = "an unknown alignment",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "properties": { "alignment": "middle" } } ] })",
         .problem = "paragraph_styles.title.properties.alignment: must be \"left\""},
        {.what = "a font size of 0",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "properties": { "fontSize": 0 } } ] })",
         .problem = "paragraph_styles.title.properties.fontSize: must be a whole number of points"},
        {.what = "a negative margin",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "properties": { "leftMargin": -5 } } ] })",
         .problem = "paragraph_styles.title.properties.leftMargin: "
                    "must be a number of points, at least 0"},
        {.what = "a color that is not a color",
         .styles = R"({ "character_styles": [ { "id": "mark", "name": { "en": "Mark" },
                                                "properties": { "textColor": "red" } } ] })",
         .problem = "character_styles.mark.properties.textColor: must be a color"},
        {.what = "a paragraph property of a character style",
         .styles = R"({ "character_styles": [ { "id": "mark", "name": { "en": "Mark" },
                                                "properties": { "alignment": "left" } } ] })",
         .problem = "character_styles.mark.properties: unknown property 'alignment'"},
        {.what = "a base style of a character style",
         .styles = R"({ "character_styles": [ { "id": "mark", "name": { "en": "Mark" },
                                                "base_style": "emphasis" } ] })",
         .problem = "character_styles.mark: unknown key 'base_style'"},
        {.what = "a style without a name",
         .styles = R"({ "paragraph_styles": [ { "id": "title" } ] })",
         .problem = "paragraph_styles.title.name: is missing"},
        {.what = "a style without an id",
         .styles = R"({ "paragraph_styles": [ { "name": { "en": "Title" } } ] })",
         .problem = "paragraph_styles[0]: needs an id"},
        {.what = "a style defined twice",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" } },
                                              { "id": "title", "name": { "en": "Title 2" } } ] })",
         .problem = "paragraph_styles.title: is defined twice"},
        {.what = "an unknown base style",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "base_style": "nrmal" } ] })",
         .problem = "paragraph_styles.title.base_style: unknown paragraph style 'nrmal'"},
        {.what = "an unknown next style",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "next_style": "body" } ] })",
         .problem = "paragraph_styles.title.next_style: unknown paragraph style 'body'"},
        {.what = "a style that inherits from itself",
         .styles = R"({ "paragraph_styles": [ { "id": "title", "name": { "en": "Title" },
                                                "base_style": "title" } ] })",
         .problem = "paragraph_styles.title.base_style: a style cannot inherit from itself"},
        {.what = "inheritance in a circle through a used package",
         .styles = R"({ "paragraph_styles": [ { "id": "normal", "name": { "en": "Normal" },
                                                "base_style": "heading" } ] })",
         .problem = "paragraph_styles.normal.base_style: "
                    "inheritance goes round in a circle: normal > heading > normal"},
    };

    for (const Broken& broken : cases) {
        INFO(broken.what);
        PackageFolder folder;
        QJsonObject type = testType();
        type.insert(QStringLiteral("styles"), QStringLiteral("styles.json"));
        folder.writeTestPackages(type);
        folder.write(QStringLiteral("test.type"), QStringLiteral("styles.json"),
                     QByteArray(broken.styles));

        BookTypeRegistry registry;
        registry.load({folder.path()});
        INFO(problemsOf(registry));
        CHECK(registry.package(QStringLiteral("test.type")) == nullptr);
        CHECK(hasProblem(registry, QStringLiteral("test.type"), QString::fromUtf8(broken.problem)));
    }
}

TEST_CASE("Book type packages: a package with a problem takes down the packages that use it",
          "[core][booktypes]") {
    PackageFolder folder;
    folder.writeTestPackages();
    QJsonObject base = testBase();

    SECTION("A package that cannot be read") {
        base.insert(QStringLiteral("start"), QJsonArray{QStringLiteral("chapter")});
        folder.write(QStringLiteral("test.base"), QStringLiteral("booktype.json"), base);
        BookTypeRegistry registry;
        registry.load({folder.path()});
        INFO(problemsOf(registry));
        CHECK(registry.packages().isEmpty());
        CHECK(hasProblem(registry, QStringLiteral("test.base"),
                         QStringLiteral("start: only a book type has elements to start with")));
        CHECK(hasProblem(registry, QStringLiteral("test.type"),
                         QStringLiteral("uses: package 'test.base' is not installed or could not "
                                        "be loaded")));
    }

    SECTION("A package with a problem found with the packages it uses") {
        base.insert(QStringLiteral("primary"), QStringLiteral("part"));
        folder.write(QStringLiteral("test.base"), QStringLiteral("booktype.json"), base);
        BookTypeRegistry registry;
        registry.load({folder.path()});
        INFO(problemsOf(registry));
        CHECK(registry.packages().isEmpty());
        CHECK(hasProblem(registry, QStringLiteral("test.base"),
                         QStringLiteral("primary: 'part' is not a text kind")));
        CHECK(hasProblem(registry, QStringLiteral("test.type"),
                         QStringLiteral("uses: package 'test.base' has problems")));
    }
}

TEST_CASE("Book type packages: a package with a problem takes down the packages that take its "
          "kinds",
          "[core][booktypes]") {
    PackageFolder folder;
    QJsonObject type = testType();
    type.insert(QStringLiteral("back"), QJsonArray{QStringLiteral("test.other:appendix")});
    folder.writeTestPackages(type);
    QJsonObject other = otherType();
    other.insert(QStringLiteral("primary"), QStringLiteral("appendix"));
    folder.writeOtherType(other);
    // And the packages that use a package taken down
    folder.write(QStringLiteral("test.third"), QStringLiteral("booktype.json"), jsonOf(R"({
      "format": 1, "id": "test.third", "version": "1.0", "role": "type",
      "name": { "en": "Third type" }, "uses": ["test.type"],
      "main": ["chapter"], "primary": "chapter"
    })"));

    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    CHECK(registry.packages().size() == 1);
    CHECK(registry.package(QStringLiteral("test.base")) != nullptr);
    CHECK(hasProblem(registry, QStringLiteral("test.other"),
                     QStringLiteral("primary: 'appendix' is not in the list of the main part")));
    CHECK(hasProblem(registry, QStringLiteral("test.type"),
                     QStringLiteral("back: package 'test.other' has problems")));
    CHECK(hasProblem(registry, QStringLiteral("test.third"),
                     QStringLiteral("uses: package 'test.type' has problems")));
}

TEST_CASE("Book type packages: only a book type says whether a new book shows its parts",
          "[core][booktypes]") {
    PackageFolder folder;
    folder.writeTestPackages();
    QJsonObject base = testBase();
    base.insert(QStringLiteral("partsLayer"), false);
    folder.write(QStringLiteral("test.base"), QStringLiteral("booktype.json"), base);

    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    CHECK(registry.packages().isEmpty());
    CHECK(hasProblem(registry, QStringLiteral("test.base"),
                     QStringLiteral("partsLayer: only a book type says whether a new book shows "
                                    "its parts")));

    // A type without the field shows them
    PackageFolder valid;
    valid.writeTestPackages();
    registry.load({valid.path()});
    REQUIRE(registry.package(QStringLiteral("test.type")) != nullptr);
    CHECK(registry.package(QStringLiteral("test.type"))->partsLayer);
}

TEST_CASE("Book type packages: packages that use each other are not loaded",
          "[core][booktypes]") {
    PackageFolder folder;
    folder.writeTestPackages();
    QJsonObject base = testBase();
    base.insert(QStringLiteral("uses"), QJsonArray{QStringLiteral("test.type")});
    folder.write(QStringLiteral("test.base"), QStringLiteral("booktype.json"), base);

    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    CHECK(registry.packages().isEmpty());
    CHECK(hasProblem(registry, QStringLiteral("test.type"),
                     QStringLiteral("uses: package 'test.base' uses this package, directly or "
                                    "through others")));
    CHECK(hasProblem(registry, QStringLiteral("test.base"),
                     QStringLiteral("uses: package 'test.type' has problems")));
}

TEST_CASE("Book type packages: a kind of a used package inside a group the type replaced",
          "[core][booktypes]") {
    PackageFolder folder;
    QJsonObject type = testType();
    // "part" of the type is a text kind; the Base chapter can be inside a "part"
    setAt(type, QStringLiteral("kinds.part"), jsonOf(R"({
        "form": "text", "places": ["main"],
        "name": { "en": "Part" }, "plural": { "en": "Parts" } })"));
    folder.writeTestPackages(type);

    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    CHECK(registry.package(QStringLiteral("test.type")) == nullptr);
    CHECK(hasProblem(registry, QStringLiteral("test.type"),
                     QStringLiteral("main: kind 'chapter' can be inside 'part', which is not a "
                                    "group kind in this package")));
}

TEST_CASE("Book type packages: a manifest that is not JSON", "[core][booktypes]") {
    PackageFolder folder;
    folder.writeTestPackages();
    folder.write(QStringLiteral("test.type"), QStringLiteral("booktype.json"),
                 QByteArray("{ \"format\": 1, "));

    BookTypeRegistry registry;
    registry.load({folder.path()});
    INFO(problemsOf(registry));
    CHECK(registry.package(QStringLiteral("test.type")) == nullptr);
    CHECK(registry.package(QStringLiteral("test.base")) != nullptr);
    CHECK(hasProblem(registry, QStringLiteral("test.type"),
                     QStringLiteral("booktype.json: not valid JSON")));
}
