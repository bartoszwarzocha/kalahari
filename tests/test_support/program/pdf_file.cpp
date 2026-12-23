// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file pdf_file.cpp
/// @brief A PDF file as a reader of PDF shows it, read by PDFium

#include "kalahari_tests/program/pdf_file.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <fpdf_annot.h>
#include <fpdf_catalog.h>
#include <fpdf_doc.h>
#include <fpdf_edit.h>
#include <fpdf_text.h>
#include <fpdfview.h>

#include <QByteArray>
#include <QChar>
#include <QColor>
#include <QDataStream>
#include <QFile>
#include <QFont>
#include <QHash>
#include <QImage>
#include <QIODevice>
#include <QList>
#include <QPointF>
#include <QRawFont>
#include <QRect>
#include <QRectF>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QRgb>
#include <QString>
#include <QStringDecoder>
#include <QStringView>
#include <Qt>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace kalahari::test {

namespace {

/// How much a letter leans before it is slanted: the skew of its matrix
constexpr double SKEW = 0.05;

/// How much flatter than long a drawn line is
constexpr double LINE_LENGTH = 3;

/// How much of a line of letters a line along it may leave at each end, and how high it may
/// be, of the height of the letters
constexpr double LINE_ROOM = 0.1;
constexpr double LINE_HEIGHT = 0.3;

/// How many pixels a point of a page is drawn as, to find the colour behind letters
constexpr double PIXELS_PER_POINT = 4;

/// The most bookmarks a file is read for: a damaged outline that goes round ends there
constexpr int MOST_BOOKMARKS = 10000;

/// The longest name of a font PDFium gives
constexpr unsigned long FONT_NAME = 256;

/// The name of the table "name" of a font that is its PostScript name, and the platforms
/// whose names are in UTF-16 (Unicode, Windows); the names of the others are in Latin 1
constexpr quint16 POSTSCRIPT_NAME = 6;
constexpr quint16 UNICODE_PLATFORM = 0;
constexpr quint16 WINDOWS_PLATFORM = 3;

/// PDFium started, once, as the program starts it
void startPdfium() {
    [[maybe_unused]] static const bool started = [] {
        FPDF_InitLibrary();
        return true;
    }();
}

/// A text that PDFium writes in UTF-16 with @p read, into a buffer of its size in bytes,
/// and gives the size it needs, the end of the text too
QString pdfText(const std::function<unsigned long(unsigned short* buffer, unsigned long size)>&
                    read) {
    const unsigned long size = read(nullptr, 0);
    if (size <= sizeof(unsigned short)) {
        return {};
    }
    std::vector<unsigned short> buffer(size / sizeof(unsigned short));
    read(buffer.data(), size);
    QString text;
    for (std::size_t index = 0; index + 1 < buffer.size(); ++index) {
        text += QChar(buffer.at(index));
    }
    return text;
}

/// Whether the name of a font names a bold one
bool boldName(const QString& font) {
    return std::ranges::any_of(
        std::array{QStringView(u"Bold"), QStringView(u"Black"), QStringView(u"Heavy")},
        [&font](QStringView weight) { return font.contains(weight, Qt::CaseInsensitive); });
}

/// Whether the name of a font names a slanted one
bool slantedName(const QString& font) {
    return font.contains(u"Italic", Qt::CaseInsensitive) ||
           font.contains(u"Oblique", Qt::CaseInsensitive);
}

/// A page of a document open in PDFium, with its text
class OpenPage {
public:
    OpenPage(FPDF_DOCUMENT document, int index)
        : m_page(FPDF_LoadPage(document, index)), m_text(FPDFText_LoadPage(m_page)) {
        INFO("Page " << index << " of the PDF file");
        REQUIRE(m_page != nullptr);
        REQUIRE(m_text != nullptr);
    }
    ~OpenPage() {
        FPDFText_ClosePage(m_text);
        FPDF_ClosePage(m_page);
    }
    OpenPage(const OpenPage&) = delete;
    OpenPage& operator=(const OpenPage&) = delete;
    OpenPage(OpenPage&&) = delete;
    OpenPage& operator=(OpenPage&&) = delete;

    /// The page
    [[nodiscard]] FPDF_PAGE page() const { return m_page; }
    /// Its text
    [[nodiscard]] FPDF_TEXTPAGE text() const { return m_text; }

private:
    FPDF_PAGE m_page;
    FPDF_TEXTPAGE m_text;
};

/// The letter @p letter of index @p index of page @p page, open as @p open
PdfLetter letterAt(const OpenPage& open, int page, int index, QChar letter) {
    double left = 0;
    double right = 0;
    double bottom = 0;
    double top = 0;
    FPDFText_GetCharBox(open.text(), index, &left, &right, &bottom, &top);
    double x = 0;
    double y = 0;
    FPDFText_GetCharOrigin(open.text(), index, &x, &y);
    FS_MATRIX matrix{};
    FPDFText_GetMatrix(open.text(), index, &matrix);
    unsigned int red = 0;
    unsigned int green = 0;
    unsigned int blue = 0;
    unsigned int alpha = 0;
    FPDFText_GetFillColor(open.text(), index, &red, &green, &blue, &alpha);
    std::array<char, FONT_NAME> font{};
    int flags = 0;
    FPDFText_GetFontInfo(open.text(), index, font.data(), FONT_NAME, &flags);
    const QString name = QString::fromLatin1(font.data());
    // The loose box of a letter starts at its origin and is as wide as the font moves on
    FS_RECTF loose{};
    FPDFText_GetLooseCharBox(open.text(), index, &loose);
    FPDF_PAGEOBJECT object = FPDFText_GetTextObject(open.text(), index);
    // Qt draws a bold letter of a font without a bold face with the outline of its strokes
    const bool outlined = object != nullptr && FPDFTextObj_GetTextRenderMode(object) ==
                                                   FPDF_TEXTRENDERMODE_FILL_STROKE;
    FPDF_FONT itsFont = object != nullptr ? FPDFTextObj_GetFont(object) : nullptr;
    return {.letter = letter,
            .page = page,
            .box = QRectF(QPointF(left, bottom), QPointF(right, top)),
            .baseline = y,
            .start = x,
            .advance = loose.right - x,
            .size = FPDFText_GetFontSize(open.text(), index) * std::abs(matrix.d),
            .color = QColor(static_cast<int>(red), static_cast<int>(green),
                            static_cast<int>(blue)),
            .font = name,
            .embedded = itsFont != nullptr && FPDFFont_GetIsEmbedded(itsFont) == 1,
            .bold = outlined || boldName(name),
            .slanted = std::abs(matrix.c) > SKEW || slantedName(name)};
}

/// The lines drawn on page @p open: its paths flatter than long, where they are, in points
/// from the bottom left of the page
QList<QRectF> linesOn(const OpenPage& open) {
    QList<QRectF> lines;
    const int count = FPDFPage_CountObjects(open.page());
    for (int index = 0; index < count; ++index) {
        FPDF_PAGEOBJECT object = FPDFPage_GetObject(open.page(), index);
        float left = 0;
        float bottom = 0;
        float right = 0;
        float top = 0;
        if (FPDFPageObj_GetType(object) == FPDF_PAGEOBJ_PATH &&
            FPDFPageObj_GetBounds(object, &left, &bottom, &right, &top) != 0 &&
            right - left >= LINE_LENGTH * (top - bottom)) {
            lines.append(QRectF(QPointF(left, bottom), QPointF(right, top)));
        }
    }
    return lines;
}

/// An annotation of PDFium, closed when it goes
using Annotation =
    std::unique_ptr<std::remove_pointer_t<FPDF_ANNOTATION>, decltype(&FPDFPage_CloseAnnot)>;

/// The text of the string @p key of @p annotation
QString valueOf(FPDF_ANNOTATION annotation, const char* key) {
    return pdfText([annotation, key](unsigned short* buffer, unsigned long size) {
        return FPDFAnnot_GetStringValue(annotation, key, buffer, size);
    });
}

/// The address and the page the link @p link of @p document goes to, given to @p annotation
void readLink(FPDF_DOCUMENT document, FPDF_LINK link, PdfAnnotation& annotation) {
    FPDF_ACTION action = FPDFLink_GetAction(link);
    if (action != nullptr && FPDFAction_GetType(action) == PDFACTION_URI) {
        QByteArray address(static_cast<qsizetype>(
                               FPDFAction_GetURIPath(document, action, nullptr, 0)),
                           '\0');
        FPDFAction_GetURIPath(document, action, address.data(),
                              static_cast<unsigned long>(address.size()));
        annotation.address = QString::fromLatin1(address.constData());
    }
    FPDF_DEST destination = FPDFLink_GetDest(document, link);
    if (destination == nullptr && action != nullptr) {
        destination = FPDFAction_GetDest(document, action);
    }
    if (destination != nullptr) {
        annotation.target = FPDFDest_GetDestPageIndex(document, destination);
    }
}

/// The annotation @p annotation of page @p page of @p document
PdfAnnotation annotationOf(FPDF_DOCUMENT document, int page, FPDF_ANNOTATION annotation) {
    PdfAnnotation read{.page = page,
                       .kind = PdfAnnotationKind::Other,
                       .text = QString(),
                       .author = QString(),
                       .address = QString(),
                       .target = -1};
    const FPDF_ANNOTATION_SUBTYPE subtype = FPDFAnnot_GetSubtype(annotation);
    if (subtype == FPDF_ANNOT_LINK) {
        read.kind = PdfAnnotationKind::Link;
        readLink(document, FPDFAnnot_GetLink(annotation), read);
    } else if (subtype == FPDF_ANNOT_TEXT) {
        read.kind = PdfAnnotationKind::Comment;
        read.text = valueOf(annotation, "Contents");
        read.author = valueOf(annotation, "T");
    }
    return read;
}

}  // namespace

/// The file open in PDFium, and its bytes, which PDFium reads
struct PdfFile::Private {
    QByteArray data;                  ///< The bytes of the file
    FPDF_DOCUMENT document = nullptr;  ///< The file open in PDFium
};

PdfFile::PdfFile(const QString& path) : m_pdf(std::make_unique<Private>()) {
    startPdfium();
    QFile file(path);
    INFO("The PDF file " << path.toStdString());
    REQUIRE(file.open(QIODevice::ReadOnly));
    m_pdf->data = file.readAll();
    m_pdf->document =
        FPDF_LoadMemDocument64(m_pdf->data.constData(),
                               static_cast<std::size_t>(m_pdf->data.size()), nullptr);
    REQUIRE(m_pdf->document != nullptr);
}

PdfFile::~PdfFile() {
    FPDF_CloseDocument(m_pdf->document);
}

int PdfFile::pageCount() const {
    return FPDF_GetPageCount(m_pdf->document);
}

QString PdfFile::text(int page) const {
    const OpenPage open(m_pdf->document, page);
    const int count = FPDFText_CountChars(open.text());
    std::vector<unsigned short> buffer(static_cast<std::size_t>(count) + 1);
    FPDFText_GetText(open.text(), 0, count, buffer.data());
    QString text;
    for (int index = 0; index < count; ++index) {
        const QChar letter(buffer.at(static_cast<std::size_t>(index)));
        if (letter != u'\r') {
            text += letter;
        }
    }
    return text + u'\n';
}

QList<PdfLetter> PdfFile::letters(int page) const {
    const OpenPage open(m_pdf->document, page);
    QList<PdfLetter> letters;
    const int count = FPDFText_CountChars(open.text());
    for (int index = 0; index < count; ++index) {
        const QChar letter(static_cast<char16_t>(FPDFText_GetUnicode(open.text(), index)));
        if (FPDFText_IsGenerated(open.text(), index) == 0 && !letter.isSpace()) {
            letters.append(letterAt(open, page, index, letter));
        }
    }
    return letters;
}

QList<PdfLetter> PdfFile::lettersOf(const QString& text, const QString& after) const {
    const QString before = QString(after).remove(u' ');
    const QString wanted = before + QString(text).remove(u' ');
    for (int page = 0; page < pageCount(); ++page) {
        const QList<PdfLetter> drawn = letters(page);
        QString read;
        for (const PdfLetter& each : drawn) {
            read += each.letter;
        }
        if (const qsizetype at = read.indexOf(wanted, 0, Qt::CaseInsensitive); at >= 0) {
            return drawn.mid(at + before.size(), wanted.size() - before.size());
        }
    }
    return {};
}

bool PdfFile::lined(const QList<PdfLetter>& letters, double from, double to) const {
    if (letters.isEmpty()) {
        return false;
    }
    QRectF along;
    for (const PdfLetter& each : letters) {
        along |= each.box;
    }
    // The box of the letters has its bottom in y, its top in y + height
    const double baseline = letters.constFirst().baseline;
    const double height = along.bottom() - baseline;
    const double room = along.width() * LINE_ROOM;
    const OpenPage open(m_pdf->document, letters.constFirst().page);
    return std::ranges::any_of(linesOn(open), [&](const QRectF& line) {
        const double middle = (line.center().y() - baseline) / height;
        return line.left() <= along.left() + room && line.right() >= along.right() - room &&
               line.height() <= height * LINE_HEIGHT && middle >= from && middle <= to;
    });
}

QColor PdfFile::behind(const QList<PdfLetter>& letters) const {
    if (letters.isEmpty()) {
        return {};
    }
    QRectF boxes;
    for (const PdfLetter& each : letters) {
        boxes |= each.box;
    }
    const int page = letters.constFirst().page;
    const double width = FPDF_GetPageWidthF(OpenPage(m_pdf->document, page).page());
    const QImage drawn = picture(page, static_cast<int>(std::lround(width * PIXELS_PER_POINT)));
    // The boxes in the pixels of the picture, whose top is the top of the page
    const QRect room = QRectF(boxes.left() * PIXELS_PER_POINT,
                              drawn.height() - (boxes.bottom() * PIXELS_PER_POINT),
                              boxes.width() * PIXELS_PER_POINT,
                              boxes.height() * PIXELS_PER_POINT)
                           .toAlignedRect()
                           .intersected(drawn.rect());
    const QRgb strokes = letters.constFirst().color.rgb();
    QHash<QRgb, int> counted;
    for (int row = room.top(); row <= room.bottom(); ++row) {
        for (int column = room.left(); column <= room.right(); ++column) {
            if (const QRgb pixel = drawn.pixel(column, row); pixel != strokes) {
                ++counted[pixel];
            }
        }
    }
    // Of a QHash the iterators give the counts, and their keys the colours
    const auto most = std::ranges::max_element(std::as_const(counted));
    return most == counted.cend() ? QColor() : QColor::fromRgb(most.key());
}

QList<PdfBookmark> PdfFile::bookmarks() const {
    QList<PdfBookmark> bookmarks;
    // The bookmarks to read, the next last, each with its level
    std::vector<std::pair<FPDF_BOOKMARK, int>> next;
    if (FPDF_BOOKMARK first = FPDFBookmark_GetFirstChild(m_pdf->document, nullptr)) {
        next.emplace_back(first, 0);
    }
    while (!next.empty() && bookmarks.size() < MOST_BOOKMARKS) {
        const auto [bookmark, level] = next.back();
        next.pop_back();
        bookmarks.append(
            {.title = pdfText([bookmark](unsigned short* buffer, unsigned long size) {
                 return FPDFBookmark_GetTitle(bookmark, buffer, size);
             }),
             .level = level});
        if (FPDF_BOOKMARK sibling = FPDFBookmark_GetNextSibling(m_pdf->document, bookmark)) {
            next.emplace_back(sibling, level);
        }
        if (FPDF_BOOKMARK child = FPDFBookmark_GetFirstChild(m_pdf->document, bookmark)) {
            next.emplace_back(child, level + 1);
        }
    }
    return bookmarks;
}

QList<PdfAnnotation> PdfFile::annotations() const {
    QList<PdfAnnotation> annotations;
    for (int page = 0; page < pageCount(); ++page) {
        const OpenPage open(m_pdf->document, page);
        const int count = FPDFPage_GetAnnotCount(open.page());
        for (int index = 0; index < count; ++index) {
            const Annotation annotation(FPDFPage_GetAnnot(open.page(), index),
                                        &FPDFPage_CloseAnnot);
            if (annotation != nullptr) {
                annotations.append(annotationOf(m_pdf->document, page, annotation.get()));
            }
        }
    }
    return annotations;
}

QString PdfFile::property(const char* key) const {
    return pdfText([this, key](unsigned short* buffer, unsigned long size) {
        return FPDF_GetMetaText(m_pdf->document, key, buffer, size);
    });
}

QString PdfFile::language() const {
    return pdfText([this](unsigned short* buffer, unsigned long size) {
        return FPDFCatalog_GetLanguage(m_pdf->document, buffer, size);
    });
}

QImage PdfFile::picture(int page, int width) const {
    const OpenPage open(m_pdf->document, page);
    const double ratio = FPDF_GetPageHeightF(open.page()) / FPDF_GetPageWidthF(open.page());
    QImage picture(width, static_cast<int>(std::lround(width * ratio)), QImage::Format_ARGB32);
    picture.fill(Qt::white);
    // QImage::Format_ARGB32 has the bytes of a pixel in the order of FPDFBitmap_BGRA
    FPDF_BITMAP bitmap = FPDFBitmap_CreateEx(picture.width(), picture.height(),
                                             FPDFBitmap_BGRA, picture.bits(),
                                             static_cast<int>(picture.bytesPerLine()));
    REQUIRE(bitmap != nullptr);
    FPDF_RenderPageBitmap(bitmap, open.page(), 0, 0, picture.width(), picture.height(), 0,
                          FPDF_ANNOT);
    FPDFBitmap_Destroy(bitmap);
    return picture;
}

QByteArray PdfFile::catalog() const {
    // The last trailer names the catalog; its last body in the file is the one a reader takes
    static const QRegularExpression root(QStringLiteral(R"(/Root\s+(\d+)\s+(\d+)\s+R)"));
    QRegularExpressionMatch last;
    for (auto match = root.globalMatch(QString::fromLatin1(m_pdf->data)); match.hasNext();) {
        last = match.next();
    }
    if (!last.hasMatch()) {
        return {};
    }
    const QByteArray head = '\n' + last.captured(1).toLatin1() + ' ' +
                            last.captured(2).toLatin1() + QByteArray(" obj");
    const qsizetype start = m_pdf->data.lastIndexOf(head);
    const qsizetype end = start < 0 ? -1 : m_pdf->data.indexOf("endobj", start);
    return end < 0 ? QByteArray() : m_pdf->data.mid(start, end - start);
}

QString PdfFile::xmp() const {
    const qsizetype begin = m_pdf->data.lastIndexOf("<?xpacket begin");
    const qsizetype end = begin < 0 ? -1 : m_pdf->data.indexOf("<?xpacket end", begin);
    return end < 0 ? QString() : QString::fromUtf8(m_pdf->data.mid(begin, end - begin));
}

QString PdfFile::fontName(const QString& family) {
    const QByteArray table = QRawFont::fromFont(QFont(family)).fontTable("name");
    QDataStream read(table);  // Big-endian, as the tables of fonts are
    quint16 format = 0;
    quint16 count = 0;
    quint16 strings = 0;
    read >> format >> count >> strings;
    for (quint16 index = 0; index < count && read.status() == QDataStream::Ok; ++index) {
        quint16 platform = 0;
        quint16 encoding = 0;
        quint16 language = 0;
        quint16 name = 0;
        quint16 length = 0;
        quint16 offset = 0;
        read >> platform >> encoding >> language >> name >> length >> offset;
        if (name != POSTSCRIPT_NAME) {
            continue;
        }
        const QByteArray bytes = table.mid(strings + offset, length);
        if (platform == UNICODE_PLATFORM || platform == WINDOWS_PLATFORM) {
            return QStringDecoder(QStringDecoder::Utf16BE).decode(bytes);
        }
        return QString::fromLatin1(bytes);
    }
    return {};
}

}  // namespace kalahari::test
