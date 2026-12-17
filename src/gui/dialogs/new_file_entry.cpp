// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_file_entry.cpp
/// @brief New File: a kind as the window describes it – where its elements can be, how many
/// the book can have, the file of a new one, the type of book, and why none can be made now

#include "kalahari/gui/dialogs/detail/new_file_entry.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/spread.h"
#include "kalahari/core/window_editor_provider.h"
#include "kalahari/gui/dialogs/new_file_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/section_words.h"

#include <QFileInfo>
#include <QHash>
#include <QLatin1Char>
#include <QLatin1String>
#include <QList>
#include <QString>
#include <QStringList>

#include <memory>

namespace kalahari::gui::dialogs::new_file {

namespace {

/// The words of the kinds of a description: the described one ({kind})
using Nouns = QHash<QString, core::KindWords>;

/// Where the elements of @p kind of part @p section of the book are added: in the parts of the
/// book and in the groups of @p groups, or in the group of the kind in the Workshop
QString whereOf(const core::ProjectBook* projectBook, const core::KindRef& kind,
                core::BookPlace section, const QList<core::KindRef>& groups)
{
    if (section == core::BookPlace::Workshop) {
        //: Where the elements of a kind of the Workshop are: in the group of the kind in the
        //: Navigator; %1: its name, e.g. Work Notes. In Polish: w Warsztacie, w grupie „%1”
        return NewFileDialog::tr("in the Workshop, in the group \"%1\"")
            .arg(kind.kind->plural.text(programLanguage()));
    }
    QStringList places;
    for (const core::BookPlace place : core::BOOK_SECTIONS) {
        if (kind.offeredIn(place)) {
            places << SectionWords::forPart(projectBook, place).inPart;
        }
    }
    for (const core::KindRef& group : groups) {
        if (kind.kind->allowsInside(group.kind->id)) {
            //: Where the elements of a kind can be: in the groups of a kind, e.g. in parts.
            //: In Polish: w {group:locativePlural}
            places << core::fillWords(NewFileDialog::tr("in {group:plural}"),
                                      {{QStringLiteral("group"), wordsOf(group)}});
        }
    }
    if (places.size() < 2) {
        return places.value(0);
    }
    const QString last = places.takeLast();
        //: The places of a kind in a sentence: %1 is the places but the last one, joined
        //: with commas; %2 is the last one. In Polish: %1 i %2
    return NewFileDialog::tr("%1 and %2").arg(places.join(QStringLiteral(", ")), last);
}

/// How many elements of @p kind the book can have
QString countOf(const core::KindRef& kind, const Nouns& nouns)
{
    if (kind.kind->limit <= 0) {
        //: How many elements of a kind the book can have. In Polish: dowolnie wiele
        return NewFileDialog::tr("any number");
    }
    if (kind.kind->limit == 1) {
        //: How many elements of a kind the book can have, e.g. one title page. In Polish:
        //: {kind:m=jeden|f=jedna|n=jedno|p=jedne} w książce
        return core::fillWords(NewFileDialog::tr("one {kind} in the book"), nouns);
    }
    //: How many elements of a kind the book can have; %1: the number. In Polish:
    //: najwyżej %1 w książce
    return NewFileDialog::tr("at most %1 in the book").arg(kind.kind->limit);
}

/// Why no element of @p kind of part @p section of the book can be made now, the tooltip of
/// its greyed tile; empty: one can. @p offered: the book can have more elements of the kind
/// there.
QString unavailableOf(const core::KindRef& kind, core::BookPlace section, bool offered,
                      const Nouns& nouns)
{
    // The program makes the elements of a window kind of the Workshop that it has a window
    // for (a material); in the book only a spread (its card), not yet a table of contents
    const bool hasEditor = section == core::BookPlace::Workshop ? core::ProjectManager::canAdd(kind)
                                    : kind.kind->form != core::ElementForm::Window ||
                                          kind.kind->editor ==
                                              QLatin1String(core::SpreadData::EDITOR);
    if (!hasEditor) {
        //: The tooltip of a greyed kind that opens in a window of its own, e.g. a table of
        //: contents. In Polish: Program nie ma jeszcze edytora {kind:genitive}.
        return core::fillWords(
            NewFileDialog::tr("The program does not have an editor for the {kind} yet."), nouns);
    }
    if (offered) {
        return {};
    }
    return kind.kind->limit == 1
               //: The tooltip of a greyed kind of which a book can have one element, e.g. a
               //: title page. In Polish: Książka ma już {kind:accusative}.
               ? core::fillWords(NewFileDialog::tr("The book already has {kind:indefinite}."),
                                 nouns)
               //: The tooltip of a greyed kind; %1: how many elements of the kind a book can
               //: have. In Polish: Książka ma już tyle elementów tego rodzaju, ile może mieć:
               //: %1.
               : NewFileDialog::tr(
                     "The book already has as many elements of this kind as it can have: %1.")
                     .arg(kind.kind->limit);
}

/// The file a new element of @p kind of part @p section of the book gets in @p pm
QString fileOf(const core::ProjectManager& pm, const core::KindRef& kind,
               core::BookPlace section, const Nouns& nouns)
{
    if (kind.kind->form == core::ElementForm::Group ||
        kind.kind->editor == QLatin1String(core::SpreadData::EDITOR)) {
        //: The file of a new group, e.g. a part, or of a spread: it has none. In Polish: brak –
        //: {kind} nie ma własnego tekstu
        return core::fillWords(
            NewFileDialog::tr("none: {kind:indefinite} has no text of its own"), nouns);
    }
    if (kind.kind->isMaterial()) {
        //: The file of a new material: a copy of a file from the disk or of a picture from the
        //: web; %1: the folder of the Workshop. In Polish: kopia pliku z dysku albo obrazu z
        //: sieci w folderze „%1”; strona i materiał bez pliku nie mają pliku
        return NewFileDialog::tr("a copy in the folder \"%1\" of a file from the disk or of a "
                                 "picture from the web; a page and a material without a file "
                                 "have none")
            .arg(QString::fromLatin1(core::BookProject::WORKSHOP_FOLDER));
    }
    // A window kind of a module: the file of the module in the Workshop's folder
    const std::shared_ptr<core::IWindowEditorProvider> module =
        kind.kind->form == core::ElementForm::Window
            ? core::windowEditorProvider(kind.kind->editor)
            : nullptr;
    return inFolder(
        module ? pm.newMaterialFile(kind.kind->id + QLatin1Char('.') + module->fileSuffix())
               : pm.newChapterFile(kind, section));
}

} // anonymous namespace

QString inFolder(const QString& path)
{
    const QFileInfo file(path);
    //: The file of a new element: %1 is its name, %2 the folder of the book it is in. In
    //: Polish: %1 w folderze „%2”
    return NewFileDialog::tr("%1 in the folder \"%2\"").arg(file.fileName(), file.path());
}

NewFileKind entryOf(const core::ProjectManager& pm, const core::KindRef& kind,
                    core::BookPlace section, bool offered, const QList<core::KindRef>& groups)
{
    const core::BookProject* project = pm.project();
    const QString language = programLanguage();
    const Nouns nouns{{QStringLiteral("kind"), wordsOf(kind)}};

    NewFileKind entry;
    entry.kind = kind;
    entry.section = section;
    entry.where = whereOf(pm.book(), kind, section, groups);
    entry.count = countOf(kind, nouns);
    // The type of the book; in a user project, the type each kind comes from
    entry.type = project != nullptr && project->type
                     ? typeNameOf(core::ProjectManager::installedBookTypes(), *project)
                     : kind.package->name.text(language);
    entry.unavailable = unavailableOf(kind, section, offered, nouns);
    if (!entry.unavailable.isEmpty()) {
        return entry;
    }
    entry.title = pm.defaultTitle(kind);
    entry.file = fileOf(pm, kind, section, nouns);

    // The elements of the Workshop are in alphabetical order: no list of places
    if (section == core::BookPlace::Workshop) {
        const QString group = kind.kind->plural.text(language);
        //: Where a new element of the Workshop goes, in place of the list of places; %1: the
        //: group of its kind in the Navigator. In Polish: W Warsztacie elementy są ułożone
        //: alfabetycznie, więc {kind} trafi do grupy „%1” na miejsce wynikające z
        //: {kind:m=jego|f=jej|n=jego|p=ich} tytułu.
        const QString note = NewFileDialog::tr("In the Workshop the elements are in alphabetical "
                                               "order, so the {kind} goes to the group \"%1\" at "
                                               "the place of its title.");
        entry.placeNote = core::fillWords(note, nouns).arg(group);
    }
    return entry;
}

}  // namespace kalahari::gui::dialogs::new_file
