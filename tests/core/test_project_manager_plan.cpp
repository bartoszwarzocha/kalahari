// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_project_manager_plan.cpp
/// @brief ProjectManager: the texts in the plan of the book, and the elements put back where
///        they were, also when their files cannot be written

#include "kalahari_tests/test_support/window_parts.h"
#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/file_trash.h>
#include <kalahari/core/project_manager.h>

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>

#include <cstdio>
#include <optional>

namespace core = kalahari::core;
using core::BookPlace;
using core::ElementPlace;
using core::ProjectElement;

namespace {

/// A novel open in the ProjectManager of the tests with "The Storm" in its body, closed when
/// the test ends
class Novel {
public:
    Novel() {
        REQUIRE(m_dir.isValid());
        core::ProjectManager::loadBookTypes({QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
        REQUIRE(m_pm.createProject(m_dir.path(), QStringLiteral("Rain"), QStringLiteral("Author"),
                                   QStringLiteral("en"), false,
                                   QStringLiteral("kalahari.novel")));
        m_storm = m_pm.addElement(chapter(), QStringLiteral("The Storm"), BookPlace::Main);
        REQUIRE_FALSE(m_storm.isEmpty());
    }
    ~Novel() {
        try {
            core::setTrashForTests({}, {});
            m_pm.closeProject(false);
        } catch (...) {
            // A destructor may not throw: the later tests then find this book open
            (void)std::fputs("Novel: the book of the test is still open\n", stderr);
        }
    }
    Novel(const Novel&) = delete;
    Novel& operator=(const Novel&) = delete;
    Novel(Novel&&) = delete;
    Novel& operator=(Novel&&) = delete;

    [[nodiscard]] core::ProjectManager& pm() const { return m_pm; }

    /// Kind @p kindId of package @p packageId
    [[nodiscard]] core::KindRef kind(const char* packageId, const char* kindId) const {
        const core::KindRef found = m_pm.bookTypes().findKind(QString::fromLatin1(packageId),
                                                               QString::fromLatin1(kindId));
        REQUIRE(found);
        return found;
    }
    [[nodiscard]] core::KindRef chapter() const { return kind("kalahari.base", "chapter"); }

    /// The path of the folder of the texts of the book
    [[nodiscard]] QString textFolder() const {
        return QDir(m_pm.getProjectPath()).filePath(QString::fromLatin1(core::BookProject::BOOK_FOLDER));
    }

    /// The chapter files in the folder of the texts of the book
    [[nodiscard]] QStringList textFiles() const {
        return QDir(textFolder()).entryList({QStringLiteral("*.kchapter")}, QDir::Files);
    }

    /// The path of the chapter file of element @p id
    [[nodiscard]] QString fileOf(const QString& id) const {
        const ProjectElement* element = m_pm.findElement(id);
        REQUIRE(element != nullptr);
        REQUIRE_FALSE(element->file.isEmpty());
        return m_pm.filePathOf(*element);
    }

    /// The elements of the body of the book as its .klh file has them
    [[nodiscard]] qsizetype savedInBody() const {
        QStringList problems;
        const std::optional<core::BookProject> saved =
            core::BookProject::load(m_pm.getManifestPath(), problems);
        REQUIRE(saved.has_value());
        return saved->elementsIn(BookPlace::Main).size();
    }

    /// The elements of the body of the book
    [[nodiscard]] qsizetype inBody() const {
        return m_pm.project()->elementsIn(BookPlace::Main).size();
    }

    /// The id of "The Storm", the chapter in the body
    [[nodiscard]] const QString& storm() const { return m_storm; }

private:
    QTemporaryDir m_dir;
    core::ProjectManager& m_pm = kalahari::test::book();
    QString m_storm;
};

/// Something in the way of file or folder @p path until the object is gone, so the program
/// cannot write there: a folder in place of a file, a file in place of a folder; what was
/// there is put aside and back
class InTheWay {
public:
    explicit InTheWay(const QString& path)
        : m_path(path), m_aside(path + QStringLiteral(".aside")), m_folder(QFileInfo(path).isDir()) {
        REQUIRE(QDir().rename(m_path, m_aside));
        if (m_folder) {
            QFile blocker(m_path);
            REQUIRE(blocker.open(QIODevice::WriteOnly));
        } else {
            REQUIRE(QDir().mkdir(m_path));
        }
    }
    ~InTheWay() {
        const bool cleared = m_folder ? QFile::remove(m_path) : QDir().rmdir(m_path);
        if (!cleared || !QDir().rename(m_aside, m_path)) {
            (void)std::fputs("InTheWay: the file of the test is not back\n", stderr);
        }
    }
    InTheWay(const InTheWay&) = delete;
    InTheWay& operator=(const InTheWay&) = delete;
    InTheWay(InTheWay&&) = delete;
    InTheWay& operator=(InTheWay&&) = delete;

private:
    QString m_path;
    QString m_aside;
    bool m_folder;
};

/// A chapter's KML with one paragraph
QString kmlWith(const QString& text) {
    return QStringLiteral("<kml><p>%1</p></kml>").arg(text);
}

}  // namespace

TEST_CASE("Book plan: a text in the plan is added only where a text of the book can be",
          "[project_manager][plan]") {
    const Novel novel;
    core::ProjectManager& pm = novel.pm();
    const qsizetype body = novel.inBody();

    // In the body, without a file and a state, in the .klh file at once
    const QString oasis =
        pm.addPlannedText(novel.chapter(), QStringLiteral("The Oasis"), BookPlace::Main);
    REQUIRE_FALSE(oasis.isEmpty());
    CHECK(pm.isPlannedText(oasis));
    CHECK(pm.findElement(oasis)->file.isEmpty());
    CHECK(pm.findElement(oasis)->status.isEmpty());
    CHECK(novel.savedInBody() == body + 1);
    CHECK_FALSE(pm.isPlannedText(novel.storm()));
    CHECK_FALSE(pm.isPlannedText(QStringLiteral("no-such-element")));

    // In a part, at the place asked for
    const QString part =
        pm.addElement(novel.kind("kalahari.base", "part"), QStringLiteral("Part One"),
                      BookPlace::Main);
    REQUIRE_FALSE(part.isEmpty());
    const QString inPart = pm.addPlannedText(novel.chapter(), QStringLiteral("The Well"),
                                             BookPlace::Main, part, 0);
    REQUIRE_FALSE(inPart.isEmpty());
    CHECK(pm.project()->placeOf(inPart) ==
          ElementPlace{.place = BookPlace::Main, .groupId = part, .index = 0});

    // Not a part, a note of the Workshop, a place beyond the list, a part that is not there, a
    // chapter before the title page
    const qsizetype before = novel.inBody();
    const qsizetype front = pm.project()->elementsIn(BookPlace::Front).size();
    CHECK(pm.addPlannedText(novel.kind("kalahari.base", "part"), QStringLiteral("Part Two"),
                            BookPlace::Main)
              .isEmpty());
    CHECK(pm.addPlannedText(novel.kind("kalahari.base", "work_note"), QStringLiteral("Idea"),
                            BookPlace::Workshop)
              .isEmpty());
    CHECK(pm.addPlannedText(novel.chapter(), QStringLiteral("Far"), BookPlace::Main, QString(),
                            before + 1)
              .isEmpty());
    CHECK(pm.addPlannedText(novel.chapter(), QStringLiteral("Lost"), BookPlace::Main,
                            QStringLiteral("no-such-part"))
              .isEmpty());
    CHECK(pm.addPlannedText(novel.chapter(), QStringLiteral("Early"), BookPlace::Front,
                            QString(), 0)
              .isEmpty());
    CHECK(novel.inBody() == before);
    CHECK(pm.project()->elementsIn(BookPlace::Front).size() == front);
}

TEST_CASE("Book plan: a text in the plan is not added when the .klh file cannot be written",
          "[project_manager][plan]") {
    const Novel novel;
    core::ProjectManager& pm = novel.pm();
    const qsizetype body = novel.inBody();
    const InTheWay manifest(pm.getManifestPath());
    CHECK(pm.addPlannedText(novel.chapter(), QStringLiteral("Unsaved"), BookPlace::Main)
              .isEmpty());
    CHECK(novel.inBody() == body);
}

TEST_CASE("Book plan: a text in the plan gets its file and goes back to the plan",
          "[project_manager][plan]") {
    const Novel novel;
    core::ProjectManager& pm = novel.pm();
    const QString oasis =
        pm.addPlannedText(novel.chapter(), QStringLiteral("The Oasis"), BookPlace::Main);
    REQUIRE_FALSE(oasis.isEmpty());

    // Its file, with the text given and the state "draft"
    const QString path = pm.createTextFile(oasis, kmlWith(QStringLiteral("Dunes")));
    REQUIRE_FALSE(path.isEmpty());
    CHECK(QFile::exists(path));
    CHECK(path == novel.fileOf(oasis));
    CHECK_FALSE(pm.isPlannedText(oasis));
    CHECK(pm.findElement(oasis)->status == QStringLiteral("draft"));
    CHECK(pm.chapterText(oasis).contains(QStringLiteral("Dunes")));
    // A text with a file and an element that is not there get none
    CHECK(pm.createTextFile(oasis).isEmpty());
    CHECK(pm.createTextFile(QStringLiteral("no-such-element")).isEmpty());

    // Back to the plan for good: without its file and its state, with its title
    REQUIRE(pm.returnToPlan(oasis, false));
    CHECK_FALSE(QFile::exists(path));
    CHECK(pm.isPlannedText(oasis));
    CHECK(pm.findElement(oasis)->status.isEmpty());
    CHECK(pm.findElement(oasis)->title == QStringLiteral("The Oasis"));

    // A text in the plan already, a note of the Workshop and an element that is not there
    // cannot go back to the plan
    CHECK_FALSE(pm.returnToPlan(oasis));
    const QString note = pm.addElement(novel.kind("kalahari.base", "work_note"),
                                       QStringLiteral("Idea"), BookPlace::Workshop);
    REQUIRE_FALSE(note.isEmpty());
    CHECK_FALSE(pm.returnToPlan(note));
    CHECK_FALSE(pm.returnToPlan(QStringLiteral("no-such-element")));
}

TEST_CASE("Book plan: a text keeps its file when the Trash does not take it",
          "[project_manager][plan]") {
    const Novel novel;
    core::ProjectManager& pm = novel.pm();
    const QString storm = novel.fileOf(novel.storm());
    QStringList trashed;
    const auto keepsItsFile = [&pm, &novel, &storm]() {
        CHECK(QFile::exists(storm));
        CHECK_FALSE(pm.isPlannedText(novel.storm()));
        CHECK(novel.fileOf(novel.storm()) == storm);
        CHECK(pm.findElement(novel.storm())->status == QStringLiteral("draft"));
    };

    SECTION("a drive without a Trash: the file is not touched") {
        core::setTrashForTests([](const QString& /*path*/) { return false; },
                               [&trashed](const QString& path) {
                                   trashed << path;
                                   return QFile::remove(path);
                               });
        CHECK_FALSE(pm.returnToPlan(novel.storm()));
        CHECK(trashed.isEmpty());
        keepsItsFile();
    }

    SECTION("a Trash that refuses the file: the text has it again, in the .klh file too") {
        core::setTrashForTests([](const QString& /*path*/) { return true; },
                               [&trashed](const QString& path) {
                                   trashed << path;
                                   return false;
                               });
        CHECK_FALSE(pm.returnToPlan(novel.storm()));
        CHECK(trashed == QStringList{storm});
        keepsItsFile();
        QStringList problems;
        const std::optional<core::BookProject> saved =
            core::BookProject::load(pm.getManifestPath(), problems);
        REQUIRE(saved.has_value());
        const ProjectElement* element = saved->findElement(novel.storm());
        REQUIRE(element != nullptr);
        CHECK_FALSE(element->file.isEmpty());
    }

    SECTION("a Trash that takes it: the text is in the plan") {
        core::setTrashForTests([](const QString& /*path*/) { return true; },
                               [&trashed](const QString& path) {
                                   trashed << path;
                                   return QFile::remove(path);
                               });
        CHECK(pm.returnToPlan(novel.storm()));
        CHECK(trashed == QStringList{storm});
        CHECK(pm.isPlannedText(novel.storm()));
    }
}

TEST_CASE("Book plan: a text stays as it was when its files cannot be written",
          "[project_manager][plan]") {
    const Novel novel;
    core::ProjectManager& pm = novel.pm();
    const QString oasis =
        pm.addPlannedText(novel.chapter(), QStringLiteral("The Oasis"), BookPlace::Main);
    REQUIRE_FALSE(oasis.isEmpty());
    const QStringList files = novel.textFiles();

    SECTION("the folder of the texts cannot be made") {
        const InTheWay folder(novel.textFolder());
        CHECK(pm.createTextFile(oasis).isEmpty());
        CHECK(pm.isPlannedText(oasis));
    }

    SECTION("the .klh file cannot be written") {
        {
            const InTheWay manifest(pm.getManifestPath());
            CHECK(pm.createTextFile(oasis).isEmpty());
            CHECK(pm.isPlannedText(oasis));
            CHECK(novel.textFiles() == files);

            const QString storm = novel.fileOf(novel.storm());
            CHECK_FALSE(pm.returnToPlan(novel.storm(), false));
            CHECK(QFile::exists(storm));
            CHECK(novel.fileOf(novel.storm()) == storm);
        }
        // Written again, the book has what it had
        CHECK_FALSE(pm.createTextFile(oasis).isEmpty());
        CHECK(novel.textFiles().size() == files.size() + 1);
    }
}

TEST_CASE("ProjectManager puts back an element where it was, with its file",
          "[project_manager][plan]") {
    const Novel novel;
    core::ProjectManager& pm = novel.pm();
    const QString part = pm.addElement(novel.kind("kalahari.base", "part"),
                                       QStringLiteral("Part One"), BookPlace::Main);
    REQUIRE_FALSE(part.isEmpty());
    const QString well =
        pm.addElement(novel.chapter(), QStringLiteral("The Well"), BookPlace::Main, part);
    REQUIRE_FALSE(well.isEmpty());

    SECTION("a text of a part, back in its part; not twice") {
        const std::optional<ElementPlace> place = pm.project()->placeOf(well);
        REQUIRE(place.has_value());
        REQUIRE(place->groupId == part);
        const std::optional<ProjectElement> removed = pm.removeElement(well);
        REQUIRE(removed.has_value());
        CHECK(pm.findElement(well) == nullptr);
        CHECK(pm.insertElement(*removed, *place));
        CHECK(pm.project()->placeOf(well) == place);
        CHECK_FALSE(pm.insertElement(*removed, *place));
    }

    SECTION("a part whose text has an id of the book already is not put back") {
        const std::optional<ElementPlace> place = pm.project()->placeOf(part);
        REQUIRE(place.has_value());
        const std::optional<ProjectElement> removed = pm.removeElement(part);
        REQUIRE(removed.has_value());
        REQUIRE(removed->elements.size() == 1);
        ProjectElement copy = *removed;
        copy.id = QStringLiteral("other-part");
        copy.elements.first().id = novel.storm();
        CHECK_FALSE(pm.insertElement(copy, *place));
        CHECK(pm.findElement(copy.id) == nullptr);
        CHECK(pm.insertElement(*removed, *place));
        CHECK(pm.findElement(well) != nullptr);
    }

    SECTION("no place: beyond the list, in a text, in a part that is not there") {
        const std::optional<ProjectElement> removed = pm.removeElement(well);
        REQUIRE(removed.has_value());
        CHECK_FALSE(pm.insertElement(
            *removed, ElementPlace{.place = BookPlace::Main, .groupId = part, .index = 1}));
        CHECK_FALSE(pm.insertElement(
            *removed, ElementPlace{.place = BookPlace::Main, .groupId = novel.storm(), .index = 0}));
        CHECK_FALSE(pm.insertElement(*removed,
                                     ElementPlace{.place = BookPlace::Main,
                                                  .groupId = QStringLiteral("no-such-part"),
                                                  .index = 0}));
        ProjectElement nameless = *removed;
        nameless.id.clear();
        CHECK_FALSE(pm.insertElement(
            nameless, ElementPlace{.place = BookPlace::Main, .groupId = part, .index = 0}));
        CHECK(pm.findElement(well) == nullptr);
    }

    SECTION("a text whose file went gets it back with its text, not over a file there") {
        const QString path = novel.fileOf(well);
        const std::optional<ElementPlace> place = pm.project()->placeOf(well);
        REQUIRE(place.has_value());
        const std::optional<ProjectElement> removed = pm.removeElement(well);
        REQUIRE(removed.has_value());
        // Its file is there still
        CHECK_FALSE(pm.insertElement(*removed, *place, kmlWith(QStringLiteral("Back"))));
        REQUIRE(QFile::remove(path));
        {
            // The .klh file cannot be written: the file written is gone again
            const InTheWay manifest(pm.getManifestPath());
            CHECK_FALSE(pm.insertElement(*removed, *place, kmlWith(QStringLiteral("Back"))));
            CHECK_FALSE(QFile::exists(path));
            CHECK(pm.findElement(well) == nullptr);
        }
        {
            // The folder of the texts cannot be made
            const InTheWay folder(novel.textFolder());
            CHECK_FALSE(pm.insertElement(*removed, *place, kmlWith(QStringLiteral("Back"))));
            CHECK(pm.findElement(well) == nullptr);
        }
        CHECK(pm.insertElement(*removed, *place, kmlWith(QStringLiteral("Back"))));
        CHECK(QFile::exists(path));
        CHECK(pm.chapterText(well).contains(QStringLiteral("Back")));
    }
}
