// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_incoming.cpp
/// @brief NavigatorCoordinator: the materials dropped on the Navigator from outside the program or
///        pasted in it – added at once, or each in the Add Element window

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/material_kinds.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/add_target.h"
#include "kalahari/gui/detail/navigator_coordinator_internal.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/new_file_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/material_downloader.h"
#include "kalahari/gui/material_source.h"
#include "kalahari/gui/panels/navigator_panel.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QLatin1String>
#include <QList>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QWidget>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

namespace kalahari::gui {

using navigator::MATERIALS_MESSAGE_MS;

namespace {

/// The kind of materials @p kindId (core::MaterialKinds) of the open book @p book; its first
/// kind of materials when it has not that one or @p kindId is empty; none without any
core::KindRef materialKind(const core::ProjectManager& book, const QString& kindId) {
    const core::BookProject* project = book.project();
    if (project == nullptr) {
        return {};
    }
    core::KindRef first;
    for (const core::KindRef& kind :
         project->kindsIn(core::ProjectManager::installedBookTypes(), core::BookPlace::Workshop)) {
        if (!kind.kind->isMaterial() || !core::ProjectManager::canAdd(kind)) {
            continue;
        }
        if (kind.kind->id == kindId) {
            return kind;
        }
        if (!first) {
            first = kind;
        }
    }
    return first;
}

/// The Add Element window on the Workshop, with the kind @p kind of a material only
AddTarget workshopTarget(const core::KindRef& kind) {
    AddTarget target;
    target.scope = AddTarget::Scope::Workshop;
    target.kinds = {kind};
    target.kind = kind;
    return target;
}

/// A material from outside the program, as it is added at once
struct IncomingMaterial {
    core::NewMaterial material;  ///< What it is
    core::KindRef kind;          ///< Its kind: that of its source, a picture, a web page...
    QString how;                 ///< How the book has it: "a copy of the file in the book"
};

/// The materials of @p incoming added at once to book @p book, linked with @p links: a copy of
/// each file, each address, and the picture saved as a PNG file
QList<IncomingMaterial> materialsOf(const core::ProjectManager& book,
                                    const IncomingMaterials& incoming, const QStringList& links) {
    QList<IncomingMaterial> materials;
    for (const QString& file : incoming.files) {
        core::NewMaterial material;
        material.title = QFileInfo(file).completeBaseName();
        material.filePath = file;
        material.links = links;
        materials << IncomingMaterial{
            .material = std::move(material),
            .kind = materialKind(book, core::MaterialKinds::ofFile(file)),
            //: What a material dropped on the Navigator is. In Polish: kopia pliku w książce
            .how = NavigatorCoordinator::tr("a copy of the file in the book")};
    }
    for (const QUrl& address : incoming.addresses) {
        core::NewMaterial material;
        material.title = titleOfAddress(address);
        material.url = address.toString();
        material.links = links;
        materials << IncomingMaterial{
            .material = std::move(material),
            .kind = materialKind(book, core::MaterialKinds::ofSource(address, QString())),
            .how = core::MaterialKinds::isPictureAddress(address)
                       //: What a material dropped on the Navigator is. In Polish: adres obrazu
                       ? NavigatorCoordinator::tr("the address of a picture")
                       //: What a material dropped on the Navigator is. In Polish: adres strony
                       : NavigatorCoordinator::tr("the address of a page")};
    }
    if (!incoming.picture.isNull()) {
        const QDateTime now = QDateTime::currentDateTime();
        core::NewMaterial material;
        material.title = IncomingMaterials::pictureTitle(now);
        material.fileName = IncomingMaterials::pictureFileName(now);
        material.data = IncomingMaterials::pngOf(incoming.picture);
        material.links = links;
        materials << IncomingMaterial{
            .material = std::move(material),
            .kind = materialKind(book, QString::fromLatin1(core::MaterialKinds::PICTURE)),
            //: In Polish: obraz zapisany w książce
            .how = NavigatorCoordinator::tr("a picture saved in the book")};
    }
    return materials;
}

/// The kind of all @p materials; none when they are of several kinds, or there are none
core::KindRef oneKindOf(const QList<IncomingMaterial>& materials) {
    if (materials.isEmpty() ||
        std::ranges::any_of(materials, [&materials](const IncomingMaterial& each) {
            return each.kind.kind != materials.constFirst().kind.kind;
        })) {
        return {};
    }
    return materials.constFirst().kind;
}

/// The name of @p link, an element or a section of the book @p book, as the Navigator shows it
QString linkName(const core::ProjectManager& book, const QString& link) {
    if (const core::ProjectElement* element = book.findElement(link)) {
        return element->title;
    }
    const core::BookProject* project = book.project();
    const std::optional<core::BookPlace> section =
        project != nullptr ? project->linkedSection(link) : std::nullopt;
    return section && book.book() != nullptr ? book.book()->sectionName(*section) : link;
}

/// What the status bar says after the materials @p added were added to book @p book at once,
/// linked with @p links
QString addedMessage(const core::ProjectManager& book, const QList<IncomingMaterial>& added,
                     const QStringList& links) {
    const core::KindRef kind = oneKindOf(added);
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(kind)}};
    const QString linked = links.isEmpty() ? QString() : linkName(book, links.constFirst());
    if (added.size() == 1) {
        const IncomingMaterial& one = added.constFirst();
        if (linked.isEmpty()) {
            //: %1: the title, %2: what it is, e.g. "a copy of the file in the book".
            //: In Polish: Dodano {kind:accusative}: %1 – %2
            return core::fillWords(NavigatorCoordinator::tr("{Kind} added: %1 – %2"), nouns)
                .arg(one.material.title, one.how);
        }
        //: %1: the title, %2: what it is, e.g. "a copy of the file in the book", %3: the
        //: element or the section it is linked with. In Polish: Dodano
        //: {kind:accusative}: %1 – %2, powiązan{kind:m=y|f=a|n=e|p=e} z „%3”
        return core::fillWords(
                   NavigatorCoordinator::tr(R"({Kind} added: %1 – %2, linked with "%3")"), nouns)
            .arg(one.material.title, one.how, linked);
    }
    // The group they went to: that of their kind, or Materials for several kinds
    QStringList titles;
    for (const IncomingMaterial& each : added) {
        titles << each.material.title;
    }
    const QString groupName = kind ? kind.kind->plural.text(programLanguage())
                                   //: The node of the Navigator with the materials of several
                                   //: kinds added at once. In Polish: Materiały
                                   : NavigatorCoordinator::tr("Materials");
    if (linked.isEmpty()) {
        //: %1: the group of the materials in the Navigator, %2: their titles. In Polish:
        //: Dodano do grupy „%1”: %2
        return NavigatorCoordinator::tr(R"(Added to "%1": %2)")
            .arg(groupName, titles.join(QStringLiteral(", ")));
    }
    //: %1: the group of the materials in the Navigator, %2: their titles, %3: the
    //: element or the section they are linked with. In Polish: Dodano do grupy „%1”:
    //: %2; wszystkie powiązane z „%3”
    return NavigatorCoordinator::tr(R"(Added to "%1": %2; all linked with "%3")")
        .arg(groupName, titles.join(QStringLiteral(", ")), linked);
}

/// How the material @p material is named when it could not be added: its file, else its
/// address, else its title
QString failedName(const core::NewMaterial& material) {
    if (!material.filePath.isEmpty()) {
        return QDir::toNativeSeparators(material.filePath);
    }
    return !material.url.isEmpty() ? material.url : material.title;
}

/// The writer is told that the materials @p failed could not be added
void sayNotAdded(QWidget* window, const QList<IncomingMaterial>& failed) {
    QStringList names;
    for (const IncomingMaterial& each : failed) {
        names << failedName(each.material);
    }
    const core::KindRef kind = oneKindOf(failed);
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(kind)}};
    dialogs::MessageDialog::warning(
        window,
        kind ? core::fillWords(NavigatorCoordinator::tr("Add {Kind} Failed"), nouns)
             //: The title of the message about materials of several kinds that could not be
             //: added. In Polish: Nie udało się dodać materiałów
             : NavigatorCoordinator::tr("Add Materials Failed"),
        //: %1: the files or the addresses, one in a line. In Polish: Nie udało się dodać
        //: do książki:\n%1\nSzczegóły są w dzienniku programu.
        NavigatorCoordinator::tr(
            "These could not be added to the book:\n%1\nThe program's log has the details.")
            .arg(navigator::listLines(names)));
}

}  // namespace

void NavigatorCoordinator::onRequestAddMaterials(const IncomingMaterials& incoming,
                                                 const QString& link) {
    if (!m_book.canChange() || !materialKind(m_book, QString())) {
        core::Logger::getInstance().warn("NavigatorCoordinator: No materials can be added now");
        return;
    }
    if (!incoming.hasMaterials()) {
        //: Ctrl+V in the Navigator with a text on the clipboard. In Polish: W schowku nie ma
        //: pliku, adresu internetowego ani obrazu, więc niczego nie dodano.
        m_statusBar->showMessage(tr("The clipboard has no file, web address or picture, so "
                                    "nothing was added."),
                                 MATERIALS_MESSAGE_MS);
        return;
    }
    const QStringList links = link.isEmpty() ? QStringList() : QStringList{link};
    if (NavigatorPanel::quickMaterials() == QLatin1String("window")) {
        addEachWithWindow(incoming, links);
    } else {
        addAtOnce(incoming, links);
    }
}

void NavigatorCoordinator::addEachWithWindow(const IncomingMaterials& incoming,
                                             const QStringList& links) {
    // Each of them in the Add Element window, filled and on its kind; Cancel stops the rest
    for (const QString& file : incoming.files) {
        const core::KindRef kind = materialKind(m_book, core::MaterialKinds::ofFile(file));
        if (!addWithWindow(workshopTarget(kind), [&file, &links](dialogs::NewFileDialog& dialog) {
                dialog.setMaterialFile(file);
                dialog.setMaterialLinks(links);
            })) {
            return;
        }
    }
    for (const QUrl& address : incoming.addresses) {
        const core::KindRef kind =
            materialKind(m_book, core::MaterialKinds::ofSource(address, QString()));
        if (!addWithWindow(workshopTarget(kind),
                           [&address, &links](dialogs::NewFileDialog& dialog) {
                               dialog.setMaterialAddress(address);
                               dialog.setMaterialLinks(links);
                           })) {
            return;
        }
    }
    if (!incoming.picture.isNull()) {
        const core::KindRef kind =
            materialKind(m_book, QString::fromLatin1(core::MaterialKinds::PICTURE));
        addWithWindow(workshopTarget(kind), [&incoming, &links](dialogs::NewFileDialog& dialog) {
            dialog.setMaterialPicture(incoming.picture);
            dialog.setMaterialLinks(links);
        });
    }
}

void NavigatorCoordinator::addAtOnce(const IncomingMaterials& incoming,
                                     const QStringList& links) {
    auto& logger = core::Logger::getInstance();
    const bool downloads = MaterialDownloader::policy() == MaterialDownloader::Policy::Always;
    QList<IncomingMaterial> added;
    QStringList addedIds;
    QList<IncomingMaterial> failed;
    for (const IncomingMaterial& each : materialsOf(m_book, incoming, links)) {
        const QString elementId = m_book.addMaterial(each.material, each.kind);
        if (elementId.isEmpty()) {
            failed << each;
            continue;
        }
        logger.info("NavigatorCoordinator: Material added at once: '{}' (id={})",
                    each.material.title.toStdString(), elementId.toStdString());
        added << each;
        addedIds << elementId;
        if (downloads && !each.material.url.isEmpty()) {
            download(elementId, false);
        }
    }

    if (!added.isEmpty()) {
        // The Navigator shows the new materials, and the Properties panel the last one
        refreshNavigator();
        for (const QString& elementId : std::as_const(addedIds)) {
            m_navigatorPanel->revealElement(elementId);
        }
        m_statusBar->showMessage(addedMessage(m_book, added, links), MATERIALS_MESSAGE_MS);
        emit documentModified();
    }
    if (!failed.isEmpty()) {
        sayNotAdded(qobject_cast<QWidget*>(parent()), failed);
    }
}

} // namespace kalahari::gui
