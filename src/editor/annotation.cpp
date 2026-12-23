// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file annotation.cpp
/// @brief Annotations on the text: comments, TODOs and notes

#include <kalahari/editor/annotation.h>

#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_points.h>

#include <QTextBlock>
#include <QTextBoundaryFinder>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QUuid>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief Whether a list has the annotation with this id on a fragment (not on a place)
bool hasFragment(const AnnotationList& list, const QString& id) {
    return std::any_of(list.cbegin(), list.cend(),
                       [&id](const Annotation& a) { return a.id == id && !a.point; });
}

/// @brief The format of the character at @p position (a character of the text, not a
/// paragraph break)
QTextCharFormat characterFormat(const QTextDocument& document, int position) {
    QTextCursor cursor(const_cast<QTextDocument*>(&document));
    cursor.setPosition(position + 1);
    return cursor.charFormat();  // of the character before the cursor
}

/// @brief The format of the nearest character of the text before @p position
///
/// Paragraph breaks and empty paragraphs are passed over. An empty format at the start of
/// the text.
QTextCharFormat textFormatBefore(const QTextDocument& document, int position) {
    int place = position;
    for (QTextBlock block = document.findBlock(position); block.isValid();
         block = block.previous()) {
        if (place > block.position()) {
            return characterFormat(document, place - 1);
        }
        if (block.previous().isValid()) {
            place = block.previous().position() + block.previous().length() - 1;
        }
    }
    return {};
}

/// @brief The format of the nearest character of the text from @p position on
///
/// Paragraph breaks and empty paragraphs are passed over. An empty format at the end of
/// the text.
QTextCharFormat textFormatFrom(const QTextDocument& document, int position) {
    int place = position;
    for (QTextBlock block = document.findBlock(position); block.isValid(); block = block.next()) {
        if (place < block.position() + block.length() - 1) {
            return characterFormat(document, place);
        }
        if (block.next().isValid()) {
            place = block.next().position();
        }
    }
    return {};
}

/// @brief A piece of the text with one format: part of a fragment, or a paragraph's own
/// format (its block character format)
struct FormatPiece {
    int start = 0;           ///< First character (for a paragraph: where it starts)
    int end = 0;             ///< After the last character (for a paragraph: -1)
    QTextCharFormat format;  ///< The format of the piece
    [[nodiscard]] bool isParagraph() const { return end < 0; }
};

/// @brief The pieces of the text from @p from to @p to with annotations, and the
/// paragraphs that start inside the range (@p from excluded) with annotations on their start
std::vector<FormatPiece> annotatedPieces(const QTextDocument& document, int from, int to,
                                         bool paragraphAtFrom) {
    std::vector<FormatPiece> pieces;
    for (QTextBlock block = document.findBlock(from); block.isValid() && block.position() <= to;
         block = block.next()) {
        const bool startsInside =
            block.position() > from || (paragraphAtFrom && block.position() == from);
        if (startsInside && !annotationsOf(block.charFormat()).isEmpty()) {
            pieces.push_back({.start = block.position(), .end = -1, .format = block.charFormat()});
        }
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            const int start = std::max(fragment.position(), from);
            const int end = std::min(fragment.position() + fragment.length(), to);
            if (start < end && !annotationsOf(fragment.charFormat()).isEmpty()) {
                pieces.push_back({.start = start, .end = end, .format = fragment.charFormat()});
            }
        }
    }
    return pieces;
}

/// @brief Give the pieces of the text new formats, as one undo step
///
/// The format of a piece is replaced as a whole: the new one is the piece's format with
/// other annotations, so nothing else changes.
void applyPieces(QTextDocument& document, const std::vector<FormatPiece>& pieces,
                 bool joinPreviousStep = false) {
    if (pieces.empty()) {
        return;
    }
    QTextCursor cursor(&document);
    if (joinPreviousStep) {
        cursor.joinPreviousEditBlock();
    } else {
        cursor.beginEditBlock();
    }
    for (const FormatPiece& piece : pieces) {
        cursor.setPosition(piece.start);
        if (piece.isParagraph()) {
            cursor.setBlockCharFormat(piece.format);
        } else {
            cursor.setPosition(piece.end, QTextCursor::KeepAnchor);
            cursor.setCharFormat(piece.format);
        }
    }
    cursor.endEditBlock();
}

/// @brief The pieces of the whole text with the annotation @p id, with new formats
///
/// @p change gives the new annotations of a piece from the annotation with @p id and its
/// current annotations.
template <typename Change>
std::vector<FormatPiece> changedPieces(const QTextDocument& document, const QString& id,
                                       Change change) {
    std::vector<FormatPiece> pieces;
    for (FormatPiece piece : annotatedPieces(document, 0, document.characterCount() - 1, true)) {
        const AnnotationList annotations = annotationsOf(piece.format);
        const auto it = std::find_if(annotations.cbegin(), annotations.cend(),
                                     [&id](const Annotation& a) { return a.id == id; });
        if (it == annotations.cend() || (piece.isParagraph() && !it->point)) {
            continue;
        }
        setAnnotations(piece.format, change(*it, annotations));
        pieces.push_back(std::move(piece));
    }
    return pieces;
}

/// @brief Insert text with a format; a line break starts a new paragraph
///
/// The new paragraphs carry no annotations of their own.
void insertLines(QTextCursor& cursor, const QString& text, const QTextCharFormat& format) {
    QStringList lines;
    qsizetype lineStart = 0;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (ch == u'\n' || ch == u'\r' || ch == QChar::ParagraphSeparator) {
            lines.append(text.mid(lineStart, i - lineStart));
            if (ch == u'\r' && i + 1 < text.size() && text.at(i + 1) == u'\n') {
                ++i;
            }
            lineStart = i + 1;
        }
    }
    if (lines.isEmpty()) {
        cursor.insertText(text, format);  // typing: one undo step with the text typed before
        return;
    }
    lines.append(text.mid(lineStart));

    QTextCharFormat paragraphFormat = format;
    setAnnotations(paragraphFormat, {});
    cursor.beginEditBlock();
    for (qsizetype i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            cursor.insertBlock(cursor.blockFormat(), paragraphFormat);
        }
        if (!lines.at(i).isEmpty()) {
            cursor.insertText(lines.at(i), format);
        }
    }
    cursor.endEditBlock();
}

/// @brief The pieces of a document whose formats @p change changes: its paragraphs' own
///        formats and its fragments', with their new formats
///
/// @p change gives the new format of a paragraph (true) or of a fragment (false) from its
/// format.
template <typename Change>
std::vector<FormatPiece> reformattedPieces(const QTextDocument& document, Change change) {
    std::vector<FormatPiece> pieces;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        if (const QTextCharFormat paragraph = change(block.charFormat(), true);
            paragraph != block.charFormat()) {
            pieces.push_back({.start = block.position(), .end = -1, .format = paragraph});
        }
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (const QTextCharFormat format = change(fragment.charFormat(), false);
                format != fragment.charFormat()) {
                pieces.push_back({.start = fragment.position(),
                                  .end = fragment.position() + fragment.length(),
                                  .format = format});
            }
        }
    }
    return pieces;
}

/// @brief Take every annotation off the text of a document
void stripAnnotations(QTextDocument& document) {
    applyPieces(document, reformattedPieces(document, [](QTextCharFormat format, bool) {
                    if (!annotationsOf(format).isEmpty()) {
                        setAnnotations(format, {});
                    }
                    return format;
                }));
}

/// @brief Where an annotation on a piece is: the place of a point (the start of a paragraph,
///        after a character), the characters of a fragment; none for a fragment on the format
///        of a paragraph
std::optional<std::pair<int, int>> placeOnPiece(const FormatPiece& piece,
                                                const Annotation& annotation) {
    if (piece.isParagraph()) {
        return annotation.point ? std::optional(std::pair(piece.start, piece.start))
                                : std::nullopt;
    }
    return annotation.point ? std::pair(piece.end, piece.end) : std::pair(piece.start, piece.end);
}

/// @brief Where the character before a place in a paragraph starts: both halves of a
///        surrogate pair
int characterStartBefore(const QTextDocument& document, const QTextBlock& block, int position) {
    int start = position - 1;
    if (start > block.position() && document.characterAt(start).isLowSurrogate() &&
        document.characterAt(start - 1).isHighSurrogate()) {
        --start;
    }
    return start;
}

/// @brief The property of a document that keeps no annotations (see keepsAnnotations())
constexpr char NO_ANNOTATIONS_PROPERTY[] = "kalahariKeepsNoAnnotations";

}  // namespace

// =============================================================================
// Annotations
// =============================================================================

QString annotationKindName(AnnotationKind kind) {
    switch (kind) {
    case AnnotationKind::Comment:
        return QStringLiteral("comment");
    case AnnotationKind::Todo:
        return QStringLiteral("todo");
    case AnnotationKind::Note:
        return QStringLiteral("note");
    }
    return QStringLiteral("comment");
}

std::optional<AnnotationKind> annotationKindFromName(QStringView name) {
    for (const AnnotationKind kind :
         {AnnotationKind::Comment, AnnotationKind::Todo, AnnotationKind::Note}) {
        if (name == annotationKindName(kind)) {
            return kind;
        }
    }
    return std::nullopt;
}

std::string annotationColorKey(AnnotationKind kind) {
    switch (kind) {
    case AnnotationKind::Comment:
        return "annotationComment";
    case AnnotationKind::Todo:
        return "annotationTodo";
    case AnnotationKind::Note:
        return "annotationNote";
    }
    return "annotationComment";
}

QString newAnnotationId() {
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

AnnotationList annotationsOf(const QTextFormat& format) {
    const QVariant value = format.property(KmlPropAnnotations);
    return value.canConvert<AnnotationList>() ? value.value<AnnotationList>() : AnnotationList();
}

void setAnnotations(QTextFormat& format, const AnnotationList& annotations) {
    if (annotations.isEmpty()) {
        format.clearProperty(KmlPropAnnotations);
    } else {
        format.setProperty(KmlPropAnnotations, QVariant::fromValue(annotations));
    }
}

AnnotationList withAnnotation(AnnotationList list, const Annotation& annotation) {
    for (Annotation& existing : list) {
        if (existing.id == annotation.id) {
            existing = annotation;
            return list;
        }
    }
    list.append(annotation);
    return list;
}

// =============================================================================
// Annotations in a document
// =============================================================================

namespace {

/// @brief The places of annotations, each from where it starts to where it ends
class AnnotationPlaces {
public:
    /// @brief An annotation from @p start to @p end: its place, or a part of it
    void add(const Annotation& annotation, int start, int end) {
        const auto it = m_placeOf.constFind(annotation.id);
        if (it == m_placeOf.cend()) {
            m_placeOf.insert(annotation.id, m_places.size());
            m_places.push_back({.annotation = annotation, .start = start, .end = end});
            return;
        }
        AnnotationPlace& place = m_places[*it];
        place.start = std::min(place.start, start);
        place.end = std::max(place.end, end);
    }

    /// @brief The places in the order of their ends (then their starts)
    std::vector<AnnotationPlace> sorted() && {
        std::ranges::stable_sort(m_places, [](const AnnotationPlace& a, const AnnotationPlace& b) {
            return a.end != b.end ? a.end < b.end : a.start < b.start;
        });
        return std::move(m_places);
    }

private:
    std::vector<AnnotationPlace> m_places;
    QHash<QString, size_t> m_placeOf;  ///< An annotation: the index of its place
};

}  // namespace

std::vector<AnnotationPlace> annotationsIn(const QTextDocument& document) {
    AnnotationPlaces places;
    for (const FormatPiece& piece :
         annotatedPieces(document, 0, document.characterCount() - 1, true)) {
        for (const Annotation& annotation : annotationsOf(piece.format)) {
            if (const auto place = placeOnPiece(piece, annotation)) {
                places.add(annotation, place->first, place->second);
            }
        }
    }
    return std::move(places).sorted();
}

std::optional<AnnotationPlace> findAnnotation(const QTextDocument& document, const QString& id) {
    for (const AnnotationPlace& place : annotationsIn(document)) {
        if (place.annotation.id == id) {
            return place;
        }
    }
    return std::nullopt;
}

QSet<QString> annotationIdsIn(const QTextDocument& document) {
    QSet<QString> ids;
    for (const AnnotationPlace& place : annotationsIn(document)) {
        ids.insert(place.annotation.id);
    }
    return ids;
}

std::vector<AnnotationMark> annotationMarksIn(const QTextBlock& block) {
    std::vector<AnnotationMark> marks;
    if (!block.isValid()) {
        return marks;
    }
    QHash<QString, size_t> markOf;  // id -> index in marks
    const auto note = [&marks, &markOf](const Annotation& annotation, int offset) {
        if (annotation.done) {
            return;
        }
        const auto it = markOf.constFind(annotation.id);
        if (it == markOf.cend()) {
            markOf.insert(annotation.id, marks.size());
            marks.push_back({.offset = offset,
                             .kind = annotation.kind,
                             .id = annotation.id,
                             .text = annotation.text,
                             .author = annotation.author,
                             .created = annotation.created});
        } else {
            marks[*it].offset = std::max(marks[*it].offset, offset);
        }
    };

    // A place at the paragraph's start is on the paragraph; every other mark is after the
    // last character of its piece
    for (const Annotation& annotation : annotationsOf(block.charFormat())) {
        if (annotation.point) {
            note(annotation, 0);
        }
    }
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        const int end = fragment.position() + fragment.length() - block.position();
        for (const Annotation& annotation : annotationsOf(fragment.charFormat())) {
            note(annotation, end);
        }
    }

    // A fragment that goes on after the paragraph has its mark later
    if (!marks.empty()) {
        const int textLength = block.length() - 1;
        const AnnotationList after =
            annotationsOf(textFormatFrom(*block.document(), block.position() + block.length()));
        marks.erase(std::remove_if(marks.begin(), marks.end(),
                                   [textLength, &after](const AnnotationMark& mark) {
                                       return mark.offset == textLength &&
                                              hasFragment(after, mark.id);
                                   }),
                    marks.end());
    }

    std::stable_sort(marks.begin(), marks.end(),
                     [](const AnnotationMark& a, const AnnotationMark& b) {
                         return a.offset < b.offset;
                     });
    return marks;
}

Annotation addAnnotation(const QTextCursor& cursor, Annotation annotation) {
    QTextDocument& document = *cursor.document();
    if (annotation.id.isEmpty()) {
        annotation.id = newAnnotationId();
    }

    // Every character of the selection - the paragraph breaks in it excluded
    std::vector<FormatPiece> pieces;
    const int from = cursor.selectionStart();
    const int to = cursor.selectionEnd();
    if (from < to) {
        annotation.point = false;
        for (QTextBlock block = document.findBlock(from); block.isValid() && block.position() < to;
             block = block.next()) {
            for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
                const QTextFragment fragment = it.fragment();
                const int start = std::max(fragment.position(), from);
                const int end = std::min(fragment.position() + fragment.length(), to);
                if (start < end) {
                    QTextCharFormat format = fragment.charFormat();
                    setAnnotations(format, withAnnotation(annotationsOf(format), annotation));
                    pieces.push_back({.start = start, .end = end, .format = format});
                }
            }
        }
    }

    if (pieces.empty()) {
        annotation.point = true;
        anchorToPlace(document, from, {annotation});
    } else {
        applyPieces(document, pieces);
    }
    return annotation;
}

bool updateAnnotation(QTextDocument& document, const Annotation& annotation,
                      bool joinPreviousStep) {
    const std::vector<FormatPiece> pieces = changedPieces(
        document, annotation.id, [&annotation](const Annotation& old, const AnnotationList& list) {
            Annotation updated = annotation;
            updated.point = old.point;  // the anchor stays as it is
            return withAnnotation(list, updated);
        });
    if (pieces.empty()) {
        return false;
    }
    applyPieces(document, pieces, joinPreviousStep);
    return true;
}

bool removeAnnotation(QTextDocument& document, const QString& id) {
    const std::vector<FormatPiece> pieces =
        changedPieces(document, id, [&id](const Annotation&, AnnotationList list) {
            list.removeIf([&id](const Annotation& a) { return a.id == id; });
            return list;
        });
    if (pieces.empty()) {
        return false;
    }
    applyPieces(document, pieces);
    return true;
}

// =============================================================================
// Editing with annotations
// =============================================================================

QTextCharFormat insertionFormat(const QTextCursor& cursor) {
    QTextCharFormat format = cursor.charFormat();
    format.clearProperty(QTextFormat::ObjectType);  // text is never an object, nor an image
    clearImage(format);
    clearField(format);     // nor a caption's number or a cross-reference
    clearFootnote(format);  // nor the number of a note

    // Inside a fragment: between two of its characters, in one paragraph
    AnnotationList inside;
    const QTextDocument& document = *cursor.document();
    const int position = cursor.position();
    const QTextBlock block = cursor.block();
    const bool betweenCharacters =
        position > block.position() && position < block.position() + block.length() - 1;
    if (betweenCharacters) {
        const AnnotationList after = annotationsOf(characterFormat(document, position));
        for (const Annotation& annotation : annotationsOf(characterFormat(document, position - 1))) {
            if (!annotation.point && hasFragment(after, annotation.id)) {
                inside.append(annotation);
            }
        }
    }
    setAnnotations(format, inside);

    // A link, too, only between two of its characters: text typed after it is not a part of it
    const QString link = linkAddressOf(format);
    if (!link.isEmpty() &&
        (!betweenCharacters || linkAddressOf(characterFormat(document, position)) != link ||
         linkAddressOf(characterFormat(document, position - 1)) != link)) {
        setLinkAddress(format, QString());
    }
    // And the points of a text for publishers
    keepTemplatePointsBetween(format, document, position);
    return format;
}

AnnotationList enclosingFragments(const QTextDocument& document, int from, int to) {
    std::optional<AnnotationList> common;
    for (QTextBlock block = document.findBlock(from); block.isValid() && block.position() < to;
         block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (std::max(fragment.position(), from) >=
                std::min(fragment.position() + fragment.length(), to)) {
                continue;
            }
            const AnnotationList annotations = annotationsOf(fragment.charFormat());
            if (!common) {
                common = annotations;
                common->removeIf([](const Annotation& a) { return a.point; });
            } else {
                common->removeIf([&annotations](const Annotation& a) {
                    return !hasFragment(annotations, a.id);
                });
            }
            if (common->isEmpty()) {
                return {};
            }
        }
    }
    return common.value_or(AnnotationList());
}

namespace {

/// @brief The fragments of annotations a removal from @p from to @p to takes whole: no
///        character of them stays
///
/// The characters of a fragment follow one another, so the nearest characters on both sides
/// of the text that goes tell.
std::vector<AnnotationPlace> fragmentsGoing(const QTextDocument& document, int from, int to,
                                            const std::vector<AnnotationPlace>& fragments) {
    std::vector<AnnotationPlace> going;
    if (fragments.empty()) {
        return going;
    }
    const AnnotationList before = annotationsOf(textFormatBefore(document, from));
    const AnnotationList after = annotationsOf(textFormatFrom(document, to));
    for (const AnnotationPlace& place : fragments) {
        if (!hasFragment(before, place.annotation.id) && !hasFragment(after, place.annotation.id)) {
            going.push_back(place);
        }
    }
    return going;
}

}  // namespace

AnnotationList annotationsLeavingWith(const QTextDocument& document, int from, int to) {
    if (from >= to) {
        return {};
    }

    // The annotations on the text that goes, with where they end: the points on a character
    // that goes or on a paragraph that starts inside (it merges into the one before it)
    std::vector<AnnotationPlace> leaving;
    std::vector<AnnotationPlace> fragments;  // annotations on a fragment with characters going
    for (const FormatPiece& piece : annotatedPieces(document, from, to, false)) {
        for (const Annotation& annotation : annotationsOf(piece.format)) {
            if (const auto place = placeOnPiece(piece, annotation)) {
                (annotation.point ? leaving : fragments)
                    .push_back(
                        {.annotation = annotation, .start = place->first, .end = place->second});
            }
        }
    }
    const std::vector<AnnotationPlace> going = fragmentsGoing(document, from, to, fragments);
    leaving.insert(leaving.end(), going.begin(), going.end());

    std::stable_sort(leaving.begin(), leaving.end(),
                     [](const AnnotationPlace& a, const AnnotationPlace& b) { return a.end < b.end; });
    AnnotationList result;
    for (AnnotationPlace& place : leaving) {
        place.annotation.point = true;
        result = withAnnotation(result, place.annotation);
    }
    return result;
}

void anchorToPlace(QTextDocument& document, int position, const AnnotationList& annotations) {
    if (annotations.isEmpty()) {
        return;
    }
    const QTextBlock block = document.findBlock(position);
    FormatPiece piece;
    if (position > block.position()) {
        // The character before the place
        piece = {.start = characterStartBefore(document, block, position), .end = position,
                 .format = characterFormat(document, position - 1)};
    } else {
        piece = {.start = block.position(), .end = -1, .format = block.charFormat()};
    }
    AnnotationList list = annotationsOf(piece.format);
    for (Annotation annotation : annotations) {
        annotation.point = true;
        list = withAnnotation(list, annotation);
    }
    setAnnotations(piece.format, list);
    applyPieces(document, {piece});
}

void removeKeepingAnnotations(QTextCursor& cursor) {
    if (!cursor.hasSelection()) {
        return;
    }
    QTextDocument& document = *cursor.document();
    const AnnotationList staying =
        annotationsLeavingWith(document, cursor.selectionStart(), cursor.selectionEnd());
    cursor.beginEditBlock();
    removeSelectionKeepingObjects(cursor);
    anchorToPlace(document, cursor.position(), staying);
    cursor.endEditBlock();
}

AnnotationList removeForReplacement(QTextCursor& cursor) {
    QTextDocument& document = *cursor.document();
    AnnotationList fragments;
    if (cursor.hasSelection()) {
        const int from = cursor.selectionStart();
        const int to = cursor.selectionEnd();
        fragments = enclosingFragments(document, from, to);
        AnnotationList staying = annotationsLeavingWith(document, from, to);
        staying.removeIf([&fragments](const Annotation& a) { return hasFragment(fragments, a.id); });

        cursor.beginEditBlock();
        removeSelectionKeepingObjects(cursor, true);  // the text goes in place of objects
        anchorToPlace(document, cursor.position(), staying);
        cursor.endEditBlock();
    }
    leaveObject(cursor);  // the new text gets a paragraph of its own next to an object
    for (const Annotation& annotation : annotationsOf(insertionFormat(cursor))) {
        fragments = withAnnotation(fragments, annotation);
    }
    return fragments;
}

void insertKeepingAnnotations(QTextCursor& cursor, const QString& source,
                              const QTextCharFormat& typed) {
    // The object replacement character is the editor's mark of an object: in plain text it
    // would be an object without a kind
    QString text = source;
    text.remove(QChar::ObjectReplacementCharacter);
    if (text.isEmpty() && !cursor.hasSelection()) {
        return;
    }
    if (isAtObject(cursor)) {
        // The text gets a paragraph of its own next to the object: one undo step
        cursor.beginEditBlock();
        leaveObject(cursor);
        QTextCharFormat format = insertionFormat(cursor);
        format.merge(typed);
        insertLines(cursor, text, format);
        cursor.endEditBlock();
        return;
    }
    if (!cursor.hasSelection()) {
        QTextCharFormat format = insertionFormat(cursor);
        format.merge(typed);
        insertLines(cursor, text, format);
        return;
    }
    if (text.isEmpty()) {
        removeKeepingAnnotations(cursor);
        return;
    }

    cursor.beginEditBlock();
    const AnnotationList fragments = removeForReplacement(cursor);
    QTextCharFormat format = insertionFormat(cursor);
    format.merge(typed);
    setAnnotations(format, fragments);
    insertLines(cursor, text, format);
    cursor.endEditBlock();
}

void insertParagraphKeepingAnnotations(QTextCursor& cursor) {
    cursor.beginEditBlock();
    removeKeepingAnnotations(cursor);
    QTextCharFormat format = insertionFormat(cursor);  // the new paragraph's own format
    setAnnotations(format, {});
    cursor.insertBlock(cursor.blockFormat(), format);
    cursor.endEditBlock();
}

namespace {

/// @brief What QTextCursor deletes forward: the character after the cursor, with its
///        combining marks, or the paragraph break; none at the end of the text
std::optional<int> deletedEnd(const QTextBlock& block, int position) {
    const int blockEnd = block.position() + block.length() - 1;
    if (position < blockEnd) {
        QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, block.text());
        finder.setPosition(position - block.position());
        const qsizetype next = finder.toNextBoundary();
        return next < 0 ? blockEnd : block.position() + static_cast<int>(next);
    }
    if (block.next().isValid()) {
        return position + 1;
    }
    return std::nullopt;
}

/// @brief What QTextCursor deletes: a character (both halves of a surrogate pair) before the
///        cursor; the character after it, with its combining marks; or the paragraph break.
///        None: nothing, at the start or the end of the text
std::optional<std::pair<int, int>> deletedSpan(const QTextCursor& cursor, bool backward) {
    const int position = cursor.position();
    if (!backward) {
        const std::optional<int> end = deletedEnd(cursor.block(), position);
        return end ? std::optional(std::pair(position, *end)) : std::nullopt;
    }
    if (position == 0) {
        return std::nullopt;
    }
    return std::pair(characterStartBefore(*cursor.document(), cursor.block(), position), position);
}

}  // namespace

void deleteCharacterKeepingAnnotations(QTextCursor& cursor, bool backward) {
    if (cursor.hasSelection()) {
        removeKeepingAnnotations(cursor);
        return;
    }
    const std::optional<std::pair<int, int>> span = deletedSpan(cursor, backward);
    if (!span) {
        return;
    }
    const auto [from, to] = *span;
    QTextDocument& document = *cursor.document();
    const AnnotationList staying = annotationsLeavingWith(document, from, to);
    if (staying.isEmpty()) {
        if (backward) {
            cursor.deletePreviousChar();
        } else {
            cursor.deleteChar();
        }
        return;
    }
    cursor.beginEditBlock();
    cursor.setPosition(from);
    cursor.setPosition(to, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    anchorToPlace(document, cursor.position(), staying);
    cursor.endEditBlock();
}

QTextCharFormat withRenamedAnnotations(QTextCharFormat format, const QHash<QString, QString>& newIds) {
    AnnotationList annotations = annotationsOf(format);
    bool renamed = false;
    for (Annotation& annotation : annotations) {
        if (const auto it = newIds.constFind(annotation.id); it != newIds.cend()) {
            annotation.id = *it;
            renamed = true;
        }
    }
    if (renamed) {
        setAnnotations(format, annotations);
    }
    return format;
}

namespace {

/// @brief The annotations of a text going into a document that come in as copies, with
///        their new ids: those the document has already, but the ones the text goes into
QHash<QString, QString> copiedAnnotationIds(const QTextDocument& content,
                                            const QTextDocument& document,
                                            const AnnotationList& fragments) {
    const QSet<QString> taken = annotationIdsIn(document);
    QHash<QString, QString> newIds;
    for (const QString& id : annotationIdsIn(content)) {
        if (taken.contains(id) && !hasFragment(fragments, id)) {
            newIds.insert(id, newAnnotationId());
        }
    }
    return newIds;
}

/// @brief The format of a paragraph or of a fragment of a text going into a document: its
///        annotations copied (@p newIds), a paragraph's points alone, and a fragment in the
///        @p fragments it goes into
QTextCharFormat insertedFormat(const QTextCharFormat& source, bool paragraph,
                               const QHash<QString, QString>& newIds,
                               const AnnotationList& fragments) {
    QTextCharFormat format = withRenamedAnnotations(source, newIds);
    AnnotationList annotations = annotationsOf(format);
    if (paragraph) {
        annotations.removeIf([](const Annotation& a) { return !a.point; });
    } else {
        for (const Annotation& annotation : fragments) {
            annotations = withAnnotation(annotations, annotation);
        }
    }
    setAnnotations(format, annotations);
    return format;
}

}  // namespace

void prepareForInsertion(QTextDocument& content, const QTextDocument& document,
                         const AnnotationList& fragments) {
    // A plain text file keeps no annotations: the text goes into it without them
    if (!keepsAnnotations(document)) {
        stripAnnotations(content);
        return;
    }
    // Annotations the document already has come in as copies, unless the text goes into
    // them: then it simply joins them
    const QHash<QString, QString> newIds = copiedAnnotationIds(content, document, fragments);
    applyPieces(content, reformattedPieces(content, [&newIds, &fragments](
                                                        const QTextCharFormat& format,
                                                        bool paragraph) {
                    return insertedFormat(format, paragraph, newIds, fragments);
                }));
}

bool keepsAnnotations(const QTextDocument& document) {
    return !document.property(NO_ANNOTATIONS_PROPERTY).toBool();
}

void setKeepsAnnotations(QTextDocument& document, bool keeps) {
    document.setProperty(NO_ANNOTATIONS_PROPERTY, keeps ? QVariant() : QVariant(true));
}

}  // namespace kalahari::editor
