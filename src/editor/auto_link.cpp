// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file auto_link.cpp
/// @brief Autocorrect: the Internet addresses typed in the text, which become links

#include "kalahari/editor/detail/auto_correct_internal.h"

#include <kalahari/editor/auto_correct.h>

#include <QRegularExpression>
#include <QString>
#include <QStringView>

#include <optional>

namespace kalahari::editor {

namespace {

using auto_correct::endsWord;
using auto_correct::isClosing;
using auto_correct::isOpening;

/// @brief Where the last word of a text starts, after the quotation marks and brackets that
///        open it
qsizetype lastWordStart(const QString& text) {
    qsizetype start = text.size();
    while (start > 0 && !text.at(start - 1).isSpace()) {
        --start;
    }
    while (start < text.size() && isOpening(text.at(start))) {
        ++start;
    }
    return start;
}

/// @brief Whether the last character of a text typed as an address is a punctuation or
///        closing mark after the address; a closing bracket the address opened is its own
///        ("…/wiki/Kalahari_(desert)")
bool endsWithMarkAfter(QStringView address) {
    const QChar last = address.back();
    if (last == u')' && address.count(u'(') >= address.count(u')')) {
        return false;
    }
    return endsWord(last) || isClosing(last);
}

/// @brief The address a link opens for a text typed, with its scheme: a web address with
///        its scheme or with "www", or an e-mail address; none for any other text
std::optional<QString> linkTarget(const QString& address) {
    const auto matches = [&address](const QString& pattern) {
        const QRegularExpression expression(
            pattern, QRegularExpression::CaseInsensitiveOption |
                         QRegularExpression::UseUnicodePropertiesOption);
        return expression.match(address).hasMatch();
    };
    const QString email = QStringLiteral("[\\w.%+-]+@[\\w-]+(\\.[\\w-]+)+");
    if (matches(QStringLiteral("^(https?|ftp)://[\\w-]")) ||
        matches(QStringLiteral("^mailto:") + email + QLatin1Char('$'))) {
        return address;
    }
    if (matches(QStringLiteral("^www\\.[\\w-]+(\\.[\\w-]+)+([/?#:]\\S*)?$"))) {
        return QStringLiteral("https://") + address;
    }
    if (matches(QLatin1Char('^') + email + QLatin1Char('$'))) {
        return QStringLiteral("mailto:") + address;
    }
    return std::nullopt;
}

}  // namespace

namespace auto_correct {

bool goesOnAsAddress(const QString& before, QChar typed) {
    const QString word = before.mid(lastWordStart(before)).toLower();
    if (typed == PERIOD) {
        return word == QStringLiteral("www") || word.contains(u'@');
    }
    return typed == u':' &&
           (word == QStringLiteral("http") || word == QStringLiteral("https") ||
            word == QStringLiteral("ftp") || word == QStringLiteral("mailto"));
}

}  // namespace auto_correct

std::optional<AutoLink> autoLink(const QString& text, const AutoCorrectOptions& options) {
    if (!options.links) {
        return std::nullopt;
    }
    const qsizetype start = lastWordStart(text);
    qsizetype end = text.size();
    while (end > start && endsWithMarkAfter(QStringView(text).mid(start, end - start))) {
        --end;
    }
    const QString address = text.mid(start, end - start);
    if (address.isEmpty() || address.contains(QChar::ObjectReplacementCharacter)) {
        return std::nullopt;
    }
    const std::optional<QString> target = linkTarget(address);
    if (!target) {
        return std::nullopt;
    }
    return AutoLink{
        .start = static_cast<int>(start), .end = static_cast<int>(end), .address = *target};
}

}  // namespace kalahari::editor
