// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_document_model_annotations.cpp
/// @brief KML reader: the annotations of a chapter (its <annotations> section)

#include "kalahari/editor/kml_document_model.h"

#include "kalahari/core/logger.h"
#include "kalahari/editor/annotation.h"
#include "kalahari/editor/kml_format_registry.h"

#include <QDateTime>
#include <QSet>
#include <QString>
#include <QStringView>
#include <QTimeZone>
#include <QXmlStreamReader>

#include <optional>

namespace kalahari::editor {

namespace {

/// @brief A time written in ISO 8601 (invalid when it is not); without a time zone, in UTC
QDateTime timeFromKml(const QString& value)
{
    QDateTime time = QDateTime::fromString(value, Qt::ISODate);
    if (time.isValid() && time.timeSpec() == Qt::LocalTime) {
        return {time.date(), time.time(), QTimeZone::utc()};
    }
    return time;
}

/// @brief An <annotation> element as its attributes are read
struct AnnotationReading {
    Annotation annotation;
    QString kindName;  ///< The name of its kind, known when the element is read
};

/// @brief Read an attribute of an <annotation> element; one the program does not know is
///        kept as it is
void readAttribute(AnnotationReading& reading, const QXmlStreamAttribute& attribute)
{
    Annotation& annotation = reading.annotation;
    const QString name = attribute.name().toString();
    const QString value = attribute.value().toString();
    if (name == QStringLiteral("id")) {
        annotation.id = value;
    } else if (name == QStringLiteral("kind")) {
        reading.kindName = value;
    } else if (name == QStringLiteral("author")) {
        annotation.author = value;
    } else if (name == QStringLiteral("done")) {
        const QString flag = value.toLower();
        annotation.done = flag == QStringLiteral("true") || flag == QStringLiteral("1");
    } else if (name == QStringLiteral("created")) {
        annotation.created = timeFromKml(value);
        if (!annotation.created.isValid()) {
            annotation.otherAttributes.insert(name, value);  // kept as it is
        }
    } else {
        annotation.otherAttributes.insert(name, value);
    }
}

/// @brief Read an <annotation> element of the <annotations> section
/// @param reader XML reader positioned at the element's start; on return it is positioned
///               at its end element
/// @return The annotation; std::nullopt when it has no id or an unknown kind
std::optional<Annotation> readAnnotationElement(QXmlStreamReader& reader)
{
    AnnotationReading reading;
    for (const QXmlStreamAttribute& attribute : reader.attributes()) {
        readAttribute(reading, attribute);
    }
    Annotation& annotation = reading.annotation;
    annotation.text = reader.readElementText(QXmlStreamReader::SkipChildElements);

    const std::optional<AnnotationKind> kind = annotationKindFromName(reading.kindName);
    if (annotation.id.isEmpty() || !kind) {
        core::Logger::getInstance().warn("KmlDocumentModel: annotation '{}' of kind '{}' left "
                                         "out (no id or an unknown kind)",
                                         annotation.id.toStdString(),
                                         reading.kindName.toStdString());
        return std::nullopt;
    }
    annotation.kind = *kind;
    return annotation;
}

/// @brief The annotations of an <annotations> section, each id once
/// @param reader XML reader positioned at the section's start; on return it is positioned
///               at its end element
AnnotationList readAnnotationSection(QXmlStreamReader& reader)
{
    AnnotationList annotations;
    QSet<QString> ids;
    while (reader.readNextStartElement()) {
        if (reader.name() != QStringLiteral("annotation")) {
            reader.skipCurrentElement();
            continue;
        }
        const std::optional<Annotation> annotation = readAnnotationElement(reader);
        if (annotation && !ids.contains(annotation->id)) {
            ids.insert(annotation->id);
            annotations.append(*annotation);
        }
    }
    return annotations;
}

}  // namespace

AnnotationList KmlDocumentModel::readAnnotations(const QString& kml)
{
    if (kml.isEmpty()) {
        return {};
    }
    QXmlStreamReader reader(KmlFormatRegistry::withRootElement(kml));
    if (!reader.readNextStartElement()) {
        return {};  // no root element
    }

    // The section comes before the paragraphs (KmlSerializer writes it there): without one
    // before the first paragraph the chapter has no annotations
    while (reader.readNextStartElement()) {
        const QStringView tag = reader.name();
        if (isBlockElement(tag)) {
            break;
        }
        if (tag == QStringLiteral("annotations")) {
            return readAnnotationSection(reader);
        }
        reader.skipCurrentElement();
    }
    return {};
}

void KmlDocumentModel::parseAnnotations(QXmlStreamReader& reader)
{
    while (reader.readNextStartElement()) {
        if (reader.name() != QStringLiteral("annotation")) {
            reader.skipCurrentElement();
            continue;
        }

        const std::optional<Annotation> annotation = readAnnotationElement(reader);
        if (!annotation) {
            continue;
        }
        if (m_annotations.contains(annotation->id)) {
            core::Logger::getInstance().warn("KmlDocumentModel::loadKml: annotation '{}' left "
                                             "out (a repeated id)",
                                             annotation->id.toStdString());
            continue;
        }
        m_annotations.insert(annotation->id, *annotation);
    }
}

}  // namespace kalahari::editor
