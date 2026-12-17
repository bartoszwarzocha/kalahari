// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_file_dialog_place.cpp
/// @brief New File: the place of the new element in its part of the book; of a new group the
/// book as it will be, with the elements that close the main section, which it can take inside
/// it; of an empty text file outside the book or with it

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/element_tree.h"
#include "kalahari/gui/dialogs/new_file_dialog.h"
#include "kalahari/gui/widgets/element_place_picker.h"

#include <QCheckBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QRadioButton>
#include <QSet>
#include <QStackedWidget>
#include <QString>
#include <QStringList>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace kalahari::gui::dialogs {

namespace {

constexpr int NOTICE_ICON_SIZE = 16;  ///< Of the icon of the note about a new group

/// @p elements without the elements @p ids, at any depth
QList<core::ProjectElement> without(QList<core::ProjectElement> elements, const QStringList& ids)
{
    const auto listed = [&ids](const core::ProjectElement& element) {
        return ids.contains(element.id);
    };
    // Each list loses its elements before the lists inside them are taken: then it does not
    // change any more, and the lists inside its elements stay where they are
    QList<QList<core::ProjectElement>*> lists{&elements};
    while (!lists.isEmpty()) {
        QList<core::ProjectElement>* list = lists.takeLast();
        list->removeIf(listed);
        for (core::ProjectElement& element : *list) {
            lists.append(&element.elements);
        }
    }
    return elements;
}

/// The titles of @p elements
QStringList titlesOf(const QList<core::ProjectElement>& elements)
{
    QStringList titles;
    for (const core::ProjectElement& element : elements) {
        titles << element.title;
    }
    return titles;
}

/// The ids of @p elements
QStringList idsOf(const QList<core::ProjectElement>& elements)
{
    QStringList ids;
    for (const core::ProjectElement& element : elements) {
        ids << element.id;
    }
    return ids;
}

} // anonymous namespace

core::ElementPlace NewFileDialog::place() const
{
    // An element of the Workshop goes to the place of its title
    const NewFileKind* entry = chosen();
    return entry != nullptr && !entry->placeNote.isEmpty() ? entry->place : m_picker->place();
}

QStringList NewFileDialog::takeInside() const
{
    const NewFileKind* entry = chosen();
    const bool group = entry != nullptr && entry->kind.kind->form == core::ElementForm::Group;
    return group && m_canTake && m_takeBox->isChecked() ? idsOf(m_closing) : QStringList();
}

bool NewFileDialog::outsideBook() const
{
    return emptyFileChosen() && !m_insideButton->isChecked();
}

bool NewFileDialog::emptyFileInBook() const
{
    return emptyFileChosen() && m_insideButton->isChecked();
}

QWidget* NewFileDialog::createPlaceGroup(QWidget* parent)
{
    //: The place of the new element in the book. In Polish: Miejsce
    auto* group = new QGroupBox(tr("Place"), parent);
    auto* layout = new QVBoxLayout(group);

    // The list of the part of the book with the element in its place, named by the group; an
    // empty text file has no place in it, and a note says where it goes instead. Both pages
    // keep their room, so a choice of a tile does not move the tiles or the title.
    // A new group (Add Element) can take inside it the elements that close the main section,
    // and the window notes what happens to them
    m_takeBox = new QCheckBox(group);
    m_takeBox->setChecked(true);
    m_takeBox->hide();
    layout->addWidget(m_takeBox);
    m_noticeBox = new QWidget(group);
    auto* noticeLayout = new QHBoxLayout(m_noticeBox);
    noticeLayout->setContentsMargins(0, 0, 0, 0);
    noticeLayout->setSpacing(FIELD_SPACING);
    m_noticeIcon = new QLabel(m_noticeBox);
    m_noticeIcon->setAlignment(Qt::AlignTop);
    noticeLayout->addWidget(m_noticeIcon);
    m_noticeText = new QLabel(m_noticeBox);
    m_noticeText->setTextFormat(Qt::PlainText);
    m_noticeText->setWordWrap(true);
    noticeLayout->addWidget(m_noticeText, 1);
    m_noticeBox->hide();
    layout->addWidget(m_noticeBox);

    m_placePages = new QStackedWidget(group);
    m_picker = new ElementPlacePicker(m_placePages);
    m_picker->setLabel(QString());
    // The list asks for the rows it keeps on a small screen and grows with the window, so
    // that in a low window the description of the kind keeps all its lines
    m_picker->setListRows(ElementPlacePicker::MINIMUM_LIST_ROWS);
    m_placePages->addWidget(m_picker);
    auto* notePage = new QWidget(m_placePages);
    auto* noteLayout = new QVBoxLayout(notePage);
    noteLayout->setContentsMargins(0, 0, 0, 0);

    // An empty text file goes outside the book, at first, or with it; the other tiles do not
    // have these buttons
    auto* emptyFilePlaces = new QHBoxLayout();
    emptyFilePlaces->setSpacing(CHOICE_SPACING);
    //: The place of an empty text file: not in the book, in a tab of its own. In Polish:
    //: &Poza książką
    m_outsideButton = new QRadioButton(tr("&Outside the book"), notePage);
    //: The place of an empty text file: in the book, among its files outside its text
    //: ("Other Files" in the Navigator). In Polish: &W książce
    m_insideButton = new QRadioButton(tr("&In the book"), notePage);
    m_outsideButton->setChecked(true);
    emptyFilePlaces->addWidget(m_outsideButton);
    emptyFilePlaces->addWidget(m_insideButton);
    emptyFilePlaces->addStretch(1);
    noteLayout->addLayout(emptyFilePlaces);

    m_placeNote = new QLabel(notePage);
    m_placeNote->setTextFormat(Qt::PlainText);
    m_placeNote->setWordWrap(true);
    noteLayout->addWidget(m_placeNote);
    noteLayout->addStretch(1);
    m_placePages->addWidget(notePage);
    // The page not shown counts as well: the place keeps the room of the list whichever page
    // is shown
    for (QWidget* page : {static_cast<QWidget*>(m_picker), notePage}) {
        QSizePolicy policy = page->sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        page->setSizePolicy(policy);
    }
    layout->addWidget(m_placePages);

    //: Under the list of a new group, which only shows the book with it. In Polish: Lista
    //: tylko pokazuje, jak będzie wyglądać książka.
    m_previewNote = new QLabel(tr("The list only shows how the book will look."), group);
    m_previewNote->setTextFormat(Qt::PlainText);
    m_previewNote->setWordWrap(true);
    m_previewNote->hide();
    layout->addWidget(m_previewNote);
    return group;
}

void NewFileDialog::showPlaces(const NewFileKind& entry)
{
    // The places of the kind in the part of the book of its tile
    QList<PickerSection> sections;
    for (const PickerSection& section : std::as_const(m_book.sections)) {
        if (section.place == entry.section) {
            sections.append(section);
        }
    }
    m_picker->setBook(sections, *m_registry);
    m_picker->setElement(entry.kind, title());
    m_picker->setPlace(entry.place);
}

void NewFileDialog::showGroup(const NewFileKind& entry)
{
    const QList<PickerSection>& sections = m_book.sections;
    const auto section = std::ranges::find(sections, entry.section, &PickerSection::place);
    if (section == sections.cend()) {
        return;
    }
    const QList<core::ProjectElement>& elements = section->elements;
    findClosing(entry, elements);
    const QStringList titles = titlesOf(m_closing);
    m_takeBox->setText(
        titles.size() == 1
            //: In Polish: Przenieś element „%1” na koniec
            //: {kind:m=nowego|f=nowej|n=nowego|p=nowych} {kind:genitive}
            ? named(tr("Move \"%1\" to the end of the new {kind}")).arg(titles.value(0))
            //: %1: the titles in quotes. In Polish: Przenieś %1 na koniec
            //: {kind:m=nowego|f=nowej|n=nowego|p=nowych} {kind:genitive}
            : named(tr("Move %1 to the end of the new {kind}"))
                  .arg(ElementPlacePicker::quoted(titles)));
    m_takeBox->setVisible(m_canTake);
    const bool taken = m_canTake && m_takeBox->isChecked();
    showClosingNotice(taken, section->words.inPart);

    // The part of the book as it will be: the group has no place to choose
    m_picker->setPreview(true);
    //: The list of a part of the book with a new group, e.g. a part. In Polish: Po dodaniu
    //: {kind:genitive}
    m_picker->setLabel(named(tr("After adding the {kind}")));
    const PickerSection preview{.place = section->place,
                                .name = section->name,
                                .words = section->words,
                                .elements = taken ? without(elements, idsOf(m_closing)) : elements};
    m_picker->setBook({preview}, *m_registry);
    m_picker->setElement(entry.kind, title(), taken ? m_closing : QList<core::ProjectElement>());
    m_picker->setPlace(entry.place);
    m_previewNote->setVisible(!m_picker->places().isEmpty());
}

void NewFileDialog::clearGroup()
{
    m_takeBox->hide();
    showNotice(QString(), QString());
    m_previewNote->hide();
    m_picker->setPreview(false);
    m_picker->setLabel(QString());
}

void NewFileDialog::findClosing(const NewFileKind& entry,
                                const QList<core::ProjectElement>& elements)
{
    m_closing.clear();
    m_canTake = false;
    if (!entry.place.groupId.isEmpty()) {
        return;
    }
    // The elements inside the groups before the place of the new group, at any depth
    QSet<QString> inGroups;
    for (const core::ProjectElement& group :
         elements.first(qMin(entry.place.index, elements.size()))) {
        for (const core::ProjectElement* inside : core::allElementsIn(group.elements)) {
            inGroups.insert(inside->id);
        }
    }
    for (const core::ProjectElement* element :
         core::BookProject::closingElementsOf(*m_registry, elements)) {
        if (inGroups.contains(element->id)) {
            m_closing.append(*element);
        }
    }
    m_canTake = !m_closing.isEmpty() &&
                std::ranges::all_of(m_closing, [this, &entry](const core::ProjectElement& element) {
                    const core::KindRef inside = core::BookProject::kindOf(*m_registry, element);
                    return inside && inside.kind->allowsInside(entry.kind.kind->id);
                });
}

void NewFileDialog::showClosingNotice(bool taken, const QString& inPart)
{
    const QStringList titles = titlesOf(m_closing);
    const QString quoted = ElementPlacePicker::quoted(titles);
    const bool one = titles.size() == 1;
    if (m_closing.isEmpty()) {
        showNotice(QString(), QString());
    } else if (taken) {
        showNotice(QStringLiteral("help.about"),
                   one
                       //: In Polish: Element „%1” jest teraz ostatni %2. Na końcu
                       //: {kind:m=nowego|f=nowej|n=nowego|p=nowych} {kind:genitive} nadal
                       //: będzie ostatni.
                       ? named(tr("\"%1\" is now the last element %2. At the end of the new "
                                  "{kind} it stays the last one."))
                             .arg(titles.first(), inPart)
                       //: In Polish: Elementy %1 są teraz ostatnie %2. Na końcu
                       //: {kind:m=nowego|f=nowej|n=nowego|p=nowych} {kind:genitive} nadal
                       //: będą ostatnie.
                       : named(tr("%1 are now the last elements %2. At the end of the new {kind} "
                                  "they stay the last ones."))
                             .arg(quoted, inPart));
    } else {
        showNotice(QStringLiteral("common.warning"),
                   one
                       //: {main:plural}: the main texts of the book, "chapters", "stories". In
                       //: Polish: Element „%1” zostanie na swoim miejscu, a {main:plural}
                       //: dodane do {kind:m=nowego|f=nowej|n=nowego|p=nowych} {kind:genitive}
                       //: znajdą się za nim.
                       ? named(tr("\"%1\" stays where it is, and the {main:plural} added to the "
                                  "new {kind} go after it."))
                             .arg(titles.first())
                       //: In Polish: Elementy %1 zostaną na swoim miejscu, a {main:plural}
                       //: dodane do {kind:m=nowego|f=nowej|n=nowego|p=nowych} {kind:genitive}
                       //: znajdą się za nimi.
                       : named(tr("%1 stay where they are, and the {main:plural} added to the "
                                  "new {kind} go after them."))
                             .arg(quoted));
    }
}

void NewFileDialog::showNotice(const QString& iconId, const QString& text)
{
    m_noticeText->setText(text);
    m_noticeIcon->setPixmap(iconId.isEmpty()
                                ? QPixmap()
                                : core::ArtProvider::getInstance().getIcon(iconId).pixmap(
                                      NOTICE_ICON_SIZE, NOTICE_ICON_SIZE));
    m_noticeBox->setVisible(!text.isEmpty());
}

} // namespace kalahari::gui::dialogs
