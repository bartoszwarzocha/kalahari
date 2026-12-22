// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file sample_book.cpp
/// @brief The sample book of the tests of the whole program

#include "kalahari_tests/program/sample_book.h"

#include "kalahari_tests/test_support/export_samples.h"

#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/clipping.h>
#include <kalahari/core/material_kinds.h>
#include <kalahari/core/project_manager.h>

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <utility>

namespace kalahari::test {

namespace {

using core::BookPlace;

/// The title and the author of the book
constexpr const char* TITLE = "The Salt Road";
constexpr const char* AUTHOR = "Anna Nowak";

/// Kind @p kindId of the base package
core::KindRef baseKind(const char* kindId) {
    const core::KindRef kind = core::ProjectManager::installedBookTypes().findKind(
        QStringLiteral("kalahari.base"), QString::fromLatin1(kindId));
    REQUIRE(kind);
    return kind;
}

/// A text of dialogues and references to the cards of the Workshop
QString dialogueKml() {
    return QStringLiteral(
        "<kml><h1>The Well</h1>"
        "<p style=\"dialogue\">– Is it far? – asked Leila.</p>"
        "<p style=\"dialogue\">– Two days, if the wind holds.</p>"
        "<p>They walked on to the old well. The brass compass pointed north all the "
        "same.</p><scene-break/><p>Night came quickly.</p></kml>");
}

/// A text of a few plain paragraphs
QString plainKml(const QString& first) {
    return QStringLiteral("<kml><p>%1</p><p>The road went on to the salt flats, white and "
                          "still under the moon.</p><p>Nobody spoke.</p></kml>")
        .arg(first);
}

/// The status of a text that the writer has revised
constexpr const char* REVISION = "revision";

}  // namespace

QString SampleBook::richChapterTitle() {
    return QStringLiteral("Chapter One: The Storm");
}

SampleBook::SampleBook(core::ProjectManager& book) : m_book(book) {
    REQUIRE(m_folder.isValid());
    QStringList problems;
    const bool created = m_book.createProject({.parentDir = m_folder.path(),
                                               .title = QString::fromLatin1(TITLE),
                                               .author = QString::fromLatin1(AUTHOR),
                                               .language = QStringLiteral("en"),
                                               .createSubfolder = false,
                                               .typeId = QStringLiteral("kalahari.novel")},
                                              &problems);
    INFO(problems.join(QLatin1Char('\n')).toStdString());
    REQUIRE(created);
    // The picture of the texts (export_samples.h), in the book's folder of images
    writeRedSquare(m_folder.path());
    m_names << QString::fromLatin1(TITLE) << QString::fromLatin1(AUTHOR);

    const auto add = [this](const core::KindRef& kind, const QString& title, BookPlace place,
                            const QString& group, const core::NewElementContent& content) {
        const QString id = m_book.addElement(kind, title, place, group, -1, content);
        REQUIRE_FALSE(id.isEmpty());
        m_names << title;
        return id;
    };
    add(baseKind("dedication"), QStringLiteral("Dedication"), BookPlace::Front, QString(),
        {.text = QStringLiteral("<kml><p>For my sister.</p></kml>")});
    const QString part = add(m_book.partKind(), QStringLiteral("Part One: The Coast"),
                             BookPlace::Main, QString(), {});
    const core::KindRef chapter = m_book.chapterKindFor(BookPlace::Main, part);
    m_richChapter = add(chapter, richChapterTitle(), BookPlace::Main, part,
                        {.text = richKml(), .status = QString::fromLatin1(REVISION)});
    add(chapter, QStringLiteral("Chapter Two: The Well"), BookPlace::Main, part,
        {.text = dialogueKml()});
    add(m_book.chapterKindFor(BookPlace::Main), QStringLiteral("Chapter Three: Salt"),
        BookPlace::Main, QString(), {.text = plainKml(QStringLiteral("Morning came grey."))});
    add(baseKind("afterword"), QStringLiteral("Afterword"), BookPlace::Back, QString(),
        {.text = plainKml(QStringLiteral("This story began on a journey."))});
    // A chapter taken out of the book: its file stays in the book's folder, outside the book
    const QString draft = add(chapter, QStringLiteral("An Old Draft"), BookPlace::Main, part,
                              {.text = plainKml(QStringLiteral("It was a dark night."))});
    REQUIRE(m_book.removeElement(draft));

    for (const auto& [kindId, title] :
         {std::pair{"character", "Leila"}, std::pair{"location", "The Old Well"},
          std::pair{"item", "Brass Compass"}, std::pair{core::MaterialKinds::WORK_NOTE, "Ideas"},
          std::pair{"mindmap", "Threads"}, std::pair{"timeline", "Events"}}) {
        add(baseKind(kindId), QString::fromLatin1(title), BookPlace::Workshop, QString(), {});
    }
    const QString clipping = QStringLiteral("A Saying");
    REQUIRE_FALSE(m_book.addClipping(clipping, plainKml(QStringLiteral("Salt keeps.")), {})
                      .isEmpty());
    const QString picture = QStringLiteral("Red Square");
    REQUIRE_FALSE(m_book
                      .addMaterial(m_folder.filePath(QStringLiteral("images/red.png")),
                                   baseKind(core::MaterialKinds::PICTURE), picture)
                      .isEmpty());
    m_names << clipping << picture;
    REQUIRE(m_book.saveManifest());
    // Open again, as the writer opens a saved book: each part of a window that shows the book
    // shows it whole (the Navigator reads the book as it opens)
    const QString file = m_book.getManifestPath();
    REQUIRE(m_book.closeProject(false));
    const bool opened = m_book.openProject(file, &problems);
    INFO(problems.join(QLatin1Char('\n')).toStdString());
    REQUIRE(opened);
}

SampleBook::~SampleBook() {
    try {
        m_book.closeProject(false);
    } catch (...) {
        // A destructor may not throw: the later tests then find this book open
        static_cast<void>(std::fputs("SampleBook: the sample book is still open\n", stderr));
    }
}

}  // namespace kalahari::test
