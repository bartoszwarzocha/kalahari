// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file card_page_portraits.cpp
/// @brief The portraits of a card and their menu: a picture from the materials or from a file,
/// one put together in the window Portrait, the main one, the arrows to the others, saved as
/// a picture, taken off; a picture dropped on the portrait

#include "kalahari/gui/panels/card_page.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/card_data.h"
#include "kalahari/core/material_kinds.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/editor/text_images.h"
#include "kalahari/gui/avatar.h"
#include "kalahari/gui/avatar_art.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/portrait_dialog.h"
#include "kalahari/gui/material_file.h"
#include "kalahari/gui/material_source.h"
#include "kalahari/gui/panels/card_parts.h"
#include "kalahari/gui/utils/program_folders.h"

#include <QAction>
#include <QDateTime>
#include <QDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QToolButton>

#include <algorithm>

namespace kalahari::gui {

namespace {

/// The fields of a character the window Portrait reads and writes
constexpr const char* GENDER = "gender";
constexpr const char* AGE = "age";
constexpr const char* APPEARANCE = "appearance";

/// @p name of a portrait with the star of the main one before it
QString starred(const QString& name) {
    return QStringLiteral("\u2605 ") + name;
}

/// The name of portrait @p index of @p card: its label, the title of its picture, else
/// "Portrait 2"
QString portraitName(const core::ProjectManager& book, const core::CardData& card,
                     qsizetype index) {
    const core::CardPortrait& portrait = card.portraits.at(index);
    if (!portrait.label.isEmpty()) {
        return portrait.label;
    }
    if (const core::ProjectElement* image =
            portrait.image.isEmpty() ? nullptr : book.findElement(portrait.image);
        image != nullptr && !image->title.isEmpty()) {
        return image->title;
    }
    //: A portrait of a card without a label; %1: its number. In Polish: Portret %1
    return CardPage::tr("Portrait %1").arg(index + 1);
}

/// The title of the picture of the portrait @p label of the card @p title in the materials
QString pictureTitle(const QString& title, const QString& label) {
    return label.isEmpty()
               //: The title of a portrait saved as a picture; %1: the name of the card. In
               //: Polish: Portret – %1
               ? CardPage::tr("Portrait – %1").arg(title)
               //: %2: the label of the portrait ("youth"). In Polish: Portret – %1 (%2)
               : CardPage::tr("Portrait – %1 (%2)").arg(title, label);
}

/// Whether @p element is a card of a character, whose portrait can be put together
bool isCharacter(const core::ProjectElement& element) {
    const core::KindRef kind = core::ProjectManager::kindOf(element);
    return kind && kind.kind->id == QLatin1String("character");
}

/// The card @p element of book @p book for the window Portrait, showing its portrait @p index
dialogs::PortraitSubject subjectOf(const core::ProjectManager& book,
                                   const core::ProjectElement& element, qsizetype index) {
    const core::KindRef kind = core::ProjectManager::kindOf(element);
    dialogs::PortraitSubject subject;
    subject.name = element.title;
    subject.gender = element.card.value(QLatin1String(GENDER));
    subject.age = element.card.value(QLatin1String(AGE));
    subject.hasAppearance = kind && book.cardField(kind, QLatin1String(APPEARANCE)) != nullptr;
    subject.appearance = element.card.value(QLatin1String(APPEARANCE));
    subject.color = QColor(element.card.color);
    subject.portraits = element.card.portraits;
    subject.current = index;
    return subject;
}

/// @p text of the field Appearance with @p description in a line after it; the text of the
/// writer stays, without the spaces at its end
QString appended(QString text, const QString& description) {
    while (!text.isEmpty() && text.back().isSpace()) {
        text.chop(1);
    }
    return text.isEmpty() ? description : text + QLatin1Char('\n') + description;
}

/// The kind of the pictures of the materials, which a portrait from a file becomes
core::KindRef pictureKind(const core::ProjectManager& book) {
    const core::BookProject* project = book.project();
    if (project == nullptr) {
        return {};
    }
    for (const core::KindRef& kind :
         project->kindsIn(core::ProjectManager::installedBookTypes(), core::BookPlace::Workshop)) {
        if (kind.kind->isMaterial() &&
            kind.kind->id == QLatin1String(core::MaterialKinds::PICTURE) &&
            core::ProjectManager::canAdd(kind)) {
            return kind;
        }
    }
    return {};
}

/// A title for a menu: each '&' doubled, so that it is not taken for an access key
QString menuText(QString text) {
    return text.replace(QLatin1Char('&'), QStringLiteral("&&"));
}

}  // namespace

QWidget* CardPage::portraitArrows(QWidget* parent) {
    m_portraitArrows = new QWidget(parent);
    m_portraitArrows->setObjectName(QStringLiteral("cardPortraitArrows"));
    auto* row = new QHBoxLayout(m_portraitArrows);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    const auto arrow = [this](const char* name, const char* iconId, const QString& tip) {
        auto* button = new QToolButton(m_portraitArrows);
        button->setObjectName(QLatin1String(name));
        button->setAutoRaise(true);
        card::keepIcon(button, QLatin1String(iconId), core::IconContext::Menu);
        button->setToolTip(tip);
        button->setAccessibleName(tip);
        return button;
    };
    //: The arrow under the portrait of a card to its portrait before. In Polish: Poprzedni
    //: portret
    m_previousPortrait =
        arrow("cardPreviousPortrait", "common.chevronLeft", tr("Previous Portrait"));
    //: In Polish: Następny portret
    m_nextPortrait = arrow("cardNextPortrait", "common.chevronRight", tr("Next Portrait"));
    m_portraitLabel = new QLabel(m_portraitArrows);
    m_portraitLabel->setObjectName(QStringLiteral("cardPortraitLabel"));
    m_portraitLabel->setAlignment(Qt::AlignCenter);
    m_portraitLabel->setForegroundRole(QPalette::PlaceholderText);
    row->addWidget(m_previousPortrait);
    row->addWidget(m_portraitLabel, 1);
    row->addWidget(m_nextPortrait);
    m_portraitArrows->setFixedWidth(FULL_PORTRAIT);
    connect(m_previousPortrait, &QToolButton::clicked, this, [this]() { showOtherPortrait(-1); });
    connect(m_nextPortrait, &QToolButton::clicked, this, [this]() { showOtherPortrait(1); });
    m_portraitArrows->hide();
    return m_portraitArrows;
}

void CardPage::showPortraitArrows(const core::ProjectElement& element) {
    if (m_portraitArrows == nullptr) {
        return;
    }
    const qsizetype count = element.card.portraits.size();
    m_portraitArrows->setVisible(count > 1);
    if (count < 2) {
        return;
    }
    const QString name = portraitName(m_book, element.card, m_shownPortrait);
    const QString shown = m_shownPortrait == 0 ? starred(name) : name;
    const int room = FULL_PORTRAIT - m_previousPortrait->sizeHint().width() -
                     m_nextPortrait->sizeHint().width();
    m_portraitLabel->setText(
        m_portraitLabel->fontMetrics().elidedText(shown, Qt::ElideRight, std::max(1, room)));
    //: Under the portrait of a card; %1: which of its portraits, %2: how many it has, %3: the
    //: name of the portrait. In Polish: Portret %1 z %2: %3
    m_portraitLabel->setToolTip(
        tr("Portrait %1 of %2: %3").arg(m_shownPortrait + 1).arg(count).arg(shown));
}

void CardPage::showOtherPortrait(int step) {
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    const qsizetype count = element != nullptr ? element->card.portraits.size() : 0;
    if (count < 2) {
        return;
    }
    m_shownPortrait = (((m_shownPortrait + step) % count) + count) % count;
    showPortrait(*element);
}

void CardPage::addComposeAction(const core::ProjectElement& element) {
    if (!isCharacter(element)) {
        return;
    }
    const QList<core::CardPortrait>& portraits = element.card.portraits;
    const bool composed =
        m_shownPortrait < portraits.size() && portraits.at(m_shownPortrait).isComposed();
    //: Opens the window Portrait: the portrait of a character put together from ready parts.
    //: In Polish: &Zestaw portret...
    QAction* compose = m_portraitMenu->addAction(
        core::ArtProvider::getInstance().getIcon(QStringLiteral("template.character"),
                                                 core::IconContext::Menu),
        tr("&Compose Portrait..."));
    compose->setObjectName(QStringLiteral("cardComposePortrait"));
    compose->setEnabled(!m_book.isReadOnly());
    connect(compose, &QAction::triggered, this,
            [this, index = composed ? m_shownPortrait : -1]() { composePortrait(index); });
    m_portraitMenu->addSeparator();
}

void CardPage::addPortraitsMenu(const core::ProjectElement& element) {
    const core::CardData& card = element.card;
    const bool readOnly = m_book.isReadOnly();
    if (card.portraits.isEmpty()) {
        return;
    }
    m_portraitMenu->addSeparator();
    //: The submenu of the portraits of a card: its versions with their labels. In Polish:
    //: Portrety &karty
    QMenu* menu = m_portraitMenu->addMenu(tr("Card &Portraits"));
    menu->setObjectName(QStringLiteral("cardPortraits"));
    for (qsizetype i = 0; i < card.portraits.size(); ++i) {
        QString name = i == 0 ? starred(portraitName(m_book, card, i))
                              : portraitName(m_book, card, i);
        QAction* action = menu->addAction(name.replace(QLatin1Char('&'), QStringLiteral("&&")));
        action->setCheckable(true);
        action->setChecked(i == m_shownPortrait);
        connect(action, &QAction::triggered, this, [this, i]() {
            m_shownPortrait = i;
            if (const core::ProjectElement* shown = m_book.findElement(m_elementId)) {
                showPortrait(*shown);
            }
        });
    }
    menu->addSeparator();
    //: Makes the portrait shown the main one: on the card, in the lists and in Properties. In
    //: Polish: Ustaw jako &główny
    QAction* main = menu->addAction(tr("Set as &Main"));
    main->setObjectName(QStringLiteral("cardMainPortrait"));
    main->setEnabled(!readOnly && m_shownPortrait > 0);
    connect(main, &QAction::triggered, this, &CardPage::setMainPortrait);
    if (isCharacter(element)) {
        //: A new portrait of a character put together from parts. In Polish: &Nowy portret...
        QAction* added = menu->addAction(tr("&New Portrait..."));
        added->setObjectName(QStringLiteral("cardNewPortrait"));
        added->setEnabled(!readOnly);
        connect(added, &QAction::triggered, this, [this]() { composePortrait(-1); });
    }
    if (m_shownPortrait < card.portraits.size() &&
        card.portraits.at(m_shownPortrait).isComposed()) {
        //: Saves the portrait put together from parts as a PNG picture among the materials of
        //: the book. In Polish: Zapisz portret jako o&braz w materiałach
        QAction* save = m_portraitMenu->addAction(tr("&Save Portrait as a Picture in the "
                                                     "Materials"));
        save->setObjectName(QStringLiteral("cardSavePortrait"));
        save->setEnabled(!readOnly);
        connect(save, &QAction::triggered, this, &CardPage::savePortraitPicture);
    }
}

void CardPage::composePortrait(qsizetype index) {
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr || m_book.isReadOnly()) {
        return;
    }
    const QString title = element->title;
    dialogs::PortraitDialog dialog(subjectOf(m_book, *element, index), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    // The window waited for the writer: the card as it is now
    element = m_book.findElement(m_elementId);
    if (element == nullptr) {
        return;
    }
    core::CardData card = element->card;
    card.portraits = dialog.portraits();
    if (dialog.appendsDescription()) {
        card.values.insert(QLatin1String(APPEARANCE),
                           appended(card.value(QLatin1String(APPEARANCE)), dialog.description()));
    }
    m_shownPortrait = dialog.current();
    saveCard(card);
    if (dialog.savesPicture()) {
        static_cast<void>(addPicture(dialog.picture(),
                                     pictureTitle(title, dialog.portraits()
                                                             .at(dialog.current())
                                                             .label)));
    }
}

void CardPage::setMainPortrait() {
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr || m_book.isReadOnly() || m_shownPortrait <= 0 ||
        m_shownPortrait >= element->card.portraits.size()) {
        return;
    }
    core::CardData card = element->card;
    card.portraits.move(m_shownPortrait, 0);
    m_shownPortrait = 0;
    saveCard(card);
}

void CardPage::savePortraitPicture() {
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr || m_book.isReadOnly() ||
        m_shownPortrait >= element->card.portraits.size() ||
        !element->card.portraits.at(m_shownPortrait).isComposed()) {
        return;
    }
    const core::CardPortrait portrait = element->card.portraits.at(m_shownPortrait);
    const QImage picture = dialogs::PortraitDialog::pictureOf(
        portrait, AvatarFrame::Bust, QColor(element->card.color),
        element->card.value(QLatin1String(GENDER)));
    static_cast<void>(addPicture(picture, pictureTitle(element->title, portrait.label)));
}

void CardPage::fillPortraitMenu() {
    // The submenu of the pictures goes with the menu's actions
    const QList<QMenu*> submenus =
        m_portraitMenu->findChildren<QMenu*>(QString(), Qt::FindDirectChildrenOnly);
    m_portraitMenu->clear();
    qDeleteAll(submenus);
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr) {
        return;
    }
    const bool readOnly = m_book.isReadOnly();
    const QList<core::CardPortrait>& portraits = element->card.portraits;
    const QString current =
        m_shownPortrait < portraits.size() ? portraits.at(m_shownPortrait).image : QString();
    auto& art = core::ArtProvider::getInstance();
    addComposeAction(*element);

    //: The submenu of the portrait of a card with the pictures of the materials of the book.
    //: In Polish: Obraz z &materiałów
    QMenu* pictures = m_portraitMenu->addMenu(
        art.getIcon(QStringLiteral("common.image"), core::IconContext::Menu),
        tr("Picture from the &Materials"));
    pictures->setObjectName(QStringLiteral("cardPortraitPictures"));
    fillPictures(pictures, current);
    pictures->setEnabled(!readOnly && !pictures->isEmpty());

    //: In Polish: Obraz z &pliku...
    QAction* file =
        m_portraitMenu->addAction(art.getIcon(QStringLiteral("file.open"), core::IconContext::Menu),
                                  tr("Picture from a &File..."));
    file->setObjectName(QStringLiteral("cardPortraitFile"));
    file->setEnabled(!readOnly && static_cast<bool>(pictureKind(m_book)));
    connect(file, &QAction::triggered, this, &CardPage::choosePortraitFile);
    addPortraitsMenu(*element);
    m_portraitMenu->addSeparator();
    //: Takes the portrait off the card; its picture stays in the materials. In Polish:
    //: &Usuń portret
    QAction* remove = m_portraitMenu->addAction(
        art.getIcon(QStringLiteral("common.remove"), core::IconContext::Menu),
        tr("&Remove Portrait"));
    remove->setObjectName(QStringLiteral("cardPortraitRemove"));
    remove->setEnabled(!readOnly && !portraits.isEmpty());
    connect(remove, &QAction::triggered, this, &CardPage::removePortrait);
}

void CardPage::fillPictures(QMenu* pictures, const QString& current) {
    QList<const core::ProjectElement*> linked;
    QList<const core::ProjectElement*> others;
    for (const core::ProjectElement* picture : m_book.pictureMaterials()) {
        (picture->linkTo(m_elementId) != nullptr ? linked : others) << picture;
    }
    const auto addPicture = [this, pictures, &current](const core::ProjectElement* picture) {
        QAction* action = pictures->addAction(
            menuText(picture->title.isEmpty() ? picture->file : picture->title));
        action->setCheckable(true);
        action->setChecked(picture->id == current);
        connect(action, &QAction::triggered, this,
                [this, imageId = picture->id]() { setPortrait(imageId); });
    };
    std::ranges::for_each(linked, addPicture);
    if (!linked.isEmpty() && !others.isEmpty()) {
        pictures->addSeparator();
    }
    std::ranges::for_each(others, addPicture);
}

void CardPage::choosePortraitFile() {
    if (m_book.isReadOnly()) {
        return;
    }
    using Operation = ProgramFolders::Operation;
    const QString path = QFileDialog::getOpenFileName(
        this,
        //: The system window choosing the picture of the portrait of a card. In Polish:
        //: Wybierz obraz portretu
        tr("Choose the Picture of the Portrait"),
        ProgramFolders::windowFolder(Operation::AddMaterial),
        //: The pictures of the window choosing a portrait. In Polish: Obrazy
        editor::imageFileFilter(tr("Images")) + QStringLiteral(";;") +
            //: In Polish: Wszystkie pliki (*)
            tr("All Files (*)"));
    if (path.isEmpty()) {
        return;
    }
    ProgramFolders::remember(Operation::AddMaterial, QFileInfo(path).absolutePath());
    addPortraitFile(path);
}

void CardPage::setPortrait(const QString& imageId) {
    if (!linkWithCard(imageId)) {
        return;
    }
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr) {
        return;
    }
    // First of the portraits, with its label when the card had it already
    core::CardData card = element->card;
    core::CardPortrait portrait;
    portrait.image = imageId;
    const auto found =
        std::ranges::find_if(card.portraits, [&imageId](const core::CardPortrait& each) {
            return each.image == imageId;
        });
    if (found != card.portraits.end()) {
        portrait = *found;
        card.portraits.erase(found);
    }
    card.portraits.prepend(portrait);
    saveCard(card);
}

bool CardPage::linkWithCard(const QString& imageId) {
    const core::ProjectElement* image = m_book.findElement(imageId);
    if (m_book.findElement(m_elementId) == nullptr || image == nullptr || m_book.isReadOnly() ||
        !core::ProjectManager::isMaterial(*image)) {
        return false;
    }
    if (image->linkTo(m_elementId) != nullptr) {
        return true;
    }
    QStringList targets;
    for (const core::ElementLink& link : image->links) {
        targets << link.to;
    }
    targets << m_elementId;
    if (!m_book.setLinks(imageId, targets)) {
        //: In Polish: Nie zmieniono portretu
        dialogs::MessageDialog::warning(this, tr("Portrait Not Changed"),
                                        tr("Failed to save changes."));
        return false;
    }
    return true;
}

void CardPage::addPortraitFile(const QString& path) {
    if (m_elementId.isEmpty() || m_book.isReadOnly() || !pictureKind(m_book)) {
        return;
    }
    if (!MaterialFile::of(path).readable) {
        //: In Polish: Nie dodano portretu
        dialogs::MessageDialog::warning(
            this, tr("Portrait Not Added"),
            //: %1: the name of the file. In Polish: Plik „%1” nie jest obrazem, który Kalahari
            //: potrafi pokazać.
            tr("The file \"%1\" is not a picture Kalahari can show.")
                .arg(QFileInfo(path).fileName()));
        return;
    }
    core::NewMaterial material;
    material.title = QFileInfo(path).completeBaseName();
    material.filePath = path;
    addPortrait(material);
}

void CardPage::addPortrait(core::NewMaterial material) {
    const core::KindRef kind = pictureKind(m_book);
    if (m_elementId.isEmpty() || m_book.isReadOnly() || !kind) {
        return;
    }
    material.links = {m_elementId};
    const QString materialId = m_book.addMaterial(material, kind);
    if (materialId.isEmpty()) {
        dialogs::MessageDialog::warning(
            this, tr("Portrait Not Added"),
            //: In Polish: Nie udało się skopiować obrazu do materiałów książki.
            tr("The picture could not be copied into the materials of the book."));
        return;
    }
    emit materialAdded(materialId);
    setPortrait(materialId);
}

QString CardPage::addPicture(const QImage& image, const QString& title) {
    const core::KindRef kind = pictureKind(m_book);
    if (m_elementId.isEmpty() || m_book.isReadOnly() || !kind || image.isNull()) {
        return {};
    }
    core::NewMaterial material;
    material.title = title;
    material.fileName = IncomingMaterials::pictureFileName(QDateTime::currentDateTime());
    material.data = IncomingMaterials::pngOf(image);
    material.links = {m_elementId};
    QString materialId = m_book.addMaterial(material, kind);
    if (materialId.isEmpty()) {
        //: In Polish: Nie zapisano obrazu
        dialogs::MessageDialog::warning(
            this, tr("Picture Not Saved"),
            tr("The picture could not be copied into the materials of the book."));
        return {};
    }
    emit materialAdded(materialId);
    return materialId;
}

void CardPage::addPortraitAction(QMenu* menu, const QString& materialId) {
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    const QList<const core::ProjectElement*> pictures = m_book.pictureMaterials();
    const bool picture =
        std::ranges::any_of(pictures, [&materialId](const core::ProjectElement* each) {
            return each->id == materialId;
        });
    if (element == nullptr || !picture) {
        return;
    }
    menu->addSeparator();
    //: In the menu of a picture linked with a card. In Polish: Ustaw jako &portret
    QAction* portrait = menu->addAction(tr("Set as &Portrait"));
    portrait->setObjectName(QStringLiteral("cardSetPortrait"));
    portrait->setEnabled(!m_book.isReadOnly() && element->card.portraitImage() != materialId);
    connect(portrait, &QAction::triggered, this,
            [this, materialId]() { setPortrait(materialId); });
}

bool CardPage::dropMaterials(const IncomingMaterials& incoming, const QPoint& at) {
    if (m_book.findElement(m_elementId) == nullptr || m_book.isReadOnly() ||
        !incoming.hasMaterials()) {
        return false;
    }
    // One picture on the portrait: the portrait
    if (m_portrait->rect().contains(m_portrait->mapFrom(this, at)) && dropPortrait(incoming)) {
        return true;
    }
    emit requestAddMaterials(incoming, m_elementId);
    return true;
}

bool CardPage::dropPortrait(const IncomingMaterials& incoming) {
    const qsizetype count = incoming.files.size() + incoming.addresses.size() +
                            (incoming.picture.isNull() ? 0 : 1);
    if (count != 1) {
        return false;
    }
    if (incoming.files.size() == 1 && core::MaterialKinds::ofFile(incoming.files.first()) ==
                                          QLatin1String(core::MaterialKinds::PICTURE)) {
        addPortraitFile(incoming.files.first());
        return true;
    }
    if (incoming.picture.isNull()) {
        return false;
    }
    const QDateTime now = QDateTime::currentDateTime();
    core::NewMaterial material;
    material.title = IncomingMaterials::pictureTitle(now);
    material.fileName = IncomingMaterials::pictureFileName(now);
    material.data = IncomingMaterials::pngOf(incoming.picture);
    addPortrait(material);
    return true;
}

void CardPage::dragEnterEvent(QDragEnterEvent* event) {
    if (m_book.findElement(m_elementId) != nullptr && !m_book.isReadOnly() &&
        IncomingMaterials::of(event->mimeData()).hasMaterials()) {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragEnterEvent(event);
}

void CardPage::dropEvent(QDropEvent* event) {
    if (dropMaterials(IncomingMaterials::of(event->mimeData()), event->position().toPoint())) {
        event->acceptProposedAction();
        return;
    }
    QWidget::dropEvent(event);
}

void CardPage::removePortrait() {
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr || m_book.isReadOnly() || element->card.portraits.isEmpty()) {
        return;
    }
    core::CardData card = element->card;
    card.portraits.removeAt(std::clamp<qsizetype>(m_shownPortrait, 0, card.portraits.size() - 1));
    m_shownPortrait = std::max<qsizetype>(0, m_shownPortrait - 1);
    saveCard(card);
}

}  // namespace kalahari::gui
