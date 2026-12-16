// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_content_rows.cpp
/// @brief What the nodes of a mind map show of the book: their rows - the fields of a card, the
/// plot of a scene, the threads, the pictures

#include <kalahari/mindmap/mind_map_content.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/core/text_statistics.h>
#include <kalahari/gui/avatar.h>
#include <kalahari/gui/avatar_art.h>
#include <kalahari/gui/kind_names.h>
#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_look.h>

#include <QColor>
#include <QImage>
#include <QList>
#include <QSize>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <optional>

namespace kalahari::mindmap {

namespace {

/// The size of a picture in a node, in pixels: twice the size it is drawn, so that it stays
/// sharp when the map is zoomed in
constexpr int IMAGE_WIDTH = 352;
constexpr int IMAGE_HEIGHT = 240;

/// A row of a field and its value, or of a text across the node (@p wide)
NodeRow rowOf(const QString& id, const QString& label, const QString& value, bool wide = false) {
    NodeRow row;
    row.id = id;
    row.label = label;
    row.value = value;
    row.wide = wide;
    return row;
}

/// The color of the header of a node of the writer of kind @p kind
NodeColor ownColorOf(const QString& kind) {
    if (kind == QLatin1String(MindMapNode::TOPIC_KIND)) {
        return NodeColor::Topic;
    }
    if (kind == QLatin1String(MindMapNode::QUESTION_KIND)) {
        return NodeColor::Question;
    }
    if (kind == QLatin1String(MindMapNode::NOTE_KIND)) {
        return NodeColor::Note;
    }
    return NodeColor::Idea;
}

/// The id of the icon of the header of a node of the writer of kind @p kind
QString ownIconOf(const QString& kind) {
    if (kind == QLatin1String(MindMapNode::TOPIC_KIND)) {
        return QStringLiteral("mindmap.kind.topic");
    }
    if (kind == QLatin1String(MindMapNode::QUESTION_KIND)) {
        return QStringLiteral("mindmap.kind.question");
    }
    if (kind == QLatin1String(MindMapNode::NOTE_KIND)) {
        return QStringLiteral("mindmap.kind.note");
    }
    return QStringLiteral("mindmap.kind.idea");
}

/// The text of a field of the plot of a scene or of a text, by its row
QString plotValue(const core::ScenePlot& plot, const QString& row) {
    if (row == QLatin1String(NodeRows::DESCRIPTION)) {
        return plot.description;
    }
    if (row == QLatin1String(NodeRows::POV)) {
        return plot.pov;
    }
    if (row == QLatin1String(NodeRows::PLACE)) {
        return plot.place;
    }
    if (row == QLatin1String(NodeRows::TIME)) {
        return plot.time;
    }
    return {};
}

}  // namespace

// =============================================================================
// The rows
// =============================================================================

QList<RowChoice> MindMapContent::rowChoices(const MindMapNode& node) const {
    QList<RowChoice> choices;
    if (m_book == nullptr || node.link.isEmpty()) {
        return choices;
    }
    const core::ProjectElement* element = m_book->findElement(node.link);
    if (element == nullptr) {
        return choices;
    }
    //: A row of a node of a mind map: the short description of its element. In Polish: W
    //: skrócie
    const QString inShort = tr("In short");
    //: A row of a node of a mind map. In Polish: Stan
    const QString status = tr("Status");
    //: A row of a node of a mind map. In Polish: Słowa
    const QString words = tr("Words");
    //: A row of a node of a mind map: the point of view. In Polish: Punkt widzenia
    const QString pov = tr("Point of view");
    //: A row of a node of a mind map: the place of the action. In Polish: Miejsce akcji
    const QString place = tr("Place of the action");
    //: A row of a node of a mind map: the time of the action. In Polish: Czas akcji
    const QString time = tr("Time of the action");
    if (node.kind == QLatin1String(MindMapNode::SCENE_KIND)) {
        //: A row of a node of a scene on a mind map. In Polish: Opis
        choices = {{.id=QString::fromLatin1(NodeRows::DESCRIPTION), .label=tr("Description")},
                   {.id=QString::fromLatin1(NodeRows::POV), .label=pov},
                   {.id=QString::fromLatin1(NodeRows::PLACE), .label=place},
                   {.id=QString::fromLatin1(NodeRows::TIME), .label=time},
                   {.id=QString::fromLatin1(NodeRows::STATUS), .label=status},
                   {.id=QString::fromLatin1(NodeRows::WORDS), .label=words}};
        return choices;
    }
    if (node.kind == QLatin1String(MindMapNode::THREAD_KIND)) {
        //: A row of a node of a thread of a timeline on a mind map: how many events it has.
        //: In Polish: Wydarzenia
        choices = {{.id=QString::fromLatin1(NodeRows::EVENTS), .label=tr("Events")}};
        return choices;
    }
    if (core::ProjectManager::isCard(*element)) {
        const core::KindRef kind = core::ProjectManager::kindOf(*element);
        if (kind) {
            for (const core::CardField& field : m_book->cardFields(kind)) {
                choices.append({.id = QString::fromLatin1(NodeRows::FIELD) + field.id,
                                .label = field.name.text(gui::programLanguage())});
            }
        }
        choices.append({.id=QString::fromLatin1(NodeRows::DESCRIPTION), .label=inShort});
        for (const NodeRow& row : relationRows(element->kind.toString())) {
            choices.append({.id=row.id, .label=row.label});
        }
        return choices;
    }
    if (colorOf(*element) == NodeColor::Text) {
        choices = {{.id=QString::fromLatin1(NodeRows::STATUS), .label=status},
                   {.id=QString::fromLatin1(NodeRows::WORDS), .label=words},
                   {.id=QString::fromLatin1(NodeRows::POV), .label=pov},
                   {.id=QString::fromLatin1(NodeRows::PLACE), .label=place},
                   {.id=QString::fromLatin1(NodeRows::TIME), .label=time},
                   {.id=QString::fromLatin1(NodeRows::DESCRIPTION), .label=inShort}};
        return choices;
    }
    choices.append({.id=QString::fromLatin1(NodeRows::DESCRIPTION), .label=inShort});
    return choices;
}

QStringList MindMapContent::defaultRows(const MindMapNode& node) const {
    if (m_book == nullptr || node.link.isEmpty()) {
        return {};
    }
    if (node.kind == QLatin1String(MindMapNode::SCENE_KIND)) {
        return {QString::fromLatin1(NodeRows::DESCRIPTION), QString::fromLatin1(NodeRows::POV),
                QString::fromLatin1(NodeRows::PLACE)};
    }
    if (node.kind == QLatin1String(MindMapNode::THREAD_KIND)) {
        return {QString::fromLatin1(NodeRows::EVENTS)};
    }
    const core::ProjectElement* element = m_book->findElement(node.link);
    if (element == nullptr) {
        return {};
    }
    if (core::ProjectManager::isCard(*element)) {
        return defaultCardRows(*element);
    }
    if (colorOf(*element) == NodeColor::Text) {
        return {QString::fromLatin1(NodeRows::STATUS), QString::fromLatin1(NodeRows::WORDS)};
    }
    return {QString::fromLatin1(NodeRows::DESCRIPTION)};
}

QStringList MindMapContent::defaultCardRows(const core::ProjectElement& card) const {
    QStringList rows;
    const core::KindRef kind = core::ProjectManager::kindOf(card);
    const core::CardField* shown = kind ? m_book->subtitleField(kind) : nullptr;
    if (shown == nullptr && kind) {
        const QList<core::CardField>& fields = m_book->cardFields(kind);
        const auto first = std::ranges::find_if(fields,
                                                [](const core::CardField& field) {
                                                    return field.inList;
                                                });
        shown = first != fields.cend() ? &*first : nullptr;
    }
    if (shown != nullptr) {
        rows.append(QString::fromLatin1(NodeRows::FIELD) + shown->id);
    }
    for (const NodeRow& row : relationRows(card.kind.toString())) {
        rows.append(row.id);
    }
    return rows;
}

void MindMapContent::addFieldRow(const core::ProjectElement& card, const core::KindRef& kind,
                                 const QString& id, NodeContent& content) const {
    const QString fieldId = id.mid(static_cast<qsizetype>(qstrlen(NodeRows::FIELD)));
    const core::CardField* field = kind ? m_book->cardField(kind, fieldId) : nullptr;
    if (field == nullptr) {
        return;
    }
    QString value = m_book->cardFieldText(card.id, fieldId);
    if (field->type == core::CardFieldType::Choice) {
        if (const core::CardFieldChoice* choice = field->choice(value)) {
            value = choice->name.text(gui::programLanguage());
        }
    }
    NodeRow row;
    row.id = id;
    row.label = field->name.text(gui::programLanguage());
    row.value = value;
    row.wide = field->type == core::CardFieldType::LongText;
    content.rows.append(row);
}

void MindMapContent::addCardRows(const MindMapNode& node, const core::ProjectElement& card,
                                 const QStringList& rows, NodeContent& content) const {
    Q_UNUSED(node)
    const core::KindRef kind = core::ProjectManager::kindOf(card);
    const QList<NodeRow> relations = relationRows(card.kind.toString());
    for (const QString& id : rows) {
        if (id.startsWith(QLatin1String(NodeRows::FIELD))) {
            addFieldRow(card, kind, id, content);
        } else if (id == QLatin1String(NodeRows::DESCRIPTION)) {
            if (!card.description.isEmpty()) {
                content.rows.append(rowOf(id, QString(), card.description, true));
            }
        } else if (id.startsWith(QLatin1String(NodeRows::RELATIONS))) {
            const auto found = std::ranges::find_if(relations,
                                            [&id](const NodeRow& row) { return row.id == id; });
            if (found != relations.cend()) {
                content.rows.append(*found);
            }
        }
    }
}

void MindMapContent::addTextRows(const MindMapNode& node, const core::ProjectElement& text,
                                 const QStringList& rows, NodeContent& content) const {
    Q_UNUSED(node)
    const QList<RowChoice> choices = rowChoices(node);
    const auto labelOf = [&choices](const QString& id) {
        const auto found = std::ranges::find_if(choices,
                                        [&id](const RowChoice& choice) { return choice.id == id; });
        return found != choices.cend() ? found->label : id;
    };
    for (const QString& id : rows) {
        NodeRow row;
        row.id = id;
        row.label = labelOf(id);
        if (id == QLatin1String(NodeRows::STATUS)) {
            row.value = statusName(core::ProjectManager::statusOf(text));
        } else if (id == QLatin1String(NodeRows::WORDS)) {
            row.value = QString::number(m_book->wordCount(text.id));
        } else if (id == QLatin1String(NodeRows::POV)) {
            row.value = text.plot.pov;
        } else if (id == QLatin1String(NodeRows::PLACE)) {
            row.value = text.plot.place;
        } else if (id == QLatin1String(NodeRows::TIME)) {
            row.value = text.plot.time;
        } else if (id == QLatin1String(NodeRows::DESCRIPTION)) {
            row.label.clear();
            row.value = text.description;
            row.wide = true;
        } else {
            continue;
        }
        if (!row.value.isEmpty() || !row.wide) {
            content.rows.append(row);
        }
    }
}

std::optional<MindMapContent::ShownScene> MindMapContent::shownSceneOf(
    const MindMapNode& node, const core::ProjectElement& text) const {
    if (node.planned) {
        if (node.scene < 0 || node.scene >= text.plot.planned.size()) {
            return std::nullopt;
        }
        return ShownScene{.plot = text.plot.planned.at(node.scene).plot, .words = 0};
    }
    const QList<core::KmlScene>& scenes = scenesOf(node.link);
    if (node.scene < 0 || node.scene >= scenes.size()) {
        return std::nullopt;
    }
    return ShownScene{.plot = node.scene == 0 ? text.plot.opening : scenes.at(node.scene).plot,
                      .words = scenes.at(node.scene).words.wordsUnder(core::wordCountRules())};
}

QString MindMapContent::sceneValue(const MindMapNode& node, const core::ProjectElement& text,
                                   const ShownScene& scene, const QString& id) {
    if (id == QLatin1String(NodeRows::STATUS)) {
        if (node.planned) {
            //: The status of a scene in the plan on a node of a mind map. In Polish: W planie
            return tr("In the plan");
        }
        return statusName(scene.plot.status.isEmpty() ? core::ProjectManager::statusOf(text)
                                                      : scene.plot.status);
    }
    if (id == QLatin1String(NodeRows::WORDS)) {
        return QString::number(scene.words);
    }
    return plotValue(scene.plot, id);
}

void MindMapContent::addSceneRows(const MindMapNode& node, const QStringList& rows,
                                  NodeContent& content) const {
    const core::ProjectElement* text = m_book->findElement(node.link);
    const std::optional<ShownScene> scene = shownSceneOf(node, *text);
    if (!scene) {
        content.missing = true;
        return;
    }
    const QList<RowChoice> choices = rowChoices(node);
    for (const QString& id : rows) {
        const auto choice = std::ranges::find_if(choices,
                                         [&id](const RowChoice& each) { return each.id == id; });
        if (choice == choices.cend()) {
            continue;
        }
        NodeRow row;
        row.id = id;
        row.label = choice->label;
        if (id == QLatin1String(NodeRows::DESCRIPTION)) {
            row.label.clear();
            row.value = scene->plot.description;
            row.wide = true;
            if (row.value.isEmpty()) {
                continue;
            }
        } else {
            row.value = sceneValue(node, *text, *scene, id);
        }
        content.rows.append(row);
    }
}

void MindMapContent::addThreadRows(const MindMapNode& node, const QStringList& rows,
                                   NodeContent& content) const {
    bool found = false;
    int events = 0;
    for (const auto& [id, thread] : threadsOf(node.link)) {
        if (id == node.thread) {
            found = true;
            events = thread.events;
        }
    }
    if (!found) {
        content.missing = true;
        return;
    }
    if (rows.contains(QLatin1String(NodeRows::EVENTS))) {
        //: A row of a node of a thread of a timeline on a mind map: how many events it has.
        //: In Polish: Wydarzenia
        content.rows.append(
            rowOf(QString::fromLatin1(NodeRows::EVENTS), tr("Events"), QString::number(events)));
    }
}

QImage MindMapContent::imageOf(const MindMapNode& node, const MindMapLook& look) const {
    if (m_book == nullptr) {
        return {};
    }
    QString image = node.image;
    if (image.isEmpty()) {
        image = look.portraits ? QString::fromLatin1(MindMapNode::PORTRAIT)
                               : QString::fromLatin1(MindMapNode::NO_IMAGE);
    }
    if (image == QLatin1String(MindMapNode::NO_IMAGE)) {
        return {};
    }
    if (image != QLatin1String(MindMapNode::PORTRAIT)) {
        return materialImage(image);
    }
    return portraitOf(node);
}

QImage MindMapContent::materialImage(const QString& materialId) const {
    const core::ProjectElement* material = m_book->findElement(materialId);
    if (material == nullptr) {
        return {};
    }
    const QString key = QStringLiteral("m:") + materialId;
    if (!m_images.contains(key)) {
        QImage read(m_book->filePathOf(*material));
        if (!read.isNull()) {
            read = read.scaled(QSize(IMAGE_WIDTH, IMAGE_HEIGHT), Qt::KeepAspectRatio,
                               Qt::SmoothTransformation);
        }
        m_images.insert(key, read);
    }
    return m_images.value(key);
}

QImage MindMapContent::portraitOf(const MindMapNode& node) const {
    const core::ProjectElement* card = m_book->findElement(node.link);
    if (card == nullptr || !core::ProjectManager::isCard(*card) ||
        node.kind != QLatin1String(MindMapNode::ELEMENT_KIND)) {
        return {};
    }
    const core::CardPortrait* portrait = card->card.mainPortrait();
    if (portrait == nullptr) {
        return {};
    }
    if (!portrait->isComposed()) {
        return materialImage(portrait->image);
    }
    const QString key = QStringLiteral("p:") + card->id;
    if (!m_images.contains(key)) {
        m_images.insert(key, gui::Avatar::imageOf(*portrait, gui::AvatarFrame::Bust,
                                                  QColor(card->card.color),
                                                  core::CardRelations::genderOf(*card),
                                                  QSize(IMAGE_HEIGHT, IMAGE_HEIGHT)));
    }
    return m_images.value(key);
}

NodeContent MindMapContent::contentOf(const MindMap& map, const MindMapNode& node,
                                      const QString& mapTitle, const MindMapLook& look) const {
    NodeContent content;
    const bool root = node.id == map.root();
    content.title = titleOf(map, node, mapTitle);
    const QString kind = node.kindOrIdea(root);
    const core::ProjectElement* element = m_book != nullptr && !node.link.isEmpty()
                                              ? m_book->findElement(node.link)
                                              : nullptr;
    if (node.isOwn(root)) {
        fillOwnNode(node, kind, element, content);
    } else if (element == nullptr) {
        content.missing = true;
        content.color = NodeColor::Element;
        content.icon = QStringLiteral("mindmap.kind.idea");
    } else {
        fillElementNode(node, kind, *element, content);
    }
    addMapRows(node, content);
    content.image = imageOf(node, look);
    return content;
}

void MindMapContent::fillOwnNode(const MindMapNode& node, const QString& kind,
                                 const core::ProjectElement* element, NodeContent& content) {
    content.kindName = ownKindName(kind);
    content.color = ownColorOf(kind);
    content.icon = ownIconOf(kind);
    content.elementId = element != nullptr ? element->id : QString();
    if (!node.link.isEmpty()) {
        //: A row of a node of a mind map: the element of the book it is about. In Polish:
        //: Element
        content.rows.append(rowOf(QString::fromLatin1(NodeRows::LINK), tr("Element"),
                                  element != nullptr ? element->title : tr("(deleted element)")));
    }
}

void MindMapContent::fillElementNode(const MindMapNode& node, const QString& kind,
                                     const core::ProjectElement& element,
                                     NodeContent& content) const {
    content.elementId = element.id;
    const QStringList rows = node.rows.value_or(defaultRows(node));
    if (kind == QLatin1String(MindMapNode::SCENE_KIND)) {
        //: The kind of a node of a mind map: a scene of a text. In Polish: Scena
        content.kindName = tr("Scene");
        content.color = NodeColor::Scene;
        content.icon = QStringLiteral("mindmap.kind.scene");
        addSceneRows(node, rows, content);
        return;
    }
    if (kind == QLatin1String(MindMapNode::THREAD_KIND)) {
        //: The kind of a node of a mind map: a thread of a timeline. In Polish: Wątek
        content.kindName = tr("Thread");
        content.color = NodeColor::Thread;
        content.icon = QStringLiteral("mindmap.kind.thread");
        addThreadRows(node, rows, content);
        return;
    }
    content.color = colorOf(element);
    const core::KindRef elementKind = core::ProjectManager::kindOf(element);
    content.kindName =
        elementKind ? elementKind.kind->name.text(gui::programLanguage()) : element.kind.kindId;
    content.icon = elementKind && !elementKind.kind->icon.isEmpty()
                       ? elementKind.kind->icon
                       : QStringLiteral("mindmap.kind.element");
    if (core::ProjectManager::isCard(element)) {
        content.cardKind = element.kind.toString();
        addCardRows(node, element, rows, content);
    } else if (content.color == NodeColor::Text) {
        addTextRows(node, element, rows, content);
    } else if (rows.contains(QLatin1String(NodeRows::DESCRIPTION)) &&
               !element.description.isEmpty()) {
        content.rows.append(rowOf(QString::fromLatin1(NodeRows::DESCRIPTION), QString(),
                                  element.description, true));
    }
}

void MindMapContent::addMapRows(const MindMapNode& node, NodeContent& content) {
    if (!node.note.isEmpty()) {
        content.rows.append(rowOf(QString::fromLatin1(NodeRows::NOTE), QString(), node.note, true));
    }
    for (const NodeAttribute& attribute : node.attributes) {
        content.rows.append(rowOf(QString::fromLatin1(NodeRows::ATTRIBUTE) + attribute.name,
                                  attribute.name, attribute.value));
    }
    if (!node.markers.isEmpty()) {
        NodeRow markers;
        markers.id = QString::fromLatin1(NodeRows::MARKERS);
        markers.markers = node.markers;
        content.rows.append(markers);
    }
}

}  // namespace kalahari::mindmap
