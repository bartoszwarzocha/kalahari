// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file epub_writer_text.cpp
/// @brief Export to an EPUB e-book: the paragraphs of the texts as XHTML, with their runs,
///        links, fields, images and the numbers of their notes, and the notes after them

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/epub_writer_internal.h"
#include <kalahari/editor/block_space.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/format_run.h>
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_link.h>

#include <QBuffer>
#include <QCryptographicHash>
#include <QImage>
#include <QLatin1String>
#include <QTextBlock>
#include <QTextCharFormat>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::exporting::epub {

namespace {

/// The beginning of every document of XHTML
constexpr QLatin1String XHTML_HEAD("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE html>\n");

/// The tags of a run's look and the CSS of the look its tags cannot give
struct RunTags {
    QStringList tags;   ///< "b", "i"... the outer one first
    QStringList style;  ///< A weight or a slant undone: a run not bold in a bold paragraph
};

/// The tags of a run's look (@p format): bold, italic, underlined, struck out, raised, lowered
RunTags runTagsOf(const QTextCharFormat& format) {
    RunTags run;
    if (format.hasProperty(QTextFormat::FontWeight)) {
        if (format.fontWeight() > QFont::Normal) {
            run.tags << QStringLiteral("b");
        } else {
            run.style << QStringLiteral("font-weight: normal");
        }
    }
    if (format.hasProperty(QTextFormat::FontItalic)) {
        if (format.fontItalic()) {
            run.tags << QStringLiteral("i");
        } else {
            run.style << QStringLiteral("font-style: normal");
        }
    }
    if (format.fontUnderline()) {
        run.tags << QStringLiteral("u");
    }
    if (format.fontStrikeOut()) {
        run.tags << QStringLiteral("s");
    }
    if (format.verticalAlignment() == QTextCharFormat::AlignSuperScript) {
        run.tags << QStringLiteral("sup");
    } else if (format.verticalAlignment() == QTextCharFormat::AlignSubScript) {
        run.tags << QStringLiteral("sub");
    }
    return run;
}

/// The CSS of a run's own font (@p format; the book's styles), in a paragraph of @p size points
QStringList fontCssOf(const QTextCharFormat& format, double size) {
    QStringList style;
    const QStringList families = format.fontFamilies().toStringList();
    const QString family = !families.isEmpty() ? families.constFirst()
                                               : format.stringProperty(QTextFormat::FontFamily);
    if (!family.isEmpty()) {
        style << QStringLiteral("font-family: ") + cssString(family);
    }
    if (format.fontPointSize() > 0.0) {
        style << QStringLiteral("font-size: ") +
                     cssNumber(format.fontPointSize() / std::max(1.0, size)) +
                     QStringLiteral("em");
    }
    return style;
}

/// The CSS of a run's colors, letter spacing and capitals (@p format), its letters of
/// @p size points
QStringList lookCssOf(const QTextCharFormat& format, double size) {
    QStringList style;
    if (format.foreground().style() != Qt::NoBrush && format.foreground().color().isValid()) {
        style << QStringLiteral("color: ") + format.foreground().color().name(QColor::HexRgb);
    }
    if (format.background().style() != Qt::NoBrush && format.background().color().isValid() &&
        format.background().color().alpha() > 0) {
        style << QStringLiteral("background-color: ") +
                     format.background().color().name(QColor::HexRgb);
    }
    if (const double spacing = format.doubleProperty(KmlPropLetterSpacing); spacing != 0.0) {
        style << QStringLiteral("letter-spacing: ") + emOf(spacing, size);
    }
    switch (format.fontCapitalization()) {
        case QFont::SmallCaps: style << QStringLiteral("font-variant: small-caps"); break;
        case QFont::AllUppercase: style << QStringLiteral("text-transform: uppercase"); break;
        case QFont::AllLowercase: style << QStringLiteral("text-transform: lowercase"); break;
        case QFont::Capitalize: style << QStringLiteral("text-transform: capitalize"); break;
        case QFont::MixedCase: break;
    }
    return style;
}

/// The tags that end the link open (@p link) and open one to @p address, which @p link
/// becomes; none when it is the same
QString linkChange(QString& link, const QString& address) {
    if (address == link) {
        return {};
    }
    QString tags = link.isEmpty() ? QString() : QStringLiteral("</a>");
    link = address;
    if (!link.isEmpty()) {
        tags += QStringLiteral("<a") + attribute("href", link) + QLatin1Char('>');
    }
    return tags;
}

/// Add the CSS of the indents of a paragraph's own formatting @p own (its font of @p size) to
/// @p css; a list item (@p inList) has the indents of its list on the left
void addIndentCss(QStringList& css, const ParagraphFormat& own, double size, bool inList) {
    if (!inList && own.leftIndent) {
        css << QStringLiteral("margin-left: ") + emOf(*own.leftIndent, size);
    }
    if (!inList && own.firstLineIndent) {
        css << QStringLiteral("text-indent: ") + emOf(*own.firstLineIndent, size);
    }
    if (own.rightIndent) {
        css << QStringLiteral("margin-right: ") + emOf(*own.rightIndent, size);
    }
}

/// Add the CSS of the room above and below a paragraph to @p css: its own (@p own), with the
/// room of an image around its paragraph and its caption, and of a table next to the paragraph
/// (@p space), over the paragraph's own room or its style's (@p properties)
void addSpaceCss(QStringList& css, const ParagraphFormat& own, const BlockSpace& space,
                 const QVariantMap& properties, double size) {
    const auto styleSpace = [&properties](const char* name) {
        return std::max(0.0, properties.value(QLatin1String(name)).toDouble());
    };
    std::optional<double> spaceBefore = own.spaceBefore;
    std::optional<double> spaceAfter = own.spaceAfter;
    if (space.before > 0.0) {
        spaceBefore = spaceBefore.value_or(styleSpace("spaceBefore")) + space.before;
    }
    if (space.after > 0.0) {
        spaceAfter = spaceAfter.value_or(styleSpace("spaceAfter")) + space.after;
    }
    if (spaceBefore) {
        css << QStringLiteral("margin-top: ") + emOf(*spaceBefore, size);
    }
    if (spaceAfter) {
        css << QStringLiteral("margin-bottom: ") + emOf(*spaceAfter, size);
    }
}

/// Add the CSS of the line height (with the styles of the book: @p bookStyles), the page break
/// and the alignment of a paragraph's own formatting (@p own of @p format) to @p css
void addLineCss(QStringList& css, const ParagraphFormat& own, const QTextBlockFormat& format,
                double size, bool bookStyles) {
    if (bookStyles && own.lineSpacing) {
        css << QStringLiteral("line-height: ") + (own.lineSpacing->rule == LineSpacingRule::Multiple
                                                      ? cssNumber(own.lineSpacing->value)
                                                      : emOf(own.lineSpacing->value, size));
    }
    if (own.pageBreakBefore.value_or(false)) {
        css << QStringLiteral("page-break-before: always");
    }
    if (const QString alignment = styleAlignmentName(ownAlignment(format)); !alignment.isEmpty()) {
        css << QStringLiteral("text-align: ") + alignment;
    }
}

}  // namespace

QString EpubWriter::document(const QString& title, const QString& body, const QString& file) const {
    const QString language = languageTag(m_book.language);
    QString css = QStringLiteral("styles/book.css");
    if (file.startsWith(QLatin1String("text/"))) {
        css.prepend(QStringLiteral("../"));
    }
    return XHTML_HEAD +
           QStringLiteral(
               "<html xmlns=\"http://www.w3.org/1999/xhtml\" "
               "xmlns:epub=\"http://www.idpf.org/2007/ops\"") +
           attribute("xml:lang", language) + attribute("lang", language) +
           QStringLiteral(">\n<head>\n<meta charset=\"UTF-8\"/>\n<title>") + xmlEscaped(title) +
           QStringLiteral("</title>\n<link rel=\"stylesheet\" type=\"text/css\"") +
           attribute("href", css) + QStringLiteral("/>\n</head>\n<body>\n") + body +
           QStringLiteral("</body>\n</html>\n");
}

QString EpubWriter::runOf(const QString& characters, const QTextCharFormat& format, double size,
                          bool code) const {
    QString text = xmlEscaped(characters);
    text.replace(QChar::LineSeparator, QStringLiteral("<br/>"));
    text.remove(QChar::ParagraphSeparator).remove(QChar::ObjectReplacementCharacter);
    if (!code) {
        text.replace(QLatin1Char('\t'), QLatin1Char(' '));
    }
    if (text.isEmpty()) {
        return text;
    }

    // The look of the run: a span with its style, then its tags
    auto [tags, style] = runTagsOf(format);
    double shownSize = size;
    if (m_book.epub.bookStyles) {
        style << fontCssOf(format, size);
        shownSize = format.fontPointSize() > 0.0 ? format.fontPointSize() : size;
    }
    style << lookCssOf(format, shownSize);
    QString open;
    QString close;
    if (!style.isEmpty()) {
        open = QStringLiteral("<span") + attribute("style", style.join(QStringLiteral("; "))) +
               QLatin1Char('>');
        close = QStringLiteral("</span>");
    }
    for (const QString& tag : std::as_const(tags)) {
        open += QLatin1Char('<') + tag + QLatin1Char('>');
        close.prepend(QStringLiteral("</") + tag + QLatin1Char('>'));
    }
    return open + text + close;
}

QStringList EpubWriter::noteContent(const Footnote& note) const {
    QStringList paragraphs;
    const double size = styleSize(QString::fromLatin1(FOOTNOTE_STYLE_ID));
    for (const NoteParagraph& paragraph : noteParagraphs(note.content)) {
        std::vector<FormatRun> runs = paragraph.formats;
        std::ranges::sort(runs, {}, &FormatRun::start);
        QString text;
        size_t at = 0;
        const auto length = static_cast<size_t>(paragraph.text.size());
        const auto write = [&](size_t from, size_t to, const QTextCharFormat& format) {
            if (to <= from) {
                return;
            }
            const QString run = runOf(
                paragraph.text.mid(static_cast<qsizetype>(from), static_cast<qsizetype>(to - from)),
                format, size, false);
            const QString address = linkAddressOf(format);
            text += isOpenableLinkAddress(address)
                        ? QStringLiteral("<a") + attribute("href", address) + QLatin1Char('>') +
                              run + QStringLiteral("</a>")
                        : run;
        };
        for (const FormatRun& run : runs) {
            const size_t start = std::min(run.start, length);
            const size_t end = std::min(run.end, length);
            if (start < at) {
                continue;
            }
            write(at, start, QTextCharFormat());
            write(start, end, run.format);
            at = end;
        }
        write(at, length, QTextCharFormat());
        paragraphs << text;
    }
    return paragraphs;
}

QString EpubWriter::noteReference(const Piece& piece) {
    // The number in the text goes to its note after the text, or at the end of the book
    const int number = m_nextNote++;
    WrittenNote note;
    note.kind = piece.note.kind;
    note.id = QStringLiteral("n%1").arg(number);
    note.reference = m_file + QStringLiteral("#r%1").arg(number);
    note.number = piece.text;
    note.content = noteContent(piece.note);
    const bool atBookEnd = note.kind == NoteKind::Endnote && m_book.endnotesAtBookEnd;
    const QString target =
        (atBookEnd ? QStringLiteral("text/endnotes.xhtml") : m_file) + QLatin1Char('#') + note.id;
    (atBookEnd ? m_bookEndnotes : m_notes).push_back(note);
    return QStringLiteral("<sup><a") + attribute("id", QStringLiteral("r%1").arg(number)) +
           attribute("href", href(target)) +
           QStringLiteral(" epub:type=\"noteref\" role=\"doc-noteref\" class=\"noteref\">") +
           xmlEscaped(piece.text) + QStringLiteral("</a></sup>");
}

QString EpubWriter::notesOf(const std::vector<WrittenNote>& notes) const {
    // The footnotes as notes the reader shows over the text (and here), the endnotes as a list
    const auto noteText = [this](const WrittenNote& note) {
        QString paragraphs;
        for (qsizetype i = 0; i < note.content.size(); ++i) {
            paragraphs += QStringLiteral("<p>");
            if (i == 0) {
                paragraphs += QStringLiteral("<a") + attribute("href", href(note.reference)) +
                              QStringLiteral(" role=\"doc-backlink\">") + xmlEscaped(note.number) +
                              QStringLiteral("</a> ");
            }
            paragraphs += note.content.at(i) + QStringLiteral("</p>");
        }
        return paragraphs;
    };
    QString footnotes;
    QString endnotes;
    for (const WrittenNote& note : notes) {
        if (note.kind == NoteKind::Footnote) {
            footnotes +=
                QStringLiteral("<aside") + attribute("id", note.id) +
                QStringLiteral(" epub:type=\"footnote\" role=\"doc-footnote\" class=\"note\">") +
                noteText(note) + QStringLiteral("</aside>\n");
        } else {
            endnotes += QStringLiteral("<li") + attribute("id", note.id) +
                        QStringLiteral(" epub:type=\"endnote\">") + noteText(note) +
                        QStringLiteral("</li>\n");
        }
    }
    QString out;
    if (!footnotes.isEmpty()) {
        out += QStringLiteral("<hr class=\"notes\"/>\n") + footnotes;
    }
    if (!endnotes.isEmpty()) {
        out += QStringLiteral(
                   "<section class=\"endnotes\" epub:type=\"endnotes\" "
                   "role=\"doc-endnotes\">\n<ol>\n") +
               endnotes + QStringLiteral("</ol>\n</section>\n");
    }
    return out;
}

QString EpubWriter::imageOf(const ImageProperties& image) {
    if (m_book.imagesFolder.isEmpty()) {
        ++m_missingImages;
        return {};
    }
    ExportPicture picture = exportPicture(m_images, image, m_textWidth, 0.0);
    if (picture.missing || picture.data.isEmpty()) {
        ++m_missingImages;
        return {};
    }
    if (picture.extension != QLatin1String("png") && picture.extension != QLatin1String("jpeg") &&
        picture.extension != QLatin1String("gif")) {
        // Not a picture every reader shows: as PNG
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        if (!QImage::fromData(picture.data).save(&buffer, "PNG")) {
            ++m_missingImages;
            return {};
        }
        picture.data = png;
        picture.extension = QStringLiteral("png");
        picture.contentType = QStringLiteral("image/png");
    }
    const QByteArray hash = QCryptographicHash::hash(picture.data, QCryptographicHash::Sha256);
    QString file = m_imageByHash.value(hash);
    if (file.isEmpty()) {
        const auto number = static_cast<size_t>(m_imageByHash.size()) + 1;
        file = QStringLiteral("images/image-") + fileNumber(number) + QLatin1Char('.') +
               (picture.extension == QLatin1String("jpeg") ? QStringLiteral("jpg")
                                                           : picture.extension);
        m_files.emplace_back(file, picture.data);
        m_resources.push_back({.id = QStringLiteral("image-%1").arg(number),
                               .href = file,
                               .mediaType = picture.contentType,
                               .properties = QString()});
        m_imageByHash.insert(hash, file);
    }
    ++m_imagesWritten;
    const QString alt = image.decorative ? QString() : image.alt.simplified();
    if (!image.decorative && alt.isEmpty()) {
        m_imagesWithoutText = true;
    }
    const double percent = std::clamp(picture.points.width() / m_textWidth * 100.0, 1.0, 100.0);
    return QStringLiteral("<img") + attribute("src", href(file)) + attribute("alt", alt) +
           (image.decorative ? QStringLiteral(" role=\"presentation\"") : QString()) +
           attribute("style", QStringLiteral("width: ") + cssNumber(percent) + QLatin1Char('%')) +
           QStringLiteral("/>");
}

QString EpubWriter::inlineOf(const ExportText& text, const QTextBlock& block, double size,
                             bool code) {
    QString result;
    QString link;  // the address of the link open; empty: none
    for (const Piece& piece : piecesOf(block, text)) {
        // A link holds no other link: the numbers of the notes and the cross-references
        // are outside it
        const bool ownLink =
            piece.kind == Piece::Kind::Note || (piece.reference && piece.reference->link &&
                                                m_captionFiles.contains(piece.reference->target));
        result += linkChange(link, ownLink ? QString() : piece.link);
        switch (piece.kind) {
            case Piece::Kind::Text:
                result += runOf(piece.text, piece.format, size, code);
                break;
            case Piece::Kind::Image:
                result += imageOf(piece.image);
                break;
            case Piece::Kind::Note:
                result += noteReference(piece);
                break;
            case Piece::Kind::Field:
                result += fieldOf(piece, runOf(piece.text, piece.format, size, code), ownLink);
                break;
        }
    }
    return result + linkChange(link, QString());
}

QString EpubWriter::fieldOf(const Piece& piece, const QString& shown, bool ownLink) {
    // The number of a caption is where the cross-references to it lead, the cross-reference
    // a link to it
    if (piece.captionNumber && m_captionFiles.value(piece.captionNumber->id) == m_file) {
        const QString id = xmlName(QStringLiteral("cap-"), piece.captionNumber->id);
        if (!m_ids.contains(id)) {
            m_ids.insert(id);
            return QStringLiteral("<span") + attribute("id", id) + QLatin1Char('>') + shown +
                   QStringLiteral("</span>");
        }
    } else if (ownLink && piece.reference) {
        const QString target = m_captionFiles.value(piece.reference->target) + QLatin1Char('#') +
                               xmlName(QStringLiteral("cap-"), piece.reference->target);
        return QStringLiteral("<a") + attribute("href", href(target)) + QLatin1Char('>') + shown +
               QStringLiteral("</a>");
    }
    return shown;
}

QString EpubWriter::paragraphOf(const ExportText& text, const QTextBlock& block, const QString& tag,
                                const QString& attributes, bool inList, const QString& lead) {
    const QString style = shownStyleOf(m_book.styles, block);
    const double size = styleSize(style);
    const bool code = isStyleBasedOn(m_book.styles, style, QStringLiteral("code"));
    QString content = inlineOf(text, block, size, code);
    if (content.isEmpty()) {
        content = QStringLiteral("<br/>");  // an empty paragraph keeps its line
    }
    content.prepend(lead);

    // The paragraph's own formatting over its style's (a list item: the indents of its list)
    const QTextBlockFormat format = block.blockFormat();
    const ParagraphFormat own = paragraphFormatOf(format);
    QStringList css;
    addIndentCss(css, own, size, inList);
    addSpaceCss(css, own, blockSpace(block), m_book.styles.shownStyle(style).properties, size);
    addLineCss(css, own, format, size, m_book.epub.bookStyles);
    return QLatin1Char('<') + tag + attributes +
           attribute("class", xmlName(QStringLiteral("s-"), style)) +
           (css.isEmpty() ? QString() : attribute("style", css.join(QStringLiteral("; ")))) +
           QLatin1Char('>') + content + QStringLiteral("</") + tag + QLatin1Char('>');
}

}  // namespace kalahari::editor::exporting::epub
