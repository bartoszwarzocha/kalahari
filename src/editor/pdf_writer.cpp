// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file pdf_writer.cpp
/// @brief Export of a book to a PDF document: the pages of the page view (BookPages) drawn by
///        Qt's PDF writer, then the bookmarks, the links inside the book, the comments and the
///        way the reader shows the pages added to the file as an incremental update (the file
///        Qt writes stays as it is, the new objects follow it)

#include "kalahari/editor/detail/book_export_internal.h"

#include <kalahari/core/ascii_characters.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/book_pages.h>
#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/render_context.h>

#include <QBuffer>
#include <QByteArray>
#include <QByteArrayView>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QTimeZone>
#include <QtGlobal>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The writer's dots per inch: of the pictures of the images (the text and the lines do not
/// depend on it), as print shops want them
constexpr int PDF_RESOLUTION = 300;

/// The icon of a comment, in points
constexpr double COMMENT_ICON = 16.0;

/// The headings deeper than this have their bookmarks closed
constexpr int OPEN_BOOKMARK_DEPTH = 2;

/// The share of the layout in the progress of the work, in percent
constexpr int LAYOUT_SHARE = 50;

/// The share of the pages in the progress of the work, in percent; the update of the file has
/// the rest
constexpr int PAGES_SHARE = 45;

/// The digits of an offset in the cross-reference table of PDF
constexpr int XREF_OFFSET_DIGITS = 10;

/// The bytes of an entry of the cross-reference table of PDF ("0000000017 00000 n \n")
constexpr int XREF_ENTRY_SIZE = 20;

/// Where the type of an entry of the cross-reference table is ('n': an object in use)
constexpr int XREF_TYPE_AT = 17;

/// @brief A text string of PDF: UTF-16BE with its byte order mark, in hex
QByteArray pdfText(const QString& text) {
    QByteArray hex("<FEFF");
    for (const QChar ch : text) {
        hex += QByteArray::number(ch.unicode(), core::HEXADECIMAL_BASE)
                   .rightJustified(4, '0')
                   .toUpper();
    }
    return hex + '>';
}

/// @brief A number of PDF: at most three decimals, without an exponent
QByteArray pdfNumber(double value) {
    QByteArray text = QByteArray::number(value, 'f', 3);
    while (text.contains('.') && (text.endsWith('0') || text.endsWith('.'))) {
        text.chop(1);
    }
    return text == "-0" ? QByteArray("0") : text;
}

/// @brief A date of PDF, in UTC
QByteArray pdfDate(const QDateTime& date) {
    return "(D:" + date.toUTC().toString(QStringLiteral("yyyyMMddHHmmss")).toLatin1() + "Z)";
}

/// @brief A color of PDF: its red, green and blue from 0 to 1
QByteArray pdfColor(const QColor& color) {
    return '[' + pdfNumber(color.redF()) + ' ' + pdfNumber(color.greenF()) + ' ' +
           pdfNumber(color.blueF()) + ']';
}

/// @brief What an update needs of a PDF file that Qt wrote
struct PdfFile {
    qint64 crossReferences = 0;         ///< Where its cross-reference section starts
    std::map<int, qint64> offsets;      ///< Where each of its objects starts
    int size = 0;                       ///< Its objects
    int root = 0;                       ///< Its catalog
    int info = 0;                       ///< Its information; 0: none
    QByteArray id;                      ///< Its identifier ("/ID [...]"); empty: none
    QByteArray catalog;                 ///< The body of its catalog
    std::vector<int> pages;             ///< Its pages, in order
    std::vector<int> annotationArrays;  ///< The array of the annotations of each of its pages
};

/// @brief The body of object @p number of a PDF file whose objects start at @p offsets, between
///        "obj" and "endobj" (not a stream)
std::optional<QByteArray> pdfObject(const QByteArray& file, const std::map<int, qint64>& offsets,
                                    int number) {
    const auto found = offsets.find(number);
    if (found == offsets.end()) {
        return std::nullopt;
    }
    const qsizetype start = file.indexOf("obj", found->second);
    const qsizetype end = start < 0 ? -1 : file.indexOf("endobj", start);
    if (end < 0) {
        return std::nullopt;
    }
    return file.mid(start + 3, end - start - 3).trimmed();
}

/// @brief Reads what an update needs of a PDF file that Qt wrote: the trailer, the catalog,
///        the pages in order and the array of the annotations each page of Qt has
class PdfReader {
public:
    explicit PdfReader(QByteArray file) : m_file(std::move(file)) {}

    /// @brief The file read; std::nullopt: not one this reader understands
    std::optional<PdfFile> read() {
        const qsizetype start = m_file.lastIndexOf("startxref");
        if (start < 0) {
            return std::nullopt;
        }
        static const QRegularExpression number(QStringLiteral("startxref\\s+(\\d+)"));
        const QRegularExpressionMatch found =
            number.match(QString::fromLatin1(m_file.mid(start, 64)));
        if (!found.hasMatch()) {
            return std::nullopt;
        }
        m_read.crossReferences = found.captured(1).toLongLong();
        if (!readCrossReferences() || !readTrailer(start) || !readPages()) {
            return std::nullopt;
        }
        return std::move(m_read);
    }

private:
    /// @brief Read the cross-reference section of the file (one, as Qt writes it)
    bool readCrossReferences() {
        qsizetype at = m_read.crossReferences;
        if (!m_file.mid(at, 4).startsWith("xref")) {
            return false;
        }
        at = m_file.indexOf('\n', at) + 1;
        static const QRegularExpression head(QStringLiteral("^(\\d+)\\s+(\\d+)\\s*$"));
        while (at > 0 && at < m_file.size() &&
               !QByteArrayView(m_file).sliced(at).startsWith("trailer")) {
            const qsizetype lineEnd = m_file.indexOf('\n', at);
            if (lineEnd < 0) {
                return false;
            }
            const QRegularExpressionMatch subsection =
                head.match(QString::fromLatin1(m_file.mid(at, lineEnd - at)).trimmed());
            if (!subsection.hasMatch()) {
                return false;
            }
            const int first = subsection.captured(1).toInt();
            const int count = subsection.captured(2).toInt();
            at = lineEnd + 1;
            for (int i = 0; i < count; ++i) {
                const QByteArray entry = m_file.mid(at, XREF_ENTRY_SIZE);
                if (entry.size() <= XREF_TYPE_AT) {
                    return false;
                }
                if (entry.at(XREF_TYPE_AT) == 'n') {
                    m_read.offsets[first + i] = entry.left(XREF_OFFSET_DIGITS).toLongLong();
                }
                at += XREF_ENTRY_SIZE;
            }
        }
        return true;
    }

    /// @brief Read the trailer of the file, which ends at @p end: the objects, the catalog,
    ///        the information and the identifier
    bool readTrailer(qsizetype end) {
        const qsizetype trailer = m_file.indexOf("trailer", m_read.crossReferences);
        if (trailer < 0) {
            return false;
        }
        const QString dictionary = QString::fromLatin1(m_file.mid(trailer, end - trailer));
        static const QRegularExpression size(QStringLiteral("/Size\\s+(\\d+)"));
        static const QRegularExpression root(QStringLiteral("/Root\\s+(\\d+)\\s+\\d+\\s+R"));
        static const QRegularExpression info(QStringLiteral("/Info\\s+(\\d+)\\s+\\d+\\s+R"));
        static const QRegularExpression id(QStringLiteral("/ID\\s*\\[[^\\]]*\\]"));
        const QRegularExpressionMatch sizeMatch = size.match(dictionary);
        const QRegularExpressionMatch rootMatch = root.match(dictionary);
        if (!sizeMatch.hasMatch() || !rootMatch.hasMatch()) {
            return false;
        }
        m_read.size = sizeMatch.captured(1).toInt();
        m_read.root = rootMatch.captured(1).toInt();
        if (const QRegularExpressionMatch infoMatch = info.match(dictionary);
            infoMatch.hasMatch()) {
            m_read.info = infoMatch.captured(1).toInt();
        }
        if (const QRegularExpressionMatch idMatch = id.match(dictionary); idMatch.hasMatch()) {
            m_read.id = idMatch.captured(0).toLatin1();
        }
        return true;
    }

    /// @brief Read the pages in order, each with the array of its annotations
    bool readPages() {
        const std::optional<QByteArray> catalog = object(m_read.root);
        if (!catalog) {
            return false;
        }
        static const QRegularExpression pages(QStringLiteral("/Pages\\s+(\\d+)\\s+\\d+\\s+R"));
        const QRegularExpressionMatch pagesMatch = pages.match(QString::fromLatin1(*catalog));
        if (!pagesMatch.hasMatch()) {
            return false;
        }
        m_read.catalog = *catalog;
        const std::optional<QByteArray> tree = object(pagesMatch.captured(1).toInt());
        if (!tree) {
            return false;
        }
        const qsizetype kidsAt = tree->indexOf("/Kids");
        const qsizetype open = tree->indexOf('[', kidsAt);
        const qsizetype close = tree->indexOf(']', open);
        if (kidsAt < 0 || open < 0 || close < 0) {
            return false;
        }
        static const QRegularExpression reference(QStringLiteral("(\\d+)\\s+\\d+\\s+R"));
        static const QRegularExpression annots(QStringLiteral("/Annots\\s+(\\d+)\\s+\\d+\\s+R"));
        const QString kids = QString::fromLatin1(tree->mid(open + 1, close - open - 1));
        for (auto it = reference.globalMatch(kids); it.hasNext();) {
            const int page = it.next().captured(1).toInt();
            const std::optional<QByteArray> body = object(page);
            const QRegularExpressionMatch annotsMatch =
                body ? annots.match(QString::fromLatin1(*body)) : QRegularExpressionMatch();
            if (!annotsMatch.hasMatch()) {
                return false;  // Qt gives each page its array of annotations
            }
            m_read.pages.push_back(page);
            m_read.annotationArrays.push_back(annotsMatch.captured(1).toInt());
        }
        return !m_read.pages.empty();
    }

    /// @brief The body of an object of the file (pdfObject())
    [[nodiscard]] std::optional<QByteArray> object(int number) const {
        return pdfObject(m_file, m_read.offsets, number);
    }

    QByteArray m_file;
    PdfFile m_read;
};

/// @brief The objects added to a PDF file that Qt wrote, and the file with them
///
/// Objects replaced (the catalog, the arrays of the annotations of the pages) and added follow
/// the file with their own cross-reference section, which points to the file's (/Prev): the
/// file's bytes stay as they are.
class PdfUpdate {
public:
    explicit PdfUpdate(QByteArray file) : m_file(std::move(file)) {}

    /// @brief The bytes of the file, with what finish() added
    [[nodiscard]] const QByteArray& file() const { return m_file; }

    /// @brief Read the file; false when it is not one PdfReader understands
    bool read() {
        std::optional<PdfFile> read = PdfReader(m_file).read();
        if (!read) {
            return false;
        }
        m_read = std::move(*read);
        return true;
    }

    /// @brief The pages of the file
    [[nodiscard]] int pageCount() const { return static_cast<int>(m_read.pages.size()); }

    /// @brief A reference to the object of a page
    [[nodiscard]] QByteArray pageReference(int page) const {
        return QByteArray::number(m_read.pages[static_cast<size_t>(page)]) + " 0 R";
    }

    /// @brief The number the next object added gets
    [[nodiscard]] int nextObject() const { return m_read.size + static_cast<int>(m_added.size()); }

    /// @brief Add an object (its body without "obj" and "endobj"); its number
    int add(const QByteArray& body) {
        const int number = nextObject();
        m_added.push_back(body);
        return number;
    }

    /// @brief Add an annotation to a page
    void annotate(int page, int annotation) {
        m_annotations[page].push_back(annotation);
    }

    /// @brief Entries added to the catalog (bookmarks, the layout of the pages, the language)
    void addToCatalog(const QByteArray& entries) { m_catalogEntries += entries; }

    /// @brief Write the update after the file
    bool finish() {
        const std::optional<std::map<int, QByteArray>> replaced = replacedObjects();
        if (!replaced) {
            return false;
        }
        if (replaced->empty() && m_added.empty()) {
            return true;  // nothing to add
        }
        std::map<int, qint64> offsets;
        if (!m_file.endsWith('\n')) {
            m_file += '\n';
        }
        const auto write = [&](int number, const QByteArray& body) {
            offsets[number] = m_file.size();
            m_file += QByteArray::number(number) + " 0 obj\n" + body + "\nendobj\n";
        };
        for (const auto& [number, body] : *replaced) {
            write(number, body);
        }
        for (size_t i = 0; i < m_added.size(); ++i) {
            write(m_read.size + static_cast<int>(i), m_added[i]);
        }
        const qint64 xref = m_file.size();
        writeCrossReferences(offsets);
        writeTrailer(xref);
        return true;
    }

private:
    /// @brief The objects the update replaces: the catalog with its entries added, the arrays
    ///        of the annotations of the pages with theirs; std::nullopt: one is not readable
    [[nodiscard]] std::optional<std::map<int, QByteArray>> replacedObjects() const {
        std::map<int, QByteArray> replaced;
        if (!m_catalogEntries.isEmpty()) {
            const qsizetype end = m_read.catalog.lastIndexOf(">>");
            if (end < 0) {
                return std::nullopt;
            }
            replaced[m_read.root] = m_read.catalog.left(end) + m_catalogEntries + ">>";
        }
        for (const auto& [page, annotations] : m_annotations) {
            const int array = m_read.annotationArrays[static_cast<size_t>(page)];
            const std::optional<QByteArray> old = pdfObject(m_file, m_read.offsets, array);
            QByteArray content = old ? *old : QByteArray("[]");
            const qsizetype close = content.lastIndexOf(']');
            if (close < 0) {
                return std::nullopt;
            }
            content.truncate(close);
            for (const int annotation : annotations) {
                content += ' ' + QByteArray::number(annotation) + " 0 R";
            }
            replaced[array] = content + " ]";
        }
        return replaced;
    }

    /// @brief The cross-references of the objects written, in runs of consecutive numbers
    void writeCrossReferences(const std::map<int, qint64>& offsets) {
        m_file += "xref\n";
        for (auto it = offsets.cbegin(); it != offsets.cend();) {
            auto end = it;
            int last = it->first;
            while (std::next(end) != offsets.cend() && std::next(end)->first == last + 1) {
                ++end;
                ++last;
            }
            m_file += QByteArray::number(it->first) + ' ' +
                      QByteArray::number(last - it->first + 1) + '\n';
            for (auto entry = it; entry != std::next(end); ++entry) {
                m_file += QByteArray::number(entry->second).rightJustified(XREF_OFFSET_DIGITS, '0') +
                          " 00000 n \n";
            }
            it = std::next(end);
        }
    }

    /// @brief The trailer of the update, its cross-reference section at @p xref
    void writeTrailer(qint64 xref) {
        m_file += "trailer\n<<\n/Size " + QByteArray::number(nextObject()) + "\n/Root " +
                  QByteArray::number(m_read.root) + " 0 R\n";
        if (m_read.info > 0) {
            m_file += "/Info " + QByteArray::number(m_read.info) + " 0 R\n";
        }
        if (!m_read.id.isEmpty()) {
            m_file += m_read.id + '\n';
        }
        m_file += "/Prev " + QByteArray::number(m_read.crossReferences) + "\n>>\nstartxref\n" +
                  QByteArray::number(xref) + "\n%%EOF\n";
    }

    QByteArray m_file;
    PdfFile m_read;  ///< What the update needs of the file
    QByteArray m_catalogEntries;
    std::map<int, std::vector<int>> m_annotations;  ///< Page, the annotations added to it
    std::vector<QByteArray> m_added;
};

/// @brief A place of a page as a destination of PDF: its top left, in the PDF's points (from
///        the bottom of the page)
QByteArray destination(const PdfUpdate& update, const PagePlace& place, double pageHeight) {
    return '[' + update.pageReference(place.page) + " /XYZ " + pdfNumber(place.point.x()) + ' ' +
           pdfNumber(pageHeight - place.point.y()) + " null]";
}

/// @brief A rectangle of a page in the PDF's points (from the bottom of the page)
QByteArray pdfRect(const QRectF& rect, double pageHeight) {
    return '[' + pdfNumber(rect.left()) + ' ' + pdfNumber(pageHeight - rect.bottom()) + ' ' +
           pdfNumber(rect.right()) + ' ' + pdfNumber(pageHeight - rect.top()) + ']';
}

/// @brief A bookmark of a heading in the tree of the bookmarks
struct Bookmark {
    int object = 0;
    int parent = -1;     ///< Index of the parent bookmark; -1: the root
    int depth = 0;
    size_t heading = 0;  ///< Of the headings
    std::vector<int> children;
};

/// @brief The bookmarks of the headings on the pages, a tree by their levels; their objects
///        from @p firstObject
std::vector<Bookmark> bookmarksOf(const std::vector<PageHeading>& headings, int pageCount,
                                  int firstObject) {
    std::vector<Bookmark> bookmarks;
    std::vector<std::pair<int, int>> open;  // level, bookmark of the headings above
    int next = firstObject;
    for (size_t i = 0; i < headings.size(); ++i) {
        const PageHeading& heading = headings[i];
        if (heading.place.page < 0 || heading.place.page >= pageCount || heading.text.isEmpty()) {
            continue;
        }
        while (!open.empty() && open.back().first >= heading.level) {
            open.pop_back();
        }
        Bookmark bookmark;
        bookmark.object = next++;
        bookmark.parent = open.empty() ? -1 : open.back().second;
        bookmark.depth = static_cast<int>(open.size());
        bookmark.heading = i;
        const int index = static_cast<int>(bookmarks.size());
        if (bookmark.parent >= 0) {
            bookmarks[static_cast<size_t>(bookmark.parent)].children.push_back(index);
        }
        bookmarks.push_back(bookmark);
        open.emplace_back(heading.level, index);
    }
    return bookmarks;
}

/// @brief The visible descendants of each bookmark: the children of an open one count
std::vector<int> visibleCounts(const std::vector<Bookmark>& bookmarks) {
    std::vector<int> visible(bookmarks.size(), 0);
    for (size_t i = bookmarks.size(); i-- > 0;) {
        for (const int child : bookmarks[i].children) {
            const auto at = static_cast<size_t>(child);
            const bool childOpen = bookmarks[at].depth < OPEN_BOOKMARK_DEPTH;
            visible[i] += 1 + (childOpen ? visible[at] : 0);
        }
    }
    return visible;
}

/// @brief A reference to the object of a bookmark
QByteArray bookmarkReference(const std::vector<Bookmark>& bookmarks, int index) {
    return QByteArray::number(bookmarks[static_cast<size_t>(index)].object) + " 0 R";
}

/// @brief The object of the bookmark @p index (its siblings: of its level under its parent)
QByteArray bookmarkObject(const std::vector<Bookmark>& bookmarks,
                          const std::vector<int>& siblings, size_t index, int visible,
                          const QByteArray& parent, const QByteArray& title,
                          const QByteArray& target) {
    const Bookmark& bookmark = bookmarks[index];
    const auto at = std::ranges::find(siblings, static_cast<int>(index));
    QByteArray body = "<<\n/Title " + title + "\n/Parent " + parent + "\n";
    if (at != siblings.cbegin()) {
        body += "/Prev " + bookmarkReference(bookmarks, *std::prev(at)) + '\n';
    }
    if (std::next(at) != siblings.cend()) {
        body += "/Next " + bookmarkReference(bookmarks, *std::next(at)) + '\n';
    }
    if (!bookmark.children.empty()) {
        const int count = bookmark.depth < OPEN_BOOKMARK_DEPTH
                              ? visible
                              : -static_cast<int>(bookmark.children.size());
        body += "/First " + bookmarkReference(bookmarks, bookmark.children.front()) +
                "\n/Last " + bookmarkReference(bookmarks, bookmark.children.back()) +
                "\n/Count " + QByteArray::number(count) + '\n';
    }
    return body + "/Dest " + target + "\n>>";
}

/// @brief The bookmarks of the headings, a tree by their levels
void addBookmarks(PdfUpdate& update, const std::vector<PageHeading>& headings, double pageHeight) {
    // The root of the outlines first
    const std::vector<Bookmark> bookmarks =
        bookmarksOf(headings, update.pageCount(), update.nextObject() + 1);
    if (bookmarks.empty()) {
        return;
    }
    std::vector<int> topLevel;
    for (size_t i = 0; i < bookmarks.size(); ++i) {
        if (bookmarks[i].parent < 0) {
            topLevel.push_back(static_cast<int>(i));
        }
    }
    const std::vector<int> visible = visibleCounts(bookmarks);
    int total = 0;
    for (const int index : topLevel) {
        const auto at = static_cast<size_t>(index);
        total += 1 + (bookmarks[at].depth < OPEN_BOOKMARK_DEPTH ? visible[at] : 0);
    }
    const int root = update.add("<<\n/Type /Outlines\n/First " +
                                bookmarkReference(bookmarks, topLevel.front()) + "\n/Last " +
                                bookmarkReference(bookmarks, topLevel.back()) + "\n/Count " +
                                QByteArray::number(total) + "\n>>");
    const QByteArray rootReference = QByteArray::number(root) + " 0 R";
    for (size_t i = 0; i < bookmarks.size(); ++i) {
        const Bookmark& bookmark = bookmarks[i];
        const bool top = bookmark.parent < 0;
        const PageHeading& heading = headings[bookmark.heading];
        update.add(bookmarkObject(
            bookmarks, top ? topLevel : bookmarks[static_cast<size_t>(bookmark.parent)].children,
            i, visible[i], top ? rootReference : bookmarkReference(bookmarks, bookmark.parent),
            pdfText(heading.text), destination(update, heading.place, pageHeight)));
    }
    update.addToCatalog("/Outlines " + QByteArray::number(root) + " 0 R\n/PageMode /UseOutlines\n");
}

/// @brief The comment of PDF of an annotation: a note beside its fragment, with its author,
///        its date and its kind's color
QByteArray commentObject(const BookExport& book, const PageComment& comment, double pageHeight,
                         bool archive) {
    const Annotation& annotation = comment.annotation;
    const EditorColors::AnnotationColors& colors = book.colors.annotations(EditorColorMode::Light);
    const QColor& color = colors.of(annotation.kind);
    QString text = annotation.text;
    const QString label = book.annotationLabels.value(annotation.kind);
    if (!label.isEmpty()) {
        text = label + QStringLiteral(": ") + text;
    }
    const QRectF icon(comment.point.x(), comment.point.y() - COMMENT_ICON, COMMENT_ICON,
                      COMMENT_ICON);
    QByteArray body =
        "<<\n/Type /Annot\n/Subtype /Text\n/Rect " + pdfRect(icon, pageHeight) + "\n/Contents " +
        pdfText(text) + "\n/Name /" +
        (annotation.kind == AnnotationKind::Note ? QByteArray("Note") : QByteArray("Comment")) +
        "\n/Open false\n";
    if (!annotation.author.isEmpty()) {
        body += "/T " + pdfText(annotation.author) + '\n';
    }
    if (annotation.created.isValid()) {
        body += "/M " + pdfDate(annotation.created) + '\n';
    }
    if (color.isValid()) {
        body += "/C " + pdfColor(color) + '\n';
    }
    if (archive) {
        body += "/F 4\n";  // PDF/A: printed with the page, never hidden
    }
    return body + ">>";
}

/// @brief A problem of the export that is not one of a file: its line; false
bool otherProblem(ExportProblem* problem, const QString& line) {
    problem->kind = ExportProblem::Kind::Other;
    problem->lines << line;
    return false;
}

/// @brief The version of PDF of the file: PDF/A-1b to archive, PDF/X-4 for a print shop (Qt
///        6.8 and later), PDF 1.6 else
void setPdfVersion(QPdfWriter& writer, PdfPurpose purpose) {
    switch (purpose) {
        case PdfPurpose::Archive:
            writer.setPdfVersion(QPagedPaintDevice::PdfVersion_A1b);
            break;
        case PdfPurpose::PrintShop:
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
            writer.setPdfVersion(QPagedPaintDevice::PdfVersion_X4);
#endif
            break;
        case PdfPurpose::Reading:
            writer.setPdfVersion(QPagedPaintDevice::PdfVersion_1_6);
            break;
    }
}

/// @brief Draw the pages of the book into @p data with Qt's PDF writer
/// @return false when the writer cannot start
bool paintPages(const BookExport& book, const BookPages& pages, QByteArray& data,
                const ExportProgress& progress) {
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    QPdfWriter writer(&buffer);
    writer.setResolution(PDF_RESOLUTION);
    writer.setCreator(QStringLiteral("Kalahari"));
    writer.setTitle(book.title);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    writer.setAuthor(book.author);
    if (book.pdf.grayscale) {
        writer.setColorModel(QPdfWriter::ColorModel::Grayscale);
    }
#endif
    setPdfVersion(writer, book.pdf.purpose);
    const QSizeF size = pages.pageSize();
    QPageLayout layout(QPageSize(size, QPageSize::Point, QString(), QPageSize::ExactMatch),
                       QPageLayout::Portrait, QMarginsF(), QPageLayout::Point);
    layout.setMode(QPageLayout::FullPageMode);
    writer.setPageLayout(layout);

    QPainter painter;
    if (!painter.begin(&writer)) {
        return false;
    }
    const double scale = static_cast<double>(PDF_RESOLUTION) / POINTS_PER_INCH;
    const int count = pages.pageCount();
    for (int page = 0; page < count; ++page) {
        if (page > 0) {
            writer.newPage();
        }
        painter.save();
        painter.scale(scale, scale);
        pages.paint(&painter, page);
        painter.restore();
        if (progress) {
            progress(LAYOUT_SHARE + (PAGES_SHARE * (page + 1) / std::max(1, count)));
        }
    }
    painter.end();
    return true;
}

/// @brief The links inside the book: to the headings and to the numbers of the captions
void addLinks(PdfUpdate& update, const BookPages& pages, double pageHeight, bool archive) {
    for (const PageLink& link : pages.links()) {
        if (link.target.page < 0 || link.page >= update.pageCount()) {
            continue;
        }
        QByteArray body = "<<\n/Type /Annot\n/Subtype /Link\n/Rect " +
                          pdfRect(link.rect, pageHeight) + "\n/Border [0 0 0]\n/Dest " +
                          destination(update, link.target, pageHeight) + '\n';
        if (archive) {
            body += "/F 4\n";
        }
        update.annotate(link.page, update.add(body + ">>"));
    }
}

/// @brief The annotations of the texts as comments of PDF
void addComments(PdfUpdate& update, const BookExport& book, const BookPages& pages,
                 double pageHeight, bool archive) {
    for (const PageComment& comment : pages.comments()) {
        if (comment.page >= 0 && comment.page < update.pageCount()) {
            update.annotate(comment.page,
                            update.add(commentObject(book, comment, pageHeight, archive)));
        }
    }
}

/// @brief How the reader shows the pages (the first page alone on the right, then the pages
///        in pairs: PDF 1.4 of PDF/A-1 has the columns, PDF 1.5 the pages), and the language
void addViewing(PdfUpdate& update, const BookExport& book, bool archive) {
    if (book.pdf.facingPages) {
        update.addToCatalog(archive ? QByteArray("/PageLayout /TwoColumnRight\n")
                                    : QByteArray("/PageLayout /TwoPageRight\n"));
    }
    static const QRegularExpression languageTag(
        QStringLiteral("^[A-Za-z]{2,8}(-[A-Za-z0-9]{1,8})*$"));
    if (languageTag.match(book.language).hasMatch()) {
        update.addToCatalog("/Lang (" + book.language.toLatin1() + ")\n");
    }
}

}  // namespace

bool pdfPurposeSupported(PdfPurpose purpose) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    Q_UNUSED(purpose)
    return true;
#else
    return purpose != PdfPurpose::PrintShop;
#endif
}

bool pdfGrayscaleSupported() {
    // Qt's QT_VERSION_CHECK shifts int numbers
    // NOLINTNEXTLINE(hicpp-signed-bitwise)
    return QT_VERSION >= QT_VERSION_CHECK(6, 8, 0);
}

bool exportPdf(const BookExport& book, const QString& path, const ExportProgress& progress,
               ExportResult* result, ExportProblem* problem) {
    const PdfOptions& options = book.pdf;
    const bool printShop = options.purpose == PdfPurpose::PrintShop;
    const bool archive = options.purpose == PdfPurpose::Archive;
    if (!pdfPurposeSupported(options.purpose)) {
        return otherProblem(problem,
                            QStringLiteral("PDF/X-4 needs Qt 6.8 or later (the program runs with "
                                           "Qt %1)")
                                .arg(QString::fromLatin1(qVersion())));
    }

    // The pages, laid out as the page view does: a file for a print shop without links
    BookPages pages(book, BookPages::Options{!printShop});
    pages.layOut([&progress](int percent) {
        if (progress) {
            progress(percent * LAYOUT_SHARE / PROGRESS_DONE);
        }
    });
    QByteArray data;
    if (!paintPages(book, pages, data, progress)) {
        return otherProblem(problem, QStringLiteral("%1: the PDF writer cannot start").arg(path));
    }

    // The bookmarks, the links inside the book, the comments, the pages in pairs, the language
    PdfUpdate update(std::move(data));
    if (!update.read() || update.pageCount() != pages.pageCount()) {
        return otherProblem(problem,
                            QStringLiteral("%1: the PDF Qt wrote cannot be read").arg(path));
    }
    const double pageHeight = pages.pageSize().height();
    if (options.bookmarks) {
        addBookmarks(update, pages.headings(), pageHeight);
    }
    if (!printShop) {
        addLinks(update, pages, pageHeight, archive);
    }
    if (!printShop && book.annotationsAsComments) {
        addComments(update, book, pages, pageHeight, archive);
    }
    addViewing(update, book, archive);
    if (!update.finish()) {
        return otherProblem(problem,
                            QStringLiteral("%1: the PDF Qt wrote cannot be updated").arg(path));
    }
    if (!exporting::writeExportFile(path, update.file(), problem)) {
        return false;
    }
    if (progress) {
        progress(PROGRESS_DONE);
    }
    result->file = path;
    result->images = pages.images() - pages.missingImages();
    result->missingImages = pages.missingImages();
    return true;
}

}  // namespace kalahari::editor
