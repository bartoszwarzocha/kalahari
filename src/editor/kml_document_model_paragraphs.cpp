// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_document_model_paragraphs.cpp
/// @brief KML reader: a paragraph as it is read (its attributes, its text with its
///        formatting, notes and objects, the anchors of annotations)

#include "kalahari/editor/kml_document_model.h"

#include "kalahari/core/logger.h"
#include "kalahari/editor/annotation.h"
#include "kalahari/editor/format_run.h"
#include "kalahari/editor/kml_format_registry.h"
#include "kalahari/editor/paragraph_format.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/text_captions.h"
#include "kalahari/editor/text_fields.h"
#include "kalahari/editor/text_footnotes.h"
#include "kalahari/editor/text_images.h"
#include "kalahari/editor/text_link.h"
#include "kalahari/editor/text_lists.h"

#include <QChar>
#include <QLatin1Char>
#include <QString>
#include <QStringView>
#include <QTextCharFormat>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::editor {

void KmlDocumentModel::anchorAfterText(Paragraph& para, const Annotation& annotation)
{
    if (para.text.isEmpty()) {
        para.startAnnotations = withAnnotation(para.startAnnotations, annotation);
        return;
    }

    // The last character gets a run of its own (the runs are in text order); a character
    // written with a surrogate pair is both of its halves
    const auto end = static_cast<size_t>(para.text.size());
    size_t last = end - 1;
    if (last > 0 && para.text.at(static_cast<qsizetype>(last)).isLowSurrogate() &&
        para.text.at(static_cast<qsizetype>(last) - 1).isHighSurrogate()) {
        --last;
    }
    if (para.formats.empty() || para.formats.back().end != end) {
        FormatRun run;
        run.start = last;
        run.end = end;
        para.formats.push_back(run);
    } else if (para.formats.back().start < last) {
        FormatRun lastCharacter = para.formats.back();
        lastCharacter.start = last;
        para.formats.back().end = last;
        para.formats.push_back(lastCharacter);
    }
    QTextCharFormat& format = para.formats.back().format;
    setAnnotations(format, withAnnotation(annotationsOf(format), annotation));
}

void KmlDocumentModel::appendText(Paragraph& para, const QString& source,
                                  const QTextCharFormat& format)
{
    // The object replacement character is the editor's mark of an object (its own element in
    // KML): in the text it would be an object without a kind
    QString text = source;
    text.remove(QChar::ObjectReplacementCharacter);
    if (text.isEmpty()) {
        return;
    }
    const auto start = static_cast<size_t>(para.text.size());
    para.text += text;

    // Add a format run for any formatting, metadata or annotation (the base format of a
    // paragraph is empty, so any property marks a non-default run)
    if (format.propertyCount() > 0) {
        FormatRun run;
        run.start = start;
        run.end = static_cast<size_t>(para.text.size());
        run.format = format;
        para.formats.push_back(run);
    }
}

void KmlDocumentModel::appendImage(Paragraph& para, const ImageProperties& image,
                                   const QTextCharFormat& format)
{
    // Its character, in the format of its place (a link, annotations) with the image's
    // properties
    FormatRun run;
    run.start = static_cast<size_t>(para.text.size());
    para.text += QChar(QChar::ObjectReplacementCharacter);
    run.end = static_cast<size_t>(para.text.size());
    run.format = format;
    setImage(run.format, image);
    para.formats.push_back(run);
}

void KmlDocumentModel::appendObject(Paragraph& para, const QTextCharFormat& format)
{
    FormatRun run;
    run.start = static_cast<size_t>(para.text.size());
    para.text += QChar(QChar::ObjectReplacementCharacter);
    run.end = static_cast<size_t>(para.text.size());
    run.format = format;
    para.formats.push_back(run);
}

void KmlDocumentModel::readParagraphAttributes(QXmlStreamReader& reader, Paragraph& para)
{
    const QString tag = reader.name().toString();

    // A heading is in the style of its level; a paragraph in the style it names (a style the
    // book does not have is kept: the editor shows it as Normal)
    const QXmlStreamAttributes attrs = reader.attributes();
    if (const int level = headingLevelOfElement(tag); level > 0) {
        para.style = headingStyleId(level);
    } else {
        para.style = attrs.value(QStringLiteral("style")).toString().trimmed();
        // The heading of a point of a skeleton of a text for publishers, which the program no
        // longer writes (style="template_point" point="..." hint="..."): a plain paragraph
        if (para.style == QLatin1String(NORMAL_STYLE_ID) ||
            para.style == QLatin1String(OLD_TEMPLATE_POINT_STYLE_ID)) {
            para.style.clear();
        }
    }

    // Parse alignment attribute
    if (attrs.hasAttribute(QStringLiteral("align"))) {
        const QString alignStr = attrs.value(QStringLiteral("align")).toString().toLower();
        if (alignStr == QStringLiteral("left")) {
            para.alignment = Qt::AlignLeft;
        } else if (alignStr == QStringLiteral("center")) {
            para.alignment = Qt::AlignHCenter;
        } else if (alignStr == QStringLiteral("right")) {
            para.alignment = Qt::AlignRight;
        } else if (alignStr == QStringLiteral("justify")) {
            para.alignment = Qt::AlignJustify;
        }
    }

    para.format = paragraphFormatFromKml(attrs);
    para.captionAbove =
        attrs.value(QStringLiteral("caption")).toString().trimmed().toLower() == u"above";
}

void KmlDocumentModel::appendListParagraph(Paragraph&& para, ListReading& list)
{
    list.items.emplace_back(m_paragraphs.size(), list.knownLevels);
    m_paragraphs.push_back(std::move(para));
}

namespace {

/// @brief Leave out the format runs left without characters
void dropEmptyRuns(std::vector<FormatRun>& formats)
{
    std::erase_if(formats, [](const FormatRun& run) { return run.start >= run.end; });
}

}  // namespace

void KmlDocumentModel::trimIndentation(Paragraph& para)
{
    QString& text = para.text;
    qsizetype end = text.size();
    bool lineEnd = false;
    while (end > 0 && text.at(end - 1).isSpace()) {
        lineEnd |= text.at(end - 1) == QLatin1Char('\n');
        --end;
    }
    if (!lineEnd) {
        return;
    }
    text.truncate(end);
    const auto length = static_cast<size_t>(end);
    for (FormatRun& run : para.formats) {
        run.end = std::min(run.end, length);
    }
    dropEmptyRuns(para.formats);
}

void KmlDocumentModel::trimLeadingIndentation(Paragraph& para)
{
    QString& text = para.text;
    qsizetype start = 0;
    bool lineEnd = false;
    while (start < text.size() && text.at(start).isSpace()) {
        lineEnd |= text.at(start) == QLatin1Char('\n');
        ++start;
    }
    if (!lineEnd) {
        return;
    }
    text.remove(0, start);
    const auto removed = static_cast<size_t>(start);
    for (FormatRun& run : para.formats) {
        run.start = run.start > removed ? run.start - removed : 0;
        run.end = run.end > removed ? run.end - removed : 0;
    }
    dropEmptyRuns(para.formats);
}

// =============================================================================
// The inline content of a paragraph
// =============================================================================

namespace {

/// @brief The format of the content of an element that formats its text: a formatting tag
///        with its inline style attributes, metadata with all of its attributes, a link with
///        its address (without an address the text is plain) or a text run; none for any
///        other element
/// @param reader On the element's start: its attributes are read before the reader moves on
std::optional<QTextCharFormat> formatInside(const QXmlStreamReader& reader, const QString& tag,
                                            const QTextCharFormat& format)
{
    QTextCharFormat inside = format;
    if (KmlFormatRegistry::isFormattingTag(tag)) {
        // Covers injected-attribute carriers (b/i/u/s/sub/sup) and the <span> carrier (span is
        // a formatting tag whose applyTagFormat is a no-op, so only the attributes take effect)
        inside = KmlFormatRegistry::applyTagFormat(tag, format);
        KmlFormatRegistry::applyInlineStyleAttributes(reader.attributes(), inside);
    } else if (const MetadataTagDef* def = KmlFormatRegistry::getMetadataTagDef(tag)) {
        inside.setProperty(def->propertyId,
                           KmlFormatRegistry::readMetadataAttributes(reader.attributes()));
    } else if (tag == QStringLiteral("a")) {
        setLinkAddress(inside,
                       reader.attributes().value(QStringLiteral("href")).toString().trimmed());
    } else if (tag != QStringLiteral("t") && tag != QStringLiteral("text")) {
        return std::nullopt;
    }
    return inside;
}

}  // namespace

bool KmlDocumentModel::parseInlineContent(QXmlStreamReader& reader,
                                          Paragraph& para,
                                          const QTextCharFormat& format,
                                          const QString& endTag,
                                          bool stopAtBlocks)
{
    // The elements open in it, the innermost last; the first is the content's own
    std::vector<InlineElement> open{{.tag = endTag, .format = format}};
    while (!reader.atEnd()) {
        if (reader.isEndElement()) {
            endInlineElement(reader, para, open.back());
            open.pop_back();
            if (open.empty()) {
                return true;
            }
        } else if (reader.isCharacters()) {
            appendText(para, reader.text().toString(), open.back().format);
            reader.readNext();
        } else if (!reader.isStartElement()) {
            reader.readNext();
        } else if (stopAtBlocks && open.size() == 1 && isBlockInItem(reader.name())) {
            return false;  // a paragraph or a list inside a list item
        } else if (std::optional<InlineElement> inner =
                       parseInlineElement(reader, para, open.back().format)) {
            open.push_back(std::move(*inner));
        }
    }
    // The elements still open end with the document
    for (const InlineElement& element : std::views::reverse(open)) {
        endInlineElement(reader, para, element);
    }
    return true;
}

void KmlDocumentModel::endInlineElement(QXmlStreamReader& reader, Paragraph& para,
                                        const InlineElement& element)
{
    // The reader stays on the end of an element it is not in
    if (reader.isEndElement() &&
        (reader.name() == element.tag || reader.name() == u"paragraph")) {
        reader.readNext();
    }
    if (!element.anchored) {
        return;
    }
    if (para.text.size() == element.start) {
        Annotation annotation = *element.anchored;
        annotation.point = true;
        anchorAfterText(para, annotation);
    }
    m_anchoredIds.insert(element.anchored->id);
}

bool KmlDocumentModel::isBlockInItem(QStringView tag)
{
    return isBlockElement(tag) && textObjectOfElement(tag.toString()) == TextObject::None;
}

std::optional<KmlDocumentModel::InlineElement> KmlDocumentModel::parseInlineElement(
    QXmlStreamReader& reader, Paragraph& para, const QTextCharFormat& format)
{
    const QString tag = reader.name().toString();
    if (tag == QStringLiteral("footnote") || tag == QStringLiteral("endnote")) {
        return parseNote(reader, para, format, tag);
    }
    if (const std::optional<QTextCharFormat> inside = formatInside(reader, tag, format)) {
        reader.readNext();
        return InlineElement{.tag = tag, .format = *inside};
    }
    if (tag == QStringLiteral("anchor")) {
        return openAnchor(reader, para, format);
    }
    parseInlineObject(reader, para, format, tag);
    return std::nullopt;
}

std::optional<KmlDocumentModel::InlineElement> KmlDocumentModel::parseNote(
    QXmlStreamReader& reader, Paragraph& para, const QTextCharFormat& format, const QString& tag)
{
    if (tag == QStringLiteral("footnote") && isOldFootnote(reader.attributes())) {
        // The old footnote on a range of the text (with its number): the text stays, without
        // a mark
        reader.readNext();
        return InlineElement{.tag = tag, .format = format};
    }
    Footnote note = readNoteElement(reader);
    if (note.id.isEmpty() || m_noteIds.contains(note.id)) {
        note.id = newFootnoteId(m_noteIds);
    }
    m_noteIds.insert(note.id);
    QTextCharFormat noteFormat = format;
    setFootnote(noteFormat, note);
    appendObject(para, noteFormat);
    reader.readNext();
    return std::nullopt;
}

KmlDocumentModel::InlineElement KmlDocumentModel::openAnchor(QXmlStreamReader& reader,
                                                             const Paragraph& para,
                                                             const QTextCharFormat& format) const
{
    const QString tag = reader.name().toString();
    const QString ref = reader.attributes().value(QStringLiteral("ref")).toString();
    reader.readNext();
    const auto record = m_annotations.constFind(ref);
    if (record == m_annotations.cend()) {
        core::Logger::getInstance().warn(
            "KmlDocumentModel::loadKml: anchor of an unknown annotation '{}'", ref.toStdString());
        return InlineElement{.tag = tag, .format = format};
    }
    QTextCharFormat inside = format;
    setAnnotations(inside, withAnnotation(annotationsOf(format), *record));
    return InlineElement{
        .tag = tag, .format = inside, .anchored = *record, .start = para.text.size()};
}

void KmlDocumentModel::parseInlineObject(QXmlStreamReader& reader, Paragraph& para,
                                         const QTextCharFormat& format, const QString& tag)
{
    const QXmlStreamAttributes attrs = reader.attributes();
    if (tag == QStringLiteral("img")) {
        // An image of the line; one without a file is nothing
        if (const ImageProperties image = imagePropertiesOfKml(attrs); !image.source.isEmpty()) {
            appendImage(para, image, format);
        }
    } else if (tag == QStringLiteral("br")) {
        // A line break in the paragraph (Shift+Enter): a character of its text, in the
        // format of its place
        appendText(para, QString(QChar(QChar::LineSeparator)), format);
    } else if (const std::optional<QTextCharFormat> field = fieldFormatOf(tag, attrs, format)) {
        appendObject(para, *field);
    }
    // Skip the element, an unknown one too, with its end tag (where skipCurrentElement()
    // stops), so the text after it is still parsed
    reader.skipCurrentElement();
    reader.readNext();
}

std::optional<QTextCharFormat> KmlDocumentModel::fieldFormatOf(const QString& tag,
                                                               const QXmlStreamAttributes& attrs,
                                                               QTextCharFormat format)
{
    if (tag == QStringLiteral("caption-number")) {
        std::optional<CaptionNumberField> field = captionNumberOfKml(attrs);
        if (!field) {
            return std::nullopt;
        }
        if (field->id.isEmpty()) {
            field->id = newCaptionId(m_captionIds);
        }
        m_captionIds.insert(field->id);
        setCaptionNumber(format, *field);
    } else if (tag == QStringLiteral("cross-reference")) {
        const std::optional<CrossReference> reference = crossReferenceOfKml(attrs);
        if (!reference) {
            return std::nullopt;
        }
        setCrossReference(format, *reference);
    } else if (tag == QStringLiteral("field")) {
        const std::optional<TextField> field = textFieldOfKml(attrs);
        if (!field) {
            return std::nullopt;
        }
        setTextField(format, *field);
    } else {
        return std::nullopt;
    }
    return format;
}

}  // namespace kalahari::editor
