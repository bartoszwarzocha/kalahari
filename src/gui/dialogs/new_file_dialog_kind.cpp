// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_file_dialog_kind.cpp
/// @brief New File: the chosen tile – its description at the left, the choices it has, the
/// title it starts with, the heading of Add Element, and whether the window can be accepted

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/gui/dialogs/new_file_dialog.h"
#include "kalahari/gui/dialogs/publishing_choice.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/widgets/element_place_picker.h"

#include <QComboBox>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace kalahari::gui::dialogs {

namespace {

constexpr int DESCRIPTION_WIDTH = 250;     ///< Of the description at the left, as in New Book
constexpr int DESCRIPTION_ICON_SIZE = 64;  ///< Of the icon above the description
constexpr int NAME_POINT_SIZE = 12;        ///< Of the name of the kind above its description
constexpr int DESCRIPTION_MARGIN = 11;     ///< Around and between its parts, as in New Book

/// The kind of @p entry; none without an entry
core::KindRef kindOf(const NewFileKind* entry)
{
    return entry != nullptr ? entry->kind : core::KindRef{};
}

} // anonymous namespace

core::KindRef NewFileDialog::kind() const
{
    // A description or a tagline for publishers is a material of the cover
    if (const NewFileKind* cover = coverEntry(); cover != nullptr && publishingGoesToCover()) {
        return cover->kind;
    }
    return kindOf(chosen());
}

QWidget* NewFileDialog::createDescriptionPanel(QWidget* parent)
{
    auto* panel = new QWidget(parent);
    panel->setFixedWidth(DESCRIPTION_WIDTH);
    auto* layout = new QVBoxLayout(panel);
    layout->setSpacing(DESCRIPTION_MARGIN);
    layout->setContentsMargins(DESCRIPTION_MARGIN, DESCRIPTION_MARGIN, DESCRIPTION_MARGIN,
                               DESCRIPTION_MARGIN);

    m_iconLabel = new QLabel(panel);
    m_iconLabel->setFixedSize(DESCRIPTION_ICON_SIZE, DESCRIPTION_ICON_SIZE);
    m_iconLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_iconLabel, 0, Qt::AlignHCenter);

    m_nameLabel = new QLabel(panel);
    QFont nameFont = m_nameLabel->font();
    nameFont.setPointSize(NAME_POINT_SIZE);
    nameFont.setBold(true);
    m_nameLabel->setFont(nameFont);
    m_nameLabel->setTextFormat(Qt::PlainText);
    m_nameLabel->setAlignment(Qt::AlignCenter);
    m_nameLabel->setWordWrap(true);
    layout->addWidget(m_nameLabel);

    auto* separator = new QFrame(panel);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Sunken);
    layout->addWidget(separator);

    // The words in grey, what they say about the kind beside them
    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(FIELD_SPACING);
    grid->setVerticalSpacing(ROW_SPACING);
    grid->setColumnStretch(1, 1);
    int rows = 0;
    QLabel* caption = nullptr;
    const auto addRow = [panel, grid, &rows, &caption](const QString& words) {
        const int row = rows++;
        caption = new QLabel(words, panel);
        caption->setForegroundRole(QPalette::PlaceholderText);
        grid->addWidget(caption, row, 0, Qt::AlignTop);
        auto* value = new QLabel(panel);
        value->setTextFormat(Qt::PlainText);
        value->setWordWrap(true);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        grid->addWidget(value, row, 1, Qt::AlignTop);
        return value;
    };
    //: Where the elements of the chosen kind can be. In Polish: Gdzie:
    m_whereLabel = addRow(tr("Where:"));
    //: How many elements of the chosen kind the book can have. In Polish: Ile:
    m_countLabel = addRow(tr("How many:"));
    //: The file a new element of the chosen kind gets. In Polish: Plik:
    m_fileLabel = addRow(tr("File:"));
    //: The type of book the chosen kind belongs to. In Polish: Typ:
    m_typeLabel = addRow(tr("Type:"));
    m_typeCaption = caption;
    layout->addLayout(grid);
    layout->addStretch(1);
    return panel;
}

void NewFileDialog::onKindChanged()
{
    const bool emptyFile = emptyFileChosen();
    const NewFileKind* entry = chosen();

    // An empty text file and an element of the Workshop have no place in the list of the
    // book: the note says where they go. Only an empty text file goes outside the book or
    // with it.
    const bool noted = emptyFile || (entry != nullptr && !entry->placeNote.isEmpty());
    m_placePages->setCurrentWidget(noted ? m_placeNote->parentWidget()
                                         : static_cast<QWidget*>(m_picker));
    m_outsideButton->setVisible(emptyFile);
    m_insideButton->setVisible(emptyFile);
    showChoicesOf(entry);
    updateHeading();
    if (emptyFile) {
        showEmptyFile();
        return;
    }
    describe(entry);
    if (entry == nullptr) {
        m_picker->setElement(core::KindRef{}, QString());
        updateCreateButton();
        return;
    }

    // A material starts with the source of its kind: a web page with its address, a quote with
    // neither a file nor an address, a picture or a document with its file; unless the program
    // gave the source or the writer chose one
    if (isMaterial(entry)) {
        resetSource();
    }

    // The title follows the kind, the source of a material or the part of a text for
    // publishers, until the writer changes it
    if (!m_titleChanged) {
        m_titleEdit->setText(startTitleOf(*entry));
    }
    if (isMaterial(entry)) {
        showSource();
    }
    if (noted) {
        m_placeNote->setText(placeNoteOf(*entry));
    } else if (entry->kind.kind->form == core::ElementForm::Group) {
        showGroup(*entry);
    } else {
        showPlaces(*entry);
    }
    updateCreateButton();
}

void NewFileDialog::showChoicesOf(const NewFileKind* entry)
{
    // A kind chosen by its name starts with the usual status (Draft)
    const bool status = hasStatus(entry) && !m_book.byName;
    m_statusLabel->setVisible(status);
    m_statusBox->setVisible(status);
    m_sourceGroup->setVisible(isMaterial(entry));
    m_coverGroup->setVisible(isCover(entry));
    m_publishing->setVisible(isPublishing(entry));
    if (entry == nullptr || entry->kind.kind->form != core::ElementForm::Group) {
        clearGroup();
    }
}

void NewFileDialog::describe(const NewFileKind* entry)
{
    m_typeCaption->show();
    m_typeLabel->show();

    updateKindIcon();
    if (entry == nullptr) {
        for (QLabel* label : {m_nameLabel, m_whereLabel, m_countLabel, m_fileLabel, m_typeLabel}) {
            label->clear();
        }
        return;
    }
    m_nameLabel->setText(entry->kind.kind->name.text(programLanguage()));
    m_whereLabel->setText(entry->where);
    m_countLabel->setText(entry->count);
    m_fileLabel->setText(entry->file);
    m_typeLabel->setText(entry->type);
}

void NewFileDialog::showEmptyFile()
{
    const bool inBook = m_insideButton->isChecked();
    updateKindIcon();
    m_nameLabel->setText(emptyFileName());
    m_insideButton->setEnabled(!m_book.bookFile.isEmpty());
    m_typeCaption->hide();
    m_typeLabel->hide();
    //: How many empty text files there can be. In Polish: dowolnie wiele
    m_countLabel->setText(tr("any number"));
    if (inBook) {
        //: Where an empty text file in the book goes: to the files of the book outside its
        //: text, "Other Files" in the Navigator. In Polish: w książce, w grupie „Inne pliki”,
        //: poza jej treścią
        m_whereLabel->setText(tr("in the book, in \"Other Files\", outside its text"));
        m_fileLabel->setText(m_book.bookFile);
        //: Where an empty text file in the book goes, in place of the list of places. In
        //: Polish: Plik trafi do folderu książki i do grupy „Inne pliki” w Nawigatorze. Nie
        //: należy do treści książki, więc gotowa książka go nie zawiera.
        m_placeNote->setText(tr("The file goes to the book's folder and to \"Other Files\" in "
                                "the Navigator. It is not part of the text of the book, so the "
                                "finished book does not have it."));
    } else {
        //: Where an empty text file outside the book goes. In Polish: poza książką, w nowej
        //: karcie
        m_whereLabel->setText(tr("outside the book, in a tab of its own"));
        //: The file of an empty text file outside the book: the writer chooses it when saving
        //: it for the first time. In Polish: wybierzesz go przy pierwszym zapisie
        m_fileLabel->setText(tr("chosen when it is saved for the first time"));
        //: Where an empty text file outside the book goes, in place of the list of places. In
        //: Polish: Plik otworzy się w nowej karcie, poza książką. Miejsce i format pliku
        //: wybierzesz przy pierwszym zapisie.
        m_placeNote->setText(tr("The file opens in a new tab, outside the book. You choose its "
                                "place and format when you save it for the first time."));
    }

    // The title of an empty text file, "Untitled 2", unless the writer changed it
    if (!m_titleChanged) {
        m_titleEdit->setText(m_book.untitled);
    }
    updateCreateButton();
}

void NewFileDialog::updateKindIcon()
{
    const bool emptyFile = emptyFileChosen();
    const NewFileKind* entry = chosen();
    if (!emptyFile && entry == nullptr) {
        m_iconLabel->clear();
        return;
    }
    const QIcon icon =
        core::ArtProvider::getInstance().getThemedIcon(iconIdOf(emptyFile ? nullptr : entry));
    m_iconLabel->setPixmap(icon.pixmap(QSize(DESCRIPTION_ICON_SIZE, DESCRIPTION_ICON_SIZE),
                                       devicePixelRatioF()));
}

QString NewFileDialog::startTitleOf(const NewFileKind& entry) const
{
    if (isMaterial(&entry)) {
        return sourceTitle();
    }
    if (isPublishing(&entry) && m_book.publishingTitle) {
        return m_book.publishingTitle(m_publishing->part());
    }
    return entry.title;
}

QString NewFileDialog::named(const QString& text) const
{
    return core::fillWords(text, {{QStringLiteral("kind"), wordsOf(kindOf(chosen()))},
                                  {QStringLiteral("main"), wordsOf(m_book.mainKind)}});
}

bool NewFileDialog::hasStatus(const NewFileKind* entry) const
{
    return m_book.adding && entry != nullptr && entry->kind.kind->form == core::ElementForm::Text &&
           entry->section != core::BookPlace::Workshop;
}

void NewFileDialog::updateHeading()
{
    if (!m_book.adding) {
        return;
    }
    const NewFileKind* entry = chosen();
    // A kind chosen by its name has a small window named after it: "Add Mind Map"
    const bool byName = m_book.byName && entry != nullptr;
    const bool workshop = workshopShown();
    QString description;
    if (isMaterial(entry)) {
        //: The heading of the Add Element window for a material. In Polish: Wybierz źródło
        //: {kind:genitive} i {kind:m=jego|f=jej|n=jego|p=ich} tytuł.
        description = named(tr("Choose the source of the {kind} and its title."));
    } else if (byName && isPublishing(entry)) {
        //: The heading of the small window of a text for publishers. In Polish: Wybierz
        //: część tekstu, jego szablon i tytuł.
        description = tr("Choose the part of the text, its template and its title.");
    } else if (byName) {
        //: The heading of the small window of an element of a kind chosen by its name, e.g.
        //: Add Mind Map. In Polish: Wpisz tytuł {kind:genitive}.
        description = named(tr("Type the title of the {kind}."));
    } else if (workshop) {
        //: The heading of the Add Element window in the Workshop. In Polish: Wybierz rodzaj
        //: nowego elementu Warsztatu i jego tytuł.
        description = tr("Choose the kind of the new element of the Workshop and its title.");
    } else if (entry != nullptr && !hasStatus(entry)) {
        //: The heading of the Add Element window for an element without a status, e.g. a
        //: part. In Polish: Wybierz rodzaj nowego elementu, jego tytuł i miejsce.
        description = tr("Choose the kind of the new element, its title and place.");
    } else {
        //: The heading of the Add Element window. In Polish: Wybierz rodzaj nowego elementu,
        //: jego tytuł, stan i miejsce.
        description = tr("Choose the kind of the new element, its title, status and place.");
    }
    if (byName) {
        //: The small window of an element of a kind chosen by its name, e.g. Add Mind Map...
        //: in the Navigator. In Polish: Dodaj {kind:accusative}
        setHeading(named(tr("Add {Kind}")), description);
        return;
    }
    //: The window of a new element at the place of the Navigator or of the editor it was
    //: opened on. In Polish: Dodaj element
    setHeading(tr("Add Element"), description);
}

void NewFileDialog::updateCreateButton()
{
    // An empty text file needs only its title, an element of the Workshop no place in the
    // list, and a material its file or its address, unless it has neither
    if (emptyFileChosen()) {
        acceptButton()->setEnabled(!title().isEmpty());
        return;
    }
    const NewFileKind* entry = chosen();
    acceptButton()->setEnabled(entry != nullptr && !title().isEmpty() &&
                               (!isMaterial(entry) || hasSource()) &&
                               (!entry->placeNote.isEmpty() || !m_picker->places().isEmpty()));
}

} // namespace kalahari::gui::dialogs
