// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_captions.cpp
/// @brief Numbered captions, cross-references to them and the list of figures

#include "kalahari/editor/text_captions.h"

#include "kalahari/editor/kml_format_registry.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/text_fields.h"
#include "kalahari/editor/text_footnotes.h"
#include "kalahari/editor/text_images.h"
#include "kalahari/editor/text_lists.h"
#include "kalahari/editor/text_tables.h"

#include <QRandomGenerator>
#include <QString>
#include <QStringList>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextTable>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>

#include <array>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The properties of the fields: of the numbers, the cross-references and the fields of
/// text_fields.h
constexpr std::array<int, 7> FIELD_PROPERTIES = {
    CAPTION_LABEL_PROPERTY,   CAPTION_ID_PROPERTY, REFERENCE_TARGET_PROPERTY,
    REFERENCE_SHOWS_PROPERTY, REFERENCE_PLAIN_PROPERTY, FIELD_TYPE_PROPERTY,
    FIELD_FORMAT_PROPERTY};

/// The names of what a cross-reference shows, in the order of ReferenceShows
constexpr std::array<const char*, 4> SHOWS_NAMES = {"number", "label", "caption", "position"};

/// The names of the number formats, in the order of ListNumberFormat (without Bullet)
constexpr std::array<const char*, 5> FORMAT_NAMES = {"1", "a", "A", "i", "I"};

/// The hexadecimal digits of a new id
constexpr int ID_DIGITS = 6;
constexpr quint32 ID_RANGE = 0x1000000;

/// The elements of KML that are paragraphs
bool isParagraphElement(QStringView name)
{
    return name == u"p" || name == u"paragraph" || name == u"li" || name == u"h1" ||
           name == u"h2" || name == u"h3";
}

/// Add text to the pieces, to the text piece at their end when there is one
void appendText(std::vector<CaptionPiece>& pieces, const QString& text)
{
    if (text.isEmpty()) {
        return;
    }
    if (!pieces.empty() && pieces.back().kind == CaptionPiece::Kind::Text) {
        pieces.back().text += text;
        return;
    }
    CaptionPiece piece;
    piece.text = text;
    pieces.push_back(piece);
}

/// A piece of a field
CaptionPiece numberPiece(const QString& id)
{
    CaptionPiece piece;
    piece.kind = CaptionPiece::Kind::Number;
    piece.text = id;
    return piece;
}

CaptionPiece referencePiece(const CrossReference& reference)
{
    CaptionPiece piece;
    piece.kind = CaptionPiece::Kind::Reference;
    piece.reference = reference;
    return piece;
}

/// The text of a block's characters: a line break or a tab a space
QString plainPart(const QString& text)
{
    QString part = text;
    part.replace(QChar(QChar::LineSeparator), QLatin1Char(' '));
    part.replace(QLatin1Char('\t'), QLatin1Char(' '));
    return part;
}

}  // namespace

// =============================================================================
// Numbering
// =============================================================================

const QStringList& captionSeparators()
{
    static const QStringList separators = {QStringLiteral("."), QString(QChar(0x2013)),
                                           QStringLiteral(":")};
    return separators;
}

CaptionNumbering normalizedNumbering(const CaptionNumbering& numbering)
{
    CaptionNumbering normalized = numbering;
    if (normalized.format == ListNumberFormat::Bullet) {
        normalized.format = ListNumberFormat::Decimal;
    }
    if (!captionSeparators().contains(normalized.separator)) {
        normalized.separator = captionSeparators().first();
    }
    normalized.withChapter = normalized.perChapter && normalized.withChapter;
    return normalized;
}

QString captionNumberText(int number, const CaptionNumbering& numbering, int chapter)
{
    const CaptionNumbering normalized = normalizedNumbering(numbering);
    QString own = listNumberText(number, normalized.format);
    if (normalized.withChapter && chapter > 0) {
        return QString::number(chapter) + normalized.separator + own;
    }
    return own;
}

QString numberFormatName(ListNumberFormat format)
{
    const auto index = static_cast<size_t>(format);
    return index < FORMAT_NAMES.size() ? QLatin1String(FORMAT_NAMES.at(index))
                                       : QLatin1String(FORMAT_NAMES.front());
}

ListNumberFormat numberFormatOfName(const QString& name)
{
    for (size_t i = 0; i < FORMAT_NAMES.size(); ++i) {
        if (name == QLatin1String(FORMAT_NAMES.at(i))) {
            return static_cast<ListNumberFormat>(i);
        }
    }
    return ListNumberFormat::Decimal;
}

QString referenceShowsName(ReferenceShows shows)
{
    const auto index = static_cast<size_t>(shows);
    return index < SHOWS_NAMES.size() ? QLatin1String(SHOWS_NAMES.at(index))
                                      : QLatin1String(SHOWS_NAMES.front());
}

ReferenceShows referenceShowsOfName(const QString& name)
{
    for (size_t i = 0; i < SHOWS_NAMES.size(); ++i) {
        if (name == QLatin1String(SHOWS_NAMES.at(i))) {
            return static_cast<ReferenceShows>(i);
        }
    }
    return ReferenceShows::Number;
}

// =============================================================================
// The fields in the formats
// =============================================================================

std::optional<CaptionNumberField> captionNumberOf(const QTextFormat& format)
{
    if (format.objectType() != CAPTION_NUMBER_OBJECT) {
        return std::nullopt;
    }
    return CaptionNumberField{.label = format.stringProperty(CAPTION_LABEL_PROPERTY),
                              .id = format.stringProperty(CAPTION_ID_PROPERTY)};
}

void setCaptionNumber(QTextCharFormat& format, const CaptionNumberField& field)
{
    clearField(format);
    format.setObjectType(CAPTION_NUMBER_OBJECT);
    format.setProperty(CAPTION_LABEL_PROPERTY, normalizedLabel(field.label));
    format.setProperty(CAPTION_ID_PROPERTY, field.id);
}

std::optional<CrossReference> crossReferenceOf(const QTextFormat& format)
{
    if (format.objectType() != CROSS_REFERENCE_OBJECT) {
        return std::nullopt;
    }
    CrossReference reference;
    reference.target = format.stringProperty(REFERENCE_TARGET_PROPERTY);
    const int shows = format.intProperty(REFERENCE_SHOWS_PROPERTY);
    if (shows >= 0 && shows < static_cast<int>(SHOWS_NAMES.size())) {
        reference.shows = static_cast<ReferenceShows>(shows);
    }
    reference.link = !format.boolProperty(REFERENCE_PLAIN_PROPERTY);
    return reference;
}

void setCrossReference(QTextCharFormat& format, const CrossReference& reference)
{
    clearField(format);
    format.setObjectType(CROSS_REFERENCE_OBJECT);
    format.setProperty(REFERENCE_TARGET_PROPERTY, reference.target);
    // The rest only where it is not the default: formats of the same reference compare equal
    if (reference.shows != ReferenceShows::Number) {
        format.setProperty(REFERENCE_SHOWS_PROPERTY, static_cast<int>(reference.shows));
    }
    if (!reference.link) {
        format.setProperty(REFERENCE_PLAIN_PROPERTY, true);
    }
}

bool isFieldFormat(const QTextFormat& format)
{
    const int type = format.objectType();
    return type == CAPTION_NUMBER_OBJECT || type == CROSS_REFERENCE_OBJECT ||
           type == TEXT_FIELD_OBJECT;
}

void clearField(QTextCharFormat& format)
{
    if (isFieldFormat(format)) {
        format.clearProperty(QTextFormat::ObjectType);
    }
    for (const int property : FIELD_PROPERTIES) {
        format.clearProperty(property);
    }
}

bool hasFields(const QTextBlock& block)
{
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        if (it.fragment().isValid() && isFieldFormat(it.fragment().charFormat())) {
            return true;
        }
    }
    return false;
}

bool isCaptionBlock(const QTextBlock& block)
{
    return block.isValid() &&
           paragraphStyleOf(block.blockFormat()) == QLatin1String(CAPTION_STYLE_ID);
}

namespace {

/// Whether two blocks are next to each other in one place: both outside tables, or in one
/// cell of a table
bool inOnePlace(const QTextBlock& one, const QTextBlock& other)
{
    const QTextTable* table = tableOf(one);
    if (table != tableOf(other)) {
        return false;
    }
    return table == nullptr || table->cellAt(one.position()) == table->cellAt(other.position());
}

/// The characters that part a caption's number from its text: "Figure 3. The bridge"
bool isNumberSeparator(QChar character)
{
    return character == QLatin1Char('.') || character == QLatin1Char(':') ||
           character == QChar(0x2013) || character == QChar(0x2014) || character.isSpace();
}

}  // namespace

QTextBlock captionBlockOf(const QTextBlock& imageBlock)
{
    if (!imageBlock.isValid()) {
        return QTextBlock();
    }
    const QTextBlock next = imageBlock.next();
    if (isCaptionBlock(next) && !isCaptionAbove(next.blockFormat()) && inOnePlace(imageBlock, next)) {
        return next;
    }
    const QTextBlock previous = imageBlock.previous();
    if (isCaptionBlock(previous) && isCaptionAbove(previous.blockFormat()) &&
        inOnePlace(imageBlock, previous)) {
        return previous;
    }
    return QTextBlock();
}

QTextBlock imageBlockOfCaption(const QTextBlock& captionBlock)
{
    if (!isCaptionBlock(captionBlock)) {
        return QTextBlock();
    }
    const QTextBlock image =
        isCaptionAbove(captionBlock.blockFormat()) ? captionBlock.next() : captionBlock.previous();
    return image.isValid() && hasImages(image) && captionBlockOf(image) == captionBlock
               ? image
               : QTextBlock();
}

QTextBlock captionBlockOfTable(const QTextTable& table)
{
    const QTextBlock before = table.firstCursorPosition().block().previous();
    if (isCaptionBlock(before) && isCaptionAbove(before.blockFormat()) && tableOf(before) == nullptr) {
        return before;
    }
    const QTextBlock after = table.lastCursorPosition().block().next();
    if (isCaptionBlock(after) && !isCaptionAbove(after.blockFormat()) && tableOf(after) == nullptr) {
        return after;
    }
    return {};
}

QTextTable* tableOfCaption(const QTextBlock& captionBlock)
{
    if (!isCaptionBlock(captionBlock) || tableOf(captionBlock) != nullptr) {
        return nullptr;
    }
    const QTextBlock beside =
        isCaptionAbove(captionBlock.blockFormat()) ? captionBlock.next() : captionBlock.previous();
    QTextTable* table = tableOf(beside);
    return table != nullptr && captionBlockOfTable(*table) == captionBlock ? table : nullptr;
}

CaptionParts captionParts(const QTextBlock& block)
{
    CaptionParts parts;
    parts.textAt = block.position();
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid()) {
            continue;
        }
        if (const std::optional<CaptionNumberField> number = captionNumberOf(fragment.charFormat())) {
            parts.numberAt = fragment.position();
            parts.number = *number;
            break;
        }
    }
    if (parts.numberAt < 0) {
        return parts;
    }
    // After the number: its separator ". ", ": ", " – "
    const QString text = block.text();
    int offset = parts.numberAt - block.position() + 1;
    while (offset < text.size() && isNumberSeparator(text.at(offset))) {
        ++offset;
    }
    parts.textAt = block.position() + offset;
    return parts;
}

QStringList captionIdsOf(const QTextBlock& block)
{
    QStringList ids;
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid()) {
            continue;
        }
        const std::optional<CaptionNumberField> number = captionNumberOf(fragment.charFormat());
        const QString id = number ? number->id : QString();
        if (id.isEmpty()) {
            continue;
        }
        for (int i = 0; i < fragment.length(); ++i) {
            ids << id;
        }
    }
    return ids;
}

bool isCaptionAbove(const QTextBlockFormat& format)
{
    return format.boolProperty(CAPTION_ABOVE_PROPERTY);
}

void setCaptionAbove(QTextBlockFormat& format, bool above)
{
    if (above) {
        format.setProperty(CAPTION_ABOVE_PROPERTY, true);
    } else {
        format.clearProperty(CAPTION_ABOVE_PROPERTY);
    }
}

QString normalizedLabel(const QString& label)
{
    QString kept = label;
    for (QChar& ch : kept) {
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7F || ch == QChar::LineSeparator ||
            ch == QChar::ParagraphSeparator || ch == QChar::ObjectReplacementCharacter) {
            ch = QLatin1Char(' ');
        }
    }
    return kept.simplified().left(MAX_CAPTION_LABEL).trimmed();
}

QString newCaptionId(const QSet<QString>& taken)
{
    QString id;
    do {
        const quint32 value = QRandomGenerator::global()->bounded(ID_RANGE);
        id = QStringLiteral("c%1").arg(value, ID_DIGITS, 16, QLatin1Char('0'));
    } while (taken.contains(id));
    return id;
}

// =============================================================================
// The captions of a text
// =============================================================================

namespace {

/// Add the pieces of a fragment of objects to @p pieces: its numbers (with their places also
/// into @p numbers when it is given) and its cross-references; another object (an image) is no
/// part of the caption's text
void appendObjectPieces(std::vector<CaptionPiece>& pieces, const QTextFragment& fragment,
                        std::vector<CaptionEntry>* numbers)
{
    const QTextCharFormat format = fragment.charFormat();
    const QString text = fragment.text();
    const std::optional<CaptionNumberField> number = captionNumberOf(format);
    const std::optional<CrossReference> reference = crossReferenceOf(format);
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) != QChar::ObjectReplacementCharacter) {
            appendText(pieces, plainPart(text.mid(i, 1)));
        } else if (number) {
            pieces.push_back(numberPiece(number->id));
            if (numbers != nullptr) {
                numbers->push_back({.id = number->id, .label = number->label, .pieces = {},
                                    .position = fragment.position() + static_cast<int>(i)});
            }
        } else if (reference) {
            pieces.push_back(referencePiece(*reference));
        }
    }
}

/// The pieces of a block's text: its text, its numbers and its cross-references; the numbers
/// (with their places) into @p numbers when it is given
std::vector<CaptionPiece> piecesOf(const QTextBlock& block, std::vector<CaptionEntry>* numbers)
{
    std::vector<CaptionPiece> pieces;
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid()) {
            continue;
        }
        if (fragment.charFormat().objectType() == QTextFormat::NoObject) {
            appendText(pieces, plainPart(fragment.text()));
        } else {
            appendObjectPieces(pieces, fragment, numbers);
        }
    }
    return pieces;
}

}  // namespace

std::vector<CaptionPiece> captionPieces(const QTextBlock& block)
{
    return piecesOf(block, nullptr);
}

std::vector<CaptionEntry> captionEntries(const QTextDocument& document)
{
    std::vector<CaptionEntry> entries;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        // The pieces of the paragraph, and its numbers
        std::vector<CaptionEntry> numbers;
        const std::vector<CaptionPiece> pieces = piecesOf(block, &numbers);
        for (CaptionEntry& entry : numbers) {
            entry.pieces = pieces;
            entries.push_back(std::move(entry));
        }
    }
    return entries;
}

namespace {

/// Reads the captions of KML: the paragraphs with numbers of captions, and their pieces
class KmlCaptionReader
{
public:
    explicit KmlCaptionReader(const QString& kml) : m_reader(kml) {}

    std::vector<CaptionEntry> read()
    {
        while (!m_reader.atEnd()) {
            m_reader.readNext();
            if (m_reader.isStartElement()) {
                start();
            } else if (m_reader.isEndElement() && isParagraphElement(m_reader.name())) {
                finishParagraph();
                m_inParagraph = false;
            } else if (m_reader.isCharacters() && m_inParagraph) {
                appendText(m_pieces, plainPart(m_reader.text().toString()));
            }
        }
        finishParagraph();
        return std::move(m_entries);
    }

private:
    /// Whether an element is no part of a caption's text: the writer's comments, the images
    /// and the notes
    [[nodiscard]] bool isLeftOut(QStringView name) const
    {
        return name == u"annotations" || name == u"img" || name == u"endnote" ||
               (name == u"footnote" && !isOldFootnote(m_reader.attributes()));
    }

    void start()
    {
        const QStringView name = m_reader.name();
        if (isLeftOut(name)) {
            m_reader.skipCurrentElement();
        } else if (isParagraphElement(name)) {
            finishParagraph();
            m_inParagraph = true;
        } else if (m_inParagraph) {
            addInline(name);
        }
    }

    /// A number of a caption, a cross-reference or a line break in a paragraph
    void addInline(QStringView name)
    {
        if (name == u"caption-number") {
            if (const std::optional<CaptionNumberField> field =
                    captionNumberOfKml(m_reader.attributes())) {
                m_pieces.push_back(numberPiece(field->id));
                m_numbers.push_back({.id = field->id,
                                     .label = field->label,
                                     .pieces = {},
                                     .position = -1});
            }
        } else if (name == u"cross-reference") {
            if (const std::optional<CrossReference> reference =
                    crossReferenceOfKml(m_reader.attributes())) {
                m_pieces.push_back(referencePiece(*reference));
            }
        } else if (name == u"br") {
            appendText(m_pieces, QStringLiteral(" "));
        } else {
            return;
        }
        m_reader.skipCurrentElement();
    }

    /// The numbers of the paragraph read are captions with its pieces
    void finishParagraph()
    {
        for (CaptionEntry& entry : m_numbers) {
            entry.pieces = m_pieces;
            m_entries.push_back(std::move(entry));
        }
        m_numbers.clear();
        m_pieces.clear();
    }

    QXmlStreamReader m_reader;
    std::vector<CaptionEntry> m_entries;
    std::vector<CaptionPiece> m_pieces;   ///< Of the paragraph read
    std::vector<CaptionEntry> m_numbers;  ///< Of the paragraph read
    bool m_inParagraph = false;
};

}  // namespace

std::vector<CaptionEntry> captionEntriesOfKml(const QString& kml)
{
    if (!kml.contains(QLatin1String("<caption-number"))) {
        return {};
    }
    return KmlCaptionReader(kml).read();
}

QHash<QString, int> crossReferenceCountsOfKml(const QString& kml)
{
    QHash<QString, int> counts;
    if (!kml.contains(QLatin1String("<cross-reference"))) {
        return counts;
    }
    QXmlStreamReader reader(kml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) {
            continue;
        }
        if (reader.name() == u"annotations") {
            reader.skipCurrentElement();  // the writer's comments are not the text
        } else if (reader.name() == u"cross-reference") {
            if (const std::optional<CrossReference> reference =
                    crossReferenceOfKml(reader.attributes())) {
                ++counts[reference->target];
            }
            reader.skipCurrentElement();
        }
    }
    return counts;
}

QHash<QString, int> crossReferenceCounts(const QTextDocument& document)
{
    QHash<QString, int> counts;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid()) {
                continue;
            }
            if (const std::optional<CrossReference> reference =
                    crossReferenceOf(fragment.charFormat())) {
                counts[reference->target] += fragment.length();
            }
        }
    }
    return counts;
}

QSet<QString> captionIds(const QTextDocument& document)
{
    QSet<QString> ids;
    for (const CaptionEntry& entry : captionEntries(document)) {
        ids.insert(entry.id);
    }
    return ids;
}

// =============================================================================
// KML
// =============================================================================

QString captionNumberKml(const CaptionNumberField& field)
{
    QString kml = QStringLiteral("<caption-number label=\"") +
                  KmlFormatRegistry::escapeXml(normalizedLabel(field.label)) + QLatin1Char('"');
    if (!field.id.isEmpty()) {
        kml += QStringLiteral(" id=\"") + KmlFormatRegistry::escapeXml(field.id) + QLatin1Char('"');
    }
    return kml + QStringLiteral("/>");
}

QString crossReferenceKml(const CrossReference& reference)
{
    QString kml = QStringLiteral("<cross-reference to=\"") +
                  KmlFormatRegistry::escapeXml(reference.target) + QLatin1Char('"');
    if (reference.shows != ReferenceShows::Number) {
        kml += QStringLiteral(" show=\"") + referenceShowsName(reference.shows) + QLatin1Char('"');
    }
    if (!reference.link) {
        kml += QStringLiteral(" link=\"false\"");
    }
    return kml + QStringLiteral("/>");
}

std::optional<CaptionNumberField> captionNumberOfKml(const QXmlStreamAttributes& attributes)
{
    CaptionNumberField field;
    field.label = normalizedLabel(attributes.value(QStringLiteral("label")).toString());
    field.id = attributes.value(QStringLiteral("id")).toString().trimmed();
    if (field.label.isEmpty()) {
        return std::nullopt;
    }
    return field;
}

std::optional<CrossReference> crossReferenceOfKml(const QXmlStreamAttributes& attributes)
{
    CrossReference reference;
    reference.target = attributes.value(QStringLiteral("to")).toString().trimmed();
    if (reference.target.isEmpty()) {
        return std::nullopt;
    }
    reference.shows =
        referenceShowsOfName(attributes.value(QStringLiteral("show")).toString().trimmed());
    const QString link = attributes.value(QStringLiteral("link")).toString().trimmed().toLower();
    reference.link = link != QLatin1String("false") && link != QLatin1String("0");
    return reference;
}

}  // namespace kalahari::editor
