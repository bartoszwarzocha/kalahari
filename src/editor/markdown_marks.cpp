// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file markdown_marks.cpp
/// @brief Import of Markdown: the text marked before Qt reads it, with what Qt does not read
///        itself (footnotes, a YAML header, hard line breaks, underline) as private characters

#include "kalahari/editor/detail/markdown_marks.h"

#include <QChar>
#include <QHash>
#include <QLatin1Char>
#include <QRegularExpression>
#include <QStringList>

#include <vector>

namespace kalahari::editor::markdown {

namespace {

/// The longest YAML header the reader looks for, in lines
constexpr qsizetype MAX_HEADER_LINES = 50;

/// Whether a line opens or closes a fenced code block (``` or ~~~)
bool isFence(const QString& line) {
    static const QRegularExpression fence(QStringLiteral("^ {0,3}(```|~~~)"));
    return fence.match(line).hasMatch();
}

/// The value of a line of YAML ("title: Szklane miasto"), without its quotation marks
QString yamlValue(const QString& line) {
    QString value = line.section(QLatin1Char(':'), 1).trimmed();
    if (value.size() >= 2 && (value.startsWith(QLatin1Char('"')) || value.startsWith(QLatin1Char('\''))) &&
        value.endsWith(value.at(0))) {
        value = value.mid(1, value.size() - 2);
    }
    return value;
}

/// Whether a match of markedLine() belongs to a code span: its backticks or a span inside it;
/// @p ticks: the backticks of the code span open
bool inCodeSpan(const QRegularExpressionMatch& match, const QString& line, QString& ticks) {
    if (!ticks.isEmpty()) {
        if (match.captured(1) == ticks) {
            ticks.clear();
        }
        return true;
    }
    if (match.captured(1).isEmpty()) {
        return false;
    }
    // A code span opens when its backticks close somewhere after it
    if (line.indexOf(match.captured(1), match.capturedEnd()) >= 0) {
        ticks = match.captured(1);
    }
    return true;
}

/// The mark of a span of markedLine(): of a reference of a footnote, of <u>, </u> or <br>;
/// empty: the span stays (an escaped character, a reference to no footnote)
QString spanMark(const QRegularExpressionMatch& match, const QHash<QString, int>& labels,
                 std::vector<QString>& references) {
    if (!match.captured(2).isEmpty()) {
        return {};  // an escaped character stays
    }
    if (const QString label = match.captured(3); !label.isEmpty()) {
        if (!labels.contains(label)) {
            return {};
        }
        const QString mark =
            QChar(MARK_NOTE_START) + QString::number(references.size()) + QChar(MARK_NOTE_END);
        references.push_back(label);
        return mark;
    }
    if (match.captured(0).startsWith(QLatin1String("<u"), Qt::CaseInsensitive) ||
        match.captured(0).startsWith(QLatin1String("</u"), Qt::CaseInsensitive)) {
        return QChar(match.captured(4).isEmpty() ? MARK_UNDERLINE_START : MARK_UNDERLINE_END);
    }
    return QChar(MARK_LINE_BREAK);
}

/// A line with the marks of its spans outside code spans: the references of the footnotes,
/// <u>, </u> and <br>
QString markedLine(const QString& line, const QHash<QString, int>& labels,
                   std::vector<QString>& references) {
    static const QRegularExpression span(
        QStringLiteral("(`+)|(\\\\.)|\\[\\^([^\\]\\s]+)\\]|<(/?)u>|<br\\s*/?>"),
        QRegularExpression::CaseInsensitiveOption);
    QString result;
    qsizetype from = 0;
    QString codeTicks;
    QRegularExpressionMatchIterator it = span.globalMatch(line);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        if (match.capturedStart() < from || inCodeSpan(match, line, codeTicks)) {
            continue;
        }
        const QString mark = spanMark(match, labels, references);
        if (!mark.isEmpty()) {
            result += line.mid(from, match.capturedStart() - from) + mark;
            from = match.capturedEnd();
        }
    }
    return result + line.mid(from);
}

/// The YAML header of the file: its title, author and language, its lines taken out
void takeYamlHeader(QStringList& lines, MarkedMarkdown& result) {
    if (lines.isEmpty() || lines.front().trimmed() != QLatin1String("---")) {
        return;
    }
    for (qsizetype i = 1; i < lines.size() && i < MAX_HEADER_LINES; ++i) {
        const QString line = lines[i].trimmed();
        if (line != QLatin1String("---") && line != QLatin1String("...")) {
            continue;
        }
        for (qsizetype k = 1; k < i; ++k) {
            const QString key = lines[k].section(QLatin1Char(':'), 0, 0).trimmed().toLower();
            if (key == QLatin1String("title")) {
                result.title = yamlValue(lines[k]);
            } else if (key == QLatin1String("author")) {
                result.author = yamlValue(lines[k]);
            } else if (key == QLatin1String("lang") || key == QLatin1String("language")) {
                result.language = yamlValue(lines[k]).section(QLatin1Char('-'), 0, 0).toLower();
            }
        }
        lines = lines.mid(i + 1);
        return;
    }
}

/// Whether a line is indented as a line of a footnote's text
bool isIndented(const QString& line) {
    return line.startsWith(QStringLiteral("    ")) || line.startsWith(QLatin1Char('\t'));
}

/// Whether the line after @p i goes on with the text of a footnote: indented, or empty with an
/// indented line after it
bool continuesNote(const QStringList& lines, qsizetype i) {
    if (i + 1 >= lines.size()) {
        return false;
    }
    const QString& next = lines[i + 1];
    return isIndented(next) ||
           (next.trimmed().isEmpty() && i + 2 < lines.size() && isIndented(lines[i + 2]));
}

/// The texts of the footnotes, "[^1]: text" and the indented lines after it, by their labels;
/// the other lines stay in @p lines
QHash<QString, QString> takeDefinitions(QStringList& lines) {
    static const QRegularExpression definition(
        QStringLiteral("^ {0,3}\\[\\^([^\\]\\s]+)\\]:\\s?(.*)$"));
    QHash<QString, QString> definitions;
    QStringList body;
    bool fenced = false;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString& line = lines[i];
        if (isFence(line)) {
            fenced = !fenced;
        }
        const QRegularExpressionMatch match =
            fenced ? QRegularExpressionMatch() : definition.match(line);
        if (!match.hasMatch()) {
            body << line;
            continue;
        }
        QStringList note{match.captured(2)};
        for (; continuesNote(lines, i); ++i) {
            note << lines[i + 1].trimmed();
        }
        definitions.insert(match.captured(1), note.join(QLatin1Char('\n')));
    }
    lines = body;
    return definitions;
}

/// A line of a paragraph with its hard line break: a backslash or two spaces at its end, when
/// @p more lines of the paragraph follow it
QString withLineBreak(QString line, bool more) {
    if (!more) {
        return line;
    }
    if (line.endsWith(QLatin1Char('\\')) && !line.endsWith(QStringLiteral("\\\\"))) {
        line.chop(1);
        return line + QChar(MARK_LINE_BREAK);
    }
    if (line.endsWith(QStringLiteral("  ")) && !line.trimmed().isEmpty()) {
        while (line.endsWith(QLatin1Char(' '))) {
            line.chop(1);
        }
        return line + QChar(MARK_LINE_BREAK);
    }
    return line;
}

/// The lines of the text with their marks, outside fenced code blocks
QStringList markedBody(const QStringList& body, const QHash<QString, int>& labels,
                       std::vector<QString>& references, bool& html) {
    static const QRegularExpression starBreak(
        QStringLiteral("^ {0,3}\\*[ \\t]*\\*[ \\t]*\\*[ \\t*]*$"));
    static const QRegularExpression htmlTag(
        QStringLiteral("<(?!/?u>|br\\s*/?>|/?sub>|/?sup>|!--)[a-zA-Z/][^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    QStringList out;
    bool fenced = false;
    for (qsizetype i = 0; i < body.size(); ++i) {
        const QString& line = body[i];
        if (isFence(line)) {
            fenced = !fenced;
            out << line;
        } else if (fenced) {
            out << line;
        } else if (starBreak.match(line).hasMatch()) {
            out << QString() << QString(QChar(MARK_SCENE_BREAK)) << QString();
        } else {
            html = html || htmlTag.match(line).hasMatch();
            const bool more = i + 1 < body.size() && !body[i + 1].trimmed().isEmpty();
            out << withLineBreak(markedLine(line, labels, references), more);
        }
    }
    return out;
}

}  // namespace

MarkedMarkdown marked(const QString& source) {
    MarkedMarkdown result;
    QString text = source;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    text.removeIf(
        [](QChar ch) { return ch.unicode() >= MARK_UNDERLINE_START && ch.unicode() <= LAST_MARK; });
    QStringList lines = text.split(QLatin1Char('\n'));
    takeYamlHeader(lines, result);
    const QHash<QString, QString> definitions = takeDefinitions(lines);

    // The marks
    QHash<QString, int> labels;
    for (auto it = definitions.begin(); it != definitions.end(); ++it) {
        labels.insert(it.key(), 0);
    }
    std::vector<QString> references;
    result.text = markedBody(lines, labels, references, result.html).join(QLatin1Char('\n'));
    for (const QString& label : references) {
        result.notes.push_back(definitions.value(label));
    }
    return result;
}

}  // namespace kalahari::editor::markdown
