// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_file.cpp
/// @brief A mind map as an outline of text, and as its .kmap file

#include <kalahari/mindmap/mind_map.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLatin1String>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <utility>

namespace kalahari::mindmap {

namespace {

// Keys of the file
constexpr QLatin1String ID("id");
constexpr QLatin1String TEXT("text");
constexpr QLatin1String LINK("link");
constexpr QLatin1String NOTE("note");
constexpr QLatin1String MARKERS("markers");
constexpr QLatin1String COLOR("color");
constexpr QLatin1String CHILDREN("children");
constexpr QLatin1String COLLAPSED("collapsed");
constexpr QLatin1String FREE("free");
constexpr QLatin1String LOOSE("loose");
constexpr QLatin1String FROM("from");
constexpr QLatin1String TO("to");
constexpr QLatin1String LABEL("label");
constexpr QLatin1String FORMAT_KEY("format");
constexpr QLatin1String ROOT("root");
constexpr QLatin1String NODES("nodes");
constexpr QLatin1String CONNECTIONS("connections");
constexpr QLatin1String VIEW("view");
constexpr QLatin1String LAYOUT("layout");
constexpr QLatin1String MODE("mode");
constexpr QLatin1String ZOOM("zoom");
constexpr QLatin1String CENTRE("centre");
constexpr QLatin1String KIND("kind");
constexpr QLatin1String FOLDED("folded");
constexpr QLatin1String PLACE("place");
constexpr QLatin1String ROWS("rows");
constexpr QLatin1String ATTRIBUTES("attributes");
constexpr QLatin1String NAME("name");
constexpr QLatin1String VALUE("value");
constexpr QLatin1String IMAGE("image");
constexpr QLatin1String SCENE("scene");
constexpr QLatin1String PLANNED("planned");
constexpr QLatin1String THREAD("thread");
constexpr QLatin1String FRAMES("frames");
constexpr QLatin1String TITLE("title");
constexpr QLatin1String RELATIONS("relations");
constexpr QLatin1String KINDS("kinds");
constexpr QLatin1String FAMILY("family");
constexpr QLatin1String OTHERS("others");
constexpr QLatin1String ACROSS("across");
constexpr QLatin1String GENERATIONS("generations");

constexpr std::array<const char*, 4> LAYOUT_NAMES{"bothSides", "right", "down", "free"};
constexpr std::array<const char*, 2> MODE_NAMES{"map", "list"};

/// Spaces a tab stands for in the indent of an outline
constexpr int TAB_WIDTH = 4;

QJsonObject unknownOf(QJsonObject json, std::initializer_list<QLatin1String> known) {
    for (const QLatin1String key : known) {
        json.remove(key);
    }
    return json;
}

void setError(QString* error, const QString& text) {
    if (error != nullptr) {
        *error = text;
    }
}

QJsonArray pointToJson(const QPointF& point) {
    return QJsonArray{point.x(), point.y()};
}

std::optional<QPointF> pointFromJson(const QJsonValue& value) {
    const QJsonArray array = value.toArray();
    if (array.size() != 2 || !array.at(0).isDouble() || !array.at(1).isDouble()) {
        return std::nullopt;
    }
    return QPointF(array.at(0).toDouble(), array.at(1).toDouble());
}

QJsonObject nodeToJson(const MindMapNode& node) {
    QJsonObject json = node.extra;
    json.insert(ID, node.id);
    json.insert(TEXT, node.text);
    const std::array<std::pair<QLatin1String, const QString*>, 6> texts{{{KIND, &node.kind},
                                                                        {LINK, &node.link},
                                                                        {NOTE, &node.note},
                                                                        {COLOR, &node.color},
                                                                        {IMAGE, &node.image},
                                                                        {THREAD, &node.thread}}};
    for (const auto& [key, value] : texts) {
        if (!value->isEmpty()) {
            json.insert(key, *value);
        }
    }
    if (!node.markers.isEmpty()) {
        json.insert(MARKERS, QJsonArray::fromStringList(node.markers));
    }
    if (!node.children.isEmpty()) {
        json.insert(CHILDREN, QJsonArray::fromStringList(node.children));
    }
    if (node.collapsed) {
        json.insert(COLLAPSED, true);
    }
    if (node.folded) {
        json.insert(FOLDED, true);
    }
    if (node.place) {
        json.insert(PLACE, pointToJson(*node.place));
    } else {
        // Not on the map yet: the places of format 1 stay until it is
        if (node.freePlace) {
            json.insert(FREE, pointToJson(*node.freePlace));
        }
        if (node.loosePlace) {
            json.insert(LOOSE, pointToJson(*node.loosePlace));
        }
    }
    if (node.rows) {
        json.insert(ROWS, QJsonArray::fromStringList(*node.rows));
    }
    if (!node.attributes.isEmpty()) {
        QJsonArray attributes;
        for (const NodeAttribute& attribute : node.attributes) {
            QJsonObject item = attribute.extra;
            item.insert(NAME, attribute.name);
            item.insert(VALUE, attribute.value);
            attributes.append(item);
        }
        json.insert(ATTRIBUTES, attributes);
    }
    if (node.scene >= 0) {
        json.insert(SCENE, node.scene);
    }
    if (node.planned) {
        json.insert(PLANNED, true);
    }
    return json;
}

QStringList textsOf(const QJsonValue& value) {
    QStringList texts;
    for (const auto& item : value.toArray()) {
        if (item.isString() && !item.toString().isEmpty() && !texts.contains(item.toString())) {
            texts.append(item.toString());
        }
    }
    return texts;
}

MindMapNode nodeFromJson(const QJsonObject& json) {
    MindMapNode node;
    node.id = json.value(ID).toString();
    node.text = json.value(TEXT).toString();
    node.kind = json.value(KIND).toString();
    if (node.kind == QLatin1String(MindMapNode::IDEA_KIND)) {
        node.kind.clear();
    }
    node.link = json.value(LINK).toString();
    node.note = json.value(NOTE).toString();
    node.markers = textsOf(json.value(MARKERS));
    node.color = json.value(COLOR).toString();
    node.children = textsOf(json.value(CHILDREN));
    node.collapsed = json.value(COLLAPSED).toBool();
    node.folded = json.value(FOLDED).toBool();
    node.place = pointFromJson(json.value(PLACE));
    if (!node.place) {
        node.freePlace = pointFromJson(json.value(FREE));
        node.loosePlace = pointFromJson(json.value(LOOSE));
    }
    if (json.value(ROWS).isArray()) {
        node.rows = textsOf(json.value(ROWS));
    }
    for (const auto& value : json.value(ATTRIBUTES).toArray()) {
        const QJsonObject item = value.toObject();
        node.attributes.append(NodeAttribute{.name=item.value(NAME).toString(),
                                             .value=item.value(VALUE).toString(),
                                             .extra=unknownOf(item, {NAME, VALUE})});
    }
    node.attributes.removeIf(
        [](const NodeAttribute& attribute) { return attribute.name.trimmed().isEmpty(); });
    node.image = json.value(IMAGE).toString();
    node.scene = json.value(SCENE).toInt(-1);
    node.planned = json.value(PLANNED).toBool();
    node.thread = json.value(THREAD).toString();
    node.extra = unknownOf(json,
                           {ID, TEXT, KIND, LINK, NOTE, MARKERS, COLOR, CHILDREN, COLLAPSED, FOLDED,
                            PLACE, FREE, LOOSE, ROWS, ATTRIBUTES, IMAGE, SCENE, PLANNED, THREAD});
    return node;
}

QJsonObject frameToJson(const MindMapFrame& frame) {
    QJsonObject json = frame.extra;
    json.insert(ID, frame.id);
    json.insert(TITLE, frame.title);
    json.insert(NODES, QJsonArray::fromStringList(frame.nodes));
    if (!frame.color.isEmpty()) {
        json.insert(COLOR, frame.color);
    }
    return json;
}

MindMapFrame frameFromJson(const QJsonObject& json) {
    return MindMapFrame{.id=json.value(ID).toString(), .title=json.value(TITLE).toString(),
                        .nodes=textsOf(json.value(NODES)), .color=json.value(COLOR).toString(),
                        .extra=unknownOf(json, {ID, TITLE, NODES, COLOR})};
}

QJsonObject relationsToJson(const RelationMapOptions& options) {
    QJsonObject json = options.extra;
    json.insert(KINDS, QJsonArray::fromStringList(options.kinds));
    json.insert(FAMILY, options.family);
    json.insert(OTHERS, options.others);
    json.insert(ACROSS, options.across);
    json.insert(GENERATIONS, options.generations);
    return json;
}

RelationMapOptions relationsFromJson(const QJsonObject& json) {
    RelationMapOptions options;
    options.kinds = textsOf(json.value(KINDS));
    options.family = json.value(FAMILY).toBool(options.family);
    options.others = json.value(OTHERS).toBool(options.others);
    options.across = json.value(ACROSS).toBool(options.across);
    options.generations = json.value(GENERATIONS).toBool(options.generations);
    options.extra = unknownOf(json, {KINDS, FAMILY, OTHERS, ACROSS, GENERATIONS});
    return options;
}

/// A line of an outline: how deep its indent is, and its text without a bullet
struct OutlineLine {
    int indent = 0;
    QString text;
};

std::optional<OutlineLine> outlineLine(const QString& line) {
    static const QRegularExpression bullet(QStringLiteral("^(?:[-*+•·–]|\\d{1,3}[.)])\\s+"));
    int indent = 0;
    qsizetype at = 0;
    for (; at < line.size() && line.at(at).isSpace(); ++at) {
        indent += line.at(at) == QLatin1Char('\t') ? TAB_WIDTH : 1;
    }
    QString text = line.mid(at).trimmed();
    text.remove(bullet);
    if (text.isEmpty()) {
        return std::nullopt;
    }
    return OutlineLine{indent, text};
}

}  // namespace

// =============================================================================
// Outlines
// =============================================================================

QString MindMap::outlineOf(const QString& id,
                           const std::function<QString(const MindMapNode&)>& shownText) const {
    QStringList lines;
    const std::function<void(const QString&, int)> add = [&](const QString& at, int level) {
        const MindMapNode* own = node(at);
        if (own == nullptr) {
            return;
        }
        lines.append(QString(level, QLatin1Char('\t')) + shownText(*own));
        for (const QString& child : own->children) {
            add(child, level + 1);
        }
    };
    add(id, 0);
    return lines.join(QLatin1Char('\n'));
}

QStringList MindMap::addOutline(const QString& parent, const QString& text, qsizetype index) {
    QStringList added;
    if (node(parent) == nullptr) {
        return added;
    }
    // The nodes the next line can go into, with their indents
    QList<std::pair<int, QString>> open;
    qsizetype at = index;
    for (const QString& line : text.split(QRegularExpression(QStringLiteral("\r\n|\r|\n")))) {
        const std::optional<OutlineLine> read = outlineLine(line);
        if (!read) {
            continue;
        }
        const OutlineLine& item = *read;
        while (!open.isEmpty() && open.last().first >= item.indent) {
            open.removeLast();
        }
        QString id;
        if (open.isEmpty()) {
            id = addChild(parent, item.text, at);
            if (at >= 0) {
                ++at;
            }
            added.append(id);
        } else {
            id = addChild(open.last().second, item.text);
        }
        open.append({item.indent, id});
    }
    return added;
}

// =============================================================================
// File
// =============================================================================

QJsonObject MindMap::toJson() const {
    QJsonArray nodes;
    for (const QString& id : nodeIds()) {
        nodes.append(nodeToJson(m_nodes.value(id)));
    }
    QJsonArray connections;
    for (const MindMapConnection& connection : m_connections) {
        QJsonObject json = connection.extra;
        json.insert(FROM, connection.from);
        json.insert(TO, connection.to);
        if (!connection.label.isEmpty()) {
            json.insert(LABEL, connection.label);
        }
        connections.append(json);
    }
    QJsonObject view = m_viewExtra;
    view.insert(LAYOUT, nameOf(m_layout));
    view.insert(MODE, QLatin1String(MODE_NAMES.at(static_cast<std::size_t>(m_mode))));
    view.insert(ZOOM, m_zoom);
    if (m_centre) {
        view.insert(CENTRE, pointToJson(*m_centre));
    }
    QJsonObject json = m_extra;
    json.insert(FORMAT_KEY, FORMAT);
    json.insert(ROOT, m_root);
    json.insert(NODES, nodes);
    json.insert(CONNECTIONS, connections);
    if (!m_frames.isEmpty()) {
        QJsonArray frames;
        for (const MindMapFrame& frame : m_frames) {
            frames.append(frameToJson(frame));
        }
        json.insert(FRAMES, frames);
    }
    if (m_relationMap) {
        json.insert(RELATIONS, relationsToJson(*m_relationMap));
    }
    json.insert(VIEW, view);
    return json;
}

bool MindMap::fromJson(const QJsonObject& json, QString* error) {
    *this = MindMap();
    const int format = json.value(FORMAT_KEY).toInt(FORMAT);
    if (format > FORMAT) {
        setError(error, QStringLiteral("the mind map has format %1, this version of Kalahari "
                                       "reads format %2")
                            .arg(format)
                            .arg(FORMAT));
        return false;
    }
    QHash<QString, MindMapNode> read;
    QStringList order;
    for (const auto& value : json.value(NODES).toArray()) {
        const MindMapNode own = nodeFromJson(value.toObject());
        if (!own.id.isEmpty() && !read.contains(own.id)) {
            read.insert(own.id, own);
            order.append(own.id);
        }
    }
    const QString root = json.value(ROOT).toString();
    if (!read.contains(root)) {
        setError(error, QStringLiteral("the mind map has no main topic"));
        return false;
    }
    m_nodes.clear();
    m_root = root;

    // Each node once, under its first parent; nodes that no parent reaches are loose
    QSet<QString> placed;
    const std::function<void(const QString&)> place = [&](const QString& id) {
        placed.insert(id);
        MindMapNode own = read.value(id);
        own.children.removeIf([&](const QString& child) {
            return !read.contains(child) || placed.contains(child) || child == root;
        });
        for (const QString& child : own.children) {
            placed.insert(child);
        }
        m_nodes.insert(id, own);
        for (const QString& child : own.children) {
            m_parents.insert(child, id);
            place(child);
        }
    };
    place(root);
    m_nodes[root].loosePlace.reset();
    for (const QString& id : order) {
        if (!placed.contains(id)) {
            place(id);
            m_loose.append(id);
            if (!m_nodes[id].loosePlace && !m_nodes[id].place) {
                m_nodes[id].loosePlace = QPointF();
            }
        }
    }
    for (MindMapNode& own : m_nodes) {
        if (!m_loose.contains(own.id)) {
            own.loosePlace.reset();
        }
    }

    for (const auto& value : json.value(CONNECTIONS).toArray()) {
        const QJsonObject item = value.toObject();
        if (connect(item.value(FROM).toString(), item.value(TO).toString(),
                    item.value(LABEL).toString())) {
            m_connections.last().extra = unknownOf(item, {FROM, TO, LABEL});
        }
    }
    for (const auto& value : json.value(FRAMES).toArray()) {
        const MindMapFrame frame = frameFromJson(value.toObject());
        if (this->frame(frame.id) == nullptr) {
            setFrame(frame);
        }
    }
    if (json.value(RELATIONS).isObject()) {
        m_relationMap = relationsFromJson(json.value(RELATIONS).toObject());
    }
    const QJsonObject view = json.value(VIEW).toObject();
    m_layout = layoutOf(view.value(LAYOUT).toString()).value_or(m_layout);
    m_mode = view.value(MODE).toString() == QLatin1String(MODE_NAMES.at(1)) ? MindMapMode::List
                                                                            : MindMapMode::Map;
    setZoom(view.value(ZOOM).toDouble(m_zoom));
    m_centre = pointFromJson(view.value(CENTRE));
    m_viewExtra = unknownOf(view, {LAYOUT, MODE, ZOOM, CENTRE});
    m_extra = unknownOf(json, {FORMAT_KEY, ROOT, NODES, CONNECTIONS, FRAMES, RELATIONS, VIEW});
    return true;
}

bool MindMap::load(const QString& path, QString* error) {
    *this = MindMap();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("%1: %2").arg(path, file.errorString()));
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (!document.isObject()) {
        setError(error, QStringLiteral("%1: %2").arg(path, parseError.errorString()));
        return false;
    }
    if (!fromJson(document.object(), error)) {
        if (error != nullptr) {
            *error = QStringLiteral("%1: %2").arg(path, *error);
        }
        return false;
    }
    return true;
}

bool MindMap::save(const QString& path, QString* error) const {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("%1: %2").arg(path, file.errorString()));
        return false;
    }
    file.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        setError(error, QStringLiteral("%1: %2").arg(path, file.errorString()));
        return false;
    }
    return true;
}

QString MindMap::nameOf(MindMapLayout layout) {
    return QString::fromLatin1(LAYOUT_NAMES.at(static_cast<std::size_t>(layout)));
}

std::optional<MindMapLayout> MindMap::layoutOf(const QString& name) {
    for (std::size_t i = 0; i < LAYOUT_NAMES.size(); ++i) {
        if (name == QLatin1String(LAYOUT_NAMES.at(i))) {
            return static_cast<MindMapLayout>(i);
        }
    }
    return std::nullopt;
}

}  // namespace kalahari::mindmap
