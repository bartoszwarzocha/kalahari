// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_page_source.cpp
/// @brief The card of a material: where it comes from – its picture or icon, the ways of
/// opening it, its title, file and address

#include "kalahari/gui/panels/material_page.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/link_names.h"
#include "kalahari/gui/material_downloader.h"
#include "kalahari/gui/material_file.h"
#include "kalahari/gui/material_source.h"
#include "kalahari/gui/panels/card_parts.h"
#include "kalahari/gui/pdf_files.h"

#include <QClipboard>
#include <QDateTime>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace kalahari::gui {

namespace {

/// Size the picture of the card is read at, before it is fitted to the panel
const QSize THUMBNAIL_BOUNDS(960, 2 * MaterialPage::MAXIMUM_THUMBNAIL_HEIGHT);

/// Space around the picture in its button
constexpr int THUMBNAIL_PADDING = 8;

using card::hintLabel;
using card::keepIcon;

/// Why Preview does not show @p file, a file that is no picture
QString previewProblemOf(const MaterialFile& file) {
    if (file.pdf) {
        //: The tooltip of Preview for a PDF file in a program built without the preview of
        //: PDF files. In Polish: Ta wersja programu nie ma podglądu plików PDF; otwiera je
        //: program systemowy
        return MaterialPage::tr("This version of the program has no preview of PDF files; the "
                                "system program opens them");
    }
    if (PdfFiles::previewAvailable()) {
        //: The tooltip of Preview for a file that is no picture nor PDF. In Polish: Program
        //: pokazuje tylko obrazy i pliki PDF
        return MaterialPage::tr("The program shows only pictures and PDF files");
    }
    //: The tooltip of Preview for a file that is no picture. In Polish: Program pokazuje
    //: tylko obrazy
    return MaterialPage::tr("The program shows only pictures");
}

}  // namespace

void MaterialPage::createInfoGroup() {
    // The picture or the source, the file and the ways of opening it; the title, the file and
    // the address
    m_infoGroup = new QGroupBox(this);
    auto* layout = new QVBoxLayout(m_infoGroup);
    layout->setContentsMargins(card::GROUP_MARGIN, card::GROUP_MARGIN, card::GROUP_MARGIN,
                               card::GROUP_MARGIN);
    layout->setSpacing(card::GROUP_SPACING);
    // A picture, not a button: no frame or background under the mouse or pressed; the keys
    // open the preview with Preview
    m_thumbnail = new QToolButton(m_infoGroup);
    m_thumbnail->setObjectName(QStringLiteral("materialThumbnail"));
    m_thumbnail->setAutoRaise(true);
    m_thumbnail->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_thumbnail->setFocusPolicy(Qt::NoFocus);
    m_thumbnail->setStyleSheet(QStringLiteral(
        "QToolButton#materialThumbnail, QToolButton#materialThumbnail:hover, "
        "QToolButton#materialThumbnail:pressed "
        "{ border: none; background: transparent; padding: 0px; }"));
    m_thumbnail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_thumbnail->installEventFilter(this);
    connect(m_thumbnail, &QToolButton::clicked, this, [this]() {
        if (m_picture) {
            emit requestPreview(m_elementId);
        }
    });
    layout->addWidget(m_thumbnail);
    m_thumbnailProblem = hintLabel(m_infoGroup, QString(), "materialThumbnailProblem");
    m_thumbnailProblem->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_thumbnailProblem);
    m_fileLabel = new QLabel(m_infoGroup);
    m_fileLabel->setObjectName(QStringLiteral("materialFileLabel"));
    m_fileLabel->setWordWrap(true);
    m_fileLabel->setAlignment(Qt::AlignCenter);
    m_fileLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_fileLabel);
    createOpenButtons(layout);
    createSourceRows(layout);
}

void MaterialPage::createOpenButtons(QVBoxLayout* layout) {
    auto* openRow = new QHBoxLayout();
    //: The button that opens the preview of a material in the program. In Polish: Podgląd
    m_previewButton = new QPushButton(tr("Preview"), m_infoGroup);
    m_previewButton->setObjectName(QStringLiteral("materialPreviewButton"));
    keepIcon(m_previewButton, QStringLiteral("common.preview"), core::IconContext::Button);
    //: The button that opens a material in the program the system has for its file. In
    //: Polish: Program systemowy
    m_systemButton = new QPushButton(tr("System Program"), m_infoGroup);
    m_systemButton->setObjectName(QStringLiteral("materialSystemButton"));
    keepIcon(m_systemButton, QStringLiteral("common.openExternal"), core::IconContext::Button);
    //: In Polish: Otwórz w programie systemowym
    m_systemButton->setToolTip(tr("Open in the System Program"));
    //: The button that opens the web address of a material in the system's browser.
    //: In Polish: Otwórz w przeglądarce
    m_browserButton = new QPushButton(tr("Open in Browser"), m_infoGroup);
    m_browserButton->setObjectName(QStringLiteral("materialBrowserButton"));
    keepIcon(m_browserButton, QStringLiteral("material.page"), core::IconContext::Button);
    //: In Polish: Kopiuj adres
    m_copyAddressButton = new QPushButton(tr("Copy Address"), m_infoGroup);
    m_copyAddressButton->setObjectName(QStringLiteral("materialCopyAddressButton"));
    keepIcon(m_copyAddressButton, QStringLiteral("edit.copy"), core::IconContext::Button);
    //: The button that downloads the picture of a material's web address and saves its copy
    //: in the book. In Polish: Zapisz kopię
    m_saveCopyButton = new QPushButton(tr("Save Copy"), m_infoGroup);
    m_saveCopyButton->setObjectName(QStringLiteral("materialSaveCopyButton"));
    keepIcon(m_saveCopyButton, QStringLiteral("common.download"), core::IconContext::Button);
    //: In Polish: Pobierz obraz z sieci i zapisz jego kopię w folderze „workshop” książki
    m_saveCopyButton->setToolTip(tr("Download the picture from the web and save its copy in "
                                    "the book's folder \"workshop\""));
    openRow->addWidget(m_saveCopyButton);
    openRow->addWidget(m_previewButton);
    openRow->addWidget(m_systemButton);
    openRow->addWidget(m_browserButton);
    openRow->addWidget(m_copyAddressButton);
    layout->addLayout(openRow);
    connect(m_previewButton, &QPushButton::clicked, this,
            [this]() { emit requestPreview(m_elementId); });
    connect(m_systemButton, &QPushButton::clicked, this,
            [this]() { emit requestOpenWithSystem(m_elementId); });
    connect(m_browserButton, &QPushButton::clicked, this,
            [this]() { emit requestOpenInBrowser(m_elementId); });
    connect(m_copyAddressButton, &QPushButton::clicked, this, &MaterialPage::copyAddress);
    connect(m_saveCopyButton, &QPushButton::clicked, this,
            [this]() { emit requestSaveCopy(m_elementId); });
}

void MaterialPage::createSourceRows(QVBoxLayout* layout) {
    m_form = new QFormLayout();
    m_form->setSpacing(card::GROUP_SPACING);
    m_titleEdit = new QLineEdit(m_infoGroup);
    m_titleEdit->setObjectName(QStringLiteral("materialTitleEdit"));
    m_form->addRow(tr("Title:"), m_titleEdit);
    m_pathLabel = new QLabel(m_infoGroup);
    m_pathLabel->setObjectName(QStringLiteral("materialPathLabel"));
    m_pathLabel->setWordWrap(true);
    m_pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    //: The file of a material, in the folder of the book. In Polish: Plik:
    m_form->addRow(tr("File:"), m_pathLabel);
    m_addressLabel = new QLabel(m_infoGroup);
    m_addressLabel->setObjectName(QStringLiteral("materialAddressLabel"));
    m_addressLabel->setTextFormat(Qt::PlainText);
    m_addressLabel->setWordWrap(true);
    m_addressLabel->setTextInteractionFlags(Qt::TextSelectableByMouse |
                                            Qt::TextSelectableByKeyboard);
    // A long address without spaces wraps anywhere, not past the card
    m_addressLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    //: The web address of a material. In Polish: Adres:
    m_form->addRow(tr("Address:"), m_addressLabel);
    layout->addLayout(m_form);
    connect(m_titleEdit, &QLineEdit::editingFinished, this, &MaterialPage::saveTitle);
}

void MaterialPage::showSource(const core::ProjectElement& element) {
    m_source = materialSourceOf(element);
    m_url = element.url;
    m_path = m_book.filePathOf(element);
    m_rotation = element.rotation;
    MaterialFile file = MaterialFile::of(m_path);
    m_picture = !element.file.isEmpty() && file.readable;
    const QString readError = updateThumbnail();
    if (file.readable && !m_picture) {
        file.unreadable(readError);
    }
    showOpenButtons(element, file, showSourceLines(element, file));
    showSourceRows(element);
}

QString MaterialPage::showSourceLines(const core::ProjectElement& element,
                                      const MaterialFile& file) {
    const bool hasFile = !element.file.isEmpty();

    QString problem;
    QString line;
    switch (m_source) {
    case MaterialSource::File:
        problem = file.problem();
        line = file.summary();
        break;
    case MaterialSource::WebPicture:
        if (hasFile) {
            problem = file.problem();
            //: The line under the picture of a material with a copy of a picture on the web:
            //: %1 its name, format and size. In Polish: %1 · kopia z sieci
            line = tr("%1 · copy from the web").arg(file.summary());
        } else {
            //: In Polish: Program pokaże obraz, gdy w książce będzie jego kopia.
            problem = tr("The program shows the picture once the book has its copy.");
            line = QUrl(m_url).host();
        }
        break;
    case MaterialSource::Page:
        line = QUrl(m_url).host();
        break;
    case MaterialSource::None:
        //: In Polish: Bez pliku i adresu. Skąd pochodzi, mówią opis i własne pola.
        problem = tr("No file and no address. Its description and own fields tell where it "
                     "comes from.");
        break;
    }
    // A material of the cover says what it is; its text is written under it
    if (m_cover) {
        if (m_source == MaterialSource::None) {
            problem.clear();
        }
        if (line.isEmpty()) {
            line = CoverNames::partName(element.cover.part);
        }
    }
    m_thumbnailProblem->setText(problem);
    m_thumbnailProblem->setVisible(!problem.isEmpty());
    m_fileLabel->setText(line);
    m_fileLabel->setVisible(!line.isEmpty());

    return problem;
}

void MaterialPage::showOpenButtons(const core::ProjectElement& element, const MaterialFile& file,
                                   const QString& problem) {
    const bool hasFile = !element.file.isEmpty();
    const bool fromFile = m_source == MaterialSource::File;
    const bool fromWeb = m_source == MaterialSource::Page || m_source == MaterialSource::WebPicture;
    m_previewButton->setVisible(fromFile || (m_source == MaterialSource::WebPicture && hasFile));
    m_previewButton->setEnabled(m_picture);
    m_previewButton->setEnabled(m_picture);
    if (m_picture) {
        //: In Polish: Otwórz podgląd
        m_previewButton->setToolTip(tr("Open the Preview"));
    } else {
        m_previewButton->setToolTip(problem.isEmpty() ? previewProblemOf(file) : problem);
    }
    // A text of the book, like a clipping, is a file of the program: no system program opens it
    const bool bookText = core::ProjectManager::formOf(element) == core::ElementForm::Text;
    m_systemButton->setVisible(fromFile && !bookText);
    m_systemButton->setEnabled(file.exists);
    m_browserButton->setVisible(fromWeb);
    //: The tooltip of Open in Browser: %1 the address. In Polish: Otwórz %1 w przeglądarce
    m_browserButton->setToolTip(tr("Open %1 in the browser").arg(m_url));
    m_copyAddressButton->setVisible(m_source == MaterialSource::Page);
    m_saveCopyButton->setVisible(m_source == MaterialSource::WebPicture && !hasFile &&
                                 MaterialDownloader::policy() !=
                                     MaterialDownloader::Policy::Never);
    const bool downloading = m_downloading.contains(m_elementId);
    m_saveCopyButton->setEnabled(!m_book.isReadOnly() && !downloading);
    //: Save Copy while the picture is being downloaded. In Polish: Pobieranie...
    m_saveCopyButton->setText(downloading ? tr("Downloading...") : tr("Save Copy"));
}

void MaterialPage::showSourceRows(const core::ProjectElement& element) {
    const bool hasFile = !element.file.isEmpty();
    const bool fromWeb = m_source == MaterialSource::Page || m_source == MaterialSource::WebPicture;
    // The file is the copy of a picture on the web; the address of a page or of a picture
    m_pathLabel->setText(element.file);
    m_form->setRowVisible(m_pathLabel, hasFile);
    if (auto* caption = qobject_cast<QLabel*>(m_form->labelForField(m_pathLabel))) {
        //: The copy of a picture on the web in the book's folder. In Polish: Kopia:
        const QString copy = tr("Copy:");
        caption->setText(m_source == MaterialSource::WebPicture ? copy : tr("File:"));
    }
    m_addressLabel->setText(m_url);
    m_addressLabel->setToolTip(m_url);
    m_form->setRowVisible(m_addressLabel, fromWeb);
}

void MaterialPage::setDownloading(const QString& elementId, bool downloading) {
    if (m_downloading.contains(elementId) == downloading) {
        return;
    }
    if (downloading) {
        m_downloading.insert(elementId);
    } else {
        m_downloading.remove(elementId);
    }
    if (elementId == m_elementId) {
        refresh();
    }
}

void MaterialPage::copyAddress() {
    if (m_url.isEmpty()) {
        return;
    }
    QGuiApplication::clipboard()->setText(m_url);
    //: %1: the address. In Polish: Skopiowano adres: %1
    emit message(tr("Address copied: %1").arg(m_url));
}

QString MaterialPage::updateThumbnail() {
    QPixmap shown;
    QString readError;
    if (m_picture) {
        shown = fittedThumbnail();
        if (shown.isNull()) {
            m_picture = false;
            readError = m_thumbnailError;
        }
    }
    if (shown.isNull()) {
        // A file that is no picture, one the program cannot show, or no file: the icon of its
        // kind or of its source
        const int iconSize =
            core::ArtProvider::getInstance().getIconSize(core::IconContext::Dialog);
        shown = linkIcon(m_book, m_elementId, core::IconContext::Dialog).pixmap(iconSize * 2);
    }
    m_thumbnail->setIcon(QIcon(shown));
    m_thumbnail->setIconSize(shown.size());
    m_thumbnail->setFixedHeight(shown.height() + THUMBNAIL_PADDING);
    m_thumbnail->setCursor(m_picture ? Qt::PointingHandCursor : Qt::ArrowCursor);
    //: The picture of a material in the Properties panel. In Polish: Otwórz podgląd
    m_thumbnail->setToolTip(m_picture ? tr("Open the Preview") : QString());
    m_thumbnail->setEnabled(true);
    m_thumbnail->setProperty("thumbnailWidth", m_thumbnail->width());
    return readError;
}

QPixmap MaterialPage::fittedThumbnail() {
    // The file is read again only for another file, turn or change of it, not when the panel
    // changes its width
    const QString key = QStringLiteral("%1|%2|%3")
                            .arg(m_path)
                            .arg(m_rotation)
                            .arg(QFileInfo(m_path).lastModified().toMSecsSinceEpoch());
    if (key != m_thumbnailKey) {
        m_thumbnailError.clear();
        m_thumbnailPicture = readPicture(m_path, m_rotation, THUMBNAIL_BOUNDS, &m_thumbnailError);
        m_thumbnailKey = key;
    }
    const QImage& picture = m_thumbnailPicture;
    if (picture.isNull()) {
        return {};
    }
    // A picture smaller than the room keeps its size
    const int width = std::max(1, m_thumbnail->width() - THUMBNAIL_PADDING);
    const QSize room(width, m_full ? MAXIMUM_FULL_THUMBNAIL_HEIGHT : MAXIMUM_THUMBNAIL_HEIGHT);
    const QSize fitted = picture.size().scaled(room, Qt::KeepAspectRatio);
    const QSize size = picture.width() <= fitted.width() && picture.height() <= fitted.height()
                           ? picture.size()
                           : fitted;
    return QPixmap::fromImage(picture.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

}  // namespace kalahari::gui
