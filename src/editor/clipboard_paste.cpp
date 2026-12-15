// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file clipboard_paste.cpp
/// @brief The clipboard's content for a paste: where it comes from, and its KML, HTML or text

#include <kalahari/editor/clipboard_handler.h>

#include "kalahari/editor/detail/clipboard_internal.h"
#include <kalahari/editor/text_images.h>

#include <QClipboard>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLatin1Char>
#include <QLatin1String>
#include <QMimeData>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QTextCursor>
#include <QTextDocumentFragment>
#include <QUrl>
#include <QXmlStreamWriter>

#include <vector>

namespace kalahari::editor {

using clipboard::PastedKml;
using clipboard::PastedNote;
using clipboard::ResourcelessDocument;

namespace {

/// @brief U+FFFE, which XML cannot hold: a byte order mark read the wrong way round
constexpr char16_t REVERSED_BYTE_ORDER_MARK = 0xFFFE;

/// @brief U+FFFF, which XML cannot hold: no character at all
constexpr char16_t NO_CHARACTER = 0xFFFF;

/// @brief A character the matching of a plain text with its HTML passes over: white space,
///        the marks of images and tables, and the invisible ones (a soft hyphen)
bool skippedInMatching(QChar ch)
{
    const char16_t code = ch.unicode();
    return ch.isSpace() || code == QChar::ObjectReplacementCharacter ||
           code == clipboard::FRAME_START || code == clipboard::FRAME_END ||
           ch.category() == QChar::Other_Format;
}

/// @brief A character of the HTML's text that ends a paragraph: a block's end, or a table's
///        start or end
bool endsParagraph(QChar ch)
{
    const char16_t code = ch.unicode();
    return code == QChar::ParagraphSeparator || code == clipboard::FRAME_START ||
           code == clipboard::FRAME_END;
}

/// @brief The white space between two paragraphs of a text with no more line ends than
///        @p kept: the last ones, with the white space after them (a CR LF is one line end)
///
/// The browsers leave a blank line between two paragraphs in the plain text, which their
/// HTML does not have; @p kept is at least 1.
QString withLastLineEnds(const QString& space, int kept)
{
    qsizetype keepFrom = space.size();
    int lineEnds = 0;
    for (qsizetype i = space.size() - 1; i >= 0; --i) {
        const QChar ch = space.at(i);
        if (ch == u'\r' && i + 1 < space.size() && space.at(i + 1) == u'\n') {
            keepFrom = i;  // the CR of a CR LF kept
        } else if (ch == u'\n' || ch == u'\r') {
            if (++lineEnds > kept) {
                return space.mid(keepFrom);
            }
            keepFrom = i;
        }
    }
    return space;
}

/// @brief The white space of the HTML's text between two of its characters
struct HtmlSpace {
    bool lineBreak = false;     ///< A line break in a paragraph
    bool paragraphEnd = false;  ///< A paragraph's end
    int lineEnds = 0;           ///< The line breaks and paragraph ends
    qsizetype end = 0;          ///< Where it ends: at the next character
};

/// @brief The white space of the HTML's text from @p from
HtmlSpace htmlSpaceAt(const QString& structure, qsizetype from)
{
    HtmlSpace space{.lineBreak = false, .paragraphEnd = false, .lineEnds = 0, .end = from};
    while (space.end < structure.size() && skippedInMatching(structure.at(space.end))) {
        const QChar ch = structure.at(space.end);
        const bool lineBreak = ch == QChar::LineSeparator;
        const bool paragraphEnd = endsParagraph(ch);
        space.lineBreak = space.lineBreak || lineBreak;
        space.paragraphEnd = space.paragraphEnd || paragraphEnd;
        space.lineEnds += lineBreak || paragraphEnd ? 1 : 0;
        ++space.end;
    }
    return space;
}

/// @brief The white space of the text between two characters with the line ends of the
///        HTML's: line breaks where the HTML has one and no paragraph end, and no more line
///        ends than the HTML has where it has a paragraph end
/// @param inside The white space is not at the start or the end of the text
QString withHtmlLineEnds(QString space, const HtmlSpace& html, bool inside)
{
    if (html.lineBreak && !html.paragraphEnd) {
        space.replace(QStringLiteral("\r\n"), QString(QChar(QChar::LineSeparator)));
        space.replace(QLatin1Char('\n'), QChar(QChar::LineSeparator));
        space.replace(QLatin1Char('\r'), QChar(QChar::LineSeparator));
        return space;
    }
    if (html.paragraphEnd && inside) {
        return withLastLineEnds(space, html.lineEnds);
    }
    return space;
}

/// The program the HTML of the clipboard comes from: the program names itself in the head
/// (Word also by its namespaces, as Outlook writing Word's HTML), Google Docs marks its
/// fragment
ClipboardSource htmlSourceOf(const QString& html)
{
    const qsizetype body = html.indexOf(QLatin1String("<body"), 0, Qt::CaseInsensitive);
    const QString head = (body < 0 ? html : html.left(body)).toLower();
    if (head.contains(QLatin1String("urn:schemas-microsoft-com:office:word")) ||
        head.contains(QLatin1String("microsoft word")) ||
        head.contains(QLatin1String("word.document"))) {
        return ClipboardSource::Word;
    }
    if (head.contains(QLatin1String("libreoffice")) ||
        head.contains(QLatin1String("openoffice"))) {
        return ClipboardSource::LibreOffice;
    }
    if (html.contains(QLatin1String("docs-internal-guid"))) {
        return ClipboardSource::GoogleDocs;
    }
    return ClipboardSource::Html;
}

}  // namespace

bool clipboard::xmlCanHold(QChar ch)
{
    const char16_t code = ch.unicode();
    return (code >= u' ' || code == u'\t') && code != REVERSED_BYTE_ORDER_MARK &&
           code != NO_CHARACTER;
}

// =============================================================================
// Paste Operations
// =============================================================================

bool ClipboardHandler::canPaste()
{
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (clipboard == nullptr) {
        return false;
    }

    const QMimeData* mimeData = clipboard->mimeData();
    if (mimeData == nullptr) {
        return false;
    }

    return mimeData->hasFormat(MIME_KML) ||
           mimeData->hasHtml() ||
           mimeData->hasText();
}

QString ClipboardHandler::pasteAsKml(PasteMode mode)
{
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (clipboard == nullptr) {
        return {};
    }

    const QMimeData* mimeData = clipboard->mimeData();
    if (mimeData == nullptr) {
        return {};
    }

    // Priority 1: Native KML format
    if (mimeData->hasFormat(MIME_KML)) {
        return QString::fromUtf8(mimeData->data(MIME_KML));
    }

    // Priority 2: HTML - convert to KML, unless only the text is wanted
    if (mimeData->hasHtml() && (mode != PasteMode::Text || !mimeData->hasText())) {
        const QString kml = htmlToKml(mimeData->html(), mode);
        if (!kml.isEmpty() || !mimeData->hasText()) {
            return kml;
        }
    }

    // Priority 3: Plain text - convert to KML, with the line breaks its HTML shows
    if (mimeData->hasText()) {
        return textToKml(withLineEndsOf(mimeData->text(),
                                        mimeData->hasHtml() ? mimeData->html() : QString()));
    }

    return {};
}

QString ClipboardHandler::pasteAsText()
{
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (clipboard == nullptr) {
        return {};
    }

    const QMimeData* mimeData = clipboard->mimeData();
    if (mimeData == nullptr) {
        return {};
    }

    // Check for text directly
    if (mimeData->hasText()) {
        return mimeData->text();
    }

    // Extract text from HTML
    if (mimeData->hasHtml()) {
        // Simple HTML text extraction - strip tags
        static const QRegularExpression tags(QStringLiteral("<[^>]*>"));
        return mimeData->html().remove(tags);
    }

    // Extract text from KML
    if (mimeData->hasFormat(MIME_KML)) {
        return kmlToText(QString::fromUtf8(mimeData->data(MIME_KML)));
    }

    return {};
}

ClipboardSource ClipboardHandler::sourceOf(const QMimeData* data)
{
    if (data == nullptr) {
        return ClipboardSource::Nothing;
    }
    if (data->hasFormat(QString::fromLatin1(MIME_KML))) {
        return ClipboardSource::Kalahari;
    }
    // Text of its own: Qt also reads the paths of copied files as text
    const bool text = data->hasFormat(QStringLiteral("text/plain")) &&
                      !data->text().trimmed().isEmpty();
    if (data->hasHtml() && text) {
        return htmlSourceOf(data->html());
    }
    if (text) {
        return ClipboardSource::Text;
    }
    if (data->hasImage()) {
        return ClipboardSource::Image;
    }
    return pictureFilesOf(*data).isEmpty() ? ClipboardSource::Nothing
                                           : ClipboardSource::ImageFiles;
}

QStringList ClipboardHandler::pictureFilesOf(const QMimeData& data)
{
    QStringList files;
    if (!data.hasUrls()) {
        return files;
    }
    for (const QUrl& url : data.urls()) {
        const QString path = url.isLocalFile() ? url.toLocalFile() : QString();
        if (!path.isEmpty() && isImageFileName(path) && QFileInfo(path).isFile()) {
            files << path;
        }
    }
    return files;
}

// =============================================================================
// Format Conversion
// =============================================================================

QString ClipboardHandler::htmlToKml(const QString& html, PasteMode mode)
{
    if (html.isEmpty()) {
        return {};
    }

    // Qt reads the HTML as a browser shows it, without what it refers to: a style sheet or
    // an image of a pasted page may be a file of the computer or of a network share
    // The notes of Word and LibreOffice: their texts out of it, their numbers marked
    QString source = html;
    const std::vector<PastedNote> notes = clipboard::takeHtmlNotes(source, mode);
    const ResourcelessDocument resources;
    const QTextDocumentFragment fragment = QTextDocumentFragment::fromHtml(
        clipboard::withMarks(source, mode == PasteMode::Source), &resources);
    ResourcelessDocument document;
    document.setUndoRedoEnabled(false);
    QTextCursor(&document).insertFragment(fragment);

    PastedKml kml(mode);
    kml.addFrame(*document.rootFrame());
    return clipboard::withPastedNotes(kml.kml(), notes, mode);
}

QString ClipboardHandler::textToKml(const QString& text)
{
    if (text.isEmpty()) {
        return {};
    }

    QString result;
    QXmlStreamWriter writer(&result);

    // Split text into paragraphs by newlines
    QStringList paragraphs = text.split('\n');

    for (QString& para : paragraphs) {
        // A line break in the paragraph: U+2028, or a vertical tab, as Word writes it
        para.replace(QLatin1Char('\v'), QChar(QChar::LineSeparator));
        // XML has no place for control characters other than tab, and a CR left by a CR LF
        // line end would come back as one more paragraph break
        para.removeIf([](QChar ch) { return !clipboard::xmlCanHold(ch); });
        writer.writeStartElement("p");
        writer.writeStartElement("text");
        const QStringList parts = para.split(QChar(QChar::LineSeparator));
        for (qsizetype i = 0; i < parts.size(); ++i) {
            if (i > 0) {
                writer.writeEmptyElement("br");
            }
            writer.writeCharacters(parts.at(i));
        }
        writer.writeEndElement();  // text
        writer.writeEndElement();  // p
    }

    return result;
}

QString ClipboardHandler::withLineEndsOf(const QString& text, const QString& html)
{
    if (html.isEmpty() || (!text.contains(u'\n') && !text.contains(u'\r'))) {
        return text;
    }
    ResourcelessDocument document;
    document.setHtml(html);
    const QString structure = document.toRawText();

    // The characters of the text and of the HTML's text, one by one: between two of them
    // the line ends of the text are line breaks where the HTML has one and no paragraph end,
    // and no more than the HTML's line ends where it has a paragraph end
    QString result;
    result.reserve(text.size());
    qsizetype inText = 0;
    qsizetype inHtml = 0;
    while (inText < text.size()) {
        // The white space of the text up to its next character, and of the HTML's text
        const qsizetype spaceStart = inText;
        while (inText < text.size() && skippedInMatching(text.at(inText))) {
            ++inText;
        }
        const HtmlSpace space = htmlSpaceAt(structure, inHtml);
        inHtml = space.end;
        result += withHtmlLineEnds(text.mid(spaceStart, inText - spaceStart), space,
                                   spaceStart > 0 && inText < text.size());
        if (inText == text.size()) {
            break;
        }
        if (inHtml == structure.size() || structure.at(inHtml) != text.at(inText)) {
            return text;  // another text: its HTML says nothing about its lines
        }
        result += text.at(inText);
        ++inText;
        ++inHtml;
    }
    return result;
}

}  // namespace kalahari::editor
