// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file scrivener_reader.cpp
/// @brief Import of a project of Scrivener: its binder, its documents and their metadata, and
///        the texts and parts of its draft

#include "kalahari/editor/scrivener_import.h"

#include "kalahari/editor/book_import.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>
#include <QXmlStreamReader>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

constexpr int MAX_HEADING_LEVEL = 9;
constexpr int PART_LEVEL = 1;
constexpr int TEXT_LEVEL = 2;
constexpr int SECONDS_PER_MINUTE = 60;
constexpr int MINUTES_PER_HOUR = 60;
constexpr int MAX_BINDER_DEPTH = 64;  ///< Items deeper than this are left out

/// The files of a document in its folder Files/Data/<UUID>/
constexpr QLatin1String CONTENT("content.rtf");
constexpr QLatin1String SYNOPSIS("synopsis.txt");
constexpr QLatin1String NOTES("notes.rtf");
constexpr QLatin1String COMMENTS("content.comments");

/// An element of XML with its children
struct Node {
    QString name;
    QXmlStreamAttributes attributes;
    std::vector<Node> children;
    QString text;  ///< Its own characters

    /// Its first child @p local, or nullptr
    [[nodiscard]] const Node* child(QLatin1String local) const {
        const auto it =
            std::ranges::find_if(children, [local](const Node& node) { return node.name == local; });
        return it == children.end() ? nullptr : &*it;
    }

    /// The text of its child @p local, trimmed; empty: none
    [[nodiscard]] QString value(QLatin1String local) const {
        const Node* found = child(local);
        return found != nullptr ? found->text.trimmed() : QString();
    }

    /// Its attribute @p local; empty: none
    [[nodiscard]] QString attr(QLatin1String local) const {
        return attributes.value(local).toString();
    }
};

/// The tree of an XML document; false when it is not well-formed
bool readXml(const QByteArray& data, Node* root) {
    QXmlStreamReader reader(data);
    std::vector<Node*> open;
    bool started = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            Node* parent = open.empty() ? nullptr : open.back();
            Node* node = root;
            if (parent != nullptr) {
                parent->children.emplace_back();
                node = &parent->children.back();
            } else if (started) {
                return false;  // a second root
            }
            started = true;
            node->name = reader.name().toString();
            node->attributes = reader.attributes();
            open.push_back(node);
        } else if (reader.isEndElement() && !open.empty()) {
            open.pop_back();
        } else if (reader.isCharacters() && !open.empty()) {
            open.back()->text += reader.text();
        }
    }
    return started && !reader.hasError();
}

/// The bytes of a file; empty when it cannot be read
QByteArray contentsOf(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/// The plain text of a document's paragraphs, one in a line
QString plainTextOf(const ImportDocument& document) {
    QStringList lines;
    for (const ImportBlock& block : document.blocks) {
        if (block.kind == ImportBlock::Kind::Paragraph) {
            lines << importPlainText(block).trimmed();
        }
    }
    return lines.join(QLatin1Char('\n')).trimmed();
}

/// The parts of the time of a snapshot in index.xml ("2025-10-27 02:20:40 -0700"): the date,
/// the time, the sign of the offset from UTC, its hours and minutes
QRegularExpressionMatch snapshotTimeParts(const QString& text) {
    static const QRegularExpression pattern(
        QStringLiteral("^(?<date>\\d{4}-\\d{2}-\\d{2})[ T](?<hours>\\d{2}):(?<minutes>\\d{2}):"
                       "(?<seconds>\\d{2})(?: ?(?<sign>[+-])(?<offsetHours>\\d{2}):?"
                       "(?<offsetMinutes>\\d{2}))?$"));
    return pattern.match(text.trimmed());
}

/// The time of a snapshot in index.xml; invalid: not one
QDateTime snapshotTime(const QString& text) {
    const QRegularExpressionMatch match = snapshotTimeParts(text);
    if (!match.hasMatch()) {
        return {};
    }
    const QDate date = QDate::fromString(match.captured(u"date"), Qt::ISODate);
    const QTime time(match.captured(u"hours").toInt(), match.captured(u"minutes").toInt(),
                     match.captured(u"seconds").toInt());
    const QString sign = match.captured(u"sign");
    if (sign.isEmpty()) {
        return {date, time};
    }
    const int minutes = (match.captured(u"offsetHours").toInt() * MINUTES_PER_HOUR) +
                        match.captured(u"offsetMinutes").toInt();
    const int offset = (sign == QLatin1String("-") ? -minutes : minutes) * SECONDS_PER_MINUTE;
    return {date, time, QTimeZone(offset)};
}

/// The name of the file of a snapshot of its time in index.xml:
/// "2025-10-27-02-20-40-0700.rtf"; empty: not a time
QString snapshotFileName(const QString& text) {
    const QRegularExpressionMatch match = snapshotTimeParts(text);
    if (!match.hasMatch()) {
        return {};
    }
    QString name = QStringLiteral("%1-%2-%3-%4")
                       .arg(match.captured(u"date"), match.captured(u"hours"),
                            match.captured(u"minutes"), match.captured(u"seconds"));
    if (const QString hours = match.captured(u"offsetHours"); !hours.isEmpty()) {
        name += QLatin1Char('-') + hours + match.captured(u"offsetMinutes");
    }
    return name + QStringLiteral(".rtf");
}

/// The time of a snapshot of the name of its file, without its offset from UTC (its sign is
/// not in the name); invalid: not a time
QDateTime snapshotTimeOfFile(const QString& fileName) {
    static const QRegularExpression pattern(QStringLiteral(
        "^(?<date>\\d{4}-\\d{2}-\\d{2})-(?<hours>\\d{2})-(?<minutes>\\d{2})-(?<seconds>\\d{2})"));
    const QRegularExpressionMatch match = pattern.match(fileName);
    if (!match.hasMatch()) {
        return {};
    }
    return {QDate::fromString(match.captured(u"date"), Qt::ISODate),
            QTime(match.captured(u"hours").toInt(), match.captured(u"minutes").toInt(),
                  match.captured(u"seconds").toInt())};
}

/// Whether a block has something of a text: a character, a picture, a table
bool hasContent(const ImportBlock& block) {
    if (block.kind == ImportBlock::Kind::Table) {
        return true;
    }
    return std::ranges::any_of(block.runs, [](const ImportRun& run) {
        return run.kind == ImportRun::Kind::Image ||
               (run.kind == ImportRun::Kind::Text && !run.text.trimmed().isEmpty());
    });
}

/// The comment or the footnote of element @p comment of content.comments: its paragraphs
LinkedNote linkedNoteOf(const Node& comment) {
    LinkedNote note;
    note.footnote = comment.attr(QLatin1String("Footnote"))
                        .compare(QLatin1String("Yes"), Qt::CaseInsensitive) == 0;
    const ImportDocument text = readRtf(comment.text.trimmed().toUtf8());
    for (const ImportBlock& block : text.blocks) {
        if (block.kind == ImportBlock::Kind::Paragraph) {
            note.paragraphs.push_back(block);
        }
    }
    return note;
}

/// The comments and the footnotes the text links to (scrivcmt://<ID>), of file @p path
QHash<QString, LinkedNote> readComments(const QString& path) {
    QHash<QString, LinkedNote> linked;
    const QByteArray data = contentsOf(path);
    Node root;
    if (data.isEmpty() || !readXml(data, &root)) {
        return linked;
    }
    std::vector<const Node*> waiting{&root};  // the next element at the back
    while (!waiting.empty()) {
        const Node* node = waiting.back();
        waiting.pop_back();
        if (const QString id = node->attr(QLatin1String("ID"));
            node->name == QLatin1String("Comment") && !id.isEmpty()) {
            linked.insert(id, linkedNoteOf(*node));
            continue;
        }
        for (const Node& child : node->children | std::views::reverse) {
            waiting.push_back(&child);
        }
    }
    return linked;
}

/// The snapshots the index.xml of @p folder names: their titles and times
std::vector<std::pair<QString, QString>> snapshotEntries(const QDir& folder) {
    std::vector<std::pair<QString, QString>> entries;
    Node index;
    const QByteArray data = contentsOf(folder.filePath(QStringLiteral("index.xml")));
    if (data.isEmpty() || !readXml(data, &index)) {
        return entries;
    }
    for (const Node& node : index.children) {
        if (node.name == QLatin1String("Snapshot")) {
            entries.emplace_back(node.value(QLatin1String("Title")),
                                 node.value(QLatin1String("Date")));
        }
    }
    return entries;
}

/// The snapshot in file @p name of @p folder, of the time its name says
ScrivenerSnapshot readSnapshot(const QDir& folder, const QString& name,
                               const RtfReadOptions& options) {
    ScrivenerSnapshot snapshot;
    snapshot.created = snapshotTimeOfFile(name);
    snapshot.text = readRtf(contentsOf(folder.filePath(name)), options);
    return snapshot;
}

/// The snapshots of a document in @p folder (Snapshots/<UUID>.snapshots), from the oldest:
/// those index.xml names, each in the file of its time, else the files of RTF in the order of
/// their names (of their times)
std::vector<ScrivenerSnapshot> readSnapshots(const QDir& folder, const RtfReadOptions& options) {
    std::vector<ScrivenerSnapshot> snapshots;
    if (!folder.exists()) {
        return snapshots;
    }
    QStringList files = folder.entryList({QStringLiteral("*.rtf")}, QDir::Files, QDir::Name);
    const std::vector<std::pair<QString, QString>> entries = snapshotEntries(folder);
    // Each entry in the file of its time, else in the file of its place (when they are as
    // many as the files)
    const bool byPlace = std::cmp_equal(entries.size(), files.size());
    const QStringList all = files;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& [title, time] = entries[i];
        const QString place = all.value(static_cast<qsizetype>(i));
        QString name = snapshotFileName(time);
        if (!files.contains(name)) {
            name = byPlace && files.contains(place) ? place : QString();
        }
        if (name.isEmpty()) {
            continue;
        }
        files.removeAll(name);
        ScrivenerSnapshot snapshot = readSnapshot(folder, name, options);
        snapshot.title = title;
        snapshot.created = snapshotTime(time);
        snapshots.push_back(std::move(snapshot));
    }
    for (const QString& name : files) {
        snapshots.push_back(readSnapshot(folder, name, options));
    }
    std::ranges::stable_sort(snapshots, std::less<>(), [](const ScrivenerSnapshot& snapshot) {
        return snapshot.created.isValid() ? snapshot.created.toMSecsSinceEpoch()
                                          : std::numeric_limits<qint64>::min();
    });
    return snapshots;
}

/// The reader of a project's binder and of the files of its documents
class ProjectReader {
public:
    ProjectReader(const QString& folder, const Node& root)
        : m_data(QDir(folder).filePath(QStringLiteral("Files/Data"))),
          m_snapshots(QDir(folder).filePath(QStringLiteral("Snapshots"))) {
        readNames(root);
    }

    /// The item of @p node of the binder, with the items in it (to MAX_BINDER_DEPTH)
    [[nodiscard]] ScrivenerItem readItem(const Node& node) const {
        ScrivenerItem top = itemOf(node);
        struct Waiting {
            const Node* node;     // with the items in it
            ScrivenerItem* item;  // to get them
            int depth;
        };
        std::vector<Waiting> waiting{{.node = &node, .item = &top, .depth = 0}};
        while (!waiting.empty()) {
            const Waiting now = waiting.back();
            waiting.pop_back();
            const Node* children = now.node->child(QLatin1String("Children"));
            if (children == nullptr || now.depth >= MAX_BINDER_DEPTH) {
                continue;
            }
            std::vector<const Node*> nodes;
            for (const Node& child : children->children) {
                if (child.name == QLatin1String("BinderItem")) {
                    nodes.push_back(&child);
                    now.item->children.push_back(itemOf(child));
                }
            }
            // The list of the items is whole: the places of its items stay
            for (std::size_t i = 0; i < nodes.size(); ++i) {
                waiting.push_back(
                    {.node = nodes[i], .item = &now.item->children[i], .depth = now.depth + 1});
            }
        }
        return top;
    }

    /// The item of @p node of the binder, without the items in it
    [[nodiscard]] ScrivenerItem itemOf(const Node& node) const {
        ScrivenerItem item;
        item.id = node.attr(QLatin1String("UUID"));
        if (item.id.isEmpty()) {
            item.id = node.attr(QLatin1String("ID"));
        }
        item.type = node.attr(QLatin1String("Type"));
        item.title = node.value(QLatin1String("Title"));
        if (item.type.contains(QLatin1String("Folder"))) {
            item.kind = ScrivenerItem::Kind::Folder;
        } else if (item.type != QLatin1String("Text")) {
            item.kind = ScrivenerItem::Kind::File;
        }
        readMetaData(node, item);
        readFiles(item);
        return item;
    }

private:
    /// The names of the labels, the statuses and the keywords by their ids
    void readNames(const Node& root) {
        const auto names = [](const Node* list, QLatin1String element, QHash<QString, QString>& into) {
            if (!list) {
                return;
            }
            for (const Node& node : list->children) {
                const QString id = node.attr(QLatin1String("ID"));
                if (node.name != element || id.isEmpty() || id == QLatin1String("-1")) {
                    continue;  // -1: No Label, No Status
                }
                const QString title = node.value(QLatin1String("Title"));
                into.insert(id, title.isEmpty() ? node.text.trimmed() : title);
            }
        };
        if (const Node* labels = root.child(QLatin1String("LabelSettings"))) {
            names(labels->child(QLatin1String("Labels")), QLatin1String("Label"), m_labels);
        }
        if (const Node* statuses = root.child(QLatin1String("StatusSettings"))) {
            names(statuses->child(QLatin1String("StatusItems")), QLatin1String("Status"),
                  m_statuses);
        }
        names(root.child(QLatin1String("Keywords")), QLatin1String("Keyword"), m_keywords);
    }

    void readMetaData(const Node& node, ScrivenerItem& item) const {
        if (const Node* meta = node.child(QLatin1String("MetaData"))) {
            item.compiled = meta->value(QLatin1String("IncludeInCompile"))
                                .compare(QLatin1String("No"), Qt::CaseInsensitive) != 0;
            item.label = m_labels.value(meta->value(QLatin1String("LabelID")));
            item.status = m_statuses.value(meta->value(QLatin1String("StatusID")));
        }
        // Its keywords: by their ids (KeywordID), or by their names (Keyword)
        if (const Node* keywords = node.child(QLatin1String("Keywords"))) {
            for (const Node& keyword : keywords->children) {
                const QString text = keyword.text.trimmed();
                QString name = keyword.name == QLatin1String("KeywordID") ? m_keywords.value(text)
                                                                           : text;
                if (keyword.name == QLatin1String("Keyword") && name.isEmpty()) {
                    name = m_keywords.value(keyword.attr(QLatin1String("ID")));
                }
                if (!name.isEmpty() && !item.keywords.contains(name)) {
                    item.keywords << name;
                }
            }
        }
    }

    /// Its text, synopsis, notes, comments, snapshots, and the file of a document of research
    void readFiles(ScrivenerItem& item) const {
        if (item.id.isEmpty()) {
            return;
        }
        const QDir folder(QDir(m_data).filePath(item.id));
        item.synopsis = QString::fromUtf8(contentsOf(folder.filePath(SYNOPSIS))).trimmed();
        if (const QByteArray notes = contentsOf(folder.filePath(NOTES)); !notes.isEmpty()) {
            item.notes = plainTextOf(readRtf(notes));
        }
        RtfReadOptions options;
        options.folder = folder.path();
        options.linked = readComments(folder.filePath(COMMENTS));
        if (const QByteArray content = contentsOf(folder.filePath(CONTENT)); !content.isEmpty()) {
            item.text = readRtf(content, options);
        }
        if (item.kind == ScrivenerItem::Kind::File) {
            const QStringList files = folder.entryList({QStringLiteral("content.*")}, QDir::Files, QDir::Name);
            for (const QString& name : files) {
                if (name != CONTENT && name != COMMENTS) {
                    item.file = folder.filePath(name);
                    break;
                }
            }
        }
        item.snapshots =
            readSnapshots(QDir(m_snapshots).filePath(item.id + QStringLiteral(".snapshots")), options);
    }

    QString m_data;
    QString m_snapshots;
    QHash<QString, QString> m_labels;
    QHash<QString, QString> m_statuses;
    QHash<QString, QString> m_keywords;
};

/// The documents of @p items, with those in them
int countItems(const std::vector<ScrivenerItem>& items) {
    int count = 0;
    std::vector<const std::vector<ScrivenerItem>*> lists{&items};
    while (!lists.empty()) {
        const std::vector<ScrivenerItem>& list = *lists.back();
        lists.pop_back();
        count += static_cast<int>(list.size());
        for (const ScrivenerItem& item : list) {
            lists.push_back(&item.children);
        }
    }
    return count;
}

// =============================================================================
// The texts of the draft
// =============================================================================

/// How far a status of the book is: "draft" 0, "revision" 1, "final" 2; -1: none
int progressOf(const QString& status) {
    static const QStringList order{QStringLiteral("draft"), QStringLiteral("revision"),
                                   QStringLiteral("final")};
    return static_cast<int>(order.indexOf(scrivenerBookStatus(status)));
}

/// The builder of the draft's document and of its texts
class DraftBuilder {
public:
    DraftBuilder(const ScrivenerProject& project, const ScrivenerDraftOptions& options)
        : m_options(options) {
        m_draft.document.title = project.title;
        m_draft.document.author = project.author;
    }

    ScrivenerDraft build(const std::vector<ScrivenerItem>& items) {
        addTop(items);
        closeText();
        return std::move(m_draft);
    }

private:
    /// Whether @p item goes to the draft: not a file, and Included in Compile when the options
    /// take only those
    [[nodiscard]] bool included(const ScrivenerItem& item) const {
        return item.kind != ScrivenerItem::Kind::File && (item.compiled || !m_options.compiledOnly);
    }

    static bool isContainer(const ScrivenerItem& item) { return !item.children.empty(); }

    /// The items of @p items that go to the draft, in the order of the binder; an item left out
    /// (counted) gives its place to its documents; with @p inside, the documents in the items
    /// that go to the draft too
    std::vector<const ScrivenerItem*> includedOf(const std::vector<ScrivenerItem>& items,
                                                 bool inside) {
        std::vector<const ScrivenerItem*> found;
        std::vector<const ScrivenerItem*> waiting;  // the next item at the back
        const auto wait = [&waiting](const std::vector<ScrivenerItem>& those) {
            for (const ScrivenerItem& item : std::views::reverse(those)) {
                waiting.push_back(&item);
            }
        };
        wait(items);
        while (!waiting.empty()) {
            const ScrivenerItem& item = *waiting.back();
            waiting.pop_back();
            const bool goes = included(item);
            if (goes) {
                found.push_back(&item);
            } else {
                countLeftOut(item);
            }
            if (!goes || inside) {
                wait(item.children);  // before the items after it
            }
        }
        return found;
    }

    /// The items at the top of the draft: parts and texts
    void addTop(const std::vector<ScrivenerItem>& items) {
        for (const ScrivenerItem* item : includedOf(items, false)) {
            if (std::ranges::any_of(item->children, isContainer)) {
                addPart(*item);
            } else {
                addText(*item, false);
            }
        }
    }

    void addPart(const ScrivenerItem& item) {
        closeText();
        m_draft.document.blocks.push_back(heading(item.title, PART_LEVEL));
        ScrivenerText part = metadataOf(item);
        part.piece.part = true;
        part.piece.title = item.title;
        part.piece.from = m_draft.document.blocks.size();
        part.piece.to = part.piece.from;
        m_draft.texts.push_back(std::move(part));
        // The part's own text: a text of the part with its title
        if (item.hasText()) {
            ScrivenerText own;
            own.piece.inPart = true;
            own.piece.title = item.title;
            startText(std::move(own));
            appendScene(item.text, nullptr);
        }
        addInPart(item.children);
    }

    /// The texts of a part
    void addInPart(const std::vector<ScrivenerItem>& items) {
        for (const ScrivenerItem* item : includedOf(items, false)) {
            addText(*item, true);
        }
    }

    /// A text of an item: its own text, and those of the items in it (its scenes)
    void addText(const ScrivenerItem& item, bool inPart) {
        const std::vector<const ScrivenerItem*> scenes = includedOf(item.children, true);
        if (item.kind == ScrivenerItem::Kind::Folder && scenes.empty() && !item.hasText()) {
            return;  // an empty folder
        }
        closeText();
        m_draft.document.blocks.push_back(heading(item.title, TEXT_LEVEL));
        ScrivenerText text = metadataOf(item);
        text.piece.inPart = inPart;
        text.piece.title = item.title;
        int progress = progressOf(item.status);
        for (const ScrivenerItem* scene : scenes) {
            text.scenes.push_back({.title = scene->title,
                                   .synopsis = scene->synopsis,
                                   .notes = scene->notes,
                                   .label = scene->label,
                                   .status = scene->status,
                                   .keywords = scene->keywords});
            const int sceneProgress = progressOf(scene->status);
            if (item.status.isEmpty() && sceneProgress >= 0 && (progress < 0 || sceneProgress < progress)) {
                progress = sceneProgress;
                text.status = scene->status;
            }
        }
        if (scenes.empty()) {
            // Versions of the text: their headings as low as its own
            text.snapshots = item.snapshots;
            for (ScrivenerSnapshot& snapshot : text.snapshots) {
                lowerHeadings(snapshot.text);
            }
        } else {
            m_draft.sceneSnapshots += static_cast<int>(item.snapshots.size());
            for (const ScrivenerItem* scene : scenes) {
                m_draft.sceneSnapshots += static_cast<int>(scene->snapshots.size());
            }
        }
        startText(std::move(text));
        appendScene(item.text, nullptr);
        for (const ScrivenerItem* scene : scenes) {
            appendScene(scene->text, &scene->title);
        }
    }

    void countLeftOut(const ScrivenerItem& item) {
        if (item.kind != ScrivenerItem::Kind::File) {
            ++m_draft.excluded;
        }
    }

    /// A text with the synopsis, notes, label, status and keywords of @p item
    [[nodiscard]] static ScrivenerText metadataOf(const ScrivenerItem& item) {
        ScrivenerText text;
        text.synopsis = item.synopsis;
        text.notes = item.notes;
        text.label = item.label;
        text.status = item.status;
        text.keywords = item.keywords;
        return text;
    }

    static ImportBlock heading(const QString& title, int level) {
        ImportBlock block;
        block.headingLevel = level;
        ImportRun run;
        run.text = title;
        block.runs.push_back(std::move(run));
        return block;
    }

    /// A text starts after its heading (the text before it is closed)
    void startText(ScrivenerText text) {
        text.piece.from = m_draft.document.blocks.size();
        m_text = std::move(text);
        m_scenes = 0;
    }

    void closeText() {
        if (!m_text) {
            return;
        }
        m_text->piece.to = m_draft.document.blocks.size();
        m_text->piece.words = importWords(m_draft.document, m_text->piece.from, m_text->piece.to);
        m_draft.texts.push_back(std::move(*m_text));
        m_text.reset();
    }

    /// A document of the text: a scene (with its @p title) after its scene break or its title,
    /// as the options say, or the text's own (@p title nullptr); its headings a level lower
    /// than the titles
    void appendScene(const ImportDocument& scene, const QString* title) {
        if (!hasText(scene)) {
            return;
        }
        using Scenes = ScrivenerDraftOptions::Scenes;
        ImportDocument copy = scene;
        lowerHeadings(copy);
        if (m_options.scenes == Scenes::Titles && title != nullptr && !title->trimmed().isEmpty()) {
            m_draft.document.blocks.push_back(heading(title->trimmed(), TEXT_LEVEL + 1));
        } else if (m_scenes > 0 && m_options.scenes != Scenes::None) {
            ImportBlock sceneBreak;
            sceneBreak.kind = ImportBlock::Kind::SceneBreak;
            m_draft.document.blocks.push_back(std::move(sceneBreak));
        }
        ++m_scenes;
        appendImportDocument(m_draft.document, std::move(copy));
    }

    /// The headings of a document of a text a level lower than the titles: of the texts, and
    /// of the scenes when they have titles
    void lowerHeadings(ImportDocument& document) const {
        const int lower =
            m_options.scenes == ScrivenerDraftOptions::Scenes::Titles ? TEXT_LEVEL + 1 : TEXT_LEVEL;
        for (ImportBlock& block : document.blocks) {
            if (const int level = document.headingLevelOf(block); level > 0) {
                block.headingLevel = std::min(level + lower, MAX_HEADING_LEVEL);
            }
        }
    }

    static bool hasText(const ImportDocument& document) {
        return std::ranges::any_of(document.blocks, hasContent);
    }

    ScrivenerDraftOptions m_options;
    ScrivenerDraft m_draft;
    std::optional<ScrivenerText> m_text;  ///< The text being written
    int m_scenes = 0;                     ///< The documents in it
};

/// Of the blocks of a document appended to another: their notes, images, annotations and lists
/// after those of the other, their styles' keys as the other has them
void shiftBlocks(std::vector<ImportBlock>& blocks, const ImportOffsets& offsets,
                 const QHash<QString, QString>& styles) {
    changeImportBlocks(blocks, [&offsets, &styles](ImportBlock& block) {
        if (!block.style.isEmpty()) {
            block.style = styles.value(block.style, block.style);
        }
        shiftImportBlock(block, offsets);
    });
}

/// Add the styles @p added of a document appended to another to @p into, the styles of the
/// other: one of the same key and name is the same (its paragraphs counted with it); another of
/// the same key gets a key of its own. The keys that changed, by their old keys
QHash<QString, QString> mergeStyles(std::vector<ImportStyle>& into,
                                    const std::vector<ImportStyle>& added) {
    QSet<QString> keys;
    for (const ImportStyle& style : into) {
        keys.insert(style.key);
    }
    QHash<QString, QString> renamed;
    std::vector<ImportStyle> others;
    for (const ImportStyle& style : added) {
        const auto same = std::ranges::find_if(into, [&style](const ImportStyle& own) {
            return own.key == style.key && own.name == style.name;
        });
        if (same != into.end()) {
            same->paragraphs += style.paragraphs;
            continue;
        }
        QString key = style.key;
        for (int n = 2; keys.contains(key); ++n) {
            key = QStringLiteral("%1_%2").arg(style.key).arg(n);
        }
        keys.insert(key);
        renamed.insert(style.key, key);
        others.push_back(style);
        others.back().key = key;
    }
    for (ImportStyle& style : others) {
        style.basedOn = renamed.value(style.basedOn, style.basedOn);
        style.next = renamed.value(style.next, style.next);
        into.push_back(std::move(style));
    }
    return renamed;
}

/// The title and the author of a project of the .scrivx file @p info (@p root its XML): of its
/// properties, else the name of its folder (of the file, outside its folder)
void readProperties(const Node& root, const QFileInfo& info, ScrivenerProject* project) {
    const QString folderName = QFileInfo(info.absolutePath()).completeBaseName();
    project->title = folderName;
    if (const Node* properties = root.child(QLatin1String("ProjectProperties"));
        properties != nullptr) {
        if (const QString title = properties->value(QLatin1String("ProjectTitle"));
            !title.isEmpty()) {
            project->title = title;
        }
        project->author = properties->value(QLatin1String("FullName"));
    }
    if (!info.absolutePath().endsWith(QLatin1String(".scriv"), Qt::CaseInsensitive) &&
        project->title == folderName) {
        project->title = info.completeBaseName();  // a .scrivx file outside its folder
    }
}

/// The items of @p binder: the draft, the research (the other folders after it: Characters,
/// Places, Notes...) and how many documents the trash has
void readBinder(const Node& binder, const ProjectReader& reader, ScrivenerProject* project) {
    std::vector<ScrivenerItem> others;
    for (const Node& node : binder.children) {
        if (node.name != QLatin1String("BinderItem")) {
            continue;
        }
        ScrivenerItem item = reader.readItem(node);
        if (item.type == QLatin1String("DraftFolder")) {
            project->draftName = item.title;
            project->draft = std::move(item.children);
        } else if (item.type == QLatin1String("ResearchFolder")) {
            std::ranges::move(item.children, std::back_inserter(project->research));
        } else if (item.type == QLatin1String("TrashFolder")) {
            project->trash = countItems(item.children);
        } else {
            others.push_back(std::move(item));
        }
    }
    std::ranges::move(others, std::back_inserter(project->research));
}

}  // namespace

bool ScrivenerItem::hasText() const {
    return std::ranges::any_of(text.blocks, hasContent);
}

QString scrivenerProjectFile(const QString& path) {
    const QFileInfo info(path);
    if (info.isFile()) {
        return info.suffix().compare(QLatin1String("scrivx"), Qt::CaseInsensitive) == 0
                   ? info.absoluteFilePath()
                   : QString();
    }
    if (!info.isDir()) {
        return {};
    }
    const QDir folder(info.absoluteFilePath());
    QString own = folder.filePath(info.completeBaseName() + QStringLiteral(".scrivx"));
    if (QFileInfo(own).isFile()) {
        return own;
    }
    const QStringList files = folder.entryList({QStringLiteral("*.scrivx")}, QDir::Files, QDir::Name);
    return files.isEmpty() ? QString() : folder.filePath(files.first());
}

bool readScrivenerProject(const QString& path, ScrivenerProject* project, ImportProblem* problem) {
    *project = ScrivenerProject();
    *problem = ImportProblem();
    const QString file = scrivenerProjectFile(path);
    if (file.isEmpty()) {
        problem->kind = ImportProblem::Kind::NotScrivener;
        problem->detail = QStringLiteral("No .scrivx file");
        return false;
    }
    QFile scrivx(file);
    if (!scrivx.open(QIODevice::ReadOnly)) {
        problem->kind = ImportProblem::Kind::CannotOpen;
        problem->detail = scrivx.errorString();
        return false;
    }
    Node root;
    const Node* binder = nullptr;
    if (readXml(scrivx.readAll(), &root) && root.name == QLatin1String("ScrivenerProject")) {
        binder = root.child(QLatin1String("Binder"));
    }
    if (binder == nullptr) {
        problem->kind = ImportProblem::Kind::Damaged;
        problem->detail = QStringLiteral("The .scrivx file is not a binder of Scrivener");
        return false;
    }
    const QFileInfo info(file);
    readProperties(root, info, project);
    readBinder(*binder, ProjectReader(info.absolutePath(), root), project);
    return true;
}

QString scrivenerBookStatus(const QString& status) {
    static const QHash<QString, QString> statuses{
        {QStringLiteral("to do"), QStringLiteral("draft")},
        {QStringLiteral("todo"), QStringLiteral("draft")},
        {QStringLiteral("first draft"), QStringLiteral("draft")},
        {QStringLiteral("draft"), QStringLiteral("draft")},
        {QStringLiteral("revised draft"), QStringLiteral("revision")},
        {QStringLiteral("revised"), QStringLiteral("revision")},
        {QStringLiteral("revision"), QStringLiteral("revision")},
        {QStringLiteral("second draft"), QStringLiteral("revision")},
        {QStringLiteral("final draft"), QStringLiteral("final")},
        {QStringLiteral("final"), QStringLiteral("final")},
        {QStringLiteral("done"), QStringLiteral("final")},
    };
    return statuses.value(status.simplified().toLower());
}

ScrivenerDraft scrivenerDraft(const ScrivenerProject& project, const ScrivenerDraftOptions& options) {
    DraftBuilder builder(project, options);
    return builder.build(project.draft);
}

void appendImportDocument(ImportDocument& into, ImportDocument from) {
    const ImportOffsets offsets = importOffsetsOf(into);
    const QHash<QString, QString> styles = mergeStyles(into.styles, from.styles);
    shiftBlocks(from.blocks, offsets, styles);
    for (ImportNote& note : from.notes) {
        shiftBlocks(note.paragraphs, offsets, styles);
    }
    std::ranges::move(from.blocks, std::back_inserter(into.blocks));
    std::ranges::move(from.notes, std::back_inserter(into.notes));
    std::ranges::move(from.images, std::back_inserter(into.images));
    std::ranges::move(from.annotations, std::back_inserter(into.annotations));
    std::ranges::move(from.lists, std::back_inserter(into.lists));
    into.trackedChanges += from.trackedChanges;
    for (const auto& [omission, count] : from.omissions.asKeyValueRange()) {
        into.omissions[omission] += count;
    }
}

}  // namespace kalahari::editor
