// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file epub_writer_look.cpp
/// @brief Export to an EPUB e-book: its look – the styles of the book as CSS, and the font of
///        its text in its files when its licence allows it

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/epub_writer_internal.h"
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/paragraph_styles.h>

#include <QByteArrayView>
#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QLatin1Char>
#include <QLatin1String>
#include <QRawFont>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cstddef>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::exporting::epub {

namespace {

/// The bits of a font's embedding permissions (OS/2 fsType) that keep it out of an e-book,
/// whose fonts a reader may take out of it: restricted, preview and print only, its bitmaps
/// only
constexpr quint16 FONT_NOT_EMBEDDABLE = 0x0002U | 0x0004U | 0x0200U;

/// Where the embedding permissions of a font (fsType, of 2 bytes) are in its table "OS/2"
constexpr qsizetype EMBEDDING_PERMISSIONS_AT = 8;

/// The tables of a font copied to its file: those of its outlines, metrics, names and
/// typography, and of the variations of a variable font
constexpr std::array<const char*, 35> FONT_TABLES = {
    "OS/2", "cmap", "cvt ", "fpgm", "gasp", "glyf", "head", "hhea", "hmtx", "kern", "loca", "maxp",
    "name", "post", "prep", "vhea", "vmtx", "GDEF", "GPOS", "GSUB", "CFF ", "CFF2", "VORG", "BASE",
    "JSTF", "fvar", "gvar", "avar", "cvar", "HVAR", "VVAR", "MVAR", "STAT", "COLR", "CPAL"};

/// The checksum of a table of a font file (OpenType)
constexpr quint32 FONT_CHECKSUM_MAGIC = 0xB1B0AFBAU;

/// The version of a font file whose outlines are of TrueType (.ttf)
constexpr quint32 TRUETYPE_FONT = 0x00010000U;

/// The version of a font file whose outlines are of CFF (.otf): "OTTO"
constexpr quint32 CFF_FONT = 0x4F54544FU;

/// The size of the header of a font file, before the directory of its tables
constexpr quint32 FONT_HEADER_SIZE = 12;

/// The size of a line of the directory of a font file's tables: its tag, checksum, offset
/// and size
constexpr quint32 TABLE_RECORD_SIZE = 16;

/// Where the adjustment of a font file's checksum (of 4 bytes) is in its table "head"
constexpr qsizetype CHECKSUM_ADJUSTMENT_AT = 8;

/// The variants of the font of the book written to its files, the regular one first
constexpr std::array<FontVariant, 4> FONT_VARIANTS = {{
    {.bold = false, .italic = false, .name = "regular"},
    {.bold = true, .italic = false, .name = "bold"},
    {.bold = false, .italic = true, .name = "italic"},
    {.bold = true, .italic = true, .name = "bold-italic"},
}};

/// A table of a font: its tag and its data
using FontTable = std::pair<QByteArray, QByteArray>;

/// A number of a style's properties; none when it has not the property or it is not a number
std::optional<double> numberOf(const QVariantMap& properties, const char* name) {
    bool ok = false;
    const double value = properties.value(QLatin1String(name)).toDouble(&ok);
    return properties.contains(QLatin1String(name)) && ok ? std::optional<double>(value)
                                                          : std::nullopt;
}

/// The rules of CSS of a style's font (the book's styles): its size (of @p size points, Normal
/// of @p normalSize), its family and its line height
QStringList fontRules(const ParagraphStyle& style, double size, double normalSize) {
    const QVariantMap& properties = style.properties;
    QStringList rules{QStringLiteral("font-size: ") + cssNumber(size / normalSize) +
                      QStringLiteral("em")};
    const QString family = properties.value(QStringLiteral("fontFamily")).toString();
    if (style.id != QLatin1String(NORMAL_STYLE_ID) && !family.isEmpty()) {
        rules << QStringLiteral("font-family: ") + cssString(family);
    }
    if (const std::optional<double> lineHeight = numberOf(properties, "lineHeight");
        lineHeight && *lineHeight > 0.0) {
        rules << QStringLiteral("line-height: ") + cssNumber(*lineHeight);
    }
    return rules;
}

/// The rules of CSS of a style's look (its @p properties): bold, italic, underlined, its color
/// and its alignment
QStringList lookRules(const QVariantMap& properties) {
    QStringList rules;
    if (properties.contains(QStringLiteral("bold"))) {
        rules << (properties.value(QStringLiteral("bold")).toBool()
                      ? QStringLiteral("font-weight: bold")
                      : QStringLiteral("font-weight: normal"));
    }
    if (properties.contains(QStringLiteral("italic"))) {
        rules << (properties.value(QStringLiteral("italic")).toBool()
                      ? QStringLiteral("font-style: italic")
                      : QStringLiteral("font-style: normal"));
    }
    if (properties.value(QStringLiteral("underline")).toBool()) {
        rules << QStringLiteral("text-decoration: underline");
    }
    if (const QColor color(properties.value(QStringLiteral("textColor")).toString());
        color.isValid()) {
        rules << QStringLiteral("color: ") + color.name(QColor::HexRgb);
    }
    if (const QString alignment = styleAlignmentName(
            styleAlignmentOf(properties.value(QStringLiteral("alignment")).toString()));
        !alignment.isEmpty()) {
        rules << QStringLiteral("text-align: ") + alignment;
    }
    return rules;
}

/// The rules of CSS of a style's indents and room (its @p properties; its font of @p size
/// points), and of its page breaks
QStringList spaceRules(const QVariantMap& properties, double size) {
    QStringList rules;
    const std::array<std::pair<const char*, const char*>, 5> lengths = {
        {{"firstLineIndent", "text-indent"},
         {"leftMargin", "margin-left"},
         {"rightMargin", "margin-right"},
         {"spaceBefore", "margin-top"},
         {"spaceAfter", "margin-bottom"}}};
    for (const auto& [name, css] : lengths) {
        if (const std::optional<double> value = numberOf(properties, name);
            value && *value != 0.0) {
            rules << QLatin1String(css) + QStringLiteral(": ") + emOf(*value, size);
        }
    }
    if (properties.value(QStringLiteral("keepWithNext")).toBool()) {
        rules << QStringLiteral("page-break-after: avoid");
    }
    if (properties.value(QStringLiteral("pageBreakBefore")).toBool()) {
        rules << QStringLiteral("page-break-before: always");
    }
    return rules;
}

/// A number as the bytes of a font file: big-endian
template <typename T>
QByteArray bigEndian(T value) {
    QByteArray bytes(static_cast<qsizetype>(sizeof(T)), '\0');
    qToBigEndian(value, bytes.data());
    return bytes;
}

/// A table of a font file with the zeros that end it on a multiple of 4 bytes
QByteArray paddedTable(const QByteArray& data) {
    return data + QByteArray((4 - (data.size() % 4)) % 4, '\0');
}

/// The checksum of a table of a font file: its 32-bit words added
quint32 fontChecksum(const QByteArray& data) {
    const QByteArray padded = paddedTable(data);
    std::vector<quint32> words(static_cast<size_t>(padded.size() / 4));
    qFromBigEndian<quint32>(padded.constData(), static_cast<qsizetype>(words.size()),
                            words.data());
    return std::accumulate(words.cbegin(), words.cend(), quint32{0});
}

/// The tables of a font copied to its file, in the order of their tags; the adjustment of the
/// checksum in "head" zero (the file's own is set when it is written)
std::vector<FontTable> fontTablesOf(const QRawFont& font) {
    std::vector<FontTable> tables;
    for (const char* tag : FONT_TABLES) {
        QByteArray data = font.fontTable(tag);
        if (data.isEmpty()) {
            continue;
        }
        const QByteArray name(tag);
        if (name == "head" && data.size() >= CHECKSUM_ADJUSTMENT_AT + 4) {
            data.replace(CHECKSUM_ADJUSTMENT_AT, 4, QByteArray(4, '\0'));
        }
        tables.emplace_back(name, data);
    }
    std::ranges::sort(tables);
    return tables;
}

/// Whether a font has a table
bool hasTable(const std::vector<FontTable>& tables, const char* tag) {
    return std::ranges::any_of(tables,
                               [tag](const FontTable& table) { return table.first == tag; });
}

/// The header of a font file and the directory of its @p tables; @p cff: its outlines are of
/// CFF
QByteArray fontDirectory(const std::vector<FontTable>& tables, bool cff) {
    const auto count = static_cast<quint16>(tables.size());
    quint16 searchRange = 1;
    quint16 entrySelector = 0;
    while (searchRange * 2 <= count) {
        searchRange = static_cast<quint16>(searchRange * 2);
        ++entrySelector;
    }
    QByteArray file = bigEndian(cff ? CFF_FONT : TRUETYPE_FONT) + bigEndian(count) +
                      bigEndian(static_cast<quint16>(searchRange * TABLE_RECORD_SIZE)) +
                      bigEndian(entrySelector) +
                      bigEndian(static_cast<quint16>((count - searchRange) * TABLE_RECORD_SIZE));
    auto offset = static_cast<quint32>(FONT_HEADER_SIZE + (TABLE_RECORD_SIZE * count));
    for (const auto& [tag, data] : tables) {
        file += tag + bigEndian(fontChecksum(data)) + bigEndian(offset) +
                bigEndian(static_cast<quint32>(data.size()));
        offset += static_cast<quint32>(paddedTable(data).size());
    }
    return file;
}

/// A font as a font file (TrueType or OpenType), built from its tables; empty when it has not
/// the tables of one
/// @param cff Set: the outlines are of CFF (an .otf file)
QByteArray fontFileOf(const QRawFont& font, bool* cff) {
    const std::vector<FontTable> tables = fontTablesOf(font);
    *cff = hasTable(tables, "CFF ") || hasTable(tables, "CFF2");
    if (!hasTable(tables, "head") || !hasTable(tables, "cmap") || !hasTable(tables, "hmtx") ||
        !hasTable(tables, "maxp") || (!hasTable(tables, "glyf") && !*cff)) {
        return {};
    }
    // The header and the directory of the tables, then the tables
    QByteArray file = fontDirectory(tables, *cff);
    qsizetype head = 0;
    for (const auto& [tag, data] : tables) {
        if (tag == "head") {
            head = file.size();
        }
        file += paddedTable(data);
    }
    file.replace(head + CHECKSUM_ADJUSTMENT_AT, 4,
                 bigEndian(static_cast<quint32>(FONT_CHECKSUM_MAGIC - fontChecksum(file))));
    return file;
}

/// Whether a font found for a variant of a family (@p raw) is of that family and of that
/// variant, not another one of the family it would be drawn from
bool isVariantOf(const QRawFont& raw, const QString& family, const FontVariant& variant) {
    return raw.isValid() && raw.familyName().compare(family, Qt::CaseInsensitive) == 0 &&
           (!variant.bold || raw.weight() >= QFont::DemiBold) &&
           (!variant.italic || raw.style() != QFont::StyleNormal);
}

/// Whether the licence of a font lets it go into an e-book (its embedding permissions)
bool isEmbeddable(const QRawFont& raw) {
    const QByteArray os2 = raw.fontTable("OS/2");
    if (os2.size() < EMBEDDING_PERMISSIONS_AT + 2) {
        return false;  // without its permissions: none
    }
    const auto permissions =
        qFromBigEndian<quint16>(QByteArrayView(os2).sliced(EMBEDDING_PERMISSIONS_AT, 2).data());
    return (permissions & FONT_NOT_EMBEDDABLE) == 0;
}

}  // namespace

QString EpubWriter::styleRules(const ParagraphStyle& style) const {
    const double size = styleSize(style.id);
    QStringList rules;
    if (m_book.epub.bookStyles) {
        rules << fontRules(style, size, m_normalSize);
    }
    rules << lookRules(style.properties) << spaceRules(style.properties, size);
    if (isStyleBasedOn(m_book.styles, style.id, QStringLiteral("code"))) {
        rules << QStringLiteral("white-space: pre-wrap");
        if (!m_book.epub.bookStyles) {
            rules << QStringLiteral("font-family: monospace");
        }
    }
    return rules.join(QStringLiteral("; "));
}

QString EpubWriter::styleCss() const {
    QString css = m_fontCss;
    QString body = QStringLiteral("margin: 0; padding: 0");
    if (m_book.epub.bookStyles && !m_book.fontFamily.isEmpty()) {
        body += QStringLiteral("; font-family: ") + cssString(m_book.fontFamily) +
                QStringLiteral(", serif");
    }
    css += QStringLiteral("body { ") + body + QStringLiteral(" }\n");
    css += QStringLiteral(
        "p { margin: 0; }\n"
        "h1, h2, h3, h4, h5, h6 { margin: 0; page-break-after: avoid; break-after: avoid; }\n"
        "img { max-width: 100%; height: auto; }\n"
        "li > p { text-indent: 0; margin-left: 0; }\n"
        "ol.marks, ul.marks { list-style: none; }\n"
        ".list-mark { display: inline-block; min-width: 1.5em; margin-left: -1.5em; }\n"
        "table { border-collapse: collapse; margin-top: 0.5em; margin-bottom: 0.5em; }\n"
        "td, th { padding: 0.2em 0.4em; vertical-align: top; text-align: left; }\n"
        "td > p, th > p { text-indent: 0; }\n"
        ".scene-break { text-align: center; text-indent: 0; margin: 1em 0; }\n"
        "hr.scene-break { width: 30%; margin: 1em auto; border: 0; border-top: 1px solid "
        "currentColor; }\n"
        ".page-break { page-break-after: always; break-after: page; }\n"
        ".figure-list { list-style: none; padding: 0; margin: 0; }\n"
        "a.noteref { text-decoration: none; }\n"
        "hr.notes { width: 25%; margin: 1.5em 0 0.5em 0; border: 0; border-top: 1px solid "
        "currentColor; }\n"
        ".note, .endnotes { font-size: 0.85em; }\n"
        ".note p, .endnotes p { text-indent: 0; }\n"
        ".endnotes ol { list-style: none; padding: 0; margin: 0; }\n"
        "nav ol { list-style: none; padding-left: 1.5em; margin: 0; }\n"
        "nav > ol { padding-left: 0; }\n"
        ".cover { margin: 0; padding: 0; text-align: center; }\n"
        ".cover img { max-height: 100%; }\n");
    for (const ParagraphStyle& style : m_book.styles.styles()) {
        const QString rules = styleRules(style);
        if (!rules.isEmpty()) {
            css += QLatin1Char('.') + xmlName(QStringLiteral("s-"), style.id) +
                   QStringLiteral(" { ") + rules + QStringLiteral(" }\n");
        }
    }
    return css;
}

void EpubWriter::addFonts() {
    if (!m_book.epub.embedFont) {
        return;
    }
    const QString family = m_book.fontFamily.isEmpty() ? QFont().family() : m_book.fontFamily;
    // A font of the system's own windows (".AppleSystemUIFont" of macOS) is not for books: its
    // licence keeps it in the system, and its file names another family
    if (QFontDatabase::isPrivateFamily(family)) {
        m_fontNotEmbedded = true;
        return;
    }
    // Without the regular one, the reader's own font; a variant missing is drawn from another
    // of the family's, as the reader will
    QSet<QByteArray> written;
    for (const FontVariant& variant : FONT_VARIANTS) {
        if (!addFont(family, variant, written) && !variant.bold && !variant.italic) {
            m_fontNotEmbedded = true;
            return;
        }
    }
}

bool EpubWriter::addFont(const QString& family, const FontVariant& variant,
                         QSet<QByteArray>& written) {
    QFont font(family);
    font.setWeight(variant.bold ? QFont::Bold : QFont::Normal);
    font.setItalic(variant.italic);
    const QRawFont raw = QRawFont::fromFont(font);
    if (!isVariantOf(raw, family, variant)) {
        return false;
    }
    // The licence of the font: the regular one's is the family's
    if (!isEmbeddable(raw)) {
        m_fontNotEmbedded = true;
        return false;
    }
    bool cff = false;
    const QByteArray data = fontFileOf(raw, &cff);
    if (data.isEmpty() || written.contains(data)) {
        return false;
    }
    written.insert(data);
    const QString file = QStringLiteral("fonts/") + xmlName(QString(), family) +
                         QLatin1Char('-') + QLatin1String(variant.name) +
                         (cff ? QStringLiteral(".otf") : QStringLiteral(".ttf"));
    m_files.emplace_back(file, data);
    m_resources.push_back(
        {.id = QStringLiteral("font-") + QLatin1String(variant.name),
         .href = file,
         .mediaType = cff ? QStringLiteral("font/otf") : QStringLiteral("font/ttf"),
         .properties = QString()});
    m_fontCss += QStringLiteral("@font-face { font-family: ") + cssString(family) +
                 QStringLiteral("; font-weight: ") +
                 (variant.bold ? QStringLiteral("bold") : QStringLiteral("normal")) +
                 QStringLiteral("; font-style: ") +
                 (variant.italic ? QStringLiteral("italic") : QStringLiteral("normal")) +
                 QStringLiteral("; src: url(\"../") + file + QStringLiteral("\"); }\n");
    return true;
}

}  // namespace kalahari::editor::exporting::epub
