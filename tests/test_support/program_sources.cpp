// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file program_sources.cpp
/// @brief The code of the program as the tests read it

#include "kalahari_tests/test_support/program_sources.h"

#include <catch2/catch_test_macros.hpp>

#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <QRegularExpressionMatchIterator>
#include <QSet>

#include <optional>
#include <utility>

namespace kalahari::test {

namespace {

/// A part of a text that is not code: what is blanked, and where the code goes on
struct NotCode {
    qsizetype blankFrom;  ///< The first character blanked
    qsizetype blankTo;    ///< After the last character blanked
    qsizetype next;       ///< Where the code goes on
};

/// A character of a name in C++
bool isNameChar(QChar c) {
    return c.isLetterOrNumber() || c == QLatin1Char('_');
}

/// The end of what @p quote opens at @p at of @p text: its closing quote, or the end of the
/// line; an escaped quote does not end it
qsizetype closingQuote(const QString& text, qsizetype at, QChar quote) {
    qsizetype end = at + 1;
    while (end < text.size() && text[end] != quote && text[end] != QLatin1Char('\n')) {
        end += text[end] == QLatin1Char('\\') ? 2 : 1;
    }
    return end;
}

/// A raw string, R"delimiter( ... )delimiter", whose quote is at @p at of @p text: it ends
/// only at its delimiter
std::optional<NotCode> rawString(const QString& text, qsizetype at) {
    static const QStringList RAW = {QStringLiteral("R"), QStringLiteral("u8R"),
                                    QStringLiteral("uR"), QStringLiteral("UR"),
                                    QStringLiteral("LR")};
    qsizetype name = at;
    while (name > 0 && isNameChar(text[name - 1])) {
        --name;
    }
    const qsizetype open = text.indexOf(QLatin1Char('('), at);
    if (!RAW.contains(text.mid(name, at - name)) || open <= at) {
        return std::nullopt;
    }
    const QString close = QLatin1Char(')') + text.mid(at + 1, open - at - 1) + QLatin1Char('"');
    qsizetype end = text.indexOf(close, open);
    end = end < 0 ? text.size() : end + close.size();
    return NotCode{.blankFrom = at + 1, .blankTo = end - 1, .next = end};
}

/// The comment, string or character that starts at @p at of @p text, if one does
std::optional<NotCode> notCodeAt(const QString& text, qsizetype at) {
    const QChar c = text[at];
    const QChar next = at + 1 < text.size() ? text[at + 1] : QChar();
    if (c == QLatin1Char('/') && next == QLatin1Char('/')) {
        qsizetype end = text.indexOf(QLatin1Char('\n'), at);
        end = end < 0 ? text.size() : end;
        return NotCode{.blankFrom = at, .blankTo = end, .next = end};
    }
    if (c == QLatin1Char('/') && next == QLatin1Char('*')) {
        qsizetype end = text.indexOf(QStringLiteral("*/"), at + 2);
        end = end < 0 ? text.size() : end + 2;
        return NotCode{.blankFrom = at, .blankTo = end, .next = end};
    }
    if (c == QLatin1Char('"')) {
        if (std::optional<NotCode> raw = rawString(text, at)) {
            return raw;
        }
        const qsizetype end = closingQuote(text, at, c);
        return NotCode{.blankFrom = at + 1, .blankTo = end, .next = end + 1};
    }
    // A character; after a digit the quote separates the digits of a number
    if (c == QLatin1Char('\'') && (at == 0 || !isNameChar(text[at - 1]))) {
        const qsizetype end = closingQuote(text, at, c);
        return NotCode{.blankFrom = at + 1, .blankTo = end, .next = end + 1};
    }
    return std::nullopt;
}

/// The code of the file @p path (codeOnly()) and its text
std::pair<QString, QString> codeOf(const QString& path) {
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(file.readAll());
    return {codeOnly(text), text};
}

/// The name a base of a class is known by: the last name of @p base ("public gui::Panel")
QString nameOfBase(const QString& base) {
    static const QRegularExpression LAST_NAME(QStringLiteral("(\\w+)\\s*(?:<[^>]*>)?\\s*$"));
    return LAST_NAME.match(base.trimmed()).captured(1);
}

/// The bases of each class of the program, by its name
QHash<QString, QSet<QString>> basesOfClasses() {
    // "class KALAHARI_API Name final : public Base, private Other {"
    static const QRegularExpression DECLARATION(QStringLiteral(
        "\\b(?:class|struct)\\s+(?:[A-Z_]+\\s+)?(\\w+)(?:\\s+final)?\\s*:(?!:)([^{;]*)\\{"));
    QHash<QString, QSet<QString>> bases;
    for (const QString& path : programFiles()) {
        QRegularExpressionMatchIterator it = DECLARATION.globalMatch(codeOf(path).first);
        while (it.hasNext()) {
            const QRegularExpressionMatch match = it.next();
            for (const QString& base : match.captured(2).split(QLatin1Char(','))) {
                bases[match.captured(1)].insert(nameOfBase(base));
            }
        }
    }
    return bases;
}

}  // namespace

QStringList programFiles() {
    QStringList files;
    for (const char* folder : {"/src", "/include"}) {
        QDirIterator it(QStringLiteral(KALAHARI_SOURCE_DIR) + QLatin1String(folder),
                        {QStringLiteral("*.h"), QStringLiteral("*.cpp")}, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            files << it.next();
        }
    }
    files.sort();
    return files;
}

QString codeOnly(const QString& text) {
    QString code = text;
    qsizetype at = 0;
    while (at < text.size()) {
        const std::optional<NotCode> notCode = notCodeAt(text, at);
        if (!notCode) {
            ++at;
            continue;
        }
        for (qsizetype i = notCode->blankFrom; i < notCode->blankTo && i < code.size(); ++i) {
            if (code[i] != QLatin1Char('\n')) {
                code[i] = QLatin1Char(' ');
            }
        }
        at = notCode->next;
    }
    return code;
}

QStringList placesOf(const QRegularExpression& pattern) {
    QStringList places;
    const QString root = QStringLiteral(KALAHARI_SOURCE_DIR "/");
    for (const QString& path : programFiles()) {
        const auto [code, text] = codeOf(path);
        QRegularExpressionMatchIterator it = pattern.globalMatch(code);
        while (it.hasNext()) {
            const qsizetype start = it.next().capturedStart();
            const qsizetype lineStart = text.lastIndexOf(QLatin1Char('\n'), start) + 1;
            qsizetype lineEnd = text.indexOf(QLatin1Char('\n'), start);
            lineEnd = lineEnd < 0 ? text.size() : lineEnd;
            const qsizetype line = text.left(start).count(QLatin1Char('\n')) + 1;
            places << QStringLiteral("%1:%2: %3")
                          .arg(QString(path).remove(0, root.size()))
                          .arg(line)
                          .arg(text.mid(lineStart, lineEnd - lineStart).trimmed());
        }
    }
    return places;
}

QStringList classesDerivedFrom(const QString& base) {
    const QHash<QString, QSet<QString>> bases = basesOfClasses();
    QSet<QString> derived;
    bool more = true;
    while (more) {
        more = false;
        for (auto each = bases.cbegin(); each != bases.cend(); ++each) {
            if (!derived.contains(each.key()) &&
                (each.value().contains(base) || each.value().intersects(derived))) {
                derived.insert(each.key());
                more = true;
            }
        }
    }
    QStringList classes(derived.cbegin(), derived.cend());
    classes.sort();
    return classes;
}

}  // namespace kalahari::test
