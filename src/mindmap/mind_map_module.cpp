// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_module.cpp
/// @brief The module of the mind maps: what the program knows of it

#include <kalahari/mindmap/mind_map_module.h>

#include <kalahari/core/icon_registry.h>
#include <kalahari/core/settings_schema.h>
#include <kalahari/core/window_editor_provider.h>
#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_editor.h>
#include <kalahari/mindmap/mind_map_look.h>
#include <kalahari/mindmap/mind_map_relation_map.h>
#include <kalahari/mindmap/mind_map_settings_page.h>

#include <QCoreApplication>
#include <QJsonDocument>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace kalahari::mindmap {

std::string MindMapModule::getPluginId() const {
    return "kalahari.mindmaps";
}

std::string MindMapModule::getVersion() const {
    return "1.0.0";
}

void MindMapModule::onInit() {
    // Nothing to prepare: the editors come with their tabs
}

void MindMapModule::onActivate() {
    // Always active while the program has the module
}

QString MindMapModule::editorId() const {
    return QString::fromLatin1(EDITOR_ID);
}

QString MindMapModule::fileSuffix() const {
    return QString::fromLatin1(FILE_SUFFIX);
}

QByteArray MindMapModule::newFile() const {
    MindMap map;
    map.setLayout(MindMapLook::newLayout());
    return QJsonDocument(map.toJson()).toJson(QJsonDocument::Indented);
}

QWidget* MindMapModule::createEditor(const core::WindowEditorContext& context, QWidget* parent) {
    return new MindMapEditor(context, parent);
}

QString MindMapModule::settingsTitle() const {
    //: The page of Settings of the mind maps. In Polish: Mapy myśli
    return QCoreApplication::translate("kalahari::mindmap::MindMapModule", "Mind Maps");
}

QWidget* MindMapModule::createSettingsPage() {
    return new MindMapSettingsPage();
}

std::vector<core::WindowEditorCommand> MindMapModule::commands() const {
    core::WindowEditorCommand command;
    command.id = NEW_RELATION_MAP;
    //: The command of the Book menu and of the Navigator that makes a map of the relations of
    //: the cards. In Polish: Nowa mapa &relacji...
    command.menuText = QCoreApplication::translate("kalahari::mindmap::MindMapModule",
                                                   "New &Relation Map...");
    constexpr int MENU_ORDER = 65;  // After New Mind Map... (60)
    command.menuOrder = MENU_ORDER;
    command.run = [](const core::WindowEditorContext& context, QWidget* parent) {
        askNewRelationMap(context, {}, parent);
    };
    return {command};
}

QWidget* MindMapModule::relationAdded(const core::WindowEditorContext& context,
                                      const QString& cardId, const QString& otherId,
                                      const QString& relationId, QWidget* parent) {
    return offerRelationMap(context, cardId, otherId, relationId, parent);
}

namespace {

/// The icons of the mind maps: the kinds of the nodes and the commands
void registerIcons() {
    struct Icon {
        const char* id;
        const char* file;
        const char* label;
    };
    static constexpr std::array<Icon, 26> ICONS{{
        {.id=MindMapIcons::KIND_TOPIC, .file="hub", .label="Mind Map: Main Topic"},
        {.id=MindMapIcons::KIND_IDEA, .file="lightbulb", .label="Mind Map: Idea"},
        {.id=MindMapIcons::KIND_QUESTION, .file="help_outline", .label="Mind Map: Question"},
        {.id=MindMapIcons::KIND_NOTE, .file="sticky_note_2", .label="Mind Map: Note"},
        {.id=MindMapIcons::KIND_SCENE, .file="theaters", .label="Mind Map: Scene"},
        {.id=MindMapIcons::KIND_THREAD, .file="timeline", .label="Mind Map: Thread"},
        {.id=MindMapIcons::KIND_ELEMENT, .file="description", .label="Mind Map: Element of the Book"},
        {.id=MindMapIcons::ADD, .file="add", .label="Mind Map: Add Node"},
        {.id=MindMapIcons::BRANCH, .file="account_tree", .label="Mind Map: Add Branch"},
        {.id=MindMapIcons::BELOW, .file="view_agenda", .label="Mind Map: Add Below"},
        {.id=MindMapIcons::RENAME, .file="edit", .label="Mind Map: Edit Name"},
        {.id=MindMapIcons::FOLD, .file="unfold_less", .label="Mind Map: Fold"},
        {.id=MindMapIcons::UNFOLD, .file="unfold_more", .label="Mind Map: Unfold"},
        {.id=MindMapIcons::FRAME, .file="select_all", .label="Mind Map: Frame"},
        {.id=MindMapIcons::ARRANGE, .file="view_quilt", .label="Mind Map: Arrange"},
        {.id=MindMapIcons::REMOVE, .file="delete", .label="Mind Map: Delete"},
        {.id=MindMapIcons::CONNECT, .file="link", .label="Mind Map: Connect To"},
        {.id=MindMapIcons::PROPERTIES, .file="tune", .label="Mind Map: Node Properties"},
        {.id=MindMapIcons::OPEN, .file="open_in_new", .label="Mind Map: Open the Element"},
        {.id=MindMapIcons::COPY, .file="content_copy", .label="Mind Map: Copy"},
        {.id=MindMapIcons::PASTE, .file="content_paste", .label="Mind Map: Paste"},
        {.id=MindMapIcons::REVERSE, .file="swap_horiz", .label="Mind Map: Reverse the Direction"},
        {.id=MindMapIcons::LABEL, .file="label", .label="Mind Map: Label"},
        {.id=MindMapIcons::ZOOM_IN, .file="zoom_in", .label="Mind Map: Zoom In"},
        {.id=MindMapIcons::ZOOM_OUT, .file="zoom_out", .label="Mind Map: Zoom Out"},
        {.id=MindMapIcons::FIT, .file="fit_screen", .label="Mind Map: Whole Map"},
    }};
    core::IconRegistry& registry = core::IconRegistry::getInstance();
    for (const Icon& icon : ICONS) {
        registry.registerIcon(
            QString::fromLatin1(icon.id),
            QStringLiteral("resources/icons/twotone/%1.svg").arg(QString::fromLatin1(icon.file)),
            QString::fromLatin1(icon.label));
    }
    for (const char* id : {MindMapIcons::RELATION_MAP, MindMapModule::NEW_RELATION_MAP}) {
        registry.registerIcon(QString::fromLatin1(id),
                              QStringLiteral("resources/icons/twotone/hub.svg"),
                              QStringLiteral("Mind Map: New Relation Map"));
    }
}

}  // namespace

void registerMindMapModule() {
    core::settings_schema::addDefaults(MindMapSettings::defaults());
    registerIcons();
    core::ExtensionPointRegistry::getInstance().registerPlugin(std::make_shared<MindMapModule>());
}

}  // namespace kalahari::mindmap
