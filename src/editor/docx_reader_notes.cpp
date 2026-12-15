// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader_notes.cpp
/// @brief Import of a Word document (DOCX): the parts of its notes and its comments with their
///        replies

#include <kalahari/editor/book_import.h>
#include <kalahari/editor/detail/docx_reader_internal.h>

#include <QDateTime>
#include <QHash>
#include <QLatin1Char>
#include <QLatin1String>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimeZone>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

constexpr auto W14 = "http://schemas.microsoft.com/office/word/2010/wordml"_L1;
constexpr auto W15 = "http://schemas.microsoft.com/office/word/2012/wordml"_L1;

/// A comment read: its annotation and the w14:paraId of its last paragraph
struct Comment {
    ImportAnnotation annotation;
    QString lastParagraph;
};

/// Whether the text of a comment's paragraph goes on under an element: not under its text,
/// its breaks, its properties or its deleted text
bool holdsCommentText(const Node& node) {
    static constexpr std::array<QLatin1StringView, 7> ends{
        "t"_L1, "tab"_L1, "br"_L1, "cr"_L1, "rPr"_L1, "pPr"_L1, "del"_L1};
    return std::ranges::none_of(ends, [&node](QLatin1StringView name) { return node.is(name); });
}

/// The text of a paragraph of a comment
QString plainTextOf(const Node& paragraph) {
    QString text;
    for (const Node* node : descendantsOf(paragraph, holdsCommentText)) {
        if (node->is("t"_L1)) {
            text += node->text;
        } else if (node->is("tab"_L1)) {
            text += QLatin1Char('\t');
        } else if (node->is("br"_L1) || node->is("cr"_L1)) {
            text += QLatin1Char('\n');
        }
    }
    return text;
}

/// The time of a comment's w:date; a time without a time zone is UTC, as KML reads it
QDateTime timeOf(const QString& date) {
    static const QRegularExpression zone(QStringLiteral("(?:Z|[+-]\\d\\d:?\\d\\d)$"));
    QDateTime time = QDateTime::fromString(date, Qt::ISODate);
    if (time.isValid() && !zone.match(date).hasMatch()) {
        return {time.date(), time.time(), QTimeZone::utc()};
    }
    return time;
}

/// A comment of its w:comment
Comment commentOf(const Node& node) {
    Comment comment;
    comment.annotation.author = node.attr("author"_L1);
    comment.annotation.created = timeOf(node.attr("date"_L1));
    QStringList lines;
    for (const Node& paragraph : node.children) {
        if (paragraph.is("p"_L1)) {
            lines << plainTextOf(paragraph);
            comment.lastParagraph = paragraph.attrIn(W14, "paraId"_L1);
        }
    }
    comment.annotation.text = lines.join(QLatin1Char('\n')).trimmed();
    return comment;
}

/// The comments resolved and the replies of commentsExtended.xml, of the comments of the
/// w14:paraId of their last paragraphs: the comment each reply answers
QHash<int, int> readCommentsExtended(const Package& package, const Relationships& rels,
                                     const QHash<QString, int>& byParagraph,
                                     std::vector<ImportAnnotation>& annotations) {
    QHash<int, int> parentOf;
    const std::optional<Node> extended =
        package.readXml(targetOfType(rels, "/commentsExtended"_L1));
    if (!extended) {
        return parentOf;
    }
    for (const Node& node : extended->children) {
        const int index =
            node.is("commentEx"_L1) ? byParagraph.value(node.attrIn(W15, "paraId"_L1), -1) : -1;
        if (index < 0) {
            continue;
        }
        annotations.at(static_cast<size_t>(index)).done =
            node.attrIn(W15, "done"_L1) == QLatin1String("1");
        const int parent = byParagraph.value(node.attrIn(W15, "paraIdParent"_L1), -1);
        if (parent >= 0 && parent != index) {
            parentOf.insert(index, parent);
        }
    }
    return parentOf;
}

/// The comment each comment's thread starts with: its own, a reply's the comment it answers
/// through the replies above it
std::vector<int> threadStartsOf(const QHash<int, int>& parentOf, size_t count) {
    std::vector<int> starts(count);
    for (size_t i = 0; i < count; ++i) {
        int start = static_cast<int>(i);
        QSet<int> seen;
        while (parentOf.contains(start) && !seen.contains(start)) {
            seen.insert(start);
            start = parentOf.value(start);
        }
        starts[i] = start;
    }
    return starts;
}

/// A reply goes into the text of the comment it answers, which its places are of
void addReplies(const std::vector<int>& starts, std::vector<ImportAnnotation>& annotations) {
    for (size_t i = 0; i < starts.size(); ++i) {
        if (std::cmp_equal(starts[i], i)) {
            continue;
        }
        const ImportAnnotation& reply = annotations[i];
        ImportAnnotation& comment = annotations[static_cast<size_t>(starts[i])];
        comment.text += QStringLiteral("\n\n") +
                        (reply.author.isEmpty() ? reply.text
                                                : reply.author + QStringLiteral(": ") + reply.text);
    }
}

}  // namespace

void NotesPart::read(const Package& package, const QString& part) {
    m_xml = package.readXml(part);
    if (!m_xml) {
        return;
    }
    for (const Node& node : m_xml->children) {
        const QString type = node.attr("type"_L1);
        if ((node.is("footnote"_L1) || node.is("endnote"_L1)) &&
            (type.isEmpty() || type == QLatin1String("normal"))) {
            m_notes.insert(node.attr("id"_L1), &node);
        }
    }
}

QHash<QString, int> readComments(const Package& package, const Relationships& rels,
                                 std::vector<ImportAnnotation>& annotations) {
    QHash<QString, int> comments;
    const std::optional<Node> part = package.readXml(targetOfType(rels, "/comments"_L1));
    if (!part) {
        return comments;
    }
    QHash<QString, int> byParagraph;  // w14:paraId of a comment's last paragraph
    for (const Node& node : part->children) {
        if (!node.is("comment"_L1)) {
            continue;
        }
        Comment comment = commentOf(node);
        const int index = static_cast<int>(annotations.size());
        annotations.push_back(std::move(comment.annotation));
        comments.insert(node.attr("id"_L1), index);
        if (!comment.lastParagraph.isEmpty()) {
            byParagraph.insert(comment.lastParagraph, index);
        }
    }
    const std::vector<int> starts = threadStartsOf(
        readCommentsExtended(package, rels, byParagraph, annotations), annotations.size());
    addReplies(starts, annotations);
    for (int& annotation : comments) {
        annotation = starts[static_cast<size_t>(annotation)];
    }
    return comments;
}

}  // namespace kalahari::editor::docx
