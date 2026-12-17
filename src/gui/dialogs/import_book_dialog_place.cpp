// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file import_book_dialog_place.cpp
/// @brief The tab Place of ImportBookDialog: the open book, a new book or Other Files, the
/// kinds and the styles of the book the texts go to, and what a new book needs

#include "kalahari/core/art_provider.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/book_styles.h"
#include "kalahari/gui/dialogs/detail/import_book_dialog_internal.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/import_book_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/utils/program_folders.h"
#include "kalahari/gui/widgets/element_place_picker.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QStackedWidget>

#include <array>
#include <string>
#include <utility>

namespace kalahari::gui::dialogs {

using import_book::chooseData;
using import_book::KIND_COLUMN;
using import_book::newLabel;
using import_book::newTab;
using import_book::stretchRow;

namespace {

/// The most letters of the title of the book in the place of the import
constexpr int TITLE_LETTERS = 40;

/// The languages a new book can have, with their names in the program's language
QList<std::pair<QString, QString>> languages() {
    return {{QStringLiteral("en"), ImportBookDialog::tr("English")},
            {QStringLiteral("pl"), ImportBookDialog::tr("Polish")},
            {QStringLiteral("de"), ImportBookDialog::tr("German")},
            {QStringLiteral("fr"), ImportBookDialog::tr("French")},
            {QStringLiteral("es"), ImportBookDialog::tr("Spanish")},
            {QStringLiteral("it"), ImportBookDialog::tr("Italian")},
            {QStringLiteral("pt"), ImportBookDialog::tr("Portuguese")},
            {QStringLiteral("ru"), ImportBookDialog::tr("Russian")},
            {QStringLiteral("cs"), ImportBookDialog::tr("Czech")},
            {QStringLiteral("uk"), ImportBookDialog::tr("Ukrainian")}};
}

}  // namespace

void ImportBookDialog::buildPlaceTab() {
    // The place: the open book, a new book, or Other Files
    //: A tab of the window of the import: where the texts go. In Polish: &Miejsce
    QGridLayout* place = newTab(m_tabs, tr("&Place"));
    QWidget* placePage = place->parentWidget();
    // A long title in its first letters, so the window fits a small screen
    const QString title = fontMetrics().elidedText(m_book.title, Qt::ElideRight,
                                                   widthOfLetters(fontMetrics(), TITLE_LETTERS));
    //: %1: the title of the open book. In Polish: Do &książki „%1”
    m_bookButton = new QRadioButton(tr("To the &book \"%1\"").arg(literal(title)), placePage);
    if (title != m_book.title) {
        m_bookButton->setToolTip(m_book.title);
    }
    //: In Polish: Do &nowej książki
    m_newBookButton = new QRadioButton(tr("To a &new book"), placePage);
    //: In Polish: Do grupy „&Inne pliki”
    m_otherFilesButton = new QRadioButton(tr("To the group \"&Other Files\""), placePage);
    auto* targets = new QHBoxLayout();
    targets->setSpacing(fontMetrics().averageCharWidth() * 3);
    targets->addWidget(m_bookButton);
    targets->addWidget(m_newBookButton);
    targets->addWidget(m_otherFilesButton);
    targets->addStretch(1);
    place->addLayout(targets, 0, 0, 1, 2);
    m_noBookNote = newRemark(placePage,
                             //: In the place of the import without a book. In Polish: Żadna
                             //: książka nie jest otwarta: import tworzy nową książkę.
                             tr("No book is open: the import makes a new book."));
    place->addWidget(m_noBookNote, 1, 0, 1, 2);

    m_targetPages = new QStackedWidget(placePage);
    m_picker = new ElementPlacePicker(m_targetPages);
    m_picker->setLabel(QString());
    m_picker->setListRows(ElementPlacePicker::MINIMUM_LIST_ROWS);
    //: Under the list of the place. In Polish: Teksty pójdą tu jeden po drugim; te o rodzajach
    //: z własnym miejscem pójdą tam same: prolog na początek tekstu głównego, podziękowania do
    //: stron końcowych.
    m_picker->setNote(
        tr("The texts go here one after another; those of kinds with places of their own go "
           "there: a prologue to the start of the main text, acknowledgments to the back "
           "matter."));
    m_targetPages->addWidget(m_picker);
    buildNewBookPage();

    m_otherFilesNote = newRemark(
        m_targetPages,
        //: The place Other Files. In Polish: Każdy tekst z pliku stanie
        //: się osobnym plikiem w grupie „Inne pliki” w Nawigatorze: jest
        //: w książce, ale poza jej treścią, tak jak notatki albo tekst
        //: wklejony skądinąd. Tytuły części nie przechodzą.
        tr("Each text of the file becomes a file of its own in the group \"Other "
           "Files\" of the Navigator: in the book, but outside its text, as notes or "
           "a text pasted from elsewhere. The titles of the parts do not go."));
    m_otherFilesNote->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_targetPages->addWidget(m_otherFilesNote);
    place->addWidget(m_targetPages, 2, 0, 1, 2);
    stretchRow(place, 2);
}

void ImportBookDialog::buildNewBookPage() {
    m_newBookPage = new QWidget(m_targetPages);
    auto* newBook = new QGridLayout(m_newBookPage);
    newBook->setContentsMargins(0, 0, 0, 0);
    newBook->setColumnStretch(1, 1);
    newBook->setColumnStretch(3, 1);
    m_titleField = new QLineEdit(m_newBookPage);
    m_authorField = new QLineEdit(m_newBookPage);
    m_languageBox = new QComboBox(m_newBookPage);
    for (const auto& [code, name] : languages()) {
        m_languageBox->addItem(name, code);
    }
    m_typeBox = new QComboBox(m_newBookPage);
    for (const BookType& type : std::as_const(m_types)) {
        m_typeBox->addItem(type.name, type.id);
    }
    QPushButton* folderButton = nullptr;
    QWidget* folderField = newPathField(&m_folderField, &folderButton);
    folderField->setParent(m_newBookPage);
    folderButton->setToolTip(tr("Choose the folder in the system window"));
    //: In Polish: &Tytuł:
    newBook->addWidget(newLabel(tr("&Title:"), m_titleField, m_newBookPage), 0, 0);
    newBook->addWidget(m_titleField, 0, 1);
    //: In Polish: A&utor:
    newBook->addWidget(newLabel(tr("A&uthor:"), m_authorField, m_newBookPage), 0, 2);
    newBook->addWidget(m_authorField, 0, 3);
    //: In Polish: &Język:
    newBook->addWidget(newLabel(tr("&Language:"), m_languageBox, m_newBookPage), 1, 0);
    newBook->addWidget(m_languageBox, 1, 1);
    //: In Polish: T&yp książki:
    newBook->addWidget(newLabel(tr("Book t&ype:"), m_typeBox, m_newBookPage), 1, 2);
    newBook->addWidget(m_typeBox, 1, 3);
    //: In Polish: Folder:
    newBook->addWidget(newLabel(tr("Folder:"), m_folderField, m_newBookPage), 2, 0);
    newBook->addWidget(folderField, 2, 1, 1, 3);
    m_newBookNote.widget = newNote(m_newBookPage, &m_newBookNote.icon, &m_newBookNote.text);
    m_newBookNote.widget->hide();
    newBook->addWidget(m_newBookNote.widget, 3, 1, 1, 3);
    newBook->setRowStretch(4, 1);
    m_targetPages->addWidget(m_newBookPage);
    connect(folderButton, &QPushButton::clicked, this, &ImportBookDialog::browseFolder);
}

void ImportBookDialog::connectPlaceFields() {
    for (QRadioButton* button : {m_bookButton, m_newBookButton, m_otherFilesButton}) {
        connect(button, &QRadioButton::toggled, this, [this](bool on) {
            if (on && !m_filling) {
                dropFailure();
                showTarget();
            }
        });
    }
    connect(m_typeBox, &QComboBox::currentIndexChanged, this, [this]() {
        if (!m_filling && m_newBookButton->isChecked()) {
            showTarget();
        }
    });
    connect(m_titleField, &QLineEdit::textEdited, this, [this]() { m_newBookTyped = true; });
    connect(m_titleField, &QLineEdit::textChanged, this, &ImportBookDialog::updateFields);
    connect(m_languageBox, &QComboBox::currentIndexChanged, this, &ImportBookDialog::updateFields);
    connect(m_picker, &ElementPlacePicker::placeChanged, this, &ImportBookDialog::dropFailure);
}

void ImportBookDialog::showBook() {
    // The book: the open one, else a new one
    const bool canChangeBook = !m_book.title.isEmpty() && !m_book.readOnly;
    m_bookButton->setVisible(canChangeBook);
    m_otherFilesButton->setVisible(canChangeBook);
    m_newBookButton->setVisible(canChangeBook);
    m_noBookNote->setVisible(!canChangeBook);
    if (m_book.readOnly && !m_book.title.isEmpty()) {
        //: In the place of the import into a book open read-only. In Polish: Otwarta książka
        //: jest tylko do odczytu: import tworzy nową książkę.
        m_noBookNote->setText(tr("The open book is read-only: the import makes a new book."));
    }
    m_picker->setBook(m_book.sections, m_registry);
    m_authorField->setText(QString::fromStdString(
        core::SettingsManager::getInstance().get<std::string>("project.defaultAuthor")));
    chooseData(m_typeBox, QStringLiteral("kalahari.novel"));
    m_newBookFolder = ProgramFolders::startFolder(ProgramFolders::Operation::NewBook);
    showPath(m_folderField, m_newBookFolder);
    setTarget(canChangeBook ? rememberedTarget() : Target::NewBook);
}

std::array<std::pair<QRadioButton*, ImportBookDialog::Target>, 3>
ImportBookDialog::targetButtons() const {
    return {{{m_bookButton, Target::Book},
             {m_newBookButton, Target::NewBook},
             {m_otherFilesButton, Target::OtherFiles}}};
}

void ImportBookDialog::setTarget(Target target) {
    for (const auto& [button, its] : targetButtons()) {
        if (its == target) {
            button->setChecked(true);
        }
    }
}

void ImportBookDialog::showTarget() {
    const bool newBook = m_newBookButton->isChecked();
    const bool otherFiles = m_otherFilesButton->isChecked();
    QWidget* page = m_picker;
    if (newBook) {
        page = m_newBookPage;
    } else if (otherFiles) {
        page = m_otherFilesNote;
    }
    m_targetPages->setCurrentWidget(page);
    // The kinds and the styles of the book the texts go to; Other Files have no kinds
    if (newBook) {
        const QString typeId = m_typeBox->currentData().toString();
        m_kinds = importKindsOf(m_registry, typeId);
        m_styles = newBookParagraphStyles(typeId);
    } else {
        m_kinds = otherFiles ? ImportKinds() : m_book.kinds;
        m_styles = m_book.styles;
    }
    m_textList->setColumnHidden(KIND_COLUMN, otherFiles);
    m_kindBox->setVisible(!otherFiles);
    m_kindBox->clear();
    for (const ImportKind& kind : std::as_const(m_kinds.kinds)) {
        m_kindBox->addItem(core::ArtProvider::getInstance().getIcon(kind.iconId,
                                                                    core::IconContext::ComboBox),
                           kind.name, kind.kind.reference());
    }
    if (!newBook && !otherFiles && m_kinds.main) {
        m_picker->setElement(m_kinds.main, m_rows.empty() ? QString() : m_rows.front().title);
        m_picker->setPlace(m_book.place);
    }
    if (m_filling) {
        return;
    }
    // The texts get the kinds of this book; the plain text reads the names of its kinds
    if (format() == ImportFormat::PlainText) {
        readFiles();
    } else {
        splitFiles();
        showStyles();
    }
}

void ImportBookDialog::browseFolder() {
    QString start = ProgramFolders::existingFolderAt(m_newBookFolder);
    if (start.isEmpty()) {
        start = ProgramFolders::documentsFolder();
    }
    //: The title of the system window that chooses the folder of the new book. In Polish:
    //: Folder nowej książki
    const QString chosen = QFileDialog::getExistingDirectory(this, tr("Folder of the New Book"),
                                                             start,
                                                             QFileDialog::ShowDirsOnly |
                                                                 QFileDialog::DontResolveSymlinks);
    if (!chosen.isEmpty()) {
        setNewBookFolder(chosen);
    }
}

void ImportBookDialog::setNewBookFolder(const QString& folder) {
    m_newBookFolder = ProgramFolders::cleanPath(folder);
    showPath(m_folderField, m_newBookFolder);
    dropFailure();
    updateFields();
}

void ImportBookDialog::suggestNewBook(const ImportFile* first) {
    // A new book takes its title, author and language from the file, until the writer types
    if (m_newBookTyped) {
        return;
    }
    QString title = first != nullptr ? first->document->title : QString();
    if (title.isEmpty() && !m_files.empty()) {
        title = QFileInfo(m_files.front().path).completeBaseName();
    }
    m_titleField->setText(title);
    if (first != nullptr && !first->document->author.isEmpty()) {
        m_authorField->setText(first->document->author);
    }
    QString language = first != nullptr ? first->document->language.left(2).toLower() : QString();
    if (m_languageBox->findData(language) < 0) {
        language = QString::fromStdString(
            core::SettingsManager::getInstance().get<std::string>("project.defaultLanguage"));
    }
    if (m_languageBox->findData(language) < 0) {
        language = programLanguage();
    }
    chooseData(m_languageBox, language);
}

bool ImportBookDialog::checkPlace() {
    if (m_bookButton->isChecked()) {
        return !m_picker->places().isEmpty();
    }
    if (!m_newBookButton->isChecked()) {
        return true;  // Other Files
    }
    const QString bookFolder = core::ProjectManager::newProjectFolder(
        m_newBookFolder, m_titleField->text().trimmed(), true);
    const QString problem = newBookProblem(bookFolder);
    if (!problem.isEmpty()) {
        showNote(m_newBookNote, problem, QStringLiteral("common.warning"));
        return false;
    }
    //: %1: the folder of the new book. In Polish: Książka powstanie w folderze %1.
    showNote(m_newBookNote,
             tr("The book is made in the folder %1.").arg(QDir::toNativeSeparators(bookFolder)));
    return true;
}

QString ImportBookDialog::newBookProblem(const QString& bookFolder) const {
    if (m_titleField->text().trimmed().isEmpty()) {
        //: Under the folder of a new book without a title. In Polish: Wpisz tytuł książki.
        return tr("Type the title of the book.");
    }
    if (const QString problem = ProgramFolders::problemOf(m_newBookFolder); !problem.isEmpty()) {
        return problem;
    }
    if (bookFolder.isEmpty() || !core::ProjectManager::canHoldNewProject(bookFolder)) {
        //: %1: the folder of the new book. In Polish: Folder %1 już istnieje i nie jest
        //: pusty. Zmień tytuł albo wybierz inny folder.
        return tr("The folder %1 exists and is not empty. Change the title or choose another "
                  "folder.")
            .arg(QDir::toNativeSeparators(bookFolder));
    }
    return {};
}

}  // namespace kalahari::gui::dialogs
