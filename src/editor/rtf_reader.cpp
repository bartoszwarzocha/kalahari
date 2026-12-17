// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file rtf_reader.cpp
/// @brief Import of RTF: the texts of Scrivener, the files of Word, WordPad and TextEdit; the
///        walk through the groups, the destinations they start, and the end of the document
///
/// RTF is groups ({...}) of control words (\b, \par), control symbols (\~, \'e9) and text. A
/// group keeps the formatting of the group around it and gives it back at its end; a group
/// that starts with a destination (\footnote, \pict, {\*\...}) is a part of its own: a note,
/// a picture, or something the program leaves out. The reader walks the bytes once, with a
/// stack of the states of the open groups, and writes the paragraphs into the document, or
/// into the note or the annotation it is in (a stack of sinks).
///
/// RTF repeats the formatting of a paragraph's style in the paragraph and its text; at the
/// end the reader takes out what the style already has, and the font and the size of most
/// of the text when the file has no styles (Scrivener's and TextEdit's texts), so that the
/// text keeps only the formatting of its own (rtf_reader_styles.cpp).

#include "kalahari/editor/book_import.h"
#include "kalahari/editor/detail/rtf_reader_internal.h"

#include <QByteArray>
#include <QLatin1Char>
#include <QLatin1String>
#include <QSet>
#include <QString>

#include <map>
#include <utility>
#include <vector>

namespace kalahari::editor::rtf {

namespace {

constexpr int MAX_DEPTH = 512;        ///< Groups deeper than this are read as their parent

}  // namespace

/// The destinations the reader leaves out with their text (also those without \*)
bool isSkippedDestination(const QByteArray& word) {
    static const QSet<QByteArray> skipped{
        "colorschememapping", "datastore", "docvar", "ftnsep", "ftnsepc", "aftnsep",
        "aftnsepc", "ftncn", "aftncn", "generator", "latentstyles", "listtable",
        "listoverridetable", "listpicture", "mmathPr", "nonshppict", "objdata", "objclass",
        "operator", "pgdsctbl", "private", "revtbl", "rsidtbl", "themedata", "txe", "userprops",
        "xmlnstbl", "xe", "tc", "filetbl", "company", "comment", "doccomm", "keywords",
        "subject", "category", "manager", "hlinkbase", "buptim", "creatim", "printim", "revtim",
        "atnid", "atnref", "atndate", "atnicn", "atrfstart", "atrfend", "bkmkstart", "bkmkend",
        "pn", "pntxta", "pntxtb", "shpinst", "sp", "sn", "sv", "picprop", "blipuid",
        "expandedcolortbl", "nesttableprops",
    };
    return skipped.contains(word);
}

/// The headers and footers of the pages
bool isHeaderOrFooter(const QByteArray& word) {
    static const QSet<QByteArray> parts{
        "header", "headerl", "headerr", "headerf", "footer", "footerl", "footerr", "footerf",
    };
    return parts.contains(word);
}

/// Whether @p word starts a part of its own: a destination
bool isDestination(const QByteArray& word) {
    static const QSet<QByteArray> destinations{
        "fonttbl", "colortbl", "stylesheet", "info", "title", "author", "footnote",
        "annotation", "atnauthor", "pict", "shppict", "fldinst", "fldrslt", "listtext",
        "pntext", "NeXTGraphic", "object", "shp",
    };
    return destinations.contains(word) || isHeaderOrFooter(word) || word.startsWith("Scrv_") ||
           isSkippedDestination(word);
}

RtfReader::RtfReader(QByteArray data, RtfReadOptions options)
    : m_data(std::move(data)), m_options(std::move(options)) {
    m_states.emplace_back();
    m_sinks.emplace_back();
}

ImportDocument RtfReader::read() {
    while (m_pos < m_data.size() && !m_finished) {
        const char ch = m_data.at(m_pos++);
        switch (ch) {
            case '{':
                openGroup();
                break;
            case '}':
                closeGroup();
                break;
            case '\\':
                readControl();
                break;
            case '\r':
            case '\n':
                break;
            case '\t':
                m_ignorable = false;
                if (!skipUnicodeFallback()) {
                    addTab();
                }
                break;
            default:
                m_ignorable = false;
                addText(ch);
                break;
        }
    }
    finish();
    return std::move(m_document);
}

void RtfReader::openGroup() {
    m_ignorable = false;
    if (m_states.size() >= MAX_DEPTH) {
        ++m_tooDeep;
        return;
    }
    State next = state();
    next.end = GroupEnd::Nothing;
    next.linkedFootnote.clear();
    // The groups of the stylesheet are its styles
    if (next.destination == Destination::StyleSheet) {
        next.destination = Destination::Style;
        next.end = GroupEnd::Style;
        next.format = ImportCharFormat();
        next.paragraph = ParagraphState();
        m_style = StyleEntry();
    }
    m_states.push_back(std::move(next));
}

void RtfReader::closeGroup() {
    m_ignorable = false;
    m_unicodeLeft = 0;
    if (m_tooDeep > 0) {
        --m_tooDeep;
        return;
    }
    if (m_states.size() <= 1) {
        return;  // a '}' too many
    }
    const GroupEnd end = state().end;
    // The last paragraph of the document, of a note or of an annotation, without \par
    if ((m_states.size() == 2 || end == GroupEnd::Note || end == GroupEnd::Annotation) &&
        !sink().paragraph.runs.empty()) {
        endParagraph();
    }
    const State ended = std::move(m_states.back());
    m_states.pop_back();
    endGroup(ended);
    endInformation(ended.destination);
    m_finished = m_states.size() == 1;
}

void RtfReader::endGroup(const State& ended) {
    switch (ended.end) {
        case GroupEnd::Nothing:
            break;
        case GroupEnd::Note:
        case GroupEnd::Annotation:
            endNoteGroup();
            break;
        case GroupEnd::Picture:
            endPicture();
            break;
        case GroupEnd::Style:
            if (ended.destination == Destination::Style) {
                endStyle(ended);
            }
            m_style = StyleEntry();
            break;
        case GroupEnd::Field:
            endField(ended);
            break;
        case GroupEnd::FieldInstruction:
            m_fieldInstruction = std::exchange(m_text, QString()).trimmed();
            break;
        case GroupEnd::ListText:
            m_listText = std::exchange(m_text, QString()).simplified();
            m_hasListText = true;
            break;
        case GroupEnd::Attachment:
            endAttachment();
            break;
    }
}

void RtfReader::endInformation(Destination ended) {
    if (ended == state().destination) {
        return;  // a group in it
    }
    if (ended == Destination::Title) {
        m_document.title = std::exchange(m_info, QString()).trimmed();
    } else if (ended == Destination::Author) {
        m_document.author = std::exchange(m_info, QString()).trimmed();
    } else if (ended == Destination::AnnotationAuthor) {
        m_annotationAuthor = std::exchange(m_info, QString()).trimmed();
    }
}

void RtfReader::startDestination(const QByteArray& word, bool ignorable) {
    State& now = state();
    if (now.destination == Destination::Skip || startDocumentPart(word, now) ||
        startTextPart(word, now) || word == "shppict") {
        return;
    }
    if (isHeaderOrFooter(word)) {
        m_document.omissions[ImportOmission::HeaderFooter] = 1;
    } else if (word == "object") {
        ++m_document.omissions[ImportOmission::Object];
    } else if (word == "shp") {
        ++m_document.omissions[ImportOmission::Shape];
    } else if (!ignorable && !isSkippedDestination(word)) {
        return;  // \title or \author outside \info
    }
    now.destination = Destination::Skip;
}

bool RtfReader::startDocumentPart(const QByteArray& word, State& now) {
    const bool inInfo = now.destination == Destination::Info;
    if (word == "fonttbl") {
        now.destination = Destination::FontTable;
    } else if (word == "colortbl") {
        now.destination = Destination::ColorTable;
    } else if (word == "stylesheet") {
        now.destination = Destination::StyleSheet;
    } else if (word == "info") {
        now.destination = Destination::Info;
    } else if (inInfo && word == "title") {
        now.destination = Destination::Title;
        m_info.clear();
    } else if (inInfo && word == "author") {
        now.destination = Destination::Author;
        m_info.clear();
    } else if (word == "atnauthor") {
        now.destination = Destination::AnnotationAuthor;
        m_info.clear();
    } else {
        return false;
    }
    return true;
}

bool RtfReader::startTextPart(const QByteArray& word, State& now) {
    if (word == "footnote") {
        startSink(Sink::Target::Note, false);
    } else if (word == "annotation") {
        startSink(Sink::Target::Annotation, false);
    } else if (word == "pict") {
        now.destination = Destination::Picture;
        now.end = GroupEnd::Picture;
        m_picture = PictureEntry();
    } else if (word == "fldinst") {
        now.destination = Destination::FieldInstruction;
        now.end = GroupEnd::FieldInstruction;
        m_text.clear();
    } else if (word == "fldrslt") {
        startFieldResult(std::exchange(m_fieldInstruction, QString()));
    } else if (word == "listtext" || word == "pntext") {
        now.destination = Destination::ListText;
        now.end = GroupEnd::ListText;
        m_text.clear();
    } else if (word == "NeXTGraphic") {
        now.destination = Destination::Attachment;
        now.end = GroupEnd::Attachment;
        m_text.clear();
        m_attachmentWidth = 0;
    } else if (word.startsWith("Scrv_")) {
        startScrivenerPart(word);
    } else {
        return false;
    }
    return true;
}

void RtfReader::startScrivenerPart(const QByteArray& word) {
    if (word.endsWith("_end")) {
        endMarker(word.startsWith("Scrv_fn") ? Sink::Target::Note : Sink::Target::Annotation);
        state().destination = Destination::Skip;
    } else if (word == "Scrv_fn") {
        startSink(Sink::Target::Note, true);
    } else if (word == "Scrv_annot" || word == "Scrv_comm" || word == "Scrv_inl") {
        startSink(Sink::Target::Annotation, true);
    } else {
        state().destination = Destination::Skip;
    }
}

void RtfReader::finish() {
    while (m_tooDeep > 0 || m_states.size() > 1) {
        closeGroup();  // the groups that the file did not close
    }
    if (!sink().paragraph.runs.empty()) {
        endParagraph();
    }
    while (m_sinks.size() > 1) {
        restoreMarker();
    }
    flushTable();
    while (!m_document.blocks.empty() &&
           m_document.blocks.back().kind == ImportBlock::Kind::PageBreak) {
        m_document.blocks.pop_back();
    }
    for (ImportStyle& style : m_styles) {
        style.paragraphs = m_used.value(style.key);
        m_document.styles.push_back(std::move(style));
    }
    m_styles.clear();
    cleanUpFormatting();
}

}  // namespace kalahari::editor::rtf

namespace kalahari::editor {

ImportDocument readRtf(const QByteArray& rtf, const RtfReadOptions& options) {
    rtf::RtfReader reader(rtf, options);
    return reader.read();
}

}  // namespace kalahari::editor
