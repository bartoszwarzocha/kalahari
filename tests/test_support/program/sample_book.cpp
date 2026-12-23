// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file sample_book.cpp
/// @brief The sample book of the tests of the whole program

#include "kalahari_tests/program/sample_book.h"

#include "kalahari_tests/test_support/export_samples.h"

#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_field_set.h>
#include <kalahari/core/clipping.h>
#include <kalahari/core/localized_text.h>
#include <kalahari/core/material_kinds.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/core/source_description.h>
#include <kalahari/gui/kind_names.h>
#include <kalahari/gui/own_fields.h>

#include <catch2/catch_test_macros.hpp>

#include <QBuffer>
#include <QDir>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QRect>
#include <QRegularExpression>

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

/// A text of dialogues and references to the cards of the Workshop in two scenes, ending
/// with paragraph @p last
QString dialogueKml(const QString& last) {
    return QStringLiteral(
               "<kml><h1>The Well</h1>"
               "<p style=\"dialogue\">– Is it far? – asked Leila.</p>"
               "<p style=\"dialogue\">– Two days, if the wind holds.</p>"
               "<p>They walked on to the old well. The brass compass pointed north all the "
               "same.</p><scene-break/><p>%1</p>%2</kml>")
        .arg(SampleBook::SECOND_SCENE, last);
}

/// A text of a few plain paragraphs: @p first, then the last two of the plain chapter
QString plainKml(QLatin1StringView first) {
    return QStringLiteral("<kml><p>%1</p><p>%2</p><p>%3</p></kml>")
        .arg(first, SampleBook::PLAIN_PARAGRAPHS[1], SampleBook::PLAIN_PARAGRAPHS[2]);
}

/// The status of a text that the writer has revised
constexpr const char* REVISION = "revision";

/// The words of the PDF document of the Workshop
constexpr QLatin1StringView DOCUMENT_TEXT("Salt was carried across the desert by camel.");

/// A PDF file of one page of A5 titled @p title, with @p text on it
QByteArray pdfOf(const QString& title, const QString& text) {
    QBuffer buffer;
    REQUIRE(buffer.open(QIODevice::WriteOnly));
    {
        QPdfWriter writer(&buffer);
        writer.setTitle(title);
        writer.setPageSize(QPageSize(QPageSize::A5));
        writer.setResolution(72);
        QPainter painter(&writer);
        painter.drawText(QRect(40, 40, 340, 100), Qt::TextWordWrap, text);
    }
    return buffer.data();
}

}  // namespace

QString SampleBook::richChapterTitle() {
    return QStringLiteral("Chapter One: The Storm");
}

QString SampleBook::plainChapterTitle() {
    return QStringLiteral("Chapter Three: Salt");
}

SampleBook::SampleBook(core::ProjectManager& book) : m_book(book) {
    REQUIRE(m_folder.isValid());
    QStringList problems;
    // In the language of the program, as the New Book window proposes it without a language
    // of new books in the settings (project.defaultLanguage, new_item_dialog.cpp:550)
    const bool created = m_book.createProject({.parentDir = m_folder.path(),
                                               .title = QString::fromLatin1(TITLE),
                                               .author = QString::fromLatin1(AUTHOR),
                                               .language = gui::programLanguage(),
                                               .createSubfolder = false,
                                               .typeId = QStringLiteral("kalahari.novel")},
                                              &problems);
    INFO(problems.join(QLatin1Char('\n')).toStdString());
    REQUIRE(created);
    // The picture of the texts (export_samples.h), in the book's folder of images, where the
    // editor finds the pictures of the texts
    const QString images = m_book.imagesBaseFolder();
    writeRedSquare(images);
    m_written << QString::fromLatin1(TITLE) << QString::fromLatin1(AUTHOR);

    const auto add = [this](const core::KindRef& kind, const QString& title, BookPlace place,
                            const QString& group, const core::NewElementContent& content) {
        const QString id = m_book.addElement(kind, title, place, group, -1, content);
        REQUIRE_FALSE(id.isEmpty());
        m_written << title;
        if (content.text) {
            m_texts << Text{.id = id, .title = title};
            noteText(*content.text);
        }
        return id;
    };
    add(baseKind("dedication"), QStringLiteral("Dedication"), BookPlace::Front, QString(),
        {.text = QStringLiteral("<kml><p>%1</p></kml>").arg(DEDICATION)});
    const QString part =
        add(m_book.partKind(), QString(PART_TITLE), BookPlace::Main, QString(), {});
    const core::KindRef chapter = m_book.chapterKindFor(BookPlace::Main, part);
    m_richChapter = add(chapter, richChapterTitle(), BookPlace::Main, part,
                        {.text = richKml(), .status = QString::fromLatin1(REVISION)});
    add(chapter, QStringLiteral("Chapter Two: The Well"), BookPlace::Main, part,
        {.text = dialogueKml(addNarrator())});
    add(m_book.chapterKindFor(BookPlace::Main), plainChapterTitle(),
        BookPlace::Main, QString(), {.text = plainKml(PLAIN_PARAGRAPHS[0])});
    add(baseKind("afterword"), QStringLiteral("Afterword"), BookPlace::Back, QString(),
        {.text = plainKml(AFTERWORD)});
    // A chapter taken out of the book: its file stays in the book's folder, outside the book
    const QString draft = add(chapter, QStringLiteral("An Old Draft"), BookPlace::Main, part,
                              {.text = plainKml(QLatin1StringView("It was a dark night."))});
    REQUIRE(m_book.removeElement(draft));
    m_texts.removeIf([&draft](const Text& text) { return text.id == draft; });

    addRole(add(baseKind("character"), QString(CHARACTER), BookPlace::Workshop, QString(), {}));
    add(baseKind("location"), QString(PLACE), BookPlace::Workshop, QString(), {});
    for (const auto& [kindId, title] :
         {std::pair{"item", "Brass Compass"},
          std::pair{core::MaterialKinds::WORK_NOTE, "Ideas"}, std::pair{"mindmap", "Threads"},
          std::pair{"timeline", "Events"}}) {
        add(baseKind(kindId), QString::fromLatin1(title), BookPlace::Workshop, QString(), {});
    }
    const QString clipping = QStringLiteral("A Saying");
    const QString saying = plainKml(QLatin1StringView("Salt keeps."));
    REQUIRE_FALSE(m_book.addClipping(clipping, saying, {}).isEmpty());
    noteText(saying);
    const QString picture = QStringLiteral("Red Square");
    REQUIRE_FALSE(m_book
                      .addMaterial(QDir(images).filePath(QStringLiteral("images/red.png")),
                                   baseKind(core::MaterialKinds::PICTURE), picture)
                      .isEmpty());
    m_written << clipping << picture;
    addSource();
    addDocument();
    REQUIRE(m_book.saveManifest());
    // Open again, as the writer opens a saved book: each part of a window that shows the book
    // shows it whole (the Navigator reads the book as it opens)
    m_file = m_book.getManifestPath();
    REQUIRE(m_book.closeProject(false));
    const bool opened = m_book.openProject(m_file, &problems);
    INFO(problems.join(QLatin1Char('\n')).toStdString());
    REQUIRE(opened);
}

void SampleBook::addSource() {
    core::SourcePerson author;
    author.name = QStringLiteral("Haddad, Amina");
    core::NewMaterial read;
    read.title = QStringLiteral("Salt Roads");
    read.source.type = QString::fromLatin1(core::SourceDescription::BOOK);
    read.source.people = {author};
    read.source.setValue(QString::fromLatin1(core::SourceDescription::TITLE), read.title);
    read.source.setValue(QString::fromLatin1(core::SourceDescription::YEAR),
                         QStringLiteral("1998"));
    read.source.setValue(QString::fromLatin1(core::SourceDescription::ISBN),
                         QStringLiteral("978-3-16-148410-0"));
    const QString source = m_book.addMaterial(read, baseKind(core::MaterialKinds::PUBLICATION));
    REQUIRE_FALSE(source.isEmpty());
    core::NewMaterial quote;
    quote.title = QStringLiteral("The Oldest Road");
    quote.description = QStringLiteral("Salt was the oldest road.");
    quote.quote.source = source;
    quote.quote.page = QStringLiteral("12");
    REQUIRE_FALSE(m_book.addMaterial(quote, baseKind(core::MaterialKinds::QUOTE)).isEmpty());
    m_written << read.title << quote.title << quote.description;
}

QString SampleBook::addNarrator() {
    gui::OwnField narrator;
    narrator.id = gui::own_fields::newId();
    narrator.name = QStringLiteral("Narrator");
    narrator.value = QStringLiteral("Ilias");
    REQUIRE(gui::own_fields::add(m_book, narrator));
    m_written << narrator.name << narrator.value;
    return QStringLiteral("<p>Told by <field type=\"custom\" id=\"%1\" name=\"%2\"/>.</p>")
        .arg(narrator.id, narrator.name);
}

void SampleBook::addRole(const QString& character) {
    const core::KindRef kind = baseKind("character");
    QList<core::BookCardField> fields = m_book.cardFieldSet(kind);
    core::BookCardField role;
    role.id = core::card_fields::newOwnId(fields, m_book.cardValueIds(kind));
    role.onCard = true;
    role.name = QStringLiteral("Role");
    role.type = core::CardFieldType::Choice;
    for (const QString& value : {QStringLiteral("Guide"), QStringLiteral("Traveller")}) {
        role.choices << core::CardFieldChoice{.id = core::card_fields::newChoiceId(role.choices),
                                              .name = core::LocalizedText::plain(value)};
        m_written << value;
    }
    fields << role;
    REQUIRE(m_book.setCardFields(kind, fields));
    REQUIRE(m_book.setCardValue(character, role.id, role.choices.constFirst().id));
    m_written << role.name;
}

void SampleBook::addDocument() {
    core::NewMaterial notes;
    notes.title = DOCUMENT_TITLE;
    notes.data = pdfOf(notes.title, DOCUMENT_TEXT);
    notes.fileName = QStringLiteral("salt-trade.pdf");
    REQUIRE_FALSE(m_book.addMaterial(notes, baseKind(core::MaterialKinds::DOCUMENT)).isEmpty());
    m_written << notes.title << DOCUMENT_TEXT;
}

void SampleBook::noteText(const QString& kml) {
    static const QRegularExpression marks(QStringLiteral("<[^>]*>"));
    QString text = kml;
    text.remove(marks);
    if (!text.isEmpty()) {
        m_written << text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    }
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
