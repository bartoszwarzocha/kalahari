// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader.cpp
/// @brief Import of a Word document (DOCX): its paragraphs, styles, lists, tables, images,
///        notes, comments, fields and tracked changes

#include <kalahari/editor/book_import.h>
#include <kalahari/editor/detail/docx_reader_internal.h>
#include <kalahari/editor/text_images.h>

#include <QFileInfo>
#include <QLatin1String>
#include <QString>

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

// =============================================================================
// The reader
// =============================================================================

/// The reader of the content of a document: its blocks, the paragraphs of its cells, notes
/// and text boxes
class DocxReader {
public:
    DocxReader(const Package& package, ImportDocument& document)
        : m_package(package), m_document(document), m_runs(document) {}
    DocxReader(const DocxReader&) = delete;
    DocxReader& operator=(const DocxReader&) = delete;
    DocxReader(DocxReader&&) = delete;
    DocxReader& operator=(DocxReader&&) = delete;
    ~DocxReader() = default;

    bool read(ImportProblem* problem) {
        const Relationships packageRels = relationshipsOf(m_package, QString());
        const QString mainPart =
            partOfType(packageRels, "/officeDocument"_L1, QStringLiteral("word/document.xml"));
        const std::optional<Node> body = m_package.readXml(mainPart);
        if (!body || !body->is("document"_L1)) {
            if (problem != nullptr) {
                problem->kind = m_package.read(mainPart) ? ImportProblem::Kind::Damaged
                                                         : ImportProblem::Kind::NotDocx;
                problem->detail = QStringLiteral("%1 cannot be read").arg(mainPart);
            }
            return false;
        }
        m_rels = relationshipsOf(m_package, mainPart);
        readProperties(m_package, packageRels, m_document);
        m_styles.read(m_package, m_rels, m_document);
        m_lists.read(m_package, m_rels);
        m_footnotes.read(m_package, targetOfType(m_rels, "/footnotes"_L1));
        m_endnotes.read(m_package, targetOfType(m_rels, "/endnotes"_L1));
        m_runs.setComments(readComments(m_package, m_rels, m_document.annotations));

        if (const Node* content = body->child("body"_L1)) {
            readContent(*content, m_document.blocks);
        }
        m_styles.finish(m_document);
        return true;
    }

private:

    // -------------------------------------------------------------------------
    // The content
    //
    // The reading goes down Word's XML, which nests content in content: a table in a cell,
    // a text box in a shape in a run, a note; a link and a change are kept and restored on
    // the way back. The functions of this descent call each other: an explicit stack would
    // be a call stack made by hand and harder to read, so each of them is marked for
    // misc-no-recursion (docs/QUALITY_GATE.md).
    // -------------------------------------------------------------------------

    /// The blocks of the body, of a cell, of a note or of a text box
    // NOLINTNEXTLINE(misc-no-recursion)
    void readContent(const Node& node, std::vector<ImportBlock>& blocks) {
        for (const Node& child : node.children) {
            if (child.is("p"_L1)) {
                readParagraph(child, blocks);
            } else if (child.is("tbl"_L1)) {
                readTable(child, blocks);
            } else if (child.is("sdt"_L1)) {
                readStructuredBlock(child, blocks);
            } else if (child.is("customXml"_L1) || child.is("ins"_L1) ||
                       child.is("moveTo"_L1)) {
                readContent(child, blocks);
            } else if (child.is("sectPr"_L1)) {
                noteHeadersAndFooters(child);
            } else if (child.is("AlternateContent"_L1)) {
                if (const Node* choice = child.child("Choice"_L1)) {
                    readContent(*choice, blocks);
                }
            }
        }
    }

    /// A content control: Word's table of contents is left out, any other is its content
    // NOLINTNEXTLINE(misc-no-recursion)
    void readStructuredBlock(const Node& node, std::vector<ImportBlock>& blocks) {
        if (const Node* properties = node.child("sdtPr"_L1)) {
            if (const Node* gallery = properties->find("docPartGallery"_L1)) {
                if (gallery->attr("val"_L1).contains(QLatin1String("Table of Contents"), Qt::CaseInsensitive)) {
                    ++m_document.omissions[ImportOmission::TableOfContents];
                    return;
                }
            }
        }
        if (const Node* content = node.child("sdtContent"_L1)) {
            readContent(*content, blocks);
        }
    }
    void noteHeadersAndFooters(const Node& section) {
        if (m_headersNoted) {
            return;
        }
        if (section.child("headerReference"_L1) != nullptr ||
            section.child("footerReference"_L1) != nullptr) {
            ++m_document.omissions[ImportOmission::HeaderFooter];
            m_headersNoted = true;
        }
    }

    // -------------------------------------------------------------------------
    // Paragraphs
    // -------------------------------------------------------------------------

    // NOLINTNEXTLINE(misc-no-recursion)
    void readParagraph(const Node& node, std::vector<ImportBlock>& blocks, bool inNote = false) {
        const ParagraphProperties properties =
            paragraphPropertiesOf(node.child("pPr"_L1), m_styles.defaultStyle());
        m_document.trackedChanges += properties.trackedChanges;
        if (properties.section != nullptr) {
            noteHeadersAndFooters(*properties.section);
        }
        // Word's table of contents: its heading goes with it
        if (m_styles.isContentsHeading(properties.model.style)) {
            skipFieldsOf(node);
            return;
        }
        ParagraphState state;
        state.blocks = &blocks;
        state.model = properties.model;
        state.inNote = inNote;
        const auto [numId, numLevel] =
            properties.numbering.value_or(m_styles.listOf(state.model.style));
        m_lists.setList(state.model, numId, numLevel, m_document.lists);

        if (properties.pageBreakBefore && !inNote) {
            addPageBreak(blocks);
        }
        const size_t first = blocks.size();
        startBlock(state);
        const bool skipping = m_runs.startParagraph();
        readInline(node, state);
        // A paragraph of a field's result left out (the table of contents) goes with it
        if ((skipping || m_runs.textLeftOut()) && !hasAnyContent(blocks, first)) {
            blocks.resize(first);
            return;
        }
        if (finishParagraph(blocks, first, properties, state.horizontalRule) && !inNote) {
            m_styles.countParagraphs(blocks, first);
        }
        for (ImportBlock& box : state.textBoxes) {
            blocks.push_back(std::move(box));
        }
        if (properties.sectionBreak && !inNote) {
            addPageBreak(blocks);
        }
    }

    /// The fields of a paragraph left out with it, kept in step
    // NOLINTNEXTLINE(misc-no-recursion)
    void skipFieldsOf(const Node& node) {
        ParagraphState state;
        std::vector<ImportBlock> scratch;
        state.blocks = &scratch;
        startBlock(state);
        readInline(node, state);
    }

    // -------------------------------------------------------------------------
    // Runs
    // -------------------------------------------------------------------------

    /// The inline content of a paragraph, a link, a field, a change...
    // NOLINTNEXTLINE(misc-no-recursion)
    void readInline(const Node& node, ParagraphState& state) {
        for (const Node& child : node.children) {
            if (child.is("r"_L1)) {
                readRun(child, state);
            } else if (const Node* content = inlineContentOf(child)) {
                readInline(*content, state);
            } else if (child.is("hyperlink"_L1)) {
                const QString saved = state.link;
                state.link = linkTarget(m_rels, child.relationship("id"_L1), saved);
                readInline(child, state);
                state.link = saved;
            } else if (const std::optional<ImportRevision> revision = revisionOf(child)) {
                ++m_document.trackedChanges;
                const ImportRevision saved = state.revision;
                state.revision = *revision;
                readInline(child, state);
                state.revision = saved;
            } else if (child.is("fldSimple"_L1)) {
                if (m_runs.openSimpleField(child.attr("instr"_L1), state)) {
                    readInline(child, state);
                    m_runs.closeField();
                }
            } else {
                m_runs.addMark(child, state);
            }
        }
    }

    // NOLINTNEXTLINE(misc-no-recursion)
    void readRun(const Node& node, ParagraphState& state) {
        const RunLook look = m_styles.runLookOf(node.child("rPr"_L1));
        m_document.trackedChanges += look.trackedChanges;
        for (const Node* child : runContentOf(node)) {
            if (m_runs.addFieldPart(*child, state, look.format) || look.hidden) {
                continue;
            }
            if (child->is("drawing"_L1)) {
                readDrawing(*child, state, look.format);
            } else if (child->is("pict"_L1) || child->is("object"_L1)) {
                readPicture(*child, state, look.format);
            } else if (const Node* base = rubyBaseOf(*child)) {
                readInline(*base, state);
            } else if (isNoteReference(*child) && !state.inNote) {
                const int note = noteOf(child->is("endnoteReference"_L1), child->attr("id"_L1));
                m_runs.addNote(state, look.format, note);
            } else {
                m_runs.addContent(*child, state, look.format);
            }
        }
    }

    // -------------------------------------------------------------------------
    // Notes
    // -------------------------------------------------------------------------

    // NOLINTNEXTLINE(misc-no-recursion)
    int noteOf(bool endnote, const QString& id) {
        const Node* node = (endnote ? m_endnotes : m_footnotes).noteOf(id);
        if (node == nullptr) {
            return -1;
        }
        ImportNote note;
        note.endnote = endnote;
        // The images of a note are not read: the relationships are those of its part
        std::vector<OpenField> fields = m_runs.setFieldsAside();
        for (const Node& child : node->children) {
            if (child.is("p"_L1)) {
                readParagraph(child, note.paragraphs, true);
            }
        }
        m_runs.restoreFields(std::move(fields));
        const int index = static_cast<int>(m_document.notes.size());
        m_document.notes.push_back(std::move(note));
        return index;
    }

    // -------------------------------------------------------------------------
    // Images and drawings
    // -------------------------------------------------------------------------

    // NOLINTNEXTLINE(misc-no-recursion)
    void readDrawing(const Node& node, ParagraphState& state, const ImportCharFormat& format) {
        if (m_runs.skippingResult() || m_runs.inInstruction()) {
            return;
        }
        for (const Node& frame : node.children) {
            if (!frame.is("inline"_L1) && !frame.is("anchor"_L1)) {
                continue;
            }
            const Node* data = frame.find("graphicData"_L1);
            switch (drawingKindOf(data)) {
                case DrawingKind::Picture:  // with its data
                    if (!state.inNote) {
                        addImage(state, format, pictureIdOf(*data), pictureLookOf(frame, *data));
                    }
                    break;
                case DrawingKind::Chart:
                    ++m_document.omissions[ImportOmission::Chart];  // SmartArt with the charts
                    break;
                case DrawingKind::Shape:
                    readShape(frame, state);
                    break;
            }
        }
    }

    /// A VML picture: its image, or a shape with its text boxes
    // NOLINTNEXTLINE(misc-no-recursion)
    void readPicture(const Node& node, ParagraphState& state, const ImportCharFormat& format) {
        if (m_runs.skippingResult() || m_runs.inInstruction() || state.inNote) {
            return;
        }
        if (const Node* image = node.find("imagedata"_L1)) {
            addImage(state, format, vmlImageIdOf(*image), vmlLookOf(node));
        } else if (isHorizontalRule(node)) {
            state.horizontalRule = true;
        } else {
            readShape(node, state);
        }
    }

    /// A shape: its text boxes' paragraphs after the paragraph
    // NOLINTNEXTLINE(misc-no-recursion)
    void readShape(const Node& node, ParagraphState& state) {
        const std::vector<const Node*> boxes = textBoxesOf(node);
        if (boxes.empty()) {
            ++m_document.omissions[ImportOmission::Shape];
            return;
        }
        for (const Node* box : boxes) {
            ++m_document.omissions[ImportOmission::TextBox];
            std::vector<OpenField> fields = m_runs.setFieldsAside();
            readContent(*box, state.textBoxes);
            m_runs.restoreFields(std::move(fields));
        }
    }

    void addImage(ParagraphState& state, const ImportCharFormat& format, const QString& id, const ImageProperties& look) {
        if (const int index = readImage(m_package, m_rels, id, look, m_document); index >= 0) {
            m_runs.addObject(state, ImportRun::Kind::Image, format, index);
        }
    }

    // -------------------------------------------------------------------------
    // Tables
    // -------------------------------------------------------------------------

    // NOLINTNEXTLINE(misc-no-recursion)
    void readTable(const Node& node, std::vector<ImportBlock>& blocks) {
        TableBuilder table(node);
        for (const Node* rowNode : tableRowsOf(node)) {
            table.startRow(*rowNode);
            for (const Node* cellNode : rowCellsOf(*rowNode)) {
                if (ImportCell* cell = table.addCell(*cellNode)) {
                    readContent(*cellNode, cell->blocks);
                }
            }
        }
        blocks.push_back(table.block());
    }

    const Package& m_package;
    ImportDocument& m_document;
    Relationships m_rels;
    Styles m_styles;
    Lists m_lists;
    NotesPart m_footnotes;
    NotesPart m_endnotes;
    RunWriter m_runs;
    bool m_headersNoted = false;
};

}  // namespace

}  // namespace docx

bool readDocx(const QString& path, ImportDocument* document, ImportProblem* problem) {
    if (problem != nullptr) {
        *problem = ImportProblem();
    }
    docx::Package package;
    if (!package.open(path)) {
        if (problem != nullptr) {
            problem->kind = QFileInfo::exists(path) ? ImportProblem::Kind::NotDocx : ImportProblem::Kind::CannotOpen;
            problem->detail = QStringLiteral("%1 cannot be opened as a ZIP package").arg(path);
        }
        return false;
    }
    ImportDocument result;
    docx::DocxReader reader(package, result);
    if (!reader.read(problem)) {
        return false;
    }
    if (document != nullptr) {
        *document = std::move(result);
    }
    return true;
}

}  // namespace kalahari::editor
