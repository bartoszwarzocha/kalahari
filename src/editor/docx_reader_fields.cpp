// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader_fields.cpp
/// @brief Import of a Word document (DOCX): its fields, what each becomes, the fields open at
///        the place being read

#include <kalahari/editor/book_import.h>
#include <kalahari/editor/detail/docx_reader_internal.h>

#include <QChar>
#include <QHash>
#include <QLatin1Char>
#include <QLatin1String>
#include <QRegularExpression>
#include <QString>

#include <algorithm>
#include <iterator>
#include <ranges>
#include <utility>

namespace kalahari::editor::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

/// A field of KML of its type and format
FieldKind kmlField(const QString& type, const QString& format = QString()) {
    return {.type = FieldKind::Type::KmlField, .value = type, .format = format};
}

/// The format of a page's number of an instruction: "I", "i"; empty: Arabic numerals
QString pageNumberFormatOf(const QString& instruction) {
    if (instruction.contains("\\* ROMAN"_L1)) {
        return QStringLiteral("I");
    }
    if (instruction.contains("\\* roman"_L1)) {
        return QStringLiteral("i");
    }
    return {};
}

/// The field of a link's instruction (HYPERLINK "address"); a link to a place in the document
/// stays text
FieldKind linkFieldOf(const QString& instruction) {
    static const QRegularExpression address(QStringLiteral("HYPERLINK\\s+\"([^\"]*)\""),
                                            QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = address.match(instruction);
    if (!match.hasMatch() || instruction.contains("\\l"_L1)) {
        return {};
    }
    return {.type = FieldKind::Type::Link, .value = match.captured(1), .format = QString()};
}

/// The field of a caption's number of its instruction (SEQ Figure)
FieldKind captionFieldOf(const QString& instruction) {
    const QString label = instruction.section(QLatin1Char(' '), 1, 1, QString::SectionSkipEmpty);
    if (label.isEmpty() || label.startsWith(QLatin1Char('\\'))) {
        return {};
    }
    return {.type = FieldKind::Type::CaptionNumber,
            .value = QString(label).replace(QLatin1Char('_'), QLatin1Char(' ')),
            .format = QString()};
}

/// The field of KML of a field of the document's pages, words, properties or dates, of the
/// first word of its instruction ("PAGE")
FieldKind documentFieldOf(const QString& word, const QString& instruction) {
    static const QHash<QString, QString> types{
        {QStringLiteral("PAGE"), QStringLiteral("page")},
        {QStringLiteral("NUMPAGES"), QStringLiteral("pages")},
        {QStringLiteral("SECTIONPAGES"), QStringLiteral("pages")},
        {QStringLiteral("NUMWORDS"), QStringLiteral("words")},
        {QStringLiteral("TITLE"), QStringLiteral("book-title")},
        {QStringLiteral("AUTHOR"), QStringLiteral("author")},
        {QStringLiteral("DATE"), QStringLiteral("date")},
        {QStringLiteral("CREATEDATE"), QStringLiteral("date")},
        {QStringLiteral("SAVEDATE"), QStringLiteral("date")},
        {QStringLiteral("PRINTDATE"), QStringLiteral("date")},
        {QStringLiteral("TIME"), QStringLiteral("date")},
    };
    const QString type = types.value(word);
    if (type.isEmpty()) {
        return {};
    }
    if (word == QLatin1String("TIME")) {
        return kmlField(type, QStringLiteral("time"));
    }
    if (type == QLatin1String("page") || type == QLatin1String("pages")) {
        return kmlField(type, pageNumberFormatOf(instruction));
    }
    if ((type == QLatin1String("book-title") || type == QLatin1String("author")) &&
        instruction.contains("\\* Upper"_L1, Qt::CaseInsensitive)) {
        return kmlField(type, QStringLiteral("upper"));
    }
    return kmlField(type);
}

/// What the field of an instruction ("PAGE \* ROMAN") becomes
FieldKind fieldKindOf(const QString& instruction) {
    const QString text = instruction.trimmed();
    const QString word = text.section(QLatin1Char(' '), 0, 0, QString::SectionSkipEmpty).toUpper();
    if (word == QLatin1String("TOC")) {
        return {.type = FieldKind::Type::Skip, .value = QString(), .format = QString()};
    }
    if (word == QLatin1String("HYPERLINK")) {
        return linkFieldOf(text);
    }
    if (word == QLatin1String("SEQ")) {
        return captionFieldOf(text);
    }
    return documentFieldOf(word, text);
}

}  // namespace

bool OpenField::hidesResult() const {
    return separated &&
           (kind.type == FieldKind::Type::Skip || kind.type == FieldKind::Type::KmlField ||
            kind.type == FieldKind::Type::CaptionNumber);
}

// =============================================================================
// The fields open at the place being read
// =============================================================================

bool RunWriter::skippingResult() const {
    return std::ranges::any_of(m_fields, &OpenField::hidesResult);
}

bool RunWriter::inInstruction() const {
    return std::ranges::any_of(m_fields, [](const OpenField& field) { return !field.separated; });
}

QString RunWriter::fieldLink() const {
    for (const OpenField& field : std::views::reverse(m_fields)) {
        if (field.separated && field.kind.type == FieldKind::Type::Link) {
            return field.kind.value;
        }
    }
    return {};
}

bool RunWriter::addFieldPart(const Node& node, ParagraphState& state,
                             const ImportCharFormat& format) {
    if (node.is("fldChar"_L1)) {
        fieldCharacter(node, state, format);
        return true;
    }
    if (node.is("instrText"_L1)) {
        if (!m_fields.empty() && !m_fields.back().separated) {
            m_fields.back().instruction += node.text;
        }
        return true;
    }
    return false;
}

void RunWriter::fieldCharacter(const Node& node, ParagraphState& state,
                               const ImportCharFormat& format) {
    const QString type = node.attr("fldCharType"_L1);
    if (type == QLatin1String("begin")) {
        m_fields.emplace_back();
    } else if (type == QLatin1String("separate") && !m_fields.empty()) {
        separateField(state, format);
    } else if (type == QLatin1String("end") && !m_fields.empty()) {
        endField(state, format);
    }
}

void RunWriter::separateField(ParagraphState& state, const ImportCharFormat& format) {
    OpenField& field = m_fields.back();
    field.separated = true;
    field.kind = fieldKindOf(field.instruction);
    if (field.kind.type == FieldKind::Type::Skip && !m_tocNoted) {
        ++m_document.omissions[ImportOmission::TableOfContents];
        m_tocNoted = true;
    }
    writeField(field, state, format);
}

void RunWriter::endField(ParagraphState& state, const ImportCharFormat& format) {
    OpenField& field = m_fields.back();
    if (!field.separated) {
        field.kind = fieldKindOf(field.instruction);
        field.separated = true;
        writeField(field, state, format);
    }
    m_fields.pop_back();
    if (m_fields.empty()) {
        m_tocNoted = false;
    }
}

void RunWriter::writeField(OpenField& field, ParagraphState& state,
                           const ImportCharFormat& format) {
    // Only of a field outside the skipped results of others, not in a note
    if (field.written || state.block == nullptr || state.inNote ||
        std::ranges::any_of(m_fields.begin(), std::prev(m_fields.end()),
                            &OpenField::hidesResult)) {
        return;
    }
    ImportRun run;
    run.format = format;
    run.revision = state.revision;
    run.text = field.kind.value;
    if (field.kind.type == FieldKind::Type::KmlField) {
        run.kind = ImportRun::Kind::Field;
        run.field = field.kind.format;
    } else if (field.kind.type == FieldKind::Type::CaptionNumber) {
        run.kind = ImportRun::Kind::CaptionNumber;
    } else {
        return;
    }
    addRun(state, std::move(run));
    field.written = true;
}

bool RunWriter::openSimpleField(const QString& instruction, ParagraphState& state) {
    OpenField field;
    field.instruction = instruction;
    field.kind = fieldKindOf(instruction);
    field.separated = true;
    if (field.kind.type == FieldKind::Type::Skip) {
        return false;
    }
    m_fields.push_back(field);
    writeField(m_fields.back(), state, ImportCharFormat());
    return true;
}

bool RunWriter::startParagraph() {
    m_skipped = false;
    return skippingResult();
}

}  // namespace kalahari::editor::docx
