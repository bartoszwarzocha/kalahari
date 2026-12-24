// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file markdown_reader.cpp
/// @brief Import of Markdown: Qt's reading of GitHub Flavored Markdown, with what it does not
///        read itself (footnotes, a YAML header, hard line breaks, underline) marked before it

#include <kalahari/editor/book_import.h>

#include "kalahari/editor/detail/markdown_marks.h"
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextList>
#include <QTextTable>
#include <QUrl>

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

using markdown::MARK_LINE_BREAK;
using markdown::MARK_NOTE_END;
using markdown::MARK_NOTE_START;
using markdown::MARK_SCENE_BREAK;
using markdown::MARK_UNDERLINE_END;
using markdown::MARK_UNDERLINE_START;
using markdown::marked;
using markdown::MarkedMarkdown;

/// The paragraph style of a block of Qt's document: a heading's, code, a quote or Normal
QString paragraphStyleOf(const QTextBlockFormat& format) {
    if (const int level = format.headingLevel(); level > 0) {
        return headingStyleId(level);
    }
    if (format.hasProperty(QTextFormat::BlockCodeFence) || format.nonBreakableLines() ||
        format.hasProperty(QTextFormat::BlockCodeLanguage)) {
        return QStringLiteral("code");
    }
    if (format.intProperty(QTextFormat::BlockQuoteLevel) > 0) {
        return QStringLiteral("quote");
    }
    return QStringLiteral("normal");
}

/// The alignment of a block of Qt's document of its own: center or right; empty: none
QString alignmentOf(const QTextBlockFormat& format) {
    if (!format.hasProperty(QTextFormat::BlockAlignment)) {
        return {};
    }
    const Qt::Alignment align = format.alignment();
    if (align.testFlag(Qt::AlignHCenter)) {
        return QStringLiteral("center");
    }
    return align.testFlag(Qt::AlignRight) ? QStringLiteral("right") : QString();
}

/// Whether a paragraph read is the marks of a scene break: the export's no-break space and a
/// line of asterisks
bool isSceneBreak(const ImportBlock& paragraph) {
    if (paragraph.list >= 0 || paragraph.style != QLatin1String("normal")) {
        return false;
    }
    const QString text = importPlainText(paragraph);
    return text == QString(QChar(MARK_SCENE_BREAK)) ||
           (!text.isEmpty() && text.trimmed().isEmpty() && text.contains(QChar(QChar::Nbsp)));
}

/// A run of a kind without text: a line break, a tab
ImportRun runOf(ImportRun::Kind kind) {
    ImportRun run;
    run.kind = kind;
    return run;
}

/// The numbers or the bullet of a level of a list, by the style of Qt's list
void setNumberFormat(ListLevel& level, QTextListFormat::Style style) {
    switch (style) {
        case QTextListFormat::ListDisc:
            level.format = ListNumberFormat::Bullet;
            level.bullet = QString(QChar(BULLET_DISC));
            break;
        case QTextListFormat::ListCircle:
            level.format = ListNumberFormat::Bullet;
            level.bullet = QString(QChar(BULLET_CIRCLE));
            break;
        case QTextListFormat::ListSquare:
            level.format = ListNumberFormat::Bullet;
            level.bullet = QString(QChar(BULLET_SQUARE));
            break;
        case QTextListFormat::ListLowerAlpha:
            level.format = ListNumberFormat::LowerAlpha;
            break;
        case QTextListFormat::ListUpperAlpha:
            level.format = ListNumberFormat::UpperAlpha;
            break;
        case QTextListFormat::ListLowerRoman:
            level.format = ListNumberFormat::LowerRoman;
            break;
        case QTextListFormat::ListUpperRoman:
            level.format = ListNumberFormat::UpperRoman;
            break;
        default:
            level.format = ListNumberFormat::Decimal;
            break;
    }
}

/// The lists of a document Qt made of Markdown, as the lists of the document read: Qt's lists one
/// after another are one list of the document, each of a level of it
class MarkdownLists {
public:
    explicit MarkdownLists(ImportDocument& document) : m_document(&document) {}

    /// @brief @p paragraph an item of @p list, of the format @p format of its block
    void addItem(QTextList& list, const QTextBlockFormat& format, ImportBlock& paragraph) {
        const QTextListFormat listFormat = list.format();
        const int level = std::clamp(listFormat.indent() - 1, 0, LIST_LEVELS - 1);
        // The lists of Qt one after another are one list of the document, each of a level of
        // it; another list of a level that has one starts a new list
        const auto owner = m_levelOwners.find(level);
        if (m_lastList == nullptr || (owner != m_levelOwners.end() && owner->second != &list)) {
            m_document->lists.push_back(ListDefinition::numbered());
            m_currentList = static_cast<int>(m_document->lists.size()) - 1;
            m_levelLists.clear();
            m_levelOwners.clear();
        }
        m_levelOwners.erase(m_levelOwners.upper_bound(level), m_levelOwners.end());
        m_levelOwners[level] = &list;
        if (!m_levelLists.contains(&list)) {
            m_levelLists.insert(&list);
            ListLevel& levelFormat = m_document->lists[static_cast<size_t>(m_currentList)].levels[static_cast<size_t>(level)];
            setNumberFormat(levelFormat, listFormat.style());
            if (levelFormat.format != ListNumberFormat::Bullet) {
                levelFormat.bullet.clear();
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
                levelFormat.start = std::max(0, listFormat.start());
#endif
            }
        }
        m_lastList = &list;
        paragraph.list = m_currentList;
        paragraph.listLevel = level;
        // A task: its box before its text
        if (format.marker() == QTextBlockFormat::MarkerType::Checked ||
            format.marker() == QTextBlockFormat::MarkerType::Unchecked) {
            ImportRun box;
            box.text = format.marker() == QTextBlockFormat::MarkerType::Checked ? QStringLiteral("☑ ")
                                                                                : QStringLiteral("☐ ");
            paragraph.runs.insert(paragraph.runs.begin(), box);
        }
    }

    /// @brief A block that is not an item: the next item starts a new list
    void interrupt() { m_lastList = nullptr; }

private:
    ImportDocument* m_document;  ///< Not null: the document outlives its lists
    const QTextList* m_lastList = nullptr;
    int m_currentList = -1;
    QSet<const QTextList*> m_levelLists;
    std::map<int, const QTextList*> m_levelOwners;  ///< The list of Qt of each level
};

/// The runs of the paragraphs of a document Qt made of Markdown: their text and formats, what
/// the marks in it say (underline, line breaks, tabs, notes) and their images
class MarkdownRuns {
public:
    MarkdownRuns(ImportDocument& document, QString folder)
        : m_document(&document), m_folder(std::move(folder)) {}

    /// The note @p note is that of the next reference of the text
    void addNoteOfReference(int note) { m_noteOfReference.push_back(note); }

    /// @brief The runs of @p block in @p paragraph; @p header: of a header row of a table
    void readRuns(const QTextBlock& block, ImportBlock& paragraph, bool inNote, bool header) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid()) {
                continue;
            }
            const QTextCharFormat format = fragment.charFormat();
            const QString link = format.isAnchor() ? format.anchorHref() : QString();
            if (!format.isImageFormat()) {
                readText(fragment.text(), paragraph, lookOf(format, paragraph, header), link,
                         inNote);
            } else if (!inNote) {
                addImage(format.toImageFormat(), paragraph, link);
            }
        }
    }

private:
    /// The formatting of a fragment's text
    static ImportCharFormat lookOf(const QTextCharFormat& format, const ImportBlock& paragraph,
                                   bool header) {
        ImportCharFormat look;
        look.bold = format.fontWeight() >= QFont::Bold && !header && paragraph.headingLevel == 0;
        // Qt reads _text_ as underline: emphasis, as Markdown has it (the marks are underline)
        look.italic = format.fontItalic() || format.fontUnderline();
        look.strike = format.fontStrikeOut();
        look.superscript = format.verticalAlignment() == QTextCharFormat::AlignSuperScript;
        look.subscript = format.verticalAlignment() == QTextCharFormat::AlignSubScript;
        return look;
    }

    /// The runs of a fragment's text: its characters, and what its marks and controls say
    void readText(const QString& text, ImportBlock& paragraph, const ImportCharFormat& look,
                  const QString& link, bool inNote) {
        QString characters;
        const auto flush = [&]() {
            if (!characters.isEmpty()) {
                ImportRun run;
                run.text = characters;
                run.format = look;
                run.format.underline = m_underline;
                run.link = link;
                paragraph.runs.push_back(std::move(run));
                characters.clear();
            }
        };
        for (qsizetype i = 0; i < text.size(); ++i) {
            const QChar ch = text.at(i);
            if (!isRunMark(ch)) {
                if (ch.category() != QChar::Other_Control) {
                    characters += ch;
                }
                continue;
            }
            flush();
            i = readMark(text, i, paragraph, look, inNote);
        }
        flush();
    }

    /// Whether a character of a fragment's text says something of its runs
    static bool isRunMark(QChar ch) {
        switch (ch.unicode()) {
            case MARK_UNDERLINE_START:
            case MARK_UNDERLINE_END:
            case MARK_LINE_BREAK:
            case QChar::LineSeparator:
            case MARK_NOTE_START:
            case u'\t':
                return true;
            default:
                return false;
        }
    }

    /// What the mark at @p i of a fragment's text says (isRunMark())
    /// @return The last character it takes
    qsizetype readMark(const QString& text, qsizetype i, ImportBlock& paragraph,
                       const ImportCharFormat& look, bool inNote) {
        switch (text.at(i).unicode()) {
            case MARK_UNDERLINE_START:
            case MARK_UNDERLINE_END:
                m_underline = text.at(i).unicode() == MARK_UNDERLINE_START;
                return i;
            case MARK_NOTE_START:
                return readNoteMark(text, i, paragraph, look, inNote);
            case u'\t':
                paragraph.runs.push_back(runOf(ImportRun::Kind::Tab));
                return i;
            default:
                // A line break; the space Qt makes of the line's end after the mark
                paragraph.runs.push_back(runOf(ImportRun::Kind::LineBreak));
                return i + 1 < text.size() && text.at(i + 1) == QLatin1Char(' ') ? i + 1 : i;
        }
    }

    /// The reference of a note at @p i of @p text, up to its end mark: a run of the note with
    /// format @p look, except in a note's own text (@p inNote)
    /// @return The position of its end mark; @p i without one
    qsizetype readNoteMark(const QString& text, qsizetype i, ImportBlock& paragraph,
                           const ImportCharFormat& look, bool inNote) {
        const qsizetype end = text.indexOf(QChar(MARK_NOTE_END), i);
        const int reference = end > i ? text.mid(i + 1, end - i - 1).toInt() : -1;
        if (reference >= 0 && static_cast<size_t>(reference) < m_noteOfReference.size() &&
            !inNote) {
            ImportRun run = runOf(ImportRun::Kind::Note);
            run.index = m_noteOfReference[static_cast<size_t>(reference)];
            run.format = look;
            paragraph.runs.push_back(run);
        }
        return std::max(end, i);
    }

    void addImage(const QTextImageFormat& format, ImportBlock& paragraph, const QString& link) {
        ImportImage image;
        const QString address = QUrl::fromPercentEncoding(format.name().toUtf8());
        image.address = address;
        image.look.alt = format.stringProperty(QTextFormat::ImageAltText).trimmed();
        const QUrl url(format.name());
        if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https")) {
            image.web = true;
            image.fileName = QFileInfo(url.path()).fileName();
        } else {
            const QString path = url.isLocalFile() ? url.toLocalFile() : address;
            const QString file = QFileInfo(path).isAbsolute() || m_folder.isEmpty() ? path : QDir(m_folder).filePath(path);
            image.fileName = QFileInfo(file).fileName();
            QFile reader(file);
            if (!m_folder.isEmpty() && isImageFileName(image.fileName) && reader.open(QIODevice::ReadOnly)) {
                image.data = reader.readAll();
            }
            image.missing = image.data.isEmpty();
        }
        const int index = static_cast<int>(m_document->images.size());
        m_document->images.push_back(std::move(image));
        ImportRun run;
        run.kind = ImportRun::Kind::Image;
        run.index = index;
        run.link = link;
        paragraph.runs.push_back(run);
    }

    ImportDocument* m_document;          ///< Not null: the document outlives its runs
    QString m_folder;                    ///< The folder of the images; empty: none read
    bool m_underline = false;            ///< The text is between the marks of underline
    std::vector<int> m_noteOfReference;  ///< The note of each reference of the text
};

/// The reader of a document Qt made of Markdown
class MarkdownWalker {
public:
    MarkdownWalker(ImportDocument& document, const QString& folder)
        : m_lists(document), m_runs(document, folder) {}

    /// The blocks of a document, also those of the frames inside it; @p notes: the marks of the
    /// notes are those of the document's
    void walk(const QTextDocument& text, std::vector<ImportBlock>& blocks, bool inNote) {
        // The frames being read, the innermost last, each at its next part
        std::vector<QTextFrame::iterator> reading{text.rootFrame()->begin()};
        while (!reading.empty()) {
            if (reading.back().atEnd()) {
                reading.pop_back();
                continue;
            }
            const QTextFrame::iterator part = reading.back()++;
            if (QTextFrame* child = part.currentFrame()) {
                if (auto* table = qobject_cast<QTextTable*>(child)) {
                    blocks.push_back(tableOf(*table, inNote));
                    m_lists.interrupt();
                } else {
                    reading.push_back(child->begin());
                }
            } else if (const QTextBlock block = part.currentBlock();
                       block.isValid() && (block.length() > 1 || block.textList() != nullptr ||
                                           block.blockFormat().hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth))) {
                addBlock(block, blocks, inNote, false);  // an empty paragraph is Qt's, after a table
            }
        }
    }

    /// The note @p note is that of the next reference of the text
    void addNoteOfReference(int note) { m_runs.addNoteOfReference(note); }

    /// The paragraphs of each style
    [[nodiscard]] const QHash<QString, int>& used() const { return m_used; }

private:
    ImportBlock tableOf(QTextTable& table, bool inNote) {
        ImportBlock block;
        block.kind = ImportBlock::Kind::Table;
        auto result = std::make_shared<ImportTable>();
        for (int r = 0; r < table.rows(); ++r) {
            ImportRow row;
            row.header = r == 0;  // a table of GitHub always has its header row
            for (int c = 0; c < table.columns(); ++c) {
                const QTextTableCell cell = table.cellAt(r, c);
                if (cell.row() != r || cell.column() != c) {
                    continue;
                }
                ImportCell importCell;
                importCell.columnSpan = cell.columnSpan();
                importCell.rowSpan = cell.rowSpan();
                for (QTextFrame::iterator it = cell.begin(); !it.atEnd(); ++it) {
                    if (it.currentBlock().isValid()) {
                        addBlock(it.currentBlock(), importCell.blocks, inNote, r == 0);
                    }
                }
                row.cells.push_back(std::move(importCell));
            }
            result->rows.push_back(std::move(row));
        }
        block.table = std::move(result);
        return block;
    }

    void addBlock(const QTextBlock& block, std::vector<ImportBlock>& blocks, bool inNote, bool header) {
        const QTextBlockFormat format = block.blockFormat();
        if (format.hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth)) {
            ImportBlock line;
            line.kind = ImportBlock::Kind::HorizontalLine;
            blocks.push_back(line);
            m_lists.interrupt();
            return;
        }
        ImportBlock paragraph;
        paragraph.style = paragraphStyleOf(format);
        paragraph.headingLevel = std::max(0, format.headingLevel());
        paragraph.align = alignmentOf(format);
        m_runs.readRuns(block, paragraph, inNote, header);

        if (QTextList* list = block.textList(); list != nullptr && !inNote) {
            m_lists.addItem(*list, format, paragraph);
        } else {
            m_lists.interrupt();
        }

        if (isSceneBreak(paragraph)) {
            ImportBlock scene;
            scene.kind = ImportBlock::Kind::SceneBreak;
            blocks.push_back(scene);
            return;
        }
        if (!inNote) {
            ++m_used[paragraph.style];
        }
        blocks.push_back(std::move(paragraph));
    }

    MarkdownLists m_lists;
    MarkdownRuns m_runs;
    QHash<QString, int> m_used;  ///< The paragraphs of each style
};

}  // namespace

ImportDocument readMarkdown(const QString& text, const QString& folder) {
    ImportDocument document;
    const MarkedMarkdown markdown = marked(text);
    document.title = markdown.title;
    document.author = markdown.author;
    document.language = markdown.language;
    if (markdown.html) {
        ++document.omissions[ImportOmission::Html];
    }

    MarkdownWalker walker(document, folder);
    // The notes first: their texts, each in a paragraph or more
    for (const QString& note : markdown.notes) {
        QTextDocument noteText;
        noteText.setMarkdown(marked(note).text, QTextDocument::MarkdownDialectGitHub);
        ImportNote importNote;
        walker.walk(noteText, importNote.paragraphs, true);
        walker.addNoteOfReference(static_cast<int>(document.notes.size()));
        document.notes.push_back(std::move(importNote));
    }

    QTextDocument textDocument;
    textDocument.setMarkdown(markdown.text, QTextDocument::MarkdownDialectGitHub);
    walker.walk(textDocument, document.blocks, false);

    document.styles = markdownStyles(walker.used());
    return document;
}

std::vector<ImportStyle> markdownStyles(const QHash<QString, int>& paragraphs) {
    std::vector<ImportStyle> styles;
    const QString normal = QStringLiteral("normal");
    for (const QString& key : {normal, headingStyleId(1), headingStyleId(2), headingStyleId(3),
                               QStringLiteral("quote"), QStringLiteral("code")}) {
        if (const int count = paragraphs.value(key); count > 0) {
            ImportStyle style;
            style.key = key;
            style.name = key;
            style.headingLevel = headingLevelOf(key);
            style.paragraphs = count;
            styles.push_back(std::move(style));
        }
    }
    return styles;
}

}  // namespace kalahari::editor
