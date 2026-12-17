// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_menu.cpp
/// @brief NavigatorPanel: the context menu of a node

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/window_editor_provider.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari/gui/utils/access_keys.h"

#include <QAction>
#include <QActionGroup>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QMenu>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace kalahari::gui {

using navigator::addKeys;
using navigator::ID_ROLE;
using navigator::nodesUnder;
using navigator::placeBeyondList;
using navigator::TITLE_ROLE;
using navigator::TYPE_ROLE;
using navigator::versionHistoryKeys;

namespace {

/// The keys of Properties... on a node of the Navigator: Alt+Enter, as in the file managers
QKeyCombination propertiesKeys() {
    return QKeyCombination(Qt::AltModifier, Qt::Key_Return);
}

/// Open (@p expand) or close @p item and all the nodes under it
void setExpandedAll(QTreeWidgetItem* item, bool expand) {
    item->setExpanded(expand);
    for (QTreeWidgetItem* node : nodesUnder(item)) {
        node->setExpanded(expand);
    }
}

/// @p action cannot be used: it says @p why in its tooltip and in the status bar
void explain(QAction* action, const QString& why) {
    action->setToolTip(why);
    action->setStatusTip(why);
}

/// @p action in bold: the command most used on its node
void makeBold(QAction* action) {
    QFont bold = action->font();
    bold.setBold(true);
    action->setFont(bold);
}

/// Where Move to Start, Move Up, Move Down and Move to End take an element in its list. From
/// the start or the end of its list, Move Up and Move Down take the element out of it: before
/// or after its part, or to the section before or after. Right after the title page, which
/// nothing goes before, an element is at the start of its list.
struct ListMoves {
    int index = -1;  ///< The place of the element in its list; -1: in none
    int start = -1;  ///< Move to Start: the first place its kind can have; -1: none
    int end = -1;    ///< Move to End: the last place its kind can have; -1: none
    bool up = false;    ///< Move Up within its list
    bool down = false;  ///< Move Down within its list
    std::optional<core::ElementPlace> above;  ///< Move Up out of its list
    std::optional<core::ElementPlace> below;  ///< Move Down out of its list

    /// The moves of element @p elementId of @p book, whose kind can have @p places
    ListMoves(const core::ProjectManager& book, const QString& elementId,
              const QList<core::ElementPlace>& places)
        : start(static_cast<int>(book.startIndexOf(elementId))),
          end(static_cast<int>(book.endIndexOf(elementId))) {
        const core::BookProject* project = book.project();
        qsizetype listIndex = -1;
        const QList<core::ProjectElement>* list =
            project != nullptr ? project->listOf(elementId, &listIndex) : nullptr;
        if (list == nullptr) {
            return;
        }
        index = static_cast<int>(listIndex);
        QList<core::ProjectElement> without = *list;
        without.removeAt(index);
        const core::ProjectElement* element = book.findElement(elementId);
        const core::KindRef kind =
            element != nullptr ? core::ProjectManager::kindOf(*element) : core::KindRef{};
        const auto canStepTo = [&without, &kind](int to) {
            return core::BookProject::canBeAt(core::ProjectManager::installedBookTypes(), without,
                                              kind, to);
        };
        up = index > 0 && canStepTo(index - 1);
        down = index < list->size() - 1 && canStepTo(index + 1);
        if (!up) {
            above = placeBeyondList(*project, book.bookOf(elementId), places, elementId, true);
        }
        if (!down) {
            below = placeBeyondList(*project, book.bookOf(elementId), places, elementId, false);
        }
    }
};

}  // namespace

/// The context menu of a node of the tree: the commands of the node by its type, each with its
/// access key, unique in its menu (test_menu_access_keys); a command that cannot be used may
/// say why in its tooltip. The commands that change the book are greyed out in a book open
/// read-only, saying why.
class NavigatorPanel::NodeMenu {
public:
    NodeMenu(NavigatorPanel& panel, QTreeWidgetItem* item)
        : m_panel(panel),
          m_book(panel.m_book),
          m_item(item),
          m_type(item->data(0, TYPE_ROLE).toString()),
          m_id(item->data(0, ID_ROLE).toString()),
          m_menu(&panel) {
        m_menu.setToolTipsVisible(true);
    }

    /// Fill the menu by the type of the node
    /// @return Whether the node has a menu
    bool fill();

    /// Show the menu at @p pos of the screen until it closes
    void exec(const QPoint& pos);

private:
    /// Add a command with icon @p iconId and text @p text
    QAction* addAction(const char* iconId, const QString& text);

    // Commands of several nodes

    /// Open (Enter): the element in the middle of the window
    void addOpen();
    /// Add... and, when @p named and the settings say so, the kinds most added at the node by
    /// name ("Add Chapter...")
    void addAdds(bool named = true);
    /// Rename... (F2) and Delete... (Del) of an element
    void addRenameDelete();
    /// Rename... of a node that is no element, which @p rename renames
    void addRenameNode(const std::function<void()>& rename);
    /// Move... and the moves within the element's list
    void addMoves();
    /// Move to Start, Move Up, Move Down and Move to End among @p places, the places of the
    /// element's list; @p why tells why a move greyed out cannot be used
    void addListMoves(const QList<core::ElementPlace>& places, const QString& why);
    /// Set Status: Draft, Revision or Final of a text
    void addStatus();
    /// Properties... (Alt+Enter), which brings the Properties panel to the front
    void addProperties();
    /// Version History... of a text with versions
    void addVersionHistory();
    /// Show in the Book Plan, with the card of the book (@p elementId empty) or of an element
    /// of its main section chosen
    void addPlotBoard(const QString& elementId);
    /// Expand All and Collapse All of the node
    void addExpandCollapse();
    /// Open List (Enter, in bold): the list @p list on a tab in the middle of the window
    void addOpenList(const QString& list);
    /// Show in Folder: the file @p path in the system's file manager
    void addShowInFolder(const QString& path);

    // The menus of the nodes, by their types

    /// A text of the book (a chapter...) or, of the Workshop, fillWorkshopText()
    void fillText();
    /// A text of the Workshop: a working note
    void fillWorkshopText();
    /// A file of the book outside its text
    void fillBookFile();
    /// A group of the book (a part)
    void fillGroup();
    /// An element that opens in a window of its own or, of the Workshop, fillMaterial()
    void fillWindowElement();
    /// An element of the Workshop that opens in a window: a material
    void fillMaterial();
    /// A section of the book: Front Matter, Body or Back Matter
    void fillSection();
    /// The book, or a volume of a series
    void fillBook();
    /// The project: the book or the series
    void fillProject();
    /// The Workshop
    void fillWorkshop();
    /// Sources: the materials with a bibliographic description
    void fillSources();
    /// A group of the Workshop: Materials, one of its kinds or a group of the cards
    void fillWorkshopGroup();
    /// A file open outside the book
    void fillStandaloneFile();
    /// A chapter file that no element has
    void fillUnassignedFile();
    /// The node of the files that no element has
    void fillUnassignedFiles();
    /// The header of the files outside the book or of the other files of the book
    void fillFileHeader();

    NavigatorPanel& m_panel;
    core::ProjectManager& m_book;  ///< The book of the panel's window
    QTreeWidgetItem* m_item;       ///< The node
    QString m_type;                ///< Its type (TYPE_ROLE)
    QString m_id;                  ///< Its id (ID_ROLE)
    QMenu m_menu;
    QList<QAction*> m_changing;  ///< The commands that change the book
};

void NavigatorPanel::showContextMenu(const QPoint& pos) {
    QTreeWidgetItem* item = m_treeWidget->itemAt(pos);
    if (item == nullptr) {
        return;
    }
    // Its commands work on its volume
    chooseBookOf(item);
    NodeMenu menu(*this, item);
    if (menu.fill()) {
        menu.exec(m_treeWidget->viewport()->mapToGlobal(pos));
    }
}

QAction* NavigatorPanel::addRenameAction(QMenu& menu, const std::function<void()>& rename) {
    QAction* renameAction = menu.addAction(
        core::ArtProvider::getInstance().getIcon("edit.rename", core::IconContext::Menu),
        ShortcutRules::menuText(tr("Rena&me..."), QKeyCombination(Qt::Key_F2)));
    connect(renameAction, &QAction::triggered, this, rename);
    renameAction->setEnabled(m_book.isProjectOpen());
    return renameAction;
}

bool NavigatorPanel::NodeMenu::fill() {
    using Fill = void (NodeMenu::*)();
    static const QHash<QString, Fill> menus{
        {QStringLiteral("text_element"), &NodeMenu::fillText},
        {QStringLiteral("window_element"), &NodeMenu::fillWindowElement},
        {QStringLiteral("group_element"), &NodeMenu::fillGroup},
        {QStringLiteral("book_file"), &NodeMenu::fillBookFile},
        {QStringLiteral("section_frontmatter"), &NodeMenu::fillSection},
        {QStringLiteral("section_body"), &NodeMenu::fillSection},
        {QStringLiteral("section_backmatter"), &NodeMenu::fillSection},
        {QStringLiteral("book"), &NodeMenu::fillBook},
        {QStringLiteral("document"), &NodeMenu::fillProject},
        {QStringLiteral("workshop"), &NodeMenu::fillWorkshop},
        {QStringLiteral("workshop_view"), &NodeMenu::fillSources},
        {QStringLiteral("workshop_shelf"), &NodeMenu::fillWorkshopGroup},
        {QStringLiteral("workshop_group"), &NodeMenu::fillWorkshopGroup},
        {QStringLiteral("standalone_file"), &NodeMenu::fillStandaloneFile},
        {QStringLiteral("unassigned_file"), &NodeMenu::fillUnassignedFile},
        {QStringLiteral("unassigned_files"), &NodeMenu::fillUnassignedFiles},
        {QStringLiteral("other_files"), &NodeMenu::fillFileHeader},
        {QStringLiteral("book_files"), &NodeMenu::fillFileHeader},
    };
    const Fill fill = menus.value(m_type);
    if (fill == nullptr) {
        return false;
    }
    (this->*fill)();
    return true;
}

void NavigatorPanel::NodeMenu::exec(const QPoint& pos) {
    if (m_panel.m_readOnly) {
        const QString why = readOnlyReason();
        for (QAction* action : std::as_const(m_changing)) {
            action->setEnabled(false);
            explain(action, why);
        }
    }
    // The items named after the kinds of the book ("Add Story...") get keys that no other item
    // of the menu has
    giveFreeAccessKeys(&m_menu);
    m_menu.exec(pos);
}

QAction* NavigatorPanel::NodeMenu::addAction(const char* iconId, const QString& text) {
    return m_menu.addAction(
        core::ArtProvider::getInstance().getIcon(iconId, core::IconContext::Menu), text);
}

// =============================================================================
// Commands of several nodes
// =============================================================================

void NavigatorPanel::NodeMenu::addOpen() {
    const QAction* open = addAction("file.open",
                                    ShortcutRules::menuText(NavigatorPanel::tr("&Open"),
                                                            QKeyCombination(Qt::Key_Enter)));
    connect(open, &QAction::triggered, &m_panel,
            [panel = &m_panel, id = m_id, title = m_item->data(0, TITLE_ROLE).toString()]() {
                emit panel->elementSelected(id, title);
            });
}

void NavigatorPanel::NodeMenu::addAdds(bool named) {
    // Add...: the Add Element window with the kinds of the node, in bold: the command most
    // used there. In variant A (ADD_COMMANDS_SETTING) also the kinds most added there, by name
    // ("Add Chapter..."), which open the window with the kind chosen.
    QAction* add = addAction("book.addElement",
                             //: The command of a node of the Navigator: the Add Element window
                             //: with the kinds of the node. In Polish: Dod&aj...
                             ShortcutRules::menuText(NavigatorPanel::tr("&Add..."), addKeys()));
    makeBold(add);
    add->setEnabled(m_panel.addTargetOf(m_item).has_value());
    connect(add, &QAction::triggered, &m_panel,
            [panel = &m_panel, item = m_item]() { panel->addOn(item); });
    m_changing << add;
    for (const core::KindRef& kind : named ? m_panel.namedKindsOf(m_item) : QList<core::KindRef>()) {
        // "Add Story...", "Dodaj opowiadanie..."
        QAction* namedAdd = m_menu.addAction(
            core::ArtProvider::getInstance().getIcon(iconIdOf(kind), core::IconContext::Menu),
            core::fillWords(NavigatorPanel::tr("Add {Kind}..."),
                            {{QStringLiteral("kind"), menuWords(wordsOf(kind))}}));
        connect(namedAdd, &QAction::triggered, &m_panel,
                [panel = &m_panel, item = m_item, kind]() { panel->addOn(item, kind); });
        m_changing << namedAdd;
    }
    // The commands of the modules whose kinds are added here: New Relation Map... where
    // mind maps are added
    for (const std::shared_ptr<core::IWindowEditorProvider>& provider :
         m_panel.windowEditorsAddedAt(m_item)) {
        for (const core::WindowEditorCommand& command : provider->commands()) {
            const QString id = QString::fromStdString(command.id);
            QAction* moduleCommand = m_menu.addAction(
                core::ArtProvider::getInstance().getIcon(id, core::IconContext::Menu),
                command.menuText);
            connect(moduleCommand, &QAction::triggered, &m_panel,
                    [panel = &m_panel, id]() { emit panel->moduleCommandRequested(id); });
            m_changing << moduleCommand;
        }
    }
}

void NavigatorPanel::NodeMenu::addRenameDelete() {
    QAction* rename = addAction("edit.rename",
                                ShortcutRules::menuText(NavigatorPanel::tr("Rena&me..."),
                                                        QKeyCombination(Qt::Key_F2)));
    connect(rename, &QAction::triggered, &m_panel,
            [panel = &m_panel, id = m_id, title = m_item->data(0, TITLE_ROLE).toString()]() {
                emit panel->requestRename(id, title);
            });
    QAction* remove = addAction("edit.delete",
                                ShortcutRules::menuText(NavigatorPanel::tr("&Delete..."),
                                                        QKeyCombination(Qt::Key_Delete)));
    connect(remove, &QAction::triggered, &m_panel,
            [panel = &m_panel, id = m_id]() { emit panel->requestDelete(id); });
    m_changing << rename << remove;
}

void NavigatorPanel::NodeMenu::addRenameNode(const std::function<void()>& rename) {
    // Rename of a node that is no element: a section, the book, the Workshop
    m_changing << m_panel.addRenameAction(m_menu, rename);
}

void NavigatorPanel::NodeMenu::addMoves() {
    // Move to any place of the book the element's kind can have, in the Move dialog; or within
    // the element's list: a section of the book or a group. Move to Start and Move to End keep
    // a prologue first and an epilogue last
    const core::ProjectElement* element = m_book.findElement(m_id);
    const bool knownKind = element != nullptr && core::ProjectManager::kindOf(*element);
    QAction* moveTo = addAction("common.driveFileMove", NavigatorPanel::tr("Mo&ve..."));
    connect(moveTo, &QAction::triggered, &m_panel,
            [panel = &m_panel, id = m_id]() { emit panel->requestMoveTo(id); });

    // The element can go to a place other than the one it has; one where its kind cannot be
    // (from an older package) has none among the places of its kind
    const core::BookProject* project = m_book.project();
    const std::optional<core::ElementPlace> current =
        project != nullptr ? project->placeOf(m_id) : std::nullopt;
    const QList<core::ElementPlace> places = m_book.movePlacesOf(m_id);
    const bool elsewhere =
        current && std::ranges::any_of(places, [&current](const core::ElementPlace& place) {
            return !(place == *current);
        });
    moveTo->setEnabled(knownKind && elsewhere);
    if (element != nullptr && !knownKind) {
        //: Why Move... cannot be used: the element's kind comes from a package of book
        //: types that this installation does not have. In Polish: Program nie ma pakietu,
        //: z którego pochodzi rodzaj tego elementu.
        explain(moveTo, NavigatorPanel::tr("The program does not have the package of this "
                                           "element's kind."));
    }
    m_changing << moveTo;

    // An element with no other place in the book (its only part): no command can move it,
    // and each says why
    QString why;
    if (knownKind && !elsewhere) {
        //: Why the Move commands cannot be used: the element's kind can be nowhere else in
        //: the book. In Polish: W tej książce nie ma innego miejsca na {kind:accusative}.
        why = core::fillWords(NavigatorPanel::tr("The book has no other place for the {kind}."),
                              {{QStringLiteral("kind"), wordsOf(m_book, *element)}});
        explain(moveTo, why);
    }
    addListMoves(places, why);
}

void NavigatorPanel::NodeMenu::addListMoves(const QList<core::ElementPlace>& places,
                                            const QString& why) {
    const ListMoves moves(m_book, m_id, places);
    NavigatorPanel* panel = &m_panel;
    QAction* toStart = addAction("navigation.top", NavigatorPanel::tr("Move to S&tart"));
    connect(toStart, &QAction::triggered, panel,
            [panel, id = m_id, start = moves.start]() { emit panel->elementMoved(id, start); });
    toStart->setEnabled(moves.start >= 0 && moves.index > moves.start);

    QAction* up = addAction("navigation.up", NavigatorPanel::tr("Move &Up"));
    connect(up, &QAction::triggered, panel, [panel, id = m_id, above = moves.above]() {
        if (above) {
            emit panel->elementMovedTo(id, *above);
        } else {
            emit panel->requestMoveElement(id, -1);
        }
    });
    up->setEnabled(moves.up || moves.above);

    QAction* down = addAction("navigation.down", NavigatorPanel::tr("Move Do&wn"));
    connect(down, &QAction::triggered, panel, [panel, id = m_id, below = moves.below]() {
        if (below) {
            emit panel->elementMovedTo(id, *below);
        } else {
            emit panel->requestMoveElement(id, +1);
        }
    });
    down->setEnabled(moves.down || moves.below);

    QAction* toEnd = addAction("navigation.bottom", NavigatorPanel::tr("Move to E&nd"));
    connect(toEnd, &QAction::triggered, panel,
            [panel, id = m_id, end = moves.end]() { emit panel->elementMoved(id, end); });
    toEnd->setEnabled(moves.index >= 0 && moves.index < moves.end);

    if (!why.isEmpty()) {
        for (QAction* action : {toStart, up, down, toEnd}) {
            explain(action, why);
        }
    }
    m_changing << toStart << up << down << toEnd;
}

void NavigatorPanel::NodeMenu::addStatus() {
    QMenu* statusMenu = m_menu.addMenu(NavigatorPanel::tr("Set &Status"));
    m_changing << statusMenu->menuAction();
    auto* statuses = new QActionGroup(statusMenu);
    statuses->setExclusive(true);
    const core::ProjectElement* element = m_book.findElement(m_id);
    const QString current =
        element != nullptr ? core::ProjectManager::statusOf(*element) : QStringLiteral("draft");
    const std::array<std::pair<QString, QString>, 3> choices{{
        {QStringLiteral("draft"), NavigatorPanel::tr("&Draft")},
        {QStringLiteral("revision"), NavigatorPanel::tr("&Revision")},
        {QStringLiteral("final"), NavigatorPanel::tr("&Final")},
    }};
    for (const auto& [status, text] : choices) {
        QAction* choice = statusMenu->addAction(text);
        choice->setCheckable(true);
        choice->setChecked(current == status);
        choice->setData(status);
        statuses->addAction(choice);
    }
    connect(statuses, &QActionGroup::triggered, &m_panel,
            [panel = &m_panel, id = m_id](const QAction* choice) {
                panel->setStatusOf(id, choice->data().toString());
            });
}

void NavigatorPanel::NodeMenu::addProperties() {
    // The icon of the Properties panel, which Properties... brings to the front
    const QAction* properties = addAction(
        "view.properties",
        ShortcutRules::menuText(NavigatorPanel::tr("P&roperties..."), propertiesKeys()));
    connect(properties, &QAction::triggered, &m_panel, [panel = &m_panel, id = m_id]() {
        emit panel->requestProperties(id);
        emit panel->requestPropertiesPanel();
    });
}

void NavigatorPanel::NodeMenu::addVersionHistory() {
    // Version History... of a text with versions, followed by a separator
    const QString textId = m_panel.versionsElementOf(m_item);
    if (textId.isEmpty()) {
        return;
    }
    const QAction* history = addAction(
        "file.versionHistory",
        //: The command of a text in the Navigator, as File > Version History... In
        //: Polish: &Historia wersji...
        ShortcutRules::menuText(NavigatorPanel::tr("Version &History..."), versionHistoryKeys()));
    connect(history, &QAction::triggered, &m_panel,
            [panel = &m_panel, textId]() { emit panel->requestVersionHistory(textId); });
    m_menu.addSeparator();
}

void NavigatorPanel::NodeMenu::addPlotBoard(const QString& elementId) {
    // Only the book and an element of its main section have a card on the board, followed by
    // a separator
    const core::BookProject* project = m_book.project();
    const std::optional<core::ElementPlace> place =
        project != nullptr && !elementId.isEmpty() ? project->placeOf(elementId) : std::nullopt;
    if (!elementId.isEmpty() && (!place || place->place != core::BookPlace::Main)) {
        return;
    }
    // The icon of Book > Book Plan
    const QAction* show = addAction(
        "view.plotBoard",
        //: The command of the book, a part and a text of the main section in the Navigator:
        //: the plan of the book with its card chosen. In Polish: Pokaż w p&lanie książki
        NavigatorPanel::tr("Show in the &Book Plan"));
    connect(show, &QAction::triggered, &m_panel,
            [panel = &m_panel, elementId]() { emit panel->requestShowOnPlotBoard(elementId); });
    m_menu.addSeparator();
}

void NavigatorPanel::NodeMenu::addExpandCollapse() {
    // The icons of the panel's Expand All and Collapse All buttons
    const QAction* expand = addAction("common.expandMore", NavigatorPanel::tr("&Expand All"));
    connect(expand, &QAction::triggered, &m_panel,
            [item = m_item]() { setExpandedAll(item, true); });
    const QAction* collapse =
        addAction("common.expandLess", NavigatorPanel::tr("&Collapse All"));
    connect(collapse, &QAction::triggered, &m_panel,
            [item = m_item]() { setExpandedAll(item, false); });
}

void NavigatorPanel::NodeMenu::addOpenList(const QString& list) {
    //: Shows the list of the materials of a kind on a tab in the middle of the window.
    //: In Polish: &Otwórz listę
    QAction* open = addAction("file.open", ShortcutRules::menuText(NavigatorPanel::tr("&Open List"),
                                                                   QKeyCombination(Qt::Key_Enter)));
    makeBold(open);
    connect(open, &QAction::triggered, &m_panel,
            [panel = &m_panel, list]() { emit panel->requestOpenMaterialList(list, true); });
    m_menu.addSeparator();
}

void NavigatorPanel::NodeMenu::addShowInFolder(const QString& path) {
    const QAction* show = addAction("common.folder", NavigatorPanel::tr("Show in &Folder"));
    connect(show, &QAction::triggered, &m_panel,
            [panel = &m_panel, path]() { panel->showInFileManager(path); });
}

// =============================================================================
// The menus of the nodes
// =============================================================================

void NavigatorPanel::NodeMenu::fillText() {
    if (isWorkshopItem(m_item)) {
        fillWorkshopText();
        return;
    }
    // Text elements (chapters, front/back matter items); a text in the plan gets its file
    if (const core::ProjectElement* element = m_book.findElement(m_id);
        element != nullptr && core::ProjectManager::isPlannedText(*element)) {
        QAction* create = addAction("plotBoard.createFile",
                                    //: The menu of a text in the plan, without a file, in the
                                    //: Navigator. In Polish: Utwó&rz plik rozdziału
                                    NavigatorPanel::tr("&Create the Chapter File"));
        m_changing << create;
        connect(create, &QAction::triggered, &m_panel,
                [panel = &m_panel, id = m_id]() { emit panel->requestCreateTextFile(id); });
    } else {
        addOpen();
    }
    addAdds();
    m_menu.addSeparator();
    addRenameDelete();
    m_menu.addSeparator();
    addMoves();
    m_menu.addSeparator();
    addStatus();
    m_menu.addSeparator();
    addVersionHistory();
    addPlotBoard(m_id);
    addProperties();
}

void NavigatorPanel::NodeMenu::fillWorkshopText() {
    // A text of the Workshop (a working note) opens in the editor; no status and no moves:
    // the finished book does not have it, and its place is that of its title
    addOpen();
    addAdds();
    m_menu.addSeparator();
    addRenameDelete();
    m_menu.addSeparator();
    addVersionHistory();
    addProperties();
}

void NavigatorPanel::NodeMenu::fillBookFile() {
    // A file of the book outside its text: no place in the text and no status
    addOpen();
    m_menu.addSeparator();
    addRenameDelete();
    m_menu.addSeparator();
    addVersionHistory();
    addProperties();
}

void NavigatorPanel::NodeMenu::fillGroup() {
    // Group (part): the main texts of the book (chapters, stories...) are added inside it
    addAdds();
    m_menu.addSeparator();
    addRenameDelete();
    m_menu.addSeparator();
    addMoves();
    m_menu.addSeparator();
    addPlotBoard(m_id);
    // The statistics of the group, in the Properties panel brought to the front
    const QAction* properties = addAction(
        "view.properties",
        ShortcutRules::menuText(NavigatorPanel::tr("P&roperties..."), propertiesKeys()));
    connect(properties, &QAction::triggered, &m_panel, [panel = &m_panel, id = m_id]() {
        emit panel->requestPartProperties(id);
        emit panel->requestPropertiesPanel();
    });
    m_menu.addSeparator();
    addExpandCollapse();
}

void NavigatorPanel::NodeMenu::fillWindowElement() {
    if (isWorkshopItem(m_item)) {
        fillMaterial();
        return;
    }
    // Element that opens in a window of its own; the program has none of them yet
    addAdds();
    m_menu.addSeparator();
    addRenameDelete();
    m_menu.addSeparator();
    addMoves();
}

void NavigatorPanel::NodeMenu::fillMaterial() {
    // A material opens as the settings say: its picture on a preview tab, its file in the
    // program the system gives it, its page in the browser; its card opens in the middle
    // of the window. The other kinds wait for the windows of the program.
    const core::ProjectElement* element = m_book.findElement(m_id);
    const core::KindRef kind =
        element != nullptr ? core::ProjectManager::kindOf(*element) : core::KindRef{};
    if (element != nullptr && kind && kind.kind->isMaterial()) {
        const QAction* open = addAction("file.open",
                                        ShortcutRules::menuText(NavigatorPanel::tr("&Open"),
                                                                QKeyCombination(Qt::Key_Enter)));
        connect(open, &QAction::triggered, &m_panel,
                [panel = &m_panel, id = m_id]() { emit panel->requestOpenMaterial(id); });
        //: Opens the card of a material in the middle of the window. In Polish: Otwórz
        //: &kartę
        const QAction* card = addAction("material.noFile", NavigatorPanel::tr("Open &Card"));
        connect(card, &QAction::triggered, &m_panel,
                [panel = &m_panel, id = m_id]() { emit panel->requestOpenMaterialCard(id); });
        // A material without a file has no folder to show
        if (!element->file.isEmpty()) {
            addShowInFolder(m_book.filePathOf(*element));
        }
    }
    addAdds();
    m_menu.addSeparator();
    addRenameDelete();
    m_menu.addSeparator();
    addProperties();
}

void NavigatorPanel::NodeMenu::fillSection() {
    // Section (Front Matter, Body, Back Matter), which the writer can name
    addAdds();
    m_menu.addSeparator();
    addRenameNode([panel = &m_panel, type = m_type]() { emit panel->requestRenameSection(type); });
    m_menu.addSeparator();
    addExpandCollapse();
}

void NavigatorPanel::NodeMenu::fillBook() {
    // The book: the kinds of all its sections, also when it shows none. A volume of a series
    // has the volume's commands in place of Rename
    const bool projectOpen = m_book.isProjectOpen();
    addAdds();
    m_menu.addSeparator();
    m_changing << m_panel.addBookActions(m_menu, m_item);
    if (projectOpen) {
        // Showing or hiding the sections moves no element
        const core::ProjectBook* book = m_book.book();
        QAction* showSections = m_menu.addAction(NavigatorPanel::tr("&Show Sections"));
        showSections->setCheckable(true);
        showSections->setChecked(book == nullptr || book->partsLayer);
        connect(showSections, &QAction::toggled, &m_panel,
                [panel = &m_panel](bool shown) { emit panel->requestShowSections(shown); });
        m_changing << showSections;
    }
    m_menu.addSeparator();
    if (projectOpen) {
        addPlotBoard(QString());
    }
    // The icon of Book > Book Properties..., which edits them
    QAction* properties = addAction("book.properties", m_panel.bookPropertiesText());
    connect(properties, &QAction::triggered, &m_panel, [panel = &m_panel]() {
        emit panel->requestProperties(QString());
        emit panel->requestPropertiesPanel();
    });
    m_changing << properties << m_panel.addVolumeRemovalActions(m_menu, m_item);
    m_menu.addSeparator();
    addExpandCollapse();
}

void NavigatorPanel::NodeMenu::fillProject() {
    // The project: its window comes with the types of books (stage 4); a click on the node
    // shows the properties of the book, or of the series. New Volume... first, as the
    // volumes are in the project; Add... after it starts at the book when the Add Element
    // window chooses where it adds. A part or a chapter by its name (Add Part...) is added
    // in the menu of the book or of its volume.
    if (m_book.isProjectOpen()) {
        m_changing << m_panel.addNewVolumeAction(m_menu);
        m_menu.addSeparator();
    }
    if (m_panel.addTargetOf(m_item)) {
        addAdds(false);
        m_menu.addSeparator();
    }
    m_panel.addProjectActions(m_menu);
    m_menu.addSeparator();
    addExpandCollapse();
}

void NavigatorPanel::NodeMenu::fillWorkshop() {
    // The Workshop: its kinds, its name, and its groups of cards and materials
    addAdds();
    m_menu.addSeparator();
    addRenameNode(
        [panel = &m_panel]() { emit panel->requestRenameNode(QStringLiteral("workshop")); });
    if (const core::BookProject* project = m_book.project()) {
        //: Whether the Workshop has its cards (characters, locations, items) in
        //: Libraries. In Polish: &Grupowanie
        QAction* grouped = m_menu.addAction(NavigatorPanel::tr("&Grouping"));
        grouped->setCheckable(true);
        grouped->setChecked(project->workshop.grouped);
        connect(grouped, &QAction::toggled, &m_panel,
                [panel = &m_panel](bool on) { emit panel->requestWorkshopGrouped(on); });
        m_changing << grouped;
    }
    m_menu.addSeparator();
    addExpandCollapse();
}

void NavigatorPanel::NodeMenu::fillSources() {
    // Sources: the list of the materials with a bibliographic description
    const std::optional<QString> list = materialListOf(m_item);
    if (!list) {
        return;
    }
    addOpenList(*list);
    //: Opens Settings > Materials at the sources. In Polish: &Ustawienia źródeł...
    const QAction* settings =
        addAction("dock.settings", NavigatorPanel::tr("Source &Settings..."));
    connect(settings, &QAction::triggered, &m_panel,
            [panel = &m_panel]() { emit panel->requestSourceSettings(); });
}

void NavigatorPanel::NodeMenu::fillWorkshopGroup() {
    // Materials, its kinds and the groups of the cards show their lists on tabs
    if (const std::optional<QString> list = listOf(m_item)) {
        addOpenList(*list);
    }
    // A group of the Workshop is named after its kind, and is there as long as the kind
    addAdds();
    // A kind of materials can be hidden in every book; the gear opens the settings of
    // the kinds (Settings > Navigator)
    if (const std::optional<QString> list = materialListOf(m_item)) {
        m_menu.addSeparator();
        if (!list->isEmpty()) {
            //: Hides a kind of materials in the Navigator of every book; its materials
            //: stay. %1: the name of the kind. In Polish: &Ukryj typ „%1”
            const QAction* hide =
                m_menu.addAction(NavigatorPanel::tr("&Hide Kind \"%1\"").arg(m_item->text(0)));
            connect(hide, &QAction::triggered, &m_panel,
                    [panel = &m_panel, kind = *list]() { emit panel->requestHideKind(kind); });
        }
        //: Opens Settings > Navigator at the kinds of materials. In Polish: Ustawienia
        //: &typów...
        const QAction* settings =
            addAction("dock.settings", NavigatorPanel::tr("Kind &Settings..."));
        connect(settings, &QAction::triggered, &m_panel,
                [panel = &m_panel]() { emit panel->requestMaterialSettings(); });
    }
    m_menu.addSeparator();
    addExpandCollapse();
}

void NavigatorPanel::NodeMenu::fillStandaloneFile() {
    // A file open outside the book: its id is its path
    const QAction* open = addAction("file.open", NavigatorPanel::tr("&Open"));
    connect(open, &QAction::triggered, &m_panel,
            [panel = &m_panel, path = m_id]() { emit panel->standaloneFileSelected(path); });
    m_menu.addSeparator();

    // A new file that has no file yet goes into the book at once, as the button of its
    // info bar adds it: no window follows
    const bool newFile = m_panel.m_newFileNames.contains(m_id);
    QAction* addToBook = addAction("book.newItem",
                                   //: The command of a new file that has no file yet; no window
                                   //: follows. In Polish: &Dodaj do książki
                                   newFile ? NavigatorPanel::tr("&Add to Book")
                                           : NavigatorPanel::tr("&Add to Book..."));
    connect(addToBook, &QAction::triggered, &m_panel,
            [panel = &m_panel, path = m_id]() { emit panel->requestAddToProject(path); });
    // Without a book it could only say that one must be opened first
    addToBook->setEnabled(m_book.isProjectOpen());
    if (!m_book.isProjectOpen()) {
        addToBook->setToolTip(NavigatorPanel::tr("No book is open"));
    }
    m_changing << addToBook;

    // The list has every file open outside the book: a new file leaves it with its tab
    if (!newFile) {
        const QAction* remove = addAction("edit.delete", NavigatorPanel::tr("&Remove from List"));
        connect(remove, &QAction::triggered, &m_panel, [panel = &m_panel, path = m_id]() {
            emit panel->requestRemoveStandaloneFile(path);
        });
    }
}

void NavigatorPanel::NodeMenu::fillUnassignedFile() {
    // A chapter file that no element has: its text, back to the book, or deleted
    const QAction* preview = addAction("common.preview", NavigatorPanel::tr("&Preview"));
    connect(preview, &QAction::triggered, &m_panel,
            [panel = &m_panel, file = m_id]() { emit panel->requestPreviewUnassigned(file); });
    QAction* add = addAction("book.newItem", NavigatorPanel::tr("&Add to Book..."));
    connect(add, &QAction::triggered, &m_panel,
            [panel = &m_panel, file = m_id]() { emit panel->requestAddUnassigned(file); });
    m_menu.addSeparator();
    addShowInFolder(QDir::cleanPath(QDir(m_panel.m_projectFolder).filePath(m_id)));
    m_menu.addSeparator();
    QAction* remove = addAction("edit.delete", NavigatorPanel::tr("&Delete File..."));
    connect(remove, &QAction::triggered, &m_panel,
            [panel = &m_panel, file = m_id]() { emit panel->requestDeleteUnassigned(file); });
    m_changing << add << remove;
}

void NavigatorPanel::NodeMenu::fillUnassignedFiles() {
    // The files that no element has: their folder, or all of them deleted
    const QString first =
        m_item->childCount() > 0 ? m_item->child(0)->data(0, ID_ROLE).toString() : QString();
    addShowInFolder(
        QFileInfo(QDir::cleanPath(QDir(m_panel.m_projectFolder).filePath(first))).absolutePath());
    m_menu.addSeparator();
    QAction* removeAll = addAction("edit.delete", NavigatorPanel::tr("&Delete All..."));
    connect(removeAll, &QAction::triggered, &m_panel,
            [panel = &m_panel]() { emit panel->requestDeleteAllUnassigned(); });
    m_changing << removeAll;
    m_menu.addSeparator();
    addExpandCollapse();
}

void NavigatorPanel::NodeMenu::fillFileHeader() {
    // The headers of the files outside the book and of the other files of the book
    addExpandCollapse();
}

void NavigatorPanel::setStatusOf(const QString& elementId, const QString& status) {
    // ProjectManager saves the project at once
    if (!m_book.setStatus(elementId, status)) {
        dialogs::MessageDialog::warning(this, tr("Status Change Failed"),
                                        tr("Failed to save changes."));
        return;
    }
    refreshItem(elementId);
    // The Properties panel shows the new status
    emit requestProperties(elementId);
}

}  // namespace kalahari::gui
