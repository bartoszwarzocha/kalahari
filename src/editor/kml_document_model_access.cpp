// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_document_model_access.cpp
/// @brief KML reader: the paragraphs and tables of a chapter it read

#include "kalahari/editor/kml_document_model.h"

#include "kalahari/editor/annotation.h"
#include "kalahari/editor/format_run.h"
#include "kalahari/editor/paragraph_format.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/text_lists.h"
#include "kalahari/editor/text_tables.h"

#include <QString>

#include <cstddef>
#include <optional>
#include <vector>

namespace kalahari::editor {

bool KmlDocumentModel::isEmpty() const
{
    return m_paragraphs.empty();
}

// =============================================================================
// Paragraph Access
// =============================================================================

size_t KmlDocumentModel::paragraphCount() const
{
    return m_paragraphs.size();
}

QString KmlDocumentModel::paragraphText(size_t index) const
{
    if (index >= m_paragraphs.size()) {
        return {};
    }
    return m_paragraphs[index].text;
}

const std::vector<FormatRun>& KmlDocumentModel::paragraphFormats(size_t index) const
{
    if (index >= m_paragraphs.size()) {
        return s_emptyFormats;
    }
    return m_paragraphs[index].formats;
}

Qt::Alignment KmlDocumentModel::paragraphAlignment(size_t index) const
{
    if (index >= m_paragraphs.size()) {
        return {};
    }
    return m_paragraphs[index].alignment;
}

QString KmlDocumentModel::paragraphStyle(size_t index) const
{
    if (index >= m_paragraphs.size()) {
        return {};
    }
    return m_paragraphs[index].style;
}

TextObject KmlDocumentModel::paragraphObject(size_t index) const
{
    if (index >= m_paragraphs.size()) {
        return TextObject::None;
    }
    return m_paragraphs[index].object;
}

SceneBreakAttributes KmlDocumentModel::paragraphSceneAttributes(size_t index) const
{
    if (index >= m_paragraphs.size()) {
        return {};
    }
    return m_paragraphs[index].sceneAttributes;
}

ParagraphFormat KmlDocumentModel::paragraphOwnFormat(size_t index) const
{
    if (index >= m_paragraphs.size()) {
        return {};
    }
    return m_paragraphs[index].format;
}

bool KmlDocumentModel::paragraphCaptionAbove(size_t index) const
{
    return index < m_paragraphs.size() && m_paragraphs[index].captionAbove;
}

std::optional<ListItem> KmlDocumentModel::paragraphList(size_t index) const
{
    if (index >= m_paragraphs.size()) {
        return std::nullopt;
    }
    return m_paragraphs[index].list;
}

AnnotationList KmlDocumentModel::paragraphStartAnnotations(size_t index) const
{
    if (index >= m_paragraphs.size()) {
        return {};
    }
    return m_paragraphs[index].startAnnotations;
}

std::optional<TableCellPlace> KmlDocumentModel::paragraphCell(size_t index) const
{
    if (index >= m_paragraphs.size()) {
        return std::nullopt;
    }
    return m_paragraphs[index].cell;
}

// =============================================================================
// Tables
// =============================================================================

size_t KmlDocumentModel::tableCount() const
{
    return m_tables.size();
}

TableShape KmlDocumentModel::table(size_t index) const
{
    if (index >= m_tables.size()) {
        return {};
    }
    return m_tables[index];
}

}  // namespace kalahari::editor
