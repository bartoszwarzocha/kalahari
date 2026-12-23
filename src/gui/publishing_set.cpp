// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file publishing_set.cpp
/// @brief The set for a publisher of the open book in the program's words

#include "kalahari/gui/publishing_set.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/publishing_texts.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/publishing_names.h"
#include "kalahari/gui/widgets/publishing_set_view.h"

#include <QClipboard>
#include <QGuiApplication>

#include <algorithm>

namespace kalahari::gui {

namespace {

using core::CoverMaterial;
using core::PublishingTexts;

/// Whether @p part is a description or a tagline, which the cover has
bool ofCover(const QString& part) {
    return part == QLatin1String(PublishingTexts::TAGLINE) ||
           part == QLatin1String(PublishingTexts::BLURB);
}

/// The title of version @p element in the list of the versions of its part, with what marks
/// it: chosen for the set, or for the cover
QString versionTitleOf(const core::ProjectElement& element) {
    if (core::ProjectManager::isPublishingText(element)) {
        if (element.publishing.state == QLatin1String(PublishingTexts::CHOSEN)) {
            //: A version of a part of the set for a publisher chosen for the set: %1 its
            //: title. In Polish: %1 ★
            return PublishingSetContents::tr("%1 ★").arg(element.title);
        }
        return element.title;
    }
    if (element.cover.state == QLatin1String(CoverMaterial::CHOSEN)) {
        //: A description or a tagline chosen for the cover, among the versions of its part of
        //: the set for a publisher: %1 its title. In Polish: %1 ★ na okładce
        return PublishingSetContents::tr("%1 ★ on the cover").arg(element.title);
    }
    return element.title;
}

/// The versions of @p part of the set of @p book: those it can have, else the one it has
QList<PublishingSetVersion> versionsOf(const core::ProjectManager& book, const QString& part,
                                       const QString& elementId) {
    QList<PublishingSetVersion> versions;
    if (const core::BookProject* project = book.project()) {
        for (const core::ProjectElement* version :
             PublishingTexts::versionsOf(*project, part, book.book())) {
            versions << PublishingSetVersion{.id = version->id, .title = versionTitleOf(*version)};
        }
    }
    const bool listed = std::ranges::any_of(versions,
                                            [&elementId](const PublishingSetVersion& version) {
                                                return version.id == elementId;
                                            });
    if (!listed) {
        if (const core::ProjectElement* element = book.findElement(elementId)) {
            versions << PublishingSetVersion{.id = element->id, .title = element->title};
        }
    }
    return versions;
}

/// The target length of element @p element of the set in the unit @p words; 0: none
int targetOf(const core::ProjectManager& book, const core::ProjectElement& element, bool words) {
    if (core::ProjectManager::isPublishingText(element)) {
        return book.publishingTargetOf(element.id, words);
    }
    return ofCover(element.cover.part) ? CoverMaterial::targetOf(element.cover, words) : 0;
}

/// Part @p part of the set of @p book as its page shows it
PublishingSetItem itemOf(const core::ProjectManager& book, const core::PublishingSetPart& part) {
    PublishingSetItem item;
    item.part = part.part;
    item.name = PublishingNames::partName(part.part);
    item.elementId = part.elementId;
    item.on = part.on;
    item.fromCover = ofCover(part.part);
    item.italic = part.part == QLatin1String(PublishingTexts::PITCH) ||
                  part.part == QLatin1String(PublishingTexts::TAGLINE);
    item.versions = versionsOf(book, part.part, part.elementId);
    const core::ProjectElement* element = book.findElement(part.elementId);
    if (element == nullptr) {
        return item;
    }
    item.text = book.publishingTextOf(element->id).trimmed();
    const bool words = CoverMaterial::countsWords();
    item.characters = PublishingTexts::lengthOf(item.text, false);
    item.words = PublishingTexts::lengthOf(item.text, true);
    item.target = targetOf(book, *element, words);
    item.length =
        PublishingNames::lengthText(words ? item.words : item.characters, item.target, words);
    return item;
}

}  // namespace

QList<PublishingSetItem> PublishingSetContents::itemsOf(const core::ProjectManager& book) {
    QList<PublishingSetItem> items;
    for (const core::PublishingSetPart& part : book.publishingSetParts()) {
        items << itemOf(book, part);
    }
    return items;
}

QList<core::PublishingSetText> PublishingSetContents::textsOf(const core::ProjectManager& book,
                                                             const core::ProjectBook* volume) {
    QList<core::PublishingSetText> texts;
    for (const core::PublishingSetPart& part : book.publishingSetParts(volume)) {
        if (!part.on || part.elementId.isEmpty()) {
            continue;
        }
        const QString text = book.publishingTextOf(part.elementId).trimmed();
        if (!text.isEmpty()) {
            texts << core::PublishingSetText{.heading = PublishingNames::partName(part.part),
                                             .text = text};
        }
    }
    return texts;
}

QString PublishingSetContents::titleOf(const core::ProjectManager& book,
                                       const core::ProjectBook* volume) {
    const core::ProjectBook* shown = volume != nullptr ? volume : book.book();
    return shown != nullptr ? shown->title : QString();
}

QString PublishingSetContents::aboutOf(const core::ProjectManager& book,
                                       const core::ProjectBook* volume) {
    const core::ProjectBook* shown = volume != nullptr ? volume : book.book();
    return shown != nullptr ? shown->author : QString();
}

QString PublishingSetContents::plainTextOf(const core::ProjectManager& book) {
    return PublishingTexts::setToPlainText(titleOf(book), aboutOf(book), textsOf(book));
}

QString PublishingSetContents::copyAll(const core::ProjectManager& book) {
    if (textsOf(book).isEmpty()) {
        return {};
    }
    QGuiApplication::clipboard()->setText(plainTextOf(book));
    //: The status bar after Copy All of the set for a publisher. In Polish: Skopiowano zestaw
    //: dla wydawnictwa
    return tr("Copied the set for the publisher");
}

bool PublishingSetContents::confirmPoints(const core::ProjectManager& book, QWidget* parent,
                                          bool exporting, QString* back) {
    if (!PublishingTexts::warnsOfPoints()) {
        return true;
    }
    for (const core::PublishingSetPart& part : book.publishingSetParts(nullptr)) {
        if (!part.on || part.elementId.isEmpty() || !PublishingTexts::hasPoints(part.part) ||
            book.publishingTextOf(part.elementId).trimmed().isEmpty()) {
            continue;
        }
        const QList<core::PublishingTemplatePoint> unlinked =
            book.unlinkedPublishingPointsOf(part.elementId);
        if (unlinked.isEmpty()) {
            continue;
        }
        QStringList names;
        for (const core::PublishingTemplatePoint& point : unlinked) {
            names << QStringLiteral("– ") + point.name.text(programLanguage());
        }
        dialogs::MessageDialog dialog(
            dialogs::MessageDialog::Kind::Warning,
            //: The title of the window before the set for a publisher is copied or exported
            //: while its synopsis has points without a fragment. In Polish: Punkty bez
            //: fragmentu w tekście
            tr("Points with No Fragment in the Text"),
            //: In Polish: Streszczenie w zestawie nie ma fragmentów powiązanych z tymi
            //: punktami szablonu:\n\n%1\n\nMożna je dopisać i powiązać (Ctrl+Shift+D) albo
            //: wysłać zestaw tak, jak jest.
            tr("The synopsis of the set has no fragments linked to these points of its "
               "template:\n\n%1\n\nYou can write them and link them (Ctrl+Shift+D) or send "
               "the set as it is.")
                .arg(names.join(QLatin1Char('\n'))),
            parent);
        dialog.setQuestionButtons(exporting
                                      //: In Polish: Eksportuj &mimo to
                                      ? tr("Export &Anyway")
                                      //: In Polish: Kopiuj &mimo to
                                      : tr("Copy &Anyway"),
                                  //: In Polish: &Wróć do streszczenia
                                  tr("&Back to the Synopsis"));
        dialog.setDefaultButton(dialogs::MessageDialog::DefaultButton::Cancel);
        dialog.exec();
        if (dialog.answer() == dialogs::MessageDialog::Answer::Accept) {
            return true;
        }
        if (back != nullptr) {
            *back = part.elementId;
        }
        return false;
    }
    return true;
}

}  // namespace kalahari::gui
