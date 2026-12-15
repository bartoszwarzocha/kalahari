// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file markdown_text.cpp
/// @brief Export to Markdown: the text escaped, the destinations of links and the anchors of
///        headings

#include "kalahari/editor/detail/markdown_text.h"

#include <QChar>
#include <QLatin1String>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QString>
#include <QStringList>
#include <QStringView>

namespace kalahari::editor::markdown {

namespace {

/// @brief The characters a backslash keeps from being Markdown anywhere in a text
constexpr QStringView SPECIAL_CHARACTERS(u"\\`*_[]<>~|");

/// @brief The room an escaped text takes more: about one character in so many is escaped
constexpr qsizetype ESCAPED_SHARE = 8;

/// @brief The spaces and tabs at the start of a line
qsizetype leadingSpaces(const QString& line) {
    qsizetype spaces = 0;
    while (spaces < line.size() && (line.at(spaces) == u' ' || line.at(spaces) == u'\t')) {
        ++spaces;
    }
    return spaces;
}

}  // namespace

QString escaped(const QString& text) {
    QString result;
    result.reserve(text.size() + (text.size() / ESCAPED_SHARE));
    for (const QChar ch : text) {
        if (SPECIAL_CHARACTERS.contains(ch)) {
            result += QLatin1Char('\\');
        }
        result += ch;
    }
    return result;
}

QString escapedLineStarts(const QString& text) {
    static const QRegularExpression orderedItem(QStringLiteral("^(\\d{1,9})([.)])"));
    QStringList lines = text.split(QLatin1Char('\n'));
    for (QString& line : lines) {
        line.remove(0, leadingSpaces(line));  // four spaces would make it code
        if (line.isEmpty()) {
            continue;
        }
        const QChar first = line.at(0);
        if (first == u'#' || first == u'+' || first == u'-' || first == u'=') {
            line.prepend(QLatin1Char('\\'));
        } else if (const QRegularExpressionMatch match = orderedItem.match(line);
                   match.hasMatch()) {
            line.insert(match.capturedLength(1), QLatin1Char('\\'));
        }
    }
    return lines.join(QLatin1Char('\n'));
}

QString destination(const QString& address) {
    QString result = address;
    result.replace(QLatin1Char('<'), QLatin1String("%3C"))
        .replace(QLatin1Char('>'), QLatin1String("%3E"));
    if (result.contains(QLatin1Char(' ')) || result.contains(QLatin1Char('(')) ||
        result.contains(QLatin1Char(')'))) {
        return QLatin1Char('<') + result + QLatin1Char('>');
    }
    return result;
}

QString headingSlug(const QString& text) {
    QString slug;
    for (const QChar ch : text.trimmed().toLower()) {
        if (ch.isLetterOrNumber() || ch.isMark() || ch == u'-' || ch == u'_') {
            slug += ch;
        } else if (ch == u' ') {
            slug += QLatin1Char('-');
        }
    }
    return slug;
}

}  // namespace kalahari::editor::markdown
