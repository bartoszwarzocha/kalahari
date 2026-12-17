// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_file_dialog_source.cpp
/// @brief New File: the source of a new material – a file from the disk, typed, pasted, dropped
/// or chosen, a web address, or neither – and what the window tells of it

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/material_kinds.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/dialogs/new_file_dialog.h"
#include "kalahari/gui/material_downloader.h"
#include "kalahari/gui/material_file.h"
#include "kalahari/gui/material_source.h"
#include "kalahari/gui/utils/program_folders.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QDropEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>

namespace kalahari::gui::dialogs {

namespace {

/// The window that chooses the file of a new material in the tests; empty: the system's one
std::function<QString(const QString&)>& fileChooser()
{
    static std::function<QString(const QString&)> chooser;
    return chooser;
}

/// The values of NewFileDialog::SOURCE_SETTING, in the order of NewFileDialog::MaterialOrigin
constexpr std::array<const char*, 3> SOURCE_NAMES{"file", "address", "none"};

/// The source a new material of @p kind starts with: a web page its address, a quote neither a
/// file nor an address, the other kinds of materials of the base package a file; none for the
/// kinds of other packages
std::optional<NewFileDialog::MaterialOrigin> originOfKind(const core::KindRef& kind)
{
    using Origin = NewFileDialog::MaterialOrigin;
    if (!kind || kind.package->id != QLatin1String(core::ProjectManager::BASE_PACKAGE)) {
        return std::nullopt;
    }
    const QString& id = kind.kind->id;
    if (id == QLatin1String(core::MaterialKinds::WEB_PAGE)) {
        return Origin::Address;
    }
    if (id == QLatin1String(core::MaterialKinds::QUOTE)) {
        return Origin::None;
    }
    if (core::MaterialKinds::all().contains(id)) {
        return Origin::File;
    }
    return std::nullopt;
}

/// The source chosen last for a kind without a source of its own (SOURCE_SETTING); a file at
/// first
NewFileDialog::MaterialOrigin rememberedOrigin()
{
    const auto last = core::SettingsManager::getInstance().get<std::string>(
        NewFileDialog::SOURCE_SETTING, SOURCE_NAMES.front());
    for (std::size_t index = 0; index < SOURCE_NAMES.size(); ++index) {
        if (last == SOURCE_NAMES.at(index)) {
            return static_cast<NewFileDialog::MaterialOrigin>(index);
        }
    }
    return NewFileDialog::MaterialOrigin::File;
}

/// A note of the source of a new material, which wraps
QLabel* newNote(QWidget* parent)
{
    auto* note = new QLabel(parent);
    note->setTextFormat(Qt::PlainText);
    note->setWordWrap(true);
    return note;
}

/// What the window tells of @p text, the web address of a new material: whether it is one,
/// @p url, and of what, a page or a picture (@p picture)
QString addressNoteOf(const QString& text, const QUrl& url, bool picture)
{
    if (text.trimmed().isEmpty()) {
        //: Under the empty web address of a new material. In Polish: Wpisz albo wklej adres
        //: strony albo obrazu; zaczyna się od https://.
        return NewFileDialog::tr(
            "Type or paste the address of a page or a picture; it starts with https://.");
    }
    if (url.isEmpty()) {
        //: Under a text that is no web address. In Polish: To nie jest adres internetowy:
        //: powinien zaczynać się od https://.
        return NewFileDialog::tr("This is not a web address: it should start with https://.");
    }
    if (picture) {
        //: Under the address of a picture; %1: its server. In Polish: Rozpoznano: obraz w
        //: sieci (%1).
        return NewFileDialog::tr("Recognized: a picture on the web (%1).").arg(url.host());
    }
    //: Under the address of a page; %1: its server. In Polish: Rozpoznano: strona
    //: internetowa (%1).
    return NewFileDialog::tr("Recognized: a web page (%1).").arg(url.host());
}

/// What the program takes from the network for the address of a page or of a picture
/// (@p picture): as the setting says (@p policy), or the box of the window (@p download)
QString networkNoteOf(MaterialDownloader::Policy policy, bool picture, bool download)
{
    const QString workshop = QString::fromLatin1(core::BookProject::WORKSHOP_FOLDER);
    if (policy == MaterialDownloader::Policy::Never) {
        if (picture) {
            //: In Polish: Program nie łączy się z siecią: materiał zapamięta sam adres, a
            //: obraz otworzy przeglądarka.
            return NewFileDialog::tr("The program does not connect to the network: the "
                                     "material keeps only its address, and the browser opens "
                                     "the picture.");
        }
        //: In Polish: Program nie łączy się z siecią: materiał zapamięta sam adres, a tytuł
        //: podpowiada koniec adresu.
        return NewFileDialog::tr("The program does not connect to the network: the "
                                 "material keeps only its address, and the end of the "
                                 "address gives its title.");
    }
    if (policy == MaterialDownloader::Policy::Always) {
        if (picture) {
            //: %1: the folder of the Workshop. In Polish: Pobieranie jest włączone w
            //: Ustawieniach > Sieć > Materiały: po „Dodaj” program pobierze obraz z tego
            //: adresu i zapisze jego kopię w folderze „%1” książki.
            return NewFileDialog::tr("Downloads are on in Settings > Network > Materials: "
                                     "after Add the program downloads the picture at this "
                                     "address and saves its copy in the book's \"%1\" "
                                     "folder.")
                .arg(workshop);
        }
        //: In Polish: Pobieranie jest włączone w Ustawieniach > Sieć > Materiały: po
        //: „Dodaj” program pobierze stronę z tego adresu tylko po to, żeby odczytać jej
        //: tytuł.
        return NewFileDialog::tr("Downloads are on in Settings > Network > Materials: "
                                 "after Add the program downloads the page at this "
                                 "address only to read its title.");
    }
    if (!download) {
        if (picture) {
            //: In Polish: Program nie połączy się z siecią: materiał zapamięta sam adres.
            //: Pole powyżej pozwala zapisać kopię obrazu, która ma podgląd i nie zniknie
            //: razem ze stroną.
            return NewFileDialog::tr("The program does not connect to the network: the "
                                     "material keeps only its address. The box above saves a "
                                     "copy of the picture, which has a preview and does not "
                                     "vanish with the page.");
        }
        //: In Polish: Program nie połączy się z siecią: materiał zapamięta sam adres. Pole
        //: powyżej pozwala pobrać tytuł strony.
        return NewFileDialog::tr("The program does not connect to the network: the "
                                 "material keeps only its address. The box above "
                                 "downloads the title of the page.");
    }
    if (picture) {
        //: %1: the folder of the Workshop. In Polish: Po „Dodaj” program pobierze obraz z
        //: tego adresu i zapisze jego kopię w folderze „%1” książki. Kopia ma podgląd i nie
        //: zniknie razem ze stroną.
        return NewFileDialog::tr("After Add the program downloads the picture at this "
                                 "address and saves its copy in the book's \"%1\" folder. "
                                 "The copy has a preview and does not vanish with the page.")
            .arg(workshop);
    }
    //: In Polish: Po „Dodaj” program pobierze stronę z tego adresu tylko po to, żeby
    //: odczytać jej tytuł. Nic więcej nie wysyła ani nie zapisuje.
    return NewFileDialog::tr("After Add the program downloads the page at this address "
                             "only to read its title. It sends and saves nothing else.");
}

} // anonymous namespace

QString NewFileDialog::downloadText(bool picture)
{
    if (picture) {
        //: The box of a material with the address of a picture. In Polish: &Zapisz kopię
        //: obrazu w książce (pobiera obraz z sieci)
        return tr("Save a &copy of the picture in the book (downloads it from "
                                 "the web)");
    }
    //: The box of a material with the address of a page. In Polish: Pobierz tytuł strony
    //: &z sieci
    return tr("&Download the title of the page from the web");
}

void NewFileDialog::setFileChooserForTests(std::function<QString(const QString& folder)> chooser)
{
    fileChooser() = std::move(chooser);
}

NewFileDialog::MaterialOrigin NewFileDialog::materialOrigin() const
{
    const int id = m_sourceButtons->checkedId();
    return isMaterial(chosen()) && id >= 0 ? static_cast<MaterialOrigin>(id) : MaterialOrigin::File;
}

QString NewFileDialog::materialFile() const
{
    return isMaterial(chosen()) && materialOrigin() == MaterialOrigin::File &&
                   m_materialPicture.isNull()
               ? typedFile()
               : QString();
}

QImage NewFileDialog::materialPicture() const
{
    return isMaterial(chosen()) && materialOrigin() == MaterialOrigin::File ? m_materialPicture
                                                                             : QImage();
}

QUrl NewFileDialog::materialAddress() const
{
    return isMaterial(chosen()) && materialOrigin() == MaterialOrigin::Address
               ? webAddress(m_addressEdit->text())
               : QUrl();
}

bool NewFileDialog::downloadChosen() const
{
    if (materialAddress().isEmpty()) {
        return false;
    }
    const MaterialDownloader::Policy policy = MaterialDownloader::policy();
    return policy == MaterialDownloader::Policy::Always ||
           (policy == MaterialDownloader::Policy::Ask && m_downloadBox->isChecked());
}

QStringList NewFileDialog::materialLinks() const
{
    return isMaterial(chosen()) ? m_materialLinks : QStringList();
}

void NewFileDialog::setMaterialFile(const QString& path)
{
    m_sourceGiven = true;
    m_materialPicture = QImage();
    m_fileEdit->setReadOnly(false);
    m_sourceButtons->button(static_cast<int>(MaterialOrigin::File))->setChecked(true);
    m_fileEdit->setText(QDir::toNativeSeparators(path));
    showSource();
}

void NewFileDialog::setMaterialAddress(const QUrl& url)
{
    m_sourceGiven = true;
    m_sourceButtons->button(static_cast<int>(MaterialOrigin::Address))->setChecked(true);
    m_addressEdit->setText(url.toString());
    showSource();
}

void NewFileDialog::setMaterialPicture(const QImage& picture)
{
    m_sourceGiven = true;
    m_materialPicture = picture;
    m_pictureTitle = IncomingMaterials::pictureTitle(QDateTime::currentDateTime());
    m_sourceButtons->button(static_cast<int>(MaterialOrigin::File))->setChecked(true);
    //: The path of a material from a picture on the clipboard, which has no file; %1 × %2: its
    //: pixels. In Polish: Obraz ze schowka (PNG, %1 × %2 px)
    m_fileEdit->setText(tr("Picture from the clipboard (PNG, %1 × %2 px)")
                            .arg(picture.width())
                            .arg(picture.height()));
    showSource();
}

void NewFileDialog::setMaterialLinks(const QStringList& links)
{
    m_materialLinks = links;
}

bool NewFileDialog::isMaterial(const NewFileKind* entry)
{
    return entry != nullptr && entry->kind.kind->isMaterial();
}

QGroupBox* NewFileDialog::createSourceGroup(QWidget* parent)
{
    //: Where a new material comes from: a file, a web address or neither. In Polish: Źródło
    m_sourceGroup = new QGroupBox(tr("Source"), parent);
    auto* layout = new QVBoxLayout(m_sourceGroup);
    layout->setSpacing(ROW_SPACING);
    layout->addLayout(createSourceButtons());

    // The page of each source; all of them keep the room of the highest one, so that a choice
    // moves nothing in the window
    m_sourcePages = new QStackedWidget(m_sourceGroup);
    m_sourcePages->addWidget(createFilePage());
    m_sourcePages->addWidget(createAddressPage());
    m_sourcePages->addWidget(createNonePage());
    for (int index = 0; index < m_sourcePages->count(); ++index) {
        QWidget* page = m_sourcePages->widget(index);
        QSizePolicy policy = page->sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        page->setSizePolicy(policy);
    }
    layout->addWidget(m_sourcePages);

    // The source chosen last, a file at first, until the kind gives its own (onKindChanged());
    // a web address on the clipboard is in its field, selected, so that typing replaces it
    m_sourceButtons->button(static_cast<int>(rememberedOrigin()))->setChecked(true);
    if (const QClipboard* clipboard = QGuiApplication::clipboard()) {
        if (const QUrl address = webAddress(clipboard->text()); !address.isEmpty()) {
            m_addressEdit->setText(address.toString());
        }
    }
    m_sourceGroup->hide();
    return m_sourceGroup;
}

QLayout* NewFileDialog::createSourceButtons()
{
    // The buttons, named with their underlined letters once the window's other words are there
    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(CHOICE_SPACING);
    m_sourceButtons = new QButtonGroup(m_sourceGroup);
    const std::array<std::pair<MaterialOrigin, QString>, 3> sources{{
        //: A source of a new material. In Polish: Plik z dysku
        {MaterialOrigin::File, tr("File from the disk")},
        //: A source of a new material. In Polish: Adres internetowy
        {MaterialOrigin::Address, tr("Web address")},
        //: A source of a new material: a paper book, a talk, a quotation. In Polish: Bez pliku
        //: i adresu
        {MaterialOrigin::None, tr("No file or address")},
    }};
    for (const auto& [origin, name] : sources) {
        auto* button = new QRadioButton(name, m_sourceGroup);
        button->setProperty("sourceName", name);
        m_sourceButtons->addButton(button, static_cast<int>(origin));
        buttons->addWidget(button);
    }
    buttons->addStretch(1);
    return buttons;
}

QWidget* NewFileDialog::createFilePage()
{
    // A file from the disk: its path, typed, pasted, dropped on it or chosen
    auto* filePage = new QWidget(m_sourcePages);
    auto* fileLayout = new QVBoxLayout(filePage);
    fileLayout->setContentsMargins(0, 0, 0, 0);
    fileLayout->setSpacing(4);
    auto* fileRow = new QHBoxLayout();
    fileRow->setSpacing(FIELD_SPACING);
    //: The file a new material is a copy of. In Polish: P&lik:
    m_fileCaption = new QLabel(tr("Fi&le:"), filePage);
    m_fileEdit = new QLineEdit(filePage);
    //: The path of the file of a new material before the writer gives it. In Polish: Ścieżka
    //: pliku albo upuść go tutaj
    m_fileEdit->setPlaceholderText(tr("The path of a file, or drop it here"));
    m_fileEdit->setClearButtonEnabled(true);
    m_fileCaption->setBuddy(m_fileEdit);
    //: Chooses the file of a new material in the system's window of files. In Polish:
    //: Wy&bierz plik...
    m_chooseButton = new QPushButton(tr("C&hoose File..."), filePage);
    fileRow->addWidget(m_fileCaption);
    fileRow->addWidget(m_fileEdit, 1);
    fileRow->addWidget(m_chooseButton);
    fileLayout->addLayout(fileRow);
    m_fileNote = newNote(filePage);
    fileLayout->addWidget(m_fileNote);
    fileLayout->addStretch(1);
    return filePage;
}

QWidget* NewFileDialog::createAddressPage()
{
    // A web address: a page or a picture, and what the program takes from the network
    auto* addressPage = new QWidget(m_sourcePages);
    auto* addressLayout = new QVBoxLayout(addressPage);
    addressLayout->setContentsMargins(0, 0, 0, 0);
    addressLayout->setSpacing(4);
    auto* addressRow = new QHBoxLayout();
    addressRow->setSpacing(FIELD_SPACING);
    //: The web address of a new material. In Polish: &Adres:
    m_addressCaption = new QLabel(tr("&Address:"), addressPage);
    m_addressEdit = new QLineEdit(addressPage);
    m_addressEdit->setPlaceholderText(QStringLiteral("https://"));
    m_addressEdit->setClearButtonEnabled(true);
    m_addressCaption->setBuddy(m_addressEdit);
    addressRow->addWidget(m_addressCaption);
    addressRow->addWidget(m_addressEdit, 1);
    addressLayout->addLayout(addressRow);
    m_addressNote = newNote(addressPage);
    addressLayout->addWidget(m_addressNote);
    // Empty each time the window opens: the program connects to the address only on the
    // writer's wish
    m_downloadBox = new QCheckBox(downloadText(false), addressPage);
    addressLayout->addWidget(m_downloadBox);
    m_networkBox = new QWidget(addressPage);
    auto* networkLayout = new QHBoxLayout(m_networkBox);
    networkLayout->setContentsMargins(0, 0, 0, 0);
    networkLayout->setSpacing(FIELD_SPACING);
    m_networkIcon = new QLabel(m_networkBox);
    m_networkIcon->setAlignment(Qt::AlignTop);
    networkLayout->addWidget(m_networkIcon);
    m_networkNote = newNote(m_networkBox);
    networkLayout->addWidget(m_networkNote, 1);
    addressLayout->addWidget(m_networkBox);
    addressLayout->addStretch(1);
    return addressPage;
}

QWidget* NewFileDialog::createNonePage()
{
    // Neither: a note
    auto* nonePage = new QWidget(m_sourcePages);
    auto* noneLayout = new QVBoxLayout(nonePage);
    noneLayout->setContentsMargins(0, 0, 0, 0);
    QLabel* noneNote = newNote(nonePage);
    //: A new material without a file and an address. In Polish: Materiał bez pliku i adresu,
    //: np. książka papierowa, rozmowa albo cytat. Treść wpiszesz w opisie, a autora, tytuł i
    //: stronę we własnych polach.
    noneNote->setText(tr("A material without a file and an address, e.g. a paper book, a talk "
                         "or a quotation. Its text goes in the description, and its author, "
                         "title and page in its own fields."));
    noneLayout->addWidget(noneNote);
    noneLayout->addStretch(1);
    return nonePage;
}

std::optional<NewFileDialog::MaterialOrigin> NewFileDialog::originOfChosen() const
{
    const NewFileKind* entry = chosen();
    if (isCover(entry)) {
        // A picture comes from a file; a text is written on the card
        return core::CoverMaterial::isPicture(m_coverPart) ? MaterialOrigin::File
                                                           : MaterialOrigin::None;
    }
    return originOfKind(entry != nullptr ? entry->kind : core::KindRef{});
}

void NewFileDialog::resetSource()
{
    if (!m_sourceGiven && !m_sourceChosen) {
        const std::optional<MaterialOrigin> origin = originOfChosen();
        m_sourceButtons->button(static_cast<int>(origin ? *origin : rememberedOrigin()))
            ->setChecked(true);
    }
}

bool NewFileDialog::takeDroppedFile(QEvent* event)
{
    if (event->type() != QEvent::DragEnter && event->type() != QEvent::DragMove &&
        event->type() != QEvent::Drop) {
        return false;
    }
    auto* drop = static_cast<QDropEvent*>(event);
    const IncomingMaterials incoming = IncomingMaterials::of(drop->mimeData());
    if (incoming.files.isEmpty()) {
        return false;
    }
    drop->acceptProposedAction();
    if (event->type() == QEvent::Drop) {
        setMaterialFile(incoming.files.constFirst());
        m_sourceGiven = false;
        m_sourceChosen = true;
    }
    return true;
}

void NewFileDialog::chooseMaterialFile()
{
    if (m_choosingFile || !isMaterial(chosen())) {
        return;
    }
    m_choosingFile = true;
    const QString typed = typedFile();
    const QString folder =
        typed.isEmpty() ? ProgramFolders::windowFolder(ProgramFolders::Operation::AddMaterial)
                        : QFileInfo(typed).absolutePath();
    QString file;
    if (fileChooser()) {
        file = fileChooser()(folder);
    } else {
        //: The filters of the window of files of a new material: any file first. In Polish:
        //: Wszystkie pliki (*)
        QStringList filters{tr("All Files (*)")};
        //: In Polish: Obrazy (*.png *.jpg *.jpeg *.gif *.bmp *.svg *.webp)
        filters.append(tr("Images (*.png *.jpg *.jpeg *.gif *.bmp *.svg *.webp)"));
        //: In Polish: Pliki PDF (*.pdf)
        filters.append(tr("PDF Files (*.pdf)"));
        //: The system's window of files of a new material. In Polish: Wybierz plik
        //: {kind:genitive}
        file = QFileDialog::getOpenFileName(this, named(tr("Choose the File of the {Kind}")),
                                            folder, filters.join(QStringLiteral(";;")));
    }
    m_choosingFile = false;
    if (file.isEmpty()) {
        return;
    }
    const QFileInfo chosenFile(file);
    ProgramFolders::remember(ProgramFolders::Operation::AddMaterial, chosenFile.absolutePath());
    // The file in place of a picture without a file
    m_materialPicture = QImage();
    m_fileEdit->setText(QDir::toNativeSeparators(chosenFile.absoluteFilePath()));
    m_fileEdit->setFocus();
}

void NewFileDialog::showSource()
{
    if (!isMaterial(chosen())) {
        return;
    }
    const MaterialOrigin origin = materialOrigin();
    m_sourcePages->setCurrentIndex(static_cast<int>(origin));
    if (origin == MaterialOrigin::File) {
        showFileNote();
    } else if (origin == MaterialOrigin::Address) {
        showAddressNotes();
    }

    // The title follows the source until the writer changes it
    if (!m_titleChanged) {
        m_titleEdit->setText(sourceTitle());
    }
    updateCreateButton();
}

void NewFileDialog::showFileNote()
{
    // A picture without a file takes the place of the path, which is no path then
    m_fileEdit->setReadOnly(!m_materialPicture.isNull());
    const QString workshop = QString::fromLatin1(core::BookProject::WORKSHOP_FOLDER);
    const QString file = typedFile();
    QString note;
    if (!m_materialPicture.isNull()) {
        //: Under the path of a material from a picture on the clipboard; %1: the folder of
        //: the Workshop. In Polish: Obraz ze schowka zapisze się w folderze „%1” książki
        //: jako plik PNG.
        note = tr("The picture from the clipboard is saved in the book's \"%1\" folder as "
                  "a PNG file.")
                   .arg(workshop);
    } else if (m_fileEdit->text().trimmed().isEmpty()) {
        //: Under the empty path of a new material; %1: the button that chooses the file.
        //: In Polish: Wpisz albo wklej ścieżkę pliku, upuść plik na to pole albo kliknij
        //: „%1”.
        note = tr("Type or paste the path of a file, drop a file on this field or click "
                  "\"%1\".")
                   .arg(QString(m_chooseButton->text()).remove(QLatin1Char('&')));
    } else if (file.isEmpty()) {
        //: Under the path of a new material that names no file. In Polish: Pod tą ścieżką
        //: nie ma pliku.
        note = tr("There is no file at this path.");
    } else {
        //: Under the path of a new material; %1: the file, e.g. "mapa.png · PNG · 1600 ×
        //: 1000 px · 245 KB"; %2: the folder of the Workshop. In Polish: %1. Kopia trafi do
        //: folderu „%2” książki; plik na dysku zostaje bez zmian.
        note = tr("%1. A copy goes to the book's \"%2\" folder; the file on the disk stays "
                  "as it is.")
                   .arg(MaterialFile::of(file).summary(), workshop);
    }
    m_fileNote->setText(note);
}

void NewFileDialog::showAddressNotes()
{
    const QUrl url = webAddress(m_addressEdit->text());
    const bool picture = !url.isEmpty() && core::MaterialKinds::isPictureAddress(url);
    m_addressNote->setText(addressNoteOf(m_addressEdit->text(), url, picture));

    // What the program takes from the network: as the setting says, or the box says
    const MaterialDownloader::Policy policy = MaterialDownloader::policy();
    m_downloadBox->setVisible(policy == MaterialDownloader::Policy::Ask);
    m_downloadBox->setText(downloadText(picture));
    m_downloadBox->setEnabled(!url.isEmpty());
    m_networkNote->setText(networkNoteOf(policy, picture, m_downloadBox->isChecked()));
    const int size = m_networkNote->fontMetrics().height();
    m_networkIcon->setPixmap(
        core::ArtProvider::getInstance()
            .getThemedIcon(QStringLiteral("material.page"))
            .pixmap(QSize(size, size), devicePixelRatioF()));
}

QString NewFileDialog::sourceTitle() const
{
    switch (materialOrigin()) {
    case MaterialOrigin::File:
        if (!m_materialPicture.isNull()) {
            return m_pictureTitle;
        }
        if (const QString file = typedFile(); !file.isEmpty()) {
            return QFileInfo(file).completeBaseName();
        }
        break;
    case MaterialOrigin::Address:
        if (const QUrl url = webAddress(m_addressEdit->text()); !url.isEmpty()) {
            return titleOfAddress(url);
        }
        break;
    case MaterialOrigin::None:
        break;
    }
    // A material of the cover without them is named after its part: "Opinion 4"
    return isCover(chosen()) && m_book.coverTitle ? m_book.coverTitle(m_coverPart) : QString();
}

QString NewFileDialog::typedFile() const
{
    QString path = m_fileEdit->text().trimmed();
    // "Copy as path" puts the path in quotes, and a file URL is a path too
    if (path.size() > 1 && path.startsWith(QLatin1Char('"')) && path.endsWith(QLatin1Char('"'))) {
        path = path.mid(1, path.size() - 2);
    }
    if (const QUrl url(path); url.isLocalFile()) {
        path = url.toLocalFile();
    }
    const QFileInfo file(QDir::fromNativeSeparators(path));
    return !path.isEmpty() && file.isAbsolute() && file.isFile() ? file.absoluteFilePath()
                                                                  : QString();
}

bool NewFileDialog::hasSource() const
{
    switch (materialOrigin()) {
    case MaterialOrigin::File:
        return !m_materialPicture.isNull() || !typedFile().isEmpty();
    case MaterialOrigin::Address:
        return !materialAddress().isEmpty();
    case MaterialOrigin::None:
        break;
    }
    return true;
}

void NewFileDialog::rememberSource()
{
    // The source of a material of a kind without a source of its own is the one such a
    // material starts with next time, unless the program gave it (a file dropped on the
    // Navigator)
    if (isMaterial(chosen()) && !m_sourceGiven && !originOfChosen()) {
        core::SettingsManager::getInstance().set<std::string>(
            SOURCE_SETTING, SOURCE_NAMES.at(static_cast<std::size_t>(materialOrigin())));
    }
}

} // namespace kalahari::gui::dialogs
