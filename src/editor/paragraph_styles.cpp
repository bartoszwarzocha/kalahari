// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file paragraph_styles.cpp
/// @brief The paragraph styles of a book, and editing around the objects of its text

#include <kalahari/editor/paragraph_styles.h>

#include <kalahari/core/ascii_characters.h>
#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/kml_document_model.h>
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/text_tables.h>

#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>

namespace kalahari::editor {

// =============================================================================
// The style of a paragraph
// =============================================================================

QString headingStyleId(int level) {
    return QStringLiteral("heading_%1").arg(std::min(level, HEADING_LEVELS));
}

int headingLevelOf(const QString& styleId) {
    // headingStyleId(): the prefix and the level, one digit. Read without building the ids,
    // as the numbers on the margin ask it of every paragraph
    static_assert(HEADING_LEVELS < core::DECIMAL_BASE, "a heading level is one digit");
    const QLatin1String prefix("heading_");
    if (styleId.size() != prefix.size() + 1 || !styleId.startsWith(prefix)) {
        return 0;
    }
    const int level = styleId.back().unicode() - u'0';
    return level >= 1 && level <= HEADING_LEVELS ? level : 0;
}

int headingLevelOfElement(QStringView element) {
    if (element.size() != 2 || element.at(0) != QLatin1Char('h')) {
        return 0;
    }
    const int level = element.at(1).digitValue();
    return level >= 1 && level <= HEADING_LEVELS ? level : 0;
}

QString paragraphStyleOf(const QTextBlockFormat& format) {
    const QString id = format.stringProperty(PARAGRAPH_STYLE_PROPERTY);
    return id.isEmpty() ? QString::fromLatin1(NORMAL_STYLE_ID) : id;
}

void setParagraphStyle(QTextBlockFormat& format, const QString& styleId) {
    if (styleId.isEmpty() || styleId == QLatin1String(NORMAL_STYLE_ID)) {
        format.clearProperty(PARAGRAPH_STYLE_PROPERTY);
    } else {
        format.setProperty(PARAGRAPH_STYLE_PROPERTY, styleId);
    }
}

// =============================================================================
// Editing around objects
// =============================================================================

namespace {

/// @brief A character format for the start of a paragraph of text: without annotations and
///        without an object type
QTextCharFormat textCharFormat(QTextCharFormat format) {
    setAnnotations(format, {});
    format.clearProperty(QTextFormat::ObjectType);
    return format;
}

/// @brief The annotations on a place that stay when a block goes: those on its start and on
///        its characters
AnnotationList annotationsOfBlock(const QTextDocument& document, const QTextBlock& block) {
    AnnotationList staying;
    for (const Annotation& annotation : annotationsOf(block.charFormat())) {
        if (annotation.point) {
            staying = withAnnotation(staying, annotation);
        }
    }
    const int end = block.position() + block.length() - 1;
    for (const Annotation& annotation : annotationsLeavingWith(document, block.position(), end)) {
        staying = withAnnotation(staying, annotation);
    }
    return staying;
}

}  // namespace

QTextBlockFormat paragraphBlockFormat() {
    QTextBlockFormat format;
    format.setTopMargin(0);
    format.setBottomMargin(0);
    return format;
}

QTextBlockFormat objectBlockFormat() {
    return paragraphBlockFormat();
}

bool isObjectAt(const QTextDocument& document, int position) {
    if (position < 0 || position >= document.characterCount() - 1 ||
        document.characterAt(position) != QChar::ObjectReplacementCharacter) {
        return false;
    }
    QTextCursor cursor(const_cast<QTextDocument*>(&document));
    cursor.setPosition(position + 1);
    return textObjectOf(cursor.charFormat()) != TextObject::None;  // of the character before
}

bool isAtObject(const QTextCursor& cursor) {
    return !cursor.hasSelection() && blockObject(cursor.block()) != TextObject::None;
}

namespace {

/// @brief Where in a paragraph of more than an object a paragraph break goes: before its
///        first object, or after it at the paragraph's start; -1: none
int objectBreakIn(const QTextDocument& document, const QTextBlock& block) {
    const QString text = block.text();
    if (text.size() <= 1) {
        return -1;
    }
    for (int i = 0; i < text.size(); ++i) {
        if (isObjectAt(document, block.position() + i)) {
            return i > 0 ? i : 1;
        }
    }
    return -1;
}

/// @brief Gives each object of a range a paragraph of its own (separateObjects())
class ObjectSeparation {
public:
    ObjectSeparation(QTextCursor& cursor, const QTextBlockFormat* tailFormat,
                     const QTextCharFormat* tailCharFormat)
        : m_cursor(&cursor), m_document(cursor.document()), m_edit(m_document),
          m_keepPosition(cursor.keepPositionOnInsert()), m_tailFormat(tailFormat),
          m_tailCharFormat(tailCharFormat) {}

    void run(int from, int to) {
        int end = to;
        for (QTextBlock block = m_document->findBlock(std::max(0, from));
             block.isValid() && block.position() <= end;) {
            const int split = objectBreakIn(*m_document, block);
            if (split < 0) {
                m_carried.reset();
                block = block.next();
                continue;
            }
            block = breakAt(block, split);  // the new block, which may hold more objects
            ++end;
        }
    }

private:
    using Formats = std::pair<QTextBlockFormat, QTextCharFormat>;

    /// A paragraph break @p split characters into a block; the new block after it
    QTextBlock breakAt(const QTextBlock& block, int split) {
        const int position = block.position() + split;
        const bool afterObject = split == 1 && isObjectAt(*m_document, block.position());
        const auto [format, charFormat] = formatsAfterBreak(block, position, afterObject);
        // The editor's cursor at the break: after an object it goes on to the text after it
        m_cursor->setKeepPositionOnInsert(m_cursor->position() == position && !afterObject);
        m_edit.setPosition(position);
        m_edit.insertBlock(format, charFormat);
        m_cursor->setKeepPositionOnInsert(m_keepPosition);
        if (afterObject && !isObjectAt(*m_document, m_edit.position())) {
            m_carried.reset();
        }
        return m_edit.block();
    }

    /// The formats of the paragraph a break starts
    Formats formatsAfterBreak(const QTextBlock& block, int position, bool afterObject) {
        if (!afterObject || isObjectAt(*m_document, position)) {
            // The object (or the next one) and what follows it get a block of their own; the
            // text after the objects later the format of the block they came from
            if (!m_carried && !afterObject) {
                m_carried.emplace(block.blockFormat(), textCharFormat(block.charFormat()));
            }
            return {objectBlockFormat(), QTextCharFormat()};
        }
        if (m_carried) {
            return *m_carried;
        }
        if (m_tailFormat != nullptr) {
            return {*m_tailFormat, textCharFormat(m_tailCharFormat != nullptr ? *m_tailCharFormat
                                                                              : QTextCharFormat())};
        }
        return {block.blockFormat(), textCharFormat(block.charFormat())};
    }

    QTextCursor* m_cursor;                    ///< Not null: the cursor outlives the separation
    QTextDocument* m_document;                ///< Not null: the cursor's document
    QTextCursor m_edit;                       ///< The cursor of the edits
    bool m_keepPosition;                      ///< Whether m_cursor kept its place on insert
    const QTextBlockFormat* m_tailFormat;     ///< Of the text after the objects; null: theirs
    const QTextCharFormat* m_tailCharFormat;  ///< Of the text after the objects; null: none
    /// The format of the text after an object, carried from the block it was split off from
    std::optional<Formats> m_carried;
};

}  // namespace

void separateObjects(QTextCursor& cursor, int from, int to, const QTextBlockFormat* tailFormat,
                     const QTextCharFormat* tailCharFormat) {
    ObjectSeparation(cursor, tailFormat, tailCharFormat).run(from, to);
}

void removeSelectionKeepingObjects(QTextCursor& cursor, bool keepParagraph) {
    if (!cursor.hasSelection()) {
        return;
    }
    const QTextDocument& document = *cursor.document();
    const QTextBlock first = document.findBlock(cursor.selectionStart());
    const bool fromObject = blockObject(first) != TextObject::None &&
                            cursor.selectionStart() == first.position();
    const QTextBlock last = document.findBlock(cursor.selectionEnd());
    const QTextBlockFormat tailFormat = last.blockFormat();
    const QTextCharFormat tailCharFormat = last.charFormat();
    const bool wholeObjects = fromObject && blockObject(last) != TextObject::None &&
                              cursor.selectionEnd() == last.position() + last.length() - 1;

    cursor.beginEditBlock();
    cursor.removeSelectedText();
    if (wholeObjects && !keepParagraph) {
        // Their blocks, left empty, go with them
        removeBlock(cursor, cursor.block());
    } else if (fromObject && blockObject(cursor.block()) == TextObject::None &&
        !isObjectAt(document, cursor.position())) {
        // The text after the selection in its own paragraph's format
        cursor.setBlockFormat(tailFormat);
        cursor.setBlockCharFormat(textCharFormat(tailCharFormat));
    }
    separateObjects(cursor, cursor.position(), cursor.position(), &tailFormat, &tailCharFormat);
    cursor.endEditBlock();
}

bool leaveObject(QTextCursor& cursor) {
    if (!isAtObject(cursor)) {
        return false;
    }
    cursor.beginEditBlock();
    if (cursor.atBlockStart()) {
        // The object goes on to a new block; the one it leaves becomes the paragraph
        const QTextBlock block = cursor.block();
        cursor.insertBlock(block.blockFormat(), block.charFormat());
        cursor.movePosition(QTextCursor::PreviousBlock);
        cursor.setBlockFormat(paragraphBlockFormat());
        cursor.setBlockCharFormat(QTextCharFormat());
    } else {
        cursor.insertBlock(paragraphBlockFormat(), QTextCharFormat());
    }
    cursor.endEditBlock();
    return true;
}

void insertObject(QTextCursor& cursor, TextObject object, const QTextBlockFormat& nextFormat) {
    if (object == TextObject::None || cursor.hasSelection()) {
        return;
    }
    const QString character(QChar::ObjectReplacementCharacter);
    const QTextCharFormat format = objectCharFormat(object);
    const QTextBlock block = cursor.block();
    const QTextBlockFormat blockFormat = block.blockFormat();
    const QTextCharFormat blockCharFormat = block.charFormat();

    cursor.beginEditBlock();
    if (blockObject(block) != TextObject::None) {
        if (cursor.atBlockStart()) {
            // The new object takes the block; the old one goes on to a block after it
            cursor.insertText(character, format);
            cursor.insertBlock(blockFormat, blockCharFormat);
        } else {
            cursor.insertBlock(objectBlockFormat(), QTextCharFormat());
            cursor.insertText(character, format);
        }
        cursor.endEditBlock();
        return;
    }

    const int offset = cursor.positionInBlock();
    const int length = block.length() - 1;
    QTextBlockFormat tailFormat = blockFormat;
    QTextCharFormat tailCharFormat = blockCharFormat;
    if (offset > 0) {
        // The text before the cursor stays; the object starts a block
        if (offset == length) {
            tailFormat = nextFormat;
            tailCharFormat = QTextCharFormat();
        } else {
            tailCharFormat = textCharFormat(cursor.charFormat());
        }
        cursor.insertBlock(objectBlockFormat(), QTextCharFormat());
    }
    // At the start of a block: the object, then the rest of the block in a block of its own
    cursor.insertText(character, format);
    cursor.insertBlock(tailFormat, tailCharFormat);
    if (offset == 0) {
        // The paragraph's formats went on with its text
        QTextCursor objectCursor(cursor.block().previous());
        objectCursor.setBlockFormat(objectBlockFormat());
        objectCursor.setBlockCharFormat(QTextCharFormat());
    }
    cursor.endEditBlock();
}

void removeBlock(QTextCursor& cursor, const QTextBlock& block) {
    if (!block.isValid()) {
        return;
    }
    QTextDocument& document = *cursor.document();
    const QTextBlock next = block.next();
    const QTextBlock previous = block.previous();
    const int end = block.position() + block.length() - 1;
    const AnnotationList staying = annotationsOfBlock(document, block);

    // A break at a table stays: the table keeps its cells and the paragraphs next to it
    const bool breakAfter = next.isValid() && !isTableBreakAt(document, end);
    const bool breakBefore = previous.isValid() && !isTableBreakAt(document, block.position() - 1);

    cursor.beginEditBlock();
    if (breakAfter) {
        // Removed with the break after it, the block would give its formats to the next one
        const QTextBlockFormat format = next.blockFormat();
        const QTextCharFormat charFormat = next.charFormat();
        cursor.setPosition(block.position());
        cursor.setPosition(next.position(), QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        cursor.setBlockFormat(format);
        cursor.setBlockCharFormat(charFormat);
    } else if (breakBefore) {
        cursor.setPosition(previous.position() + previous.length() - 1);
        cursor.setPosition(end, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    } else {
        // The only paragraph of the text, or of a cell (whose format keeps its span)
        cursor.setPosition(block.position());
        cursor.setPosition(end, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        cursor.setBlockFormat(paragraphBlockFormat());
        if (tableOf(block) == nullptr) {
            cursor.setBlockCharFormat(QTextCharFormat());
        }
    }
    anchorToPlace(document, cursor.position(), staying);
    cursor.endEditBlock();
}

// =============================================================================
// The styles of a book
// =============================================================================

ParagraphStyleSet::ParagraphStyleSet() {
    ParagraphStyle normal;
    normal.id = QString::fromLatin1(NORMAL_STYLE_ID);
    m_styles.append(normal);
}

ParagraphStyleSet ParagraphStyleSet::fromPackage(
    const QList<core::PackageParagraphStyle>& styles, const QString& language) {
    QHash<QString, const core::PackageParagraphStyle*> byId;
    for (const core::PackageParagraphStyle& style : styles) {
        byId.insert(style.id, &style);
    }

    // A style's properties: those of its base styles, the nearest last (a circle, which the
    // registry does not load, ends where it closes)
    const auto resolved = [&byId](const core::PackageParagraphStyle& style) {
        QList<const core::PackageParagraphStyle*> chain;
        QSet<QString> seen;
        for (const core::PackageParagraphStyle* current = &style;
             current != nullptr && !seen.contains(current->id);
             current = byId.value(current->baseStyle, nullptr)) {
            seen.insert(current->id);
            chain.prepend(current);
        }
        QVariantMap properties;
        for (const core::PackageParagraphStyle* link : chain) {
            for (auto it = link->properties.cbegin(); it != link->properties.cend(); ++it) {
                properties.insert(it.key(), it.value());
            }
        }
        return properties;
    };

    ParagraphStyleSet set;
    set.m_styles.clear();
    for (const core::PackageParagraphStyle& style : styles) {
        ParagraphStyle resolvedStyle;
        resolvedStyle.id = style.id;
        resolvedStyle.name = style.name.text(language);
        if (resolvedStyle.name.isEmpty()) {
            resolvedStyle.name = style.id;
        }
        resolvedStyle.baseStyle = byId.contains(style.baseStyle) ? style.baseStyle : QString();
        resolvedStyle.nextStyle = style.nextStyle;
        resolvedStyle.properties = resolved(style);
        resolvedStyle.ownProperties = style.properties;
        set.m_styles.append(resolvedStyle);
    }
    if (!set.contains(QString::fromLatin1(NORMAL_STYLE_ID))) {
        set.m_styles.prepend(ParagraphStyleSet().normal());
    }
    return set;
}

QString styleAlignmentName(Qt::Alignment alignment) {
    switch (alignment & Qt::AlignHorizontal_Mask) {
        case Qt::AlignLeft:
            return QStringLiteral("left");
        case Qt::AlignHCenter:
            return QStringLiteral("center");
        case Qt::AlignRight:
            return QStringLiteral("right");
        case Qt::AlignJustify:
            return QStringLiteral("justify");
        default:
            return QString();
    }
}

Qt::Alignment styleAlignmentOf(const QString& name) {
    if (name == QLatin1String("left")) {
        return Qt::AlignLeft;
    }
    if (name == QLatin1String("center")) {
        return Qt::AlignHCenter;
    }
    if (name == QLatin1String("right")) {
        return Qt::AlignRight;
    }
    if (name == QLatin1String("justify")) {
        return Qt::AlignJustify;
    }
    return {};
}

QHash<QString, int> paragraphStyleCounts(const QString& kml) {
    QHash<QString, int> counts;
    KmlDocumentModel content;
    content.loadKml(kml);  // an unreadable rest: the paragraphs read before it
    for (size_t i = 0; i < content.paragraphCount(); ++i) {
        if (content.paragraphObject(i) != TextObject::None) {
            continue;
        }
        const QString style = content.paragraphStyle(i);
        ++counts[style.isEmpty() ? QString::fromLatin1(NORMAL_STYLE_ID) : style];
    }
    return counts;
}

namespace {

/// @brief The attribute of a style in KML
QString styleAttribute(const QString& style) {
    return QStringLiteral(" style=\"") + KmlFormatRegistry::escapeXml(style) + QLatin1Char('"');
}

/// @brief The paragraphs of a style in KML replaced by those of another one
class StyleReplacement {
public:
    /// @param to The new style; @p normal: Normal, written without an attribute
    StyleReplacement(QString kml, const QString& from, const QString& to, bool normal)
        : m_kml(std::move(kml)), m_fromLevel(headingLevelOf(from)), m_toLevel(headingLevelOf(to)),
          m_toAttribute(normal ? QString() : styleAttribute(to)) {
        // The paragraphs of the style: <hN> of its level, or <p> and <li> with its attribute
        // (a list item has the attribute whatever its style)
        const QString fromAttribute = QRegularExpression::escape(styleAttribute(from));
        m_opening.setPattern(
            m_fromLevel > 0 ? QStringLiteral("<(h%1)((?:\\s[^>]*)?)>|<(li)([^>]*?)%2([^>]*)>")
                                  .arg(m_fromLevel)
                                  .arg(fromAttribute)
                            : QStringLiteral("<(p|li)([^>]*?)%1([^>]*)>").arg(fromAttribute));
    }

    QString run() {
        QRegularExpressionMatchIterator matches = m_opening.globalMatch(m_kml);
        while (matches.hasNext()) {
            const QRegularExpressionMatch match = matches.next();
            if (match.capturedStart() >= m_done) {  // not inside a paragraph already changed
                replace(match);
            }
        }
        m_result += m_kml.mid(m_done);
        return m_result;
    }

    [[nodiscard]] int changed() const { return m_changed; }

private:
    /// The element of an opening tag, and its attributes without the style's
    struct Opening {
        QString element;
        QString attributes;
    };

    [[nodiscard]] Opening openingOf(const QRegularExpressionMatch& match) const {
        if (m_fromLevel > 0 && !match.captured(1).isEmpty()) {
            return {.element = match.captured(1), .attributes = match.captured(2)};
        }
        const int first = m_fromLevel > 0 ? 3 : 1;
        return {.element = match.captured(first),
                .attributes = match.captured(first + 1) + match.captured(first + 2)};
    }

    void replace(const QRegularExpressionMatch& match) {
        m_result += m_kml.mid(m_done, match.capturedStart() - m_done);
        m_done = match.capturedEnd();
        const Opening opening = openingOf(match);
        ++m_changed;
        if (opening.element == QLatin1String("li")) {
            // A list item keeps its element; its style is an attribute, Normal none
            m_result += QStringLiteral("<li") + m_toAttribute + opening.attributes + QLatin1Char('>');
            return;
        }
        // A paragraph or a heading becomes the element of the new style, closed as it
        const QString newElement =
            m_toLevel > 0 ? QStringLiteral("h%1").arg(m_toLevel) : QStringLiteral("p");
        m_result += QLatin1Char('<') + newElement + (m_toLevel > 0 ? QString() : m_toAttribute) +
                    opening.attributes + QLatin1Char('>');
        const QString closing = QStringLiteral("</") + opening.element + QLatin1Char('>');
        const qsizetype end = m_kml.indexOf(closing, m_done);
        if (end < 0) {
            return;  // not closed: the rest stays as it is
        }
        m_result += m_kml.mid(m_done, end - m_done) + QStringLiteral("</") + newElement +
                    QLatin1Char('>');
        m_done = end + closing.size();
    }

    QString m_kml;                  ///< The KML whose paragraphs change
    int m_fromLevel;                ///< The heading level of the old style; 0: not a heading
    int m_toLevel;                  ///< The heading level of the new style; 0: not a heading
    QString m_toAttribute;          ///< The attribute of the new style; empty: Normal
    QRegularExpression m_opening;   ///< The opening tags of the paragraphs of the old style
    QString m_result;               ///< The KML with the new style, up to m_done
    qsizetype m_done = 0;           ///< The KML up to here is in the result
    int m_changed = 0;              ///< The paragraphs changed
};

}  // namespace

QString replaceParagraphStyleInKml(const QString& kml, const QString& from, const QString& to,
                                   int* count) {
    const QString normal = QString::fromLatin1(NORMAL_STYLE_ID);
    const QString target = to.isEmpty() ? normal : to;
    if (count != nullptr) {
        *count = 0;
    }
    if (from.isEmpty() || from == normal || from == target) {
        return kml;
    }
    StyleReplacement replacement(kml, from, target, target == normal);
    QString result = replacement.run();
    if (count != nullptr) {
        *count = replacement.changed();
    }
    return result;
}

ParagraphStyleSet ParagraphStyleSet::forBook(const QList<core::PackageParagraphStyle>& styles,
                                            const QList<core::BookParagraphStyle>& bookStyles,
                                            const QString& language) {
    QList<core::PackageParagraphStyle> merged = styles;
    QHash<QString, StyleOrigin> origins;
    for (const core::BookParagraphStyle& entry : bookStyles) {
        if (entry.id.isEmpty()) {
            continue;
        }
        const auto typeStyle = std::find_if(
            merged.begin(), merged.end(),
            [&entry](const core::PackageParagraphStyle& style) { return style.id == entry.id; });
        if (typeStyle != merged.end() && !origins.contains(entry.id)) {
            typeStyle->nextStyle = entry.nextStyle;
            typeStyle->properties = entry.properties;
            origins.insert(entry.id, StyleOrigin::Changed);
        } else if (typeStyle == merged.end()) {
            core::PackageParagraphStyle own;
            own.id = entry.id;
            // The writer's name in every language: the text of English, which any falls back to
            own.name.values.insert(QStringLiteral("en"), entry.name.isEmpty() ? entry.id : entry.name);
            own.baseStyle = entry.baseStyle;
            own.nextStyle = entry.nextStyle;
            own.properties = entry.properties;
            merged.append(own);
            origins.insert(entry.id, StyleOrigin::Own);
        }
    }
    ParagraphStyleSet set = fromPackage(merged, language);
    for (ParagraphStyle& style : set.m_styles) {
        style.origin = origins.value(style.id, StyleOrigin::Type);
    }
    return set;
}

const ParagraphStyle* ParagraphStyleSet::find(const QString& id) const {
    for (const ParagraphStyle& style : m_styles) {
        if (style.id == id) {
            return &style;
        }
    }
    return nullptr;
}

const ParagraphStyle& ParagraphStyleSet::normal() const {
    // The constructor and fromPackage() always give the set a style Normal
    return *find(QString::fromLatin1(NORMAL_STYLE_ID));
}

const ParagraphStyle& ParagraphStyleSet::shownStyle(const QString& id) const {
    const ParagraphStyle* style = find(id);
    return style != nullptr ? *style : normal();
}

QString ParagraphStyleSet::nextStyleOf(const QString& id) const {
    const ParagraphStyle* style = find(id);
    if (style == nullptr) {
        return id;  // a style the book does not have stays
    }
    return style->nextStyle.isEmpty() || !contains(style->nextStyle) ? style->id
                                                                      : style->nextStyle;
}

QVariant ParagraphStyleSet::property(const QString& id, const QString& name) const {
    return shownStyle(id).properties.value(name);
}

bool ParagraphStyleSet::isChecked(const QString& id) const {
    const QVariant check = property(id, QStringLiteral("spellCheck"));
    return !check.isValid() || check.toBool();
}

// =============================================================================
// Changes of the styles of a book
// =============================================================================

QString successorOf(const ParagraphStyleSet& styles, const QString& id) {
    const ParagraphStyle* style = styles.find(id);
    if (style != nullptr && !style->baseStyle.isEmpty() && style->baseStyle != id &&
        styles.contains(style->baseStyle)) {
        return style->baseStyle;
    }
    return QString::fromLatin1(NORMAL_STYLE_ID);
}

QList<core::BookParagraphStyle> withoutOwnStyle(const QList<core::BookParagraphStyle>& entries,
                                                const ParagraphStyleSet& styles,
                                                const QString& id) {
    const auto deleted = std::find_if(entries.cbegin(), entries.cend(),
                                      [&id](const core::BookParagraphStyle& entry) {
                                          return entry.id == id;
                                      });
    if (deleted == entries.cend()) {
        return entries;
    }
    const core::BookParagraphStyle& gone = *deleted;
    const QString successor = successorOf(styles, id);
    QList<core::BookParagraphStyle> result;
    for (const core::BookParagraphStyle& entry : entries) {
        if (entry.id == id) {
            continue;
        }
        core::BookParagraphStyle kept = entry;
        if (kept.baseStyle == id) {
            // Its look as it was: the deleted style's own properties under its own
            kept.baseStyle = gone.baseStyle;
            QVariantMap properties = gone.properties;
            for (auto it = entry.properties.cbegin(); it != entry.properties.cend(); ++it) {
                properties.insert(it.key(), it.value());
            }
            kept.properties = properties;
        }
        if (kept.nextStyle == id) {
            kept.nextStyle = successor;
        }
        result.append(kept);
    }
    return result;
}

QList<core::BookParagraphStyle> withStyleEntry(const QList<core::BookParagraphStyle>& entries,
                                               const core::BookParagraphStyle& entry) {
    QList<core::BookParagraphStyle> result = entries;
    const auto place = std::find_if(result.begin(), result.end(),
                                    [&entry](const core::BookParagraphStyle& each) {
                                        return each.id == entry.id;
                                    });
    if (place != result.end()) {
        *place = entry;
    } else {
        result.append(entry);
    }
    return result;
}

QList<core::BookParagraphStyle> withoutStyleEntry(const QList<core::BookParagraphStyle>& entries,
                                                  const QString& id) {
    QList<core::BookParagraphStyle> result = entries;
    result.removeIf([&id](const core::BookParagraphStyle& entry) { return entry.id == id; });
    return result;
}

namespace {

/// The ASCII letters of a lower-case letter that does not decompose into a Latin letter and a
/// mark (the Polish l with a stroke, the German sharp s); empty: another character
QString latinOf(QChar lower) {
    switch (lower.unicode()) {
        case u'\u0142':  // l with a stroke
            return QStringLiteral("l");
        case u'\u00F8':  // o with a stroke
            return QStringLiteral("o");
        case u'\u0111':  // d with a stroke
            return QStringLiteral("d");
        case u'\u00DF':  // sharp s
            return QStringLiteral("ss");
        case u'\u00E6':  // ae
            return QStringLiteral("ae");
        case u'\u0153':  // oe
            return QStringLiteral("oe");
        default:
            return {};
    }
}

/// The letters and digits of @p name in ASCII, in lower case, without the marks of the letters;
/// each run of other characters between them is one '_'
QString asciiIdOf(const QString& name) {
    QString id;
    bool gap = false;
    for (const QChar character : name.normalized(QString::NormalizationForm_KD)) {
        if (character.category() == QChar::Mark_NonSpacing) {
            continue;
        }
        const QChar lower = character.toLower();
        const QString ascii = core::isAsciiLetterOrNumber(lower) ? QString(lower) : latinOf(lower);
        if (ascii.isEmpty()) {
            gap = !id.isEmpty();
            continue;
        }
        if (gap) {
            id += QLatin1Char('_');
            gap = false;
        }
        id += ascii;
    }
    return id;
}

}  // namespace

QString paragraphStyleIdFor(const QString& name, const QStringList& taken, const QString& prefix) {
    const QString ascii = asciiIdOf(name);
    const QString id = prefix + (ascii.isEmpty() ? QStringLiteral("style") : ascii);
    if (!taken.contains(id)) {
        return id;
    }
    for (int number = 2;; ++number) {
        const QString numbered = id + QLatin1Char('_') + QString::number(number);
        if (!taken.contains(numbered)) {
            return numbered;
        }
    }
}

QStringList possibleBaseStyles(const ParagraphStyleSet& styles, const QString& id) {
    // A style is based on @p id when its chain of base styles comes to it
    const auto basedOn = [&styles, &id](const ParagraphStyle& style) {
        QSet<QString> seen;
        for (QString base = style.baseStyle; !base.isEmpty() && !seen.contains(base);) {
            if (base == id) {
                return true;
            }
            seen.insert(base);
            const ParagraphStyle* next = styles.find(base);
            base = next != nullptr ? next->baseStyle : QString();
        }
        return false;
    };
    QStringList ids;
    for (const ParagraphStyle& style : styles.styles()) {
        if (id.isEmpty() || (style.id != id && !basedOn(style))) {
            ids.append(style.id);
        }
    }
    return ids;
}

}  // namespace kalahari::editor
