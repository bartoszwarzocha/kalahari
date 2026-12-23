// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file findings.h
/// @brief What the checks of the tests of the whole program found, and the defects known
///        already, which wait for the writer's decision

#ifndef KALAHARI_TESTS_PROGRAM_FINDINGS_H
#define KALAHARI_TESTS_PROGRAM_FINDINGS_H

#include <QList>
#include <QString>
#include <QStringList>

namespace kalahari::test {

/// @brief Something a check found wrong in a window of the program
struct Finding {
    QString check;    ///< The check: "contrast", "cut text"...
    QString window;   ///< The class of the window (classOf())
    QString element;  ///< The element (describe()); empty: the window itself
    QString detail;   ///< What is wrong: "2.9:1, at least 4.5:1"

    /// @brief "check | window | element", which a known defect names
    [[nodiscard]] QString key() const;
};

/// @brief A defect the tests found, written down in a file of known defects
///        (tests/data/program/known_defects/<suite>.txt) until it is mended
///
/// A line of the file: "system | look | check | window | element | detail | description".
/// The system is Windows, Linux or macOS; the look a Look::name(). Each column but the
/// description is a pattern in which "*" stands for any text: one line can name a defect
/// with one cause in many windows. Lines that begin with # and empty lines are comments.
struct KnownDefect {
    QString system;       ///< Windows, Linux or macOS
    QString look;         ///< A Look::name()
    QString check;        ///< As Finding::check
    QString window;       ///< As Finding::window
    QString element;      ///< As Finding::element
    QString detail;       ///< As Finding::detail
    QString description;  ///< What the defect is, in words

    /// @brief Whether @p finding is this defect
    [[nodiscard]] bool matches(const Finding& finding) const;
};

/// @brief What the checks of a test found in look @p look of the program, against the known
///        defects of suite @p suite on this system
///
/// report() shows each known defect found as a warning; a defect that is not known, and a
/// known defect that is not found any more (mended: off the list), each fail the test.
class Findings {
public:
    /// @brief The findings of suite @p suite in look @p look, with its known defects on this system
    Findings(QString suite, QString look);

    /// @brief Add @p found, found by the way @p where; the same finding twice counts once,
    ///        where it was found first
    void add(const QList<Finding>& found, const QString& where);

    /// @brief Check @p check does not run here, as a task left out on this system or in a
    ///        program of this version of Qt: its known defects are not looked for
    void leaveOut(const QString& check);

    /// @brief Report the findings to the test
    void report() const;

private:
    QString m_suite;
    QString m_look;
    /// A finding and the way to where it was found first: the step, the windows, the view
    struct Found {
        Finding finding;
        QString where;
    };

    QList<Found> m_found;
    QList<KnownDefect> m_known;  ///< Of this system and this look
    QStringList m_leftOut;       ///< The checks that do not run here
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_FINDINGS_H
