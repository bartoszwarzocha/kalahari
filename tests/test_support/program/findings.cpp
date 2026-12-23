// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file findings.cpp
/// @brief What the checks of the tests of the whole program found, and the known defects

#include "kalahari_tests/program/findings.h"

#include "kalahari_tests/program/test_data.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <string>
#include <utility>

namespace kalahari::test {

namespace {

/// The columns of a line of a file of known defects
constexpr int COLUMNS = 7;

/// The name of this system in the files of known defects
QString thisSystem() {
#if defined(Q_OS_WIN)
    return QStringLiteral("Windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macOS");
#else
    return QStringLiteral("Linux");
#endif
}

/// Whether @p pattern of a known defect, where "*" stands for any text, takes @p value
bool takes(const QString& pattern, const QString& value) {
    QStringList parts = pattern.split(QLatin1Char('*'));
    for (QString& part : parts) {
        part = QRegularExpression::escape(part);
    }
    const QRegularExpression whole(
        QRegularExpression::anchoredPattern(parts.join(QStringLiteral(".*"))),
        QRegularExpression::DotMatchesEverythingOption);
    return whole.match(value).hasMatch();
}

/// The known defects of @p suite for @p system and @p look
QList<KnownDefect> knownDefects(const QString& suite, const QString& system, const QString& look) {
    QList<KnownDefect> known;
    for (const QStringList& row :
         rowsOf(QStringLiteral("known_defects/") + suite + QStringLiteral(".txt"), COLUMNS)) {
        KnownDefect defect{.system = row.at(0),
                           .look = row.at(1),
                           .check = row.at(2),
                           .window = row.at(3),
                           .element = row.at(4),
                           .detail = row.at(5),
                           .description = row.at(6)};
        if (takes(defect.system, system) && takes(defect.look, look)) {
            known << std::move(defect);
        }
    }
    return known;
}

/// A finding @p finding, found by the way @p where, in a line
std::string lineOf(const Finding& finding, const QString& where) {
    return (finding.key() + QStringLiteral(" (") + finding.detail + QStringLiteral("), in ") +
            where)
        .toStdString();
}

}  // namespace

QString Finding::key() const {
    return QStringList{check, window, element}.join(QStringLiteral(" | "));
}

bool KnownDefect::matches(const Finding& finding) const {
    return takes(check, finding.check) && takes(window, finding.window) &&
           takes(element, finding.element) && takes(detail, finding.detail);
}

Findings::Findings(QString suite, QString look)
    : m_suite(std::move(suite)),
      m_look(std::move(look)),
      m_known(knownDefects(m_suite, thisSystem(), m_look)) {}

void Findings::add(const QList<Finding>& found, const QString& where) {
    for (const Finding& finding : found) {
        const bool twice = std::ranges::any_of(m_found, [&finding](const Found& each) {
            return each.finding.key() == finding.key();
        });
        if (!twice) {
            m_found << Found{.finding = finding, .where = where};
        }
    }
}

void Findings::leaveOut(const QString& check) {
    m_leftOut << check;
}

void Findings::report() const {
    for (const auto& [finding, where] : m_found) {
        const auto known = std::ranges::find_if(
            m_known, [&finding](const KnownDefect& defect) { return defect.matches(finding); });
        if (known == m_known.cend()) {
            FAIL_CHECK("A defect in " << m_look.toStdString() << ": " << lineOf(finding, where));
        } else {
            WARN("A known defect in " << m_look.toStdString() << ": "
                                      << known->description.toStdString() << " - "
                                      << lineOf(finding, where));
        }
    }
    for (const KnownDefect& defect : m_known) {
        const bool found = std::ranges::any_of(
            m_found, [&defect](const Found& each) { return defect.matches(each.finding); });
        const bool leftOut = std::ranges::any_of(
            m_leftOut, [&defect](const QString& check) { return takes(defect.check, check); });
        if (!found && !leftOut) {
            FAIL_CHECK("A known defect is not found any more, off the list of "
                       << m_suite.toStdString() << ": " << defect.description.toStdString());
        }
    }
}

}  // namespace kalahari::test
