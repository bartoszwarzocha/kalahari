// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file publishing_card_versions.cpp
/// @brief The card For Publishers: the versions of the part chosen - their list, their
///        commands and menu, a version opened, added, put in the set or rejected

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/publishing_texts.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/panels/detail/publishing_card_internal.h"
#include "kalahari/gui/panels/publishing_card_panel.h"
#include "kalahari/gui/panels/publishing_text_box.h"
#include "kalahari/gui/publishing_names.h"
#include "kalahari/gui/publishing_set.h"
#include "kalahari/gui/widgets/publishing_set_view.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QFont>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMap>
#include <QMenu>
#include <QPoint>
#include <QPushButton>
#include <QRect>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QString>
#include <QTimer>
#include <QToolButton>

#include <optional>

namespace kalahari::gui {

using publishing_card::EDITOR_PAGE;
using publishing_card::EMPTY_PAGE;
using publishing_card::ID_ROLE;
using publishing_card::ofCover;
using publishing_card::OUTSIDE_PAGE;
using publishing_card::PREVIEW_PAGE;
using publishing_card::VERSIONS_PAGE;

namespace {

using core::PublishingTexts;

/// Whether @p event is the key of a menu: the menu key or Shift+F10
bool isMenuKey(const QKeyEvent& event) {
    return event.key() == Qt::Key_Menu ||
           (event.key() == Qt::Key_F10 && event.modifiers() == Qt::ShiftModifier);
}

/// Whether @p version (a text for publishers or a material of the cover) is rejected
bool isRejected(const core::ProjectElement& version) {
    if (core::ProjectManager::isPublishingText(version)) {
        return version.publishing.state == QLatin1String(PublishingTexts::REJECTED);
    }
    return version.cover.state == QLatin1String(core::CoverMaterial::REJECTED);
}

}  // namespace

// =============================================================================
// The versions
// =============================================================================

void PublishingCardPanel::fillVersions() {
    m_loading = true;
    m_versions->clear();
    const core::BookProject* project = m_book.project();
    const QString inSet = versionInSet();
    if (project != nullptr) {
        for (const core::ProjectElement* version :
             PublishingTexts::versionsOf(*project, m_part, m_book.book())) {
            addVersionItem(*version, inSet);
        }
    }
    // The note about the author: the one of the back part, which the set has
    if (m_versions->count() == 0 && !inSet.isEmpty()) {
        if (const core::ProjectElement* element = m_book.findElement(inSet)) {
            auto* item = new QListWidgetItem(tr("%1 ★").arg(element->title), m_versions);
            item->setData(ID_ROLE, element->id);
        }
    }
    const int row = rowOfVersion(m_versionId.isEmpty() ? inSet : m_versionId);
    m_versions->setCurrentRow(row);
    m_loading = false;
    openVersion(row >= 0 ? m_versions->item(row)->data(ID_ROLE).toString() : QString());
}

QString PublishingCardPanel::versionInSet() const {
    QString inSet;
    for (const core::PublishingSetPart& each : m_book.publishingSetParts()) {
        if (each.part == m_part) {
            inSet = each.elementId;
        }
    }
    return inSet;
}

void PublishingCardPanel::addVersionItem(const core::ProjectElement& version,
                                         const QString& inSet) {
    auto* item = new QListWidgetItem(version.title, m_versions);
    item->setData(ID_ROLE, version.id);
    if (version.id == inSet) {
        //: A version in the set on the card For Publishers: %1 its title. In Polish:
        //: %1 ★
        item->setText(tr("%1 ★").arg(version.title));
        //: For screen readers. In Polish: w zestawie
        item->setData(Qt::AccessibleDescriptionRole, tr("in the set"));
    }
    if (isRejected(version)) {
        QFont struck = item->font();
        struck.setStrikeOut(true);
        item->setFont(struck);
        //: For screen readers. In Polish: odrzucona
        item->setData(Qt::AccessibleDescriptionRole, tr("rejected"));
    }
    if (writtenHere() && !m_book.isReadOnly()) {
        item->setFlags(item->flags() | Qt::ItemIsEditable);
    }
}

int PublishingCardPanel::rowOfVersion(const QString& elementId) const {
    for (int i = 0; i < m_versions->count(); ++i) {
        if (m_versions->item(i)->data(ID_ROLE).toString() == elementId) {
            return i;
        }
    }
    return m_versions->count() > 0 ? 0 : -1;
}

bool PublishingCardPanel::showVersion(const QString& elementId, bool keys) {
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element == nullptr) {
        return false;
    }
    QString part = element->publishing.part;
    if (part.isEmpty() && ofCover(element->cover.part)) {
        part = element->cover.part;
    }
    if (part.isEmpty()) {
        for (const core::PublishingSetPart& each : m_book.publishingSetParts()) {
            if (each.elementId == elementId) {
                part = each.part;
            }
        }
    }
    if (part.isEmpty()) {
        return false;
    }
    showPreview(false);
    fillTiles();
    if (part != m_part) {
        saveNow();
        m_part = part;
        markTiles();
    }
    m_versionId = elementId;
    fillVersions();
    updateCommands();
    if (keys) {
        if (writtenHere()) {
            getBookEditor()->setFocus(Qt::OtherFocusReason);
        } else {
            m_versions->setFocus(Qt::OtherFocusReason);
        }
    }
    return true;
}

void PublishingCardPanel::refresh() {
    if (!m_book.isProjectOpen()) {
        return;
    }
    // The version shown may be gone
    if (!m_versionId.isEmpty() && m_book.findElement(m_versionId) == nullptr) {
        m_versionId.clear();
        setProperty("elementId", QString());
    }
    fillTiles();
    if (!m_order.contains(m_part)) {
        m_part = m_order.value(0);
        markTiles();
    }
    const bool keys = m_versions->hasFocus();
    fillVersions();
    if (keys) {
        m_versions->setFocus(Qt::OtherFocusReason);
    }
    if (m_preview->isVisible()) {
        showPreview(true);
    }
    updateCommands();
}

void PublishingCardPanel::openVersion(const QString& elementId) {
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element != nullptr && elementId == m_versionId &&
        property("elementId").toString() == elementId) {
        reopenVersion(*element);
        return;
    }
    saveNow();
    if (element == nullptr) {
        m_versionId.clear();
        m_data = core::PublishingData{};
        setProperty("elementId", QString());
        showNoVersion();
    } else {
        m_versionId = elementId;
        m_data = element->publishing;
        const bool here = core::ProjectManager::isPublishingText(*element);
        // The tab is the editor of the version written here, for Save, spelling and the menus
        setProperty("elementId", here ? elementId : QString());
        if (here) {
            showWrittenVersion(elementId);
        } else {
            showOutsideVersion(elementId);
        }
    }
    updateManualNote();
    updateCommands();
    emit versionShown(m_versionId);
}

void PublishingCardPanel::reopenVersion(const core::ProjectElement& element) {
    // The same version: its data again (with the fields typed and not yet saved), the text as
    // it is; another template has other fields
    const QString shownTemplate = m_data.templateId;
    const QString shownPattern = m_fieldsPattern;
    const QMap<QString, QString> typed = m_data.fields;
    m_data = element.publishing;
    if (m_fieldsTimer->isActive()) {
        m_data.fields = typed;
    }
    const std::optional<core::PublishingTemplate> templ = currentTemplate();
    const QString pattern = templ ? templ->pattern.text(m_book.bookLanguage()) : QString();
    if (writtenHere() && (shownTemplate != m_data.templateId || shownPattern != pattern)) {
        buildFields();
        if (!m_data.manual) {
            compose();
        }
    }
    if (writtenHere()) {
        m_textBox->showText(element.id, getBookEditor());
    }
    updateManualNote();
    updateCommands();
}

void PublishingCardPanel::showWrittenVersion(const QString& elementId) {
    // A text with changes not saved (Replace All in Book) has them in the editor, saved. Read
    // before its file: loading the file makes the book forget them
    const bool unsaved = m_book.hasUnsavedText(elementId);
    const QString unsavedText = unsaved ? m_book.chapterText(elementId) : QString();
    m_loading = true;
    setContent(m_book.loadChapterContent(elementId));
    if (unsaved) {
        getBookEditor()->replaceWithKml(unsavedText);
    }
    getBookEditor()->setReadOnly(m_book.isReadOnly());
    setImagesFolder(m_book.imagesBaseFolder());
    m_loading = false;
    m_textStack->setCurrentIndex(EDITOR_PAGE);
    buildFields();
    m_textBox->showText(elementId, getBookEditor());
    if (unsaved) {
        saveNow();
    }
}

void PublishingCardPanel::renameVersion(const QString& elementId, const QString& title) {
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element == nullptr || title.isEmpty() || title == element->title) {
        return;
    }
    if (m_book.renameElement(elementId, title)) {
        emit titleChanged(elementId);
    }
}

void PublishingCardPanel::showOutsideVersion(const QString& elementId) {
    m_textBox->showText(QString(), nullptr);
    m_textStack->setCurrentIndex(OUTSIDE_PAGE);
    m_outsideText->setText(m_book.publishingTextOf(elementId).trimmed());
    if (ofCover(m_part)) {
        //: Over a tagline or a description on the card For Publishers. In Polish:
        //: Pochodzi z Okładki – tam się go zmienia.
        m_outsideSource->setText(tr("It comes from the Cover – it is changed there."));
        //: In Polish: Pokaż w &Okładce
        m_outsideButton->setText(tr("Show in the &Cover"));
    } else {
        //: Over the note about the author on the card For Publishers. In Polish:
        //: Pochodzi z sekcji końcowej książki – tam się ją zmienia.
        m_outsideSource->setText(
            tr("It comes from the back part of the book – it is changed there."));
        //: In Polish: &Otwórz
        m_outsideButton->setText(tr("&Open"));
    }
}

void PublishingCardPanel::showNoVersion() {
    m_textBox->showText(QString(), nullptr);
    m_textStack->setCurrentIndex(EMPTY_PAGE);
    m_emptyText->setText(
        writtenHere()
            //: A part of the set without versions on the card For Publishers. In
            //: Polish: Ta część nie ma jeszcze wersji. Insert albo „Nowa wersja”
            //: dodaje pierwszą.
            ? tr("This part has no version yet. Insert or New Version adds the first.")
            //: In Polish: Ta część nie ma jeszcze tekstu.
            : tr("This part has no text yet."));
}

bool PublishingCardPanel::versionKey(const QKeyEvent& event) {
    const bool none = event.modifiers() == Qt::NoModifier || event.modifiers() == Qt::KeypadModifier;
    if (isMenuKey(event)) {
        const QListWidgetItem* item = m_versions->currentItem();
        const QRect rect = item != nullptr ? m_versions->visualItemRect(item) : QRect();
        showVersionMenu(m_versions->viewport()->mapToGlobal(rect.bottomLeft()));
        return true;
    }
    if (!none) {
        return false;
    }
    switch (event.key()) {
    case Qt::Key_Space:
        toggleVersionInSet();
        return true;
    case Qt::Key_Insert:
        addVersion(false);
        return true;
    case Qt::Key_Delete:
        if (writtenHere() && !m_versionId.isEmpty() && !m_book.isReadOnly()) {
            emit requestDelete(m_versionId);
        }
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (m_textStack->currentIndex() == EDITOR_PAGE) {
            getBookEditor()->setFocus(Qt::OtherFocusReason);
        } else if (m_textStack->currentIndex() == OUTSIDE_PAGE) {
            m_outsideButton->setFocus(Qt::OtherFocusReason);
        }
        return true;
    case Qt::Key_Escape:
        if (m_tiles.contains(m_part)) {
            m_tiles.value(m_part)->setFocus(Qt::OtherFocusReason);
            return true;
        }
        return false;
    default:
        return false;
    }
}

QString PublishingCardPanel::addVersion(bool copy) {
    if (!writtenHere() || m_book.isReadOnly()) {
        if (!m_book.isReadOnly()) {
            //: Insert on a tagline or a description on the card For Publishers. In Polish:
            //: Hasło i opis pisze się w Okładce.
            emit statusMessage(tr("A tagline and a description are written in the Cover."));
        }
        return {};
    }
    saveNow();
    // What the copy takes, before the book has one more element
    const core::ProjectElement* source = copy ? m_book.findElement(m_versionId) : nullptr;
    if (copy && source == nullptr) {
        return {};
    }
    const core::PublishingData sourceData =
        source != nullptr ? source->publishing : core::PublishingData{};
    const QString sourceText = source != nullptr ? m_book.chapterText(source->id) : QString();
    QString title = PublishingNames::newTitle(m_book, m_part);
    if (source != nullptr) {
        //: The title of a copy of a version on the card For Publishers: %1 its title. In
        //: Polish: %1 – kopia
        title = tr("%1 – copy").arg(source->title);
    }
    QString id = m_book.addPublishingText(
        m_part, source != nullptr ? sourceData.templateId : m_data.templateId, title);
    if (id.isEmpty()) {
        return {};
    }
    if (copy) {
        // The copy has the text and what the version says, as a draft
        core::PublishingData copied = sourceData;
        copied.state.clear();
        m_book.setPublishing(id, copied);
        m_book.setChapterContent(id, sourceText);
        m_book.saveChapterContent(id);
    }
    emit publishingChanged(id);
    showVersion(id, true);
    showSaved();
    return id;
}

void PublishingCardPanel::toggleVersionInSet() {
    if (m_versionId.isEmpty() || m_book.isReadOnly()) {
        return;
    }
    saveNow();
    bool inSet = false;
    bool picked = false;
    for (const core::PublishingSetPart& each : m_book.publishingSetParts()) {
        if (each.part == m_part && each.elementId == m_versionId) {
            inSet = true;
            picked = each.picked;
        }
    }
    const core::ProjectElement* element = m_book.findElement(m_versionId);
    bool done = false;
    if (!inSet && element != nullptr && core::ProjectManager::isPublishingText(*element)) {
        // Chosen for the set, in place of the version chosen before
        done = m_book.setPublishingState(m_versionId,
                                         QString::fromLatin1(PublishingTexts::CHOSEN));
    } else if (!inSet) {
        done = m_book.pickForPublishingSet(m_versionId);
    } else if (picked) {
        core::PublishingSet set = m_book.publishingSet();
        set.picks.remove(m_part);
        done = m_book.setPublishingSet(set);
    } else if (element != nullptr && core::ProjectManager::isPublishingText(*element)) {
        // Chosen for the set: a draft again
        done = m_book.setPublishingState(m_versionId, QString());
    }
    if (done) {
        emit publishingChanged(m_versionId);
        showSaved();
    }
    refresh();
}

void PublishingCardPanel::toggleRejected() {
    const core::ProjectElement* element = m_book.findElement(m_versionId);
    if (element == nullptr || !core::ProjectManager::isPublishingText(*element) ||
        m_book.isReadOnly()) {
        return;
    }
    const bool rejected = element->publishing.state == QLatin1String(PublishingTexts::REJECTED);
    if (m_book.setPublishingState(m_versionId, rejected
                                                   ? QString()
                                                   : QString::fromLatin1(PublishingTexts::REJECTED))) {
        emit publishingChanged(m_versionId);
        showSaved();
    }
    refresh();
}

void PublishingCardPanel::copyText() {
    const QString text = m_textStack->currentIndex() == EDITOR_PAGE
                             ? getBookEditor()->plainText().trimmed()
                             : m_outsideText->text();
    if (text.isEmpty()) {
        return;
    }
    QApplication::clipboard()->setText(text);
    //: The status bar after Copy the Text on the card For Publishers. In Polish: Tekst
    //: skopiowany do schowka
    emit statusMessage(tr("The text is copied to the clipboard"));
}

void PublishingCardPanel::showVersionMenu(const QPoint& globalPos) {
    if (m_versionId.isEmpty()) {
        return;
    }
    QMenu menu(this);
    fillVersionMenu(menu);
    menu.exec(globalPos);
}

void PublishingCardPanel::fillVersionMenu(QMenu& menu) {
    const bool readOnly = m_book.isReadOnly();
    auto& art = core::ArtProvider::getInstance();
    //: The menu of a version on the card For Publishers. In Polish: Wybierz do &zestawu
    QAction* choose = menu.addAction(art.getIcon(QStringLiteral("cover.choose")),
                                     tr("Choose for the &Set"));
    choose->setEnabled(!readOnly);
    connect(choose, &QAction::triggered, this, &PublishingCardPanel::toggleVersionInSet);
    if (writtenHere()) {
        const bool rejected = m_data.state == QLatin1String(PublishingTexts::REJECTED);
        QAction* reject = menu.addAction(art.getIcon(QStringLiteral("cover.reject")),
                                         rejected
                                             //: In Polish: Przywróć jako &roboczą
                                             ? tr("Restore as a &Draft")
                                             //: In Polish: &Odrzuć
                                             : tr("&Reject"));
        reject->setEnabled(!readOnly);
        connect(reject, &QAction::triggered, this, &PublishingCardPanel::toggleRejected);
        //: In Polish: Zmień &nazwę (F2)
        QAction* rename = menu.addAction(art.getIcon(QStringLiteral("edit.rename")),
                                         tr("Re&name (F2)"));
        rename->setEnabled(!readOnly);
        connect(rename, &QAction::triggered, this, [this]() {
            if (QListWidgetItem* item = m_versions->currentItem()) {
                m_versions->editItem(item);
            }
        });
        //: In Polish: &Kopia wersji
        QAction* copy = menu.addAction(art.getIcon(QStringLiteral("edit.copy")),
                                       tr("Cop&y of the Version"));
        copy->setEnabled(!readOnly);
        connect(copy, &QAction::triggered, this, [this]() { addVersion(true); });
    }
    //: In Polish: Kopiuj &tekst
    QAction* copyText = menu.addAction(art.getIcon(QStringLiteral("edit.copy")),
                                       tr("Copy the &Text"));
    connect(copyText, &QAction::triggered, this, &PublishingCardPanel::copyText);
    if (ofCover(m_part)) {
        menu.addSeparator();
        //: In Polish: Pokaż w &Okładce
        QAction* cover = menu.addAction(art.getIcon(QStringLiteral("material.cover")),
                                        tr("Show in the &Cover"));
        connect(cover, &QAction::triggered, this,
                [this]() { emit requestShowInCover(m_versionId); });
    }
    if (writtenHere()) {
        menu.addSeparator();
        //: In Polish: &Usuń (Delete)
        QAction* remove = menu.addAction(art.getIcon(QStringLiteral("edit.delete")),
                                         tr("&Delete (Delete)"));
        remove->setEnabled(!readOnly);
        connect(remove, &QAction::triggered, this,
                [this]() { emit requestDelete(m_versionId); });
    }
}

void PublishingCardPanel::updateCommands() {
    const bool readOnly = m_book.isReadOnly();
    const bool here = writtenHere();
    const bool version = !m_versionId.isEmpty();
    m_buttons.value(QStringLiteral("new"))->setEnabled(here && !readOnly);
    m_buttons.value(QStringLiteral("copy"))->setEnabled(here && version && !readOnly);
    m_buttons.value(QStringLiteral("choose"))->setEnabled(version && !readOnly);
    m_buttons.value(QStringLiteral("reject"))->setEnabled(here && version && !readOnly);
    m_buttons.value(QStringLiteral("copyText"))->setEnabled(version);
    const qsizetype index = m_order.indexOf(m_part);
    m_buttons.value(QStringLiteral("earlier"))->setEnabled(!readOnly && index > 0);
    m_buttons.value(QStringLiteral("later"))
        ->setEnabled(!readOnly && index >= 0 && index + 1 < m_order.size());
    m_buttons.value(QStringLiteral("undo"))->setEnabled(here && version && !readOnly);
    m_buttons.value(QStringLiteral("redo"))->setEnabled(here && version && !readOnly);
    if (QToolButton* reject = m_buttons.value(QStringLiteral("reject"))) {
        const bool rejected = m_data.state == QLatin1String(PublishingTexts::REJECTED);
        reject->setToolTip(rejected ? tr("Restore as a &Draft").remove(QLatin1Char('&'))
                                    : tr("Reject"));
    }
}

void PublishingCardPanel::showPreview(bool shown) {
    QToolButton* button = m_buttons.value(QStringLiteral("preview"));
    if (button != nullptr && button->isChecked() != shown) {
        const QSignalBlocker blocker(button);
        button->setChecked(shown);
    }
    if (shown) {
        saveNow();
        m_preview->setHeader(PublishingSetContents::titleOf(m_book),
                             PublishingSetContents::aboutOf(m_book));
        m_preview->setItems(PublishingSetContents::itemsOf(m_book));
        m_preview->setCurrent(m_part);
    }
    m_body->setCurrentIndex(shown ? PREVIEW_PAGE : VERSIONS_PAGE);
}

}  // namespace kalahari::gui
