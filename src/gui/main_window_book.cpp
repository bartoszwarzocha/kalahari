// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_book.cpp
/// @brief The Book menu of the book window: adding to the book, its volumes, the commands of
///        the modules and the properties of the book, enabled while the book can be changed

#include "kalahari/gui/main_window.h"

#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/spread.h"
#include "kalahari/core/window_editor_provider.h"
#include "kalahari/gui/add_target.h"
#include "kalahari/gui/book_export_coordinator.h"
#include "kalahari/gui/chapter_break_coordinator.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/detail/call_on.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/document_coordinator.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/plugin_coordinator.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/utils/access_keys.h"
#include "kalahari/gui/utils/document_commands.h"
#include "kalahari/gui/utils/panel_toggle.h"

#include <algorithm>
#include <array>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>

namespace kalahari::gui {

namespace {

/// The commands of the Book menu that add an element of a kind of the Workshop, with the id of
/// the kind in the base package
constexpr std::array WORKSHOP_COMMANDS = {
    std::pair{"book.newCharacter", "character"}, std::pair{"book.newLocation", "location"},
    std::pair{"book.newItem", "item"},           std::pair{"book.newMindMap", "mindmap"},
    std::pair{"book.newTimeline", "timeline"},
};

/// The kind @p kindId of the Workshop of the base package; none when the program has none
core::KindRef workshopKind(const QString& kindId) {
    return core::ProjectManager::installedBookTypes().findKind(
        QString::fromLatin1(core::ProjectManager::BASE_PACKAGE), kindId);
}

/// Command @p commandId is enabled when command @p like is, greyed out for the same reason
/// Why a command that changes @p book is greyed out: the book is open read-only; empty when it
/// is not
QString whyReadOnly(const core::ProjectManager& book) {
    return book.isProjectOpen() && book.isReadOnly() ? readOnlyReason() : QString();
}

void enableLike(CommandRegistry& registry, const std::string& commandId,
                const std::string& like) {
    Command* command = registry.getCommand(commandId);
    const Command* model = registry.getCommand(like);
    if (command != nullptr && model != nullptr) {
        command->isEnabled = model->isEnabled;
        command->disabledReason = model->disabledReason;
    }
}

} // namespace

void MainWindow::setBookCallbacks(CommandCallbacks& callbacks) {
    // Book commands: Add... for what is in front, a main text of the book (a chapter, a
    // story...) placed in the window of adding it, and the book's properties
    callbacks.onAddElement =
        callOn(m_navigatorCoordinator, &NavigatorCoordinator::onRequestAddHere);
    callbacks.onNewChapter =
        callOn(m_navigatorCoordinator, &NavigatorCoordinator::onRequestNewChapter);
    callbacks.onNewSpread =
        callOn(m_navigatorCoordinator, &NavigatorCoordinator::onRequestNewSpread);
    // A new book of the series, or the second volume that makes a book a series
    callbacks.onNewVolume =
        callOn(m_navigatorCoordinator, &NavigatorCoordinator::onRequestNewVolume);
    callbacks.onJoinVolume = [this]() { joinBookAsVolume(); };
    // The kinds of the Workshop, each by its name: its small window, a card at once
    callbacks.onNewWorkshopElement = [this](const QString& kindId) {
        if (m_navigatorCoordinator == nullptr) {
            return;
        }
        AddTarget target;
        target.scope = AddTarget::Scope::Workshop;
        target.kind = workshopKind(kindId);
        target.byName = true;
        m_navigatorCoordinator->onRequestAdd(target);
    };
    callbacks.onBookProperties = [this]() { showBookProperties(); };
}

int MainWindow::registerModuleCommands() {
    int count = 0;
    // The commands of the modules (New Relation Map... of the mind maps) in the Book menu
    for (const std::shared_ptr<core::IWindowEditorProvider>& provider :
         core::windowEditorProviders()) {
        for (const core::WindowEditorCommand& moduleCommand : provider->commands()) {
            Command command;
            command.id = moduleCommand.id;
            command.menuText = moduleCommand.menuText.toStdString();
            command.label = withoutAccessKey(moduleCommand.menuText).toStdString();
            command.tooltip = command.label;
            command.category = "BOOK";
            command.menuPath = "BOOK/" + command.label;
            command.menuOrder = moduleCommand.menuOrder;
            command.phase = 1;
            command.execute = [this, id = moduleCommand.id]() {
                if (m_navigatorCoordinator != nullptr) {
                    m_navigatorCoordinator->runWindowEditorCommand(id);
                }
            };
            // As New Mind Map...: in a book that can be changed and adds the kinds of the module
            command.isEnabled = [this, editorId = provider->editorId()]() {
                const auto& projects = book();
                if (!projects.canChange()) {
                    return false;
                }
                const QList<core::KindRef> offered = projects.kindsFor(core::BookPlace::Workshop);
                return std::ranges::any_of(offered,
                                   [&editorId](const core::KindRef& kind) {
                                       return kind && kind.kind->editor == editorId &&
                                              core::ProjectManager::canAdd(kind);
                                   });
            };
            commands().registerCommand(command);
            ++count;
        }
    }
    return count;
}

void MainWindow::bindBookCommands() {
    CommandRegistry& registry = commands();
    // The Book menu works with a book open, and changes it: over a book open read-only it is
    // greyed out, its tooltips and the status bar saying why. New Chapter... also needs a kind
    // of text the body of the book can have (see updateBookCommands())
    const auto canChange = [this]() { return book().canChange(); };
    const auto readOnly = [this]() { return whyReadOnly(book()); };
    if (auto* newText = registry.getCommand("book.newChapter")) {
        newText->isEnabled = [this]() {
            const auto& projects = book();
            return projects.canChange()
                   && static_cast<bool>(projects.chapterKindFor(core::BookPlace::Main));
        };
        newText->disabledReason = readOnly;
    }
    // New Spread... in a book whose type can have spreads in its body
    if (auto* newSpread = registry.getCommand("book.newSpread")) {
        newSpread->isEnabled = [this]() {
            const auto& projects = book();
            const core::BookProject* project = projects.project();
            if (project == nullptr || projects.isReadOnly()) {
                return false;
            }
            const QList<core::KindRef> kinds =
                project->kindsIn(core::ProjectManager::installedBookTypes(), core::BookPlace::Main);
            return std::ranges::any_of(kinds, [](const core::KindRef& kind) {
                return kind.kind->editor == QLatin1String(core::SpreadData::EDITOR);
            });
        };
        newSpread->disabledReason = readOnly;
    }
    if (auto* properties = registry.getCommand("book.properties")) {
        properties->isEnabled = canChange;
        properties->disabledReason = readOnly;
    }
    // A new volume and a book joined as a volume, as the properties of the book: in a book
    // that can be changed
    enableLike(registry, "book.newVolume", "book.properties");
    enableLike(registry, "book.joinVolume", "book.newVolume");
    // Add... adds to the book open, after the element in front or anywhere in it; it leads the
    // menu, in bold, as in the menus of the Navigator
    if (auto* add = registry.getCommand("book.addElement")) {
        add->isEnabled = canChange;
        add->disabledReason = readOnly;
        if (QAction* action = registry.getAction(std::string("book.addElement"))) {
            QFont bold = action->font();
            bold.setBold(true);
            action->setFont(bold);
        }
    }
    bindWorkshopCommands();
}

void MainWindow::bindWorkshopCommands() {
    // The kinds of the Workshop wait for their editors, saying so: "The program does not have
    // an editor for the character yet."
    for (const auto& [commandId, kindId] : WORKSHOP_COMMANDS) {
        Command* command = commands().getCommand(commandId);
        if (command == nullptr) {
            continue;
        }
        const QString kindName = QString::fromLatin1(kindId);
        command->isEnabled = [this, kindName]() {
            const auto& projects = book();
            const core::KindRef kind = workshopKind(kindName);
            const QList<core::KindRef> offered =
                projects.isProjectOpen() ? projects.kindsFor(core::BookPlace::Workshop)
                                         : QList<core::KindRef>{};
            return kind && core::ProjectManager::canAdd(kind) && !projects.isReadOnly() &&
                   std::ranges::any_of(offered, [&kind](const core::KindRef& other) {
                       return other.kind == kind.kind;
                   });
        };
        command->disabledReason = [this, kindName]() {
            const core::KindRef kind = workshopKind(kindName);
            if (kind && !core::ProjectManager::canAdd(kind)) {
                //: The tooltip of a greyed command of the Book menu that adds an element of a
                //: kind of the Workshop, e.g. New Character.... In Polish: Program nie ma
                //: jeszcze edytora {kind:genitive}.
                return core::fillWords(
                    tr("The program does not have an editor for the {kind} yet."),
                    {{QStringLiteral("kind"), wordsOf(kind)}});
            }
            return whyReadOnly(book());
        };
    }
}

void MainWindow::updateBookCommands() {
    auto& registry = commands();
    // The new text and the break between texts are named after the texts of the book: "New
    // Story..." and "Story Break" in a collection of short stories, "New Chapter..." without
    // a book
    const auto& projects = book();
    const core::KindRef kind = projects.isProjectOpen()
                                   ? projects.chapterKindFor(core::BookPlace::Main)
                                   : core::KindRef{};
    const auto rename = [&registry](const std::string& commandId, const QString& menuText) {
        Command* command = registry.getCommand(commandId);
        if (command == nullptr) {
            return;
        }
        command->menuText = menuText.toStdString();
        command->label = withoutAccessKey(menuText).toStdString();
        command->tooltip = command->label;
        if (QAction* action = registry.getAction(commandId)) {
            action->setText(menuText);
        }
    };
    rename("book.newChapter", newTextMenuText(kind));
    rename(ChapterBreakCoordinator::COMMAND, textBreakMenuText(kind));
    registry.updateActionState("book.addElement");
    registry.updateActionState("book.newChapter");
    registry.updateActionState("book.newSpread");
    registry.updateActionState("book.newVolume");
    registry.updateActionState("book.joinVolume");
    for (const auto& [commandId, kindId] : WORKSHOP_COMMANDS) {
        registry.updateActionState(commandId);
    }
    for (const std::shared_ptr<core::IWindowEditorProvider>& provider :
         core::windowEditorProviders()) {
        for (const core::WindowEditorCommand& moduleCommand : provider->commands()) {
            registry.updateActionState(moduleCommand.id);
        }
    }
    registry.updateActionState("book.properties");
    utils::updateOpenBookCommands(registry);
    if (m_bookExportCoordinator != nullptr) {
        m_bookExportCoordinator->updateCommands();
    }
    // The commands of the plugins that need a book
    if (m_pluginCoordinator != nullptr) {
        m_pluginCoordinator->updateCommands();
    }
    // A book open read-only says so in the status bar, and in the title of the window
    updateReadOnlyStatus();
    // Save saves the open book also with no tab of it in front
    utils::updateSaveCommands(registry);
}

void MainWindow::joinBookAsVolume() {
    if (m_navigatorCoordinator == nullptr) {
        return;
    }
    // The volume gets the text the writer sees in the window of the book
    m_navigatorCoordinator->onRequestJoinVolume([this](const QString& manifest) {
        MainWindow* other = windowOfBook(manifest);
        return other == nullptr || other == this ||
               other->m_documentCoordinator->saveAllChanges();
    });
}

void MainWindow::showBookProperties() {
    if (m_dockCoordinator == nullptr || !book().isProjectOpen()) {
        return;
    }
    utils::showPanel(m_dockCoordinator->propertiesDock(), true);
    m_dockCoordinator->propertiesPanel()->editProjectProperties();
}

} // namespace kalahari::gui
