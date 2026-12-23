// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_export.cpp
/// @brief What the writers of DOCX and Markdown share: the texts read as the editor reads
///        them, the pieces of their paragraphs, the kinds of the styles and the pictures

#include "kalahari/editor/detail/book_editor_internal.h"
#include "kalahari/editor/detail/book_export_internal.h"
#include <kalahari/core/text_statistics.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/kml_document_model.h>
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/spread_look.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <zip.h>

#include <QAnyStringView>
#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QLatin1Char>
#include <QLatin1String>
#include <QPainter>
#include <QPen>
#include <QSaveFile>
#include <QTextCursor>
#include <QTextFragment>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The pixels a picture is drawn in: a drawing at 300 an inch, a photo at most so (no more
/// than its file has), a framed one at least at 144 so its frame is smooth, and at most so many
/// pixels on its longer side
constexpr double DRAWING_PIXELS_PER_POINT = 300.0 / 72.0;
constexpr double FRAME_PIXELS_PER_POINT = 2.0;
constexpr int MAX_PICTURE_PIXELS = 6000;

/// The JPEG quality of a photo drawn again (cropped, turned, recolored)
constexpr int PHOTO_QUALITY = 92;

/// The text of a page is at least so wide and so high, whatever its margins: half an inch,
/// in points
constexpr double MIN_TEXT_POINTS = 36.0;

/// The most styles followed from a style to the styles it is based on: more is a loop
constexpr int MAX_BASE_STYLES = 64;

}  // namespace

double ExportPage::textWidthPoints() const {
    const double margins = mirrored ? inner + outer : left + right;
    return std::max(MIN_TEXT_POINTS, (width - margins) * POINTS_PER_MILLIMETRE);
}

double ExportPage::textHeightPoints() const {
    return std::max(MIN_TEXT_POINTS, (height - top - bottom) * POINTS_PER_MILLIMETRE);
}

QString markdownImagesFolderName(const QString& baseName, const QString& imagesWord) {
    return baseName + QStringLiteral(" – ") + imagesWord;
}

QString spreadCaptionId(const QString& elementId) {
    return QStringLiteral("spread-") + elementId;
}

void spreadsAsTexts(BookExport& book) {
    for (ExportItem& item : book.items) {
        if (item.kind != ExportItemKind::Spread) {
            continue;
        }
        item.kind = ExportItemKind::Text;
        const QString label = item.spreadCaption ? item.spreadLabel : QString();
        const QString text = item.spreadCaption ? item.spreadText : QString();
        item.kml = spreadKml(item.spread, item.title, label, text, spreadCaptionId(item.elementId));
        if (!item.inContents) {
            item.title.clear();
        }
    }
}

FieldContext exportFieldContext(const BookExport& book, const ExportItem& item) {
    FieldContext context;
    context.bookTitle = book.title;
    context.author = book.author;
    context.textTitle = item.title;
    context.language = book.language;
    context.customFields = book.customFields;
    context.now = QDateTime::currentDateTime();
    return context;
}

namespace exporting {

// =============================================================================
// A text of the export
// =============================================================================

ExportText::ExportText(const ExportItem& item, FieldContext  fields)
    : m_document(std::make_unique<QTextDocument>()), m_fields(std::move(fields)) {
    m_document->setUndoRedoEnabled(false);
    if (item.kind == ExportItemKind::Text && !item.kml.isEmpty()) {
        KmlDocumentModel model;
        model.loadKml(item.kml);  // unreadable KML: the paragraphs read before the error
        setTabGuidesOf(*m_document, model.tabGuides());
        QTextCursor cursor(m_document.get());
        cursor.beginEditBlock();
        appendParagraphs(cursor, model);
        cursor.endEditBlock();
    }
    m_captions = CaptionNumbers(*m_document, item.captions);
    m_notes = FootnoteNumbers(*m_document, item.footnotes);
    m_listNumbers = listNumbers(*m_document);
    m_listMarkers = listMarkers(*m_document);
    m_annotations = annotationsIn(*m_document);
    // The words, for a field of the words (as the editor counts them, without the notes)
    bool words = false;
    for (QTextBlock block = m_document->begin(); block.isValid() && !words; block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd() && !words; ++it) {
            const std::optional<TextField> field =
                it.fragment().isValid() ? textFieldOf(it.fragment().charFormat()) : std::nullopt;
            words = field && field->type == FieldType::Words;
        }
    }
    if (words) {
        m_words = core::countText(m_document->toPlainText(), core::WordCountRules{}).words;
    }
}

QString ExportText::fieldText(const TextField& field) const {
    if (isPageField(field.type)) {
        return {};
    }
    FieldCounts counts;
    counts.words = m_words;
    return textFieldText(field, m_fields, counts);
}

int ExportText::listNumber(const QTextBlock& block) const {
    const auto index = static_cast<size_t>(block.blockNumber());
    return index < m_listNumbers.size() ? m_listNumbers[index] : -1;
}

QString ExportText::listMarker(const QTextBlock& block) const {
    const auto index = static_cast<size_t>(block.blockNumber());
    return index < m_listMarkers.size() ? m_listMarkers[index] : QString();
}

// =============================================================================
// The pieces of a paragraph
// =============================================================================

namespace {

/// The piece of an object character at @p position: an image, a field, a note; std::nullopt:
/// one without
std::optional<Piece> objectPiece(const QTextCharFormat& format, int position,
                                 const ExportText& text) {
    Piece piece;
    piece.position = position;
    piece.length = 1;
    piece.format = format;
    if (const std::optional<ImageProperties> image = imageOf(format)) {
        piece.kind = Piece::Kind::Image;
        piece.image = *image;
    } else if (const std::optional<CaptionNumberField> number = captionNumberOf(format)) {
        piece.kind = Piece::Kind::Field;
        piece.captionNumber = number;
        piece.text = text.captions().fieldText(position, format).text;
    } else if (const std::optional<CrossReference> reference = crossReferenceOf(format)) {
        piece.kind = Piece::Kind::Field;
        piece.reference = reference;
        piece.text = text.captions().fieldText(position, format).text;
    } else if (const std::optional<TextField> field = textFieldOf(format)) {
        piece.text = text.fieldText(*field);
        if (piece.text.isEmpty()) {
            return std::nullopt;  // a page field: only a print has pages
        }
        piece.kind = Piece::Kind::Field;
    } else if (const std::optional<Footnote> note = footnoteOf(format)) {
        piece.kind = Piece::Kind::Note;
        piece.note = *note;
        piece.text = text.notes().numberAt(position);
    } else {
        return std::nullopt;  // the object of a block (a line, a break), or one the program does not know
    }
    return piece;
}

/// Text of a fragment after the pieces: in the last one when it goes on with its format
void addTextPiece(std::vector<Piece>& pieces, const QString& part, const QTextCharFormat& format,
                  int position, const QString& link) {
    if (Piece* last = pieces.empty() ? nullptr : &pieces.back();
        last != nullptr && last->kind == Piece::Kind::Text && last->format == format &&
        last->position + last->length == position) {
        last->text += part;
        last->length += static_cast<int>(part.size());
        return;
    }
    Piece piece;
    piece.text = part;
    piece.format = format;
    piece.position = position;
    piece.length = static_cast<int>(part.size());
    piece.link = link;
    pieces.push_back(std::move(piece));
}

/// The pieces of a fragment of a paragraph added: its runs of text and its objects
void addFragmentPieces(std::vector<Piece>& pieces, const QTextFragment& fragment,
                       const ExportText& text) {
    const QString characters = fragment.text();
    const QTextCharFormat format = fragment.charFormat();
    const QString address = linkAddressOf(format);
    const QString link = isOpenableLinkAddress(address) ? address : QString();
    qsizetype i = 0;
    while (i < characters.size()) {
        const int position = fragment.position() + static_cast<int>(i);
        if (characters.at(i) != QChar::ObjectReplacementCharacter) {
            const qsizetype object = characters.indexOf(QChar::ObjectReplacementCharacter, i);
            const qsizetype end = object < 0 ? characters.size() : object;
            addTextPiece(pieces, characters.mid(i, end - i), format, position, link);
            i = end;
        } else {
            if (std::optional<Piece> piece = objectPiece(format, position, text)) {
                piece->link = link;
                pieces.push_back(std::move(*piece));
            }
            ++i;
        }
    }
}

}  // namespace

std::vector<Piece> piecesOf(const QTextBlock& block, const ExportText& text) {
    std::vector<Piece> pieces;
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        if (const QTextFragment fragment = it.fragment(); fragment.isValid()) {
            addFragmentPieces(pieces, fragment, text);
        }
    }
    return pieces;
}

QString plainTextOf(const QTextBlock& block, const ExportText& text) {
    QString result;
    for (const Piece& piece : piecesOf(block, text)) {
        if (piece.kind == Piece::Kind::Text) {
            result += QString(piece.text).replace(QChar::LineSeparator, QLatin1Char(' '));
        } else if (piece.kind == Piece::Kind::Field) {
            result += piece.text;
        }
    }
    return result.simplified();
}

// =============================================================================
// Styles
// =============================================================================

int headingLevelOfStyle(const ParagraphStyleSet& styles, const QString& id) {
    QString current = id;
    for (int depth = 0; depth < MAX_BASE_STYLES && !current.isEmpty(); ++depth) {
        if (const int level = headingLevelOf(current); level > 0) {
            return level;
        }
        const ParagraphStyle* style = styles.find(current);
        if (style == nullptr) {
            return 0;
        }
        current = style->baseStyle;
    }
    return 0;
}

bool isStyleBasedOn(const ParagraphStyleSet& styles, const QString& id, const QString& ancestor) {
    QString current = id;
    for (int depth = 0; depth < MAX_BASE_STYLES && !current.isEmpty(); ++depth) {
        if (current == ancestor) {
            return true;
        }
        const ParagraphStyle* style = styles.find(current);
        if (style == nullptr) {
            return false;
        }
        current = style->baseStyle;
    }
    return false;
}

QString shownStyleOf(const ParagraphStyleSet& styles, const QTextBlock& block) {
    const QString id = paragraphStyleOf(block.blockFormat());
    return styles.contains(id) ? id : QString::fromLatin1(NORMAL_STYLE_ID);
}

bool startsWithHeading(const QTextDocument& document, const ParagraphStyleSet& styles) {
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        if (tableOf(block) != nullptr || blockObject(block) != TextObject::None) {
            return false;
        }
        if (block.text().trimmed().isEmpty()) {
            continue;
        }
        return headingLevelOfStyle(styles, shownStyleOf(styles, block)) > 0;
    }
    return false;
}

QString titleStyleOf(const ExportItem& item, const ParagraphStyleSet& styles) {
    if (!item.titleStyle.isEmpty() && styles.contains(item.titleStyle)) {
        return item.titleStyle;
    }
    return headingStyleId(1);
}

double tableWidthPoints(const TableShape& shape, double lineWidth) {
    if (shape.properties.width && *shape.properties.width > 0.0) {
        return std::min(*shape.properties.width, lineWidth);
    }
    return lineWidth;
}

std::vector<double> columnWidthsPoints(const TableShape& shape, double tableWidth) {
    std::vector<double> widths;
    const int columns = std::max(1, shape.columns);
    double total = 0.0;
    if (static_cast<int>(shape.columnWidths.size()) == columns) {
        for (const double percent : shape.columnWidths) {
            total += std::max(0.0, percent);
        }
    }
    for (int column = 0; column < columns; ++column) {
        const double share = total > 0.0
                                 ? std::max(0.0, shape.columnWidths[static_cast<size_t>(column)]) / total
                                 : 1.0 / columns;
        widths.push_back(tableWidth * share);
    }
    return widths;
}

// =============================================================================
// Pictures
// =============================================================================

namespace {

/// The size of an image's picture in points, as the editor gives it
/// (KalahariTextDocumentLayout::imageSize()): its width, its own height or its proportions,
/// in the line and the page less its @p frame
QSizeF picturePoints(const ImageProperties& image, const QSize& natural, double lineWidth,
                     double pageHeight, const QSizeF& frame) {
    double width = 0.0;
    switch (image.unit) {
        case ImageWidthUnit::Natural:
            width = natural.width() * IMAGE_POINTS_PER_PIXEL;
            break;
        case ImageWidthUnit::Percent:
            width = lineWidth * image.width / 100.0;
            break;
        case ImageWidthUnit::Centimeters:
            width = image.width * POINTS_PER_CENTIMETRE;
            break;
    }
    width = std::max(1.0, width);
    double height = image.height > 0.0 ? image.height * POINTS_PER_CENTIMETRE
                                       : width * natural.height() / natural.width();
    const double widest = std::max(1.0, lineWidth - frame.width());
    if (width > widest) {
        height *= widest / width;
        width = widest;
    }
    const double tallest = pageHeight - frame.height();
    if (pageHeight > 0.0 && tallest >= 1.0 && height > tallest) {
        width *= tallest / height;
        height = tallest;
    }
    return {width, std::max(1.0, height)};
}

/// Whether a picture's file is a drawing (SVG)
bool isDrawing(const QString& path, const QByteArray& format) {
    return QFileInfo(path).suffix().compare(QLatin1String("svg"), Qt::CaseInsensitive) == 0 ||
           format == "svg" || format == "svgz";
}

/// Whether every program reads pictures of a format
bool isCommonFormat(const QByteArray& format) {
    return format == "png" || format == "jpeg" || format == "jpg" || format == "gif" ||
           format == "bmp";
}

/// The picture of a file every program reads, shown as it is: its own bytes
ExportPicture withOwnBytes(ExportPicture picture, const QString& path, const QByteArray& format) {
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        picture.data = file.readAll();
        picture.extension = format == "jpg" ? QStringLiteral("jpeg") : QString::fromLatin1(format);
        picture.contentType = QStringLiteral("image/") + picture.extension;
        picture.missing = picture.data.isEmpty();
    }
    return picture;
}

/// The pixels of a point of a picture drawn: its file's, at most DRAWING_PIXELS_PER_POINT (a
/// drawing: that), in a frame at least FRAME_PIXELS_PER_POINT, all of it at most
/// MAX_PICTURE_PIXELS long
/// @param width The width of the picture in points
/// @param points The size of the picture with its frame
double drawnPixelsPerPoint(const ImageProperties& image, const QSize& natural, double width,
                           bool drawing, const QSizeF& points) {
    double perPoint = DRAWING_PIXELS_PER_POINT;
    if (!drawing) {
        perPoint = std::min(natural.width() / width, DRAWING_PIXELS_PER_POINT);
        if (image.hasFrame()) {
            perPoint = std::max(perPoint, FRAME_PIXELS_PER_POINT);
        }
    }
    const double longest = std::max(points.width(), points.height()) * perPoint;
    return longest > MAX_PICTURE_PIXELS ? perPoint * MAX_PICTURE_PIXELS / longest : perPoint;
}

/// A size in points as whole pixels, at least one by one
QSize pixelsOf(const QSizeF& points, double perPoint) {
    return {std::max(1, static_cast<int>(std::lround(points.width() * perPoint))),
            std::max(1, static_cast<int>(std::lround(points.height() * perPoint)))};
}

/// The picture in the frame of its image (@p points large with it), as the editor draws it
QImage framed(const QImage& picture, const ImageProperties& image, const QSizeF& points,
              double perPoint) {
    QImage drawn(pixelsOf(points, perPoint), QImage::Format_ARGB32_Premultiplied);
    drawn.fill(Qt::transparent);
    QPainter painter(&drawn);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    // The color of the text where the image has none of its own: black on paper
    const QRectF outer = drawImageFrame(painter, QRectF(drawn.rect()), image, perPoint,
                                        QColor(Qt::black), QBrush(Qt::white));
    const double side = image.frameSide() * perPoint;
    painter.drawImage(outer.adjusted(side, side, -side, -side), picture);
    painter.end();
    return drawn;
}

/// The bytes of a picture drawn: a photo a JPEG, anything else a PNG; empty: not written
QByteArray encodedPicture(const QImage& drawn, bool photo) {
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, photo ? QByteArrayLiteral("jpeg") : QByteArrayLiteral("png"));
    if (photo) {
        writer.setQuality(PHOTO_QUALITY);
    }
    if (!writer.write(photo ? drawn.convertToFormat(QImage::Format_RGB32) : drawn)) {
        return {};
    }
    buffer.close();
    return data;
}

}  // namespace

ExportPicture exportPicture(const ImageStore& store, const ImageProperties& properties,
                            double lineWidth, double pageHeight) {
    ExportPicture result;
    const ImageProperties image = normalizedImage(properties);
    const QString path = store.filePath(image.source);
    const std::optional<QSize> natural = store.shownPixelSize(image);
    if (path.isEmpty() || !natural || natural->isEmpty()) {
        return result;
    }
    // The size of the picture and of its frame, in points, as the editor gives them
    const double frameSize = (2.0 * image.frameSide()) + (image.shadow ? IMAGE_SHADOW_POINTS : 0.0);
    const QSizeF frame(frameSize, frameSize);
    const QSizeF picture = picturePoints(image, *natural, lineWidth, pageHeight, frame);
    result.points = picture + frame;

    // A file every program reads, shown as it is: its own bytes
    QImageReader const reader(path);
    const QByteArray format = reader.format().toLower();
    const bool drawing = isDrawing(path, format);
    if (image.hasPlainPicture() && !image.hasFrame() && !drawing && isCommonFormat(format) &&
        reader.transformation() == QImageIOHandler::TransformationNone) {
        return withOwnBytes(result, path, format);
    }

    // Drawn as the editor shows it: cropped, turned, recolored, in its frame
    const double perPoint =
        drawnPixelsPerPoint(image, *natural, picture.width(), drawing, result.points);
    const QImage shown = store.shownImage(image, pixelsOf(picture, perPoint));
    if (shown.isNull()) {
        return result;
    }
    // A photo without transparency stays a JPEG; anything else is a PNG
    const bool photo = (format == "jpeg" || format == "jpg") && image.transparency == 0 &&
                       !image.hasFrame();
    result.data = encodedPicture(
        image.hasFrame() ? framed(shown, image, result.points, perPoint) : shown, photo);
    if (result.data.isEmpty()) {
        return result;
    }
    result.extension = photo ? QStringLiteral("jpeg") : QStringLiteral("png");
    result.contentType = QStringLiteral("image/") + result.extension;
    result.missing = false;
    return result;
}

// =============================================================================
// XML
// =============================================================================

namespace {

/// The room kept for the entities of an escaped text: a character more for each so many
constexpr qsizetype ENTITY_ROOM_PART = 8;

/// The entity of a character XML writes so; empty: one written as it is
QLatin1String entityOf(char16_t code) {
    switch (code) {
        case u'&':
            return QLatin1String("&amp;");
        case u'<':
            return QLatin1String("&lt;");
        case u'>':
            return QLatin1String("&gt;");
        case u'"':
            return QLatin1String("&quot;");
        default:
            return {};
    }
}

}  // namespace

QString xmlEscaped(const QString& text) {
    QString result;
    result.reserve(text.size() + (text.size() / ENTITY_ROOM_PART));
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (ch.isHighSurrogate()) {
            if (i + 1 < text.size() && text.at(i + 1).isLowSurrogate()) {
                result += ch;
                result += text.at(i + 1);
                ++i;
            }
            continue;
        }
        if (const QLatin1String entity = entityOf(ch.unicode()); !entity.isEmpty()) {
            result += entity;
        } else if (KmlFormatRegistry::isXmlCharacter(ch.unicode())) {
            result += ch;
        }
    }
    return result;
}

QString attribute(QAnyStringView name, const QString& value) {
    QString escaped = xmlEscaped(value);
    escaped.replace(QLatin1Char('\t'), QLatin1String("&#9;"))
        .replace(QLatin1Char('\n'), QLatin1String("&#10;"))
        .replace(QLatin1Char('\r'), QLatin1String("&#13;"));
    return QLatin1Char(' ') + name.toString() + QStringLiteral("=\"") + escaped + QLatin1Char('"');
}

// =============================================================================
// Files
// =============================================================================

namespace {

/// Whether a file goes in an archive as it is: pictures are packed already, an EPUB's mimetype
/// is stored as it is
bool isStoredInZip(const QString& name) {
    return name == QLatin1String("mimetype") || name.endsWith(QLatin1String(".png")) ||
           name.endsWith(QLatin1String(".jpeg")) || name.endsWith(QLatin1String(".jpg")) ||
           name.endsWith(QLatin1String(".gif"));
}

/// A file added to an archive being written; false: it could not be added (its error in
/// @p problem)
bool addZipFile(zip_t* archive, const std::pair<QString, QByteArray>& file,
                ExportProblem* problem) {
    const auto& [name, data] = file;
    zip_source_t* source =
        zip_source_buffer(archive, data.constData(), static_cast<zip_uint64_t>(data.size()), 0);
    const zip_int64_t index =
        source != nullptr ? zip_file_add(archive, name.toUtf8().constData(), source,
                                         ZIP_FL_ENC_UTF_8 | ZIP_FL_OVERWRITE)
                          : -1;
    if (index < 0) {
        if (source != nullptr) {
            zip_source_free(source);
        }
        problem->lines << QStringLiteral("%1: %2").arg(
            name, QString::fromUtf8(zip_strerror(archive)));
        return false;
    }
    zip_set_file_compression(archive, static_cast<zip_uint64_t>(index),
                             isStoredInZip(name) ? ZIP_CM_STORE : ZIP_CM_DEFLATE, 0);
    return true;
}

/// The files added to an archive being written; false: one could not be added (its error in
/// @p problem)
bool addZipFiles(zip_t* archive, const std::vector<std::pair<QString, QByteArray>>& files,
                 ExportProblem* problem) {
    return std::ranges::all_of(files, [&](const auto& file) {
        return addZipFile(archive, file, problem);
    });
}

/// The bytes written to a source of libzip; empty: they could not be read
QByteArray sourceBytes(zip_source_t* source) {
    QByteArray data;
    zip_stat_t stat;
    zip_stat_init(&stat);
    if (zip_source_stat(source, &stat) == 0 && zip_source_open(source) == 0) {
        data.resize(static_cast<qsizetype>(stat.size));
        const zip_int64_t read = zip_source_read(source, data.data(), stat.size);
        zip_source_close(source);
        if (std::cmp_not_equal(read, stat.size)) {
            data.clear();
        }
    }
    return data;
}

}  // namespace

QByteArray zipped(const std::vector<std::pair<QString, QByteArray>>& files,
                  ExportProblem* problem) {
    zip_error_t error;
    zip_error_init(&error);
    zip_source_t* buffer = zip_source_buffer_create(nullptr, 0, 0, &error);
    if (buffer == nullptr) {
        problem->kind = ExportProblem::Kind::Other;
        problem->lines << QString::fromUtf8(zip_error_strerror(&error));
        zip_error_fini(&error);
        return {};
    }
    zip_source_keep(buffer);
    zip_t* archive = zip_open_from_source(buffer, ZIP_TRUNCATE, &error);
    if (archive == nullptr) {
        problem->kind = ExportProblem::Kind::Other;
        problem->lines << QString::fromUtf8(zip_error_strerror(&error));
        zip_source_free(buffer);
        zip_source_free(buffer);
        zip_error_fini(&error);
        return {};
    }
    if (!addZipFiles(archive, files, problem)) {
        zip_discard(archive);
        zip_source_free(buffer);
        zip_error_fini(&error);
        problem->kind = ExportProblem::Kind::Other;
        return {};
    }
    if (zip_close(archive) != 0) {
        problem->kind = ExportProblem::Kind::Other;
        problem->lines << QString::fromUtf8(zip_strerror(archive));
        zip_discard(archive);
        zip_source_free(buffer);
        zip_error_fini(&error);
        return {};
    }
    const QByteArray data = sourceBytes(buffer);
    zip_source_free(buffer);
    zip_error_fini(&error);
    if (data.isEmpty()) {
        problem->kind = ExportProblem::Kind::Other;
        problem->lines << QStringLiteral("The packed document could not be read from memory.");
    }
    return data;
}

bool writeExportFile(const QString& path, const QByteArray& data, ExportProblem* problem) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        problem->kind = ExportProblem::Kind::CannotWrite;
        problem->lines << QStringLiteral("%1: %2").arg(path, file.errorString());
        return false;
    }
    if (file.write(data) != data.size() || !file.commit()) {
        // Qt says that the disk has no room left with ResourceError
        problem->kind = file.error() == QFileDevice::ResourceError ? ExportProblem::Kind::DiskFull
                                                                   : ExportProblem::Kind::CannotWrite;
        problem->lines << QStringLiteral("%1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

}  // namespace exporting

}  // namespace kalahari::editor
