// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_document_model_paragraphs.cpp
/// @brief KML reader: a paragraph as it is read (its attributes, its text and objects, the
///        anchors of annotations)

#include "kalahari/editor/kml_document_model.h"

#include "kalahari/editor/annotation.h"
#include "kalahari/editor/format_run.h"
#include "kalahari/editor/paragraph_format.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/text_images.h"
#include "kalahari/editor/text_lists.h"

#include <QString>
#include <QTextCharFormat>
#include <QXmlStreamReader>

#include <cstddef>
#include <utility>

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

}  // namespace kalahari::editor
