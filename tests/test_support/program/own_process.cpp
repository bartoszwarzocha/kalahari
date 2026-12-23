// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file own_process.cpp
/// @brief Each test of the whole program in a process of its own

#include "kalahari_tests/program/own_process.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/interfaces/catch_interfaces_capture.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QLatin1StringView>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QXmlStreamReader>

namespace kalahari::test {

namespace {

/// The test cases the process started until now, the one that runs too
int& startedCases() {
    static int started = 0;
    return started;
}

/// Counts the test cases the process starts
class StartedCases : public Catch::EventListenerBase {
public:
    using Catch::EventListenerBase::EventListenerBase;

    void testCaseStarting(const Catch::TestCaseInfo& /*testInfo*/) override { ++startedCases(); }
};

/// The characters with a meaning in a test spec of the command line of Catch2
constexpr QLatin1StringView SPEC_CHARACTERS("\\,[]*\"~");

/// The characters of the end of the output of the process shown when it ended badly
constexpr qsizetype OUTPUT_END = 2000;

/// Test case @p name as a test spec of the command line of Catch2 names it alone: each
/// character with a meaning there escaped
QString specOf(const QString& name) {
    QString spec;
    for (const QChar character : name) {
        if (SPEC_CHARACTERS.contains(character)) {
            spec += QLatin1Char('\\');
        }
        spec += character;
    }
    return spec;
}

/// The results a test case reported in Catch2's XML (reporter "xml"), reported again here
class ReportedResults {
public:
    /// @brief The results in file @p path reported here
    /// @return The failures reported, or -1 when the file could not be read
    int reportFrom(const QString& path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            return -1;
        }
        QXmlStreamReader xml(&file);
        while (!xml.atEnd()) {
            if (xml.readNext() == QXmlStreamReader::StartElement) {
                take(xml);
            }
        }
        return xml.hasError() ? -1 : m_failures;
    }

private:
    /// Element @p xml, its start read, reported when it is a result; a test case or a section
    /// is gone into
    void take(QXmlStreamReader& xml) {
        const QStringView name = xml.name();
        if (name == u"Info") {
            m_infos << xml.readElementText();
        } else if (name == u"Warning") {
            WARN(xml.readElementText().toStdString());
        } else if (name == u"Expression") {
            takeExpression(xml);
        } else if (name == u"Failure" || name == u"Exception" || name == u"FatalErrorCondition") {
            const QString where = whereOf(xml);
            fail(where + xml.readElementText());
        } else if (name != u"Catch2TestRun" && name != u"Group" && name != u"TestCase" &&
                   name != u"Section") {
            xml.skipCurrentElement();
        }
    }

    /// Assertion @p xml, its start read: a failure reported with what it checked and found
    void takeExpression(QXmlStreamReader& xml) {
        const bool failed = xml.attributes().value(QLatin1StringView("success")) == u"false";
        const QString where = whereOf(xml);
        const QString type = xml.attributes().value(QLatin1StringView("type")).toString();
        QString original;
        QString expanded;
        while (xml.readNextStartElement()) {
            if (xml.name() == u"Original") {
                original = xml.readElementText().trimmed();
            } else if (xml.name() == u"Expanded") {
                expanded = xml.readElementText().trimmed();
            } else {
                xml.skipCurrentElement();
            }
        }
        if (failed) {
            fail(QStringLiteral("%1%2( %3 ) with expansion: %4")
                     .arg(where, type, original, expanded));
        }
        m_infos.clear();
    }

    /// "file:line: " of element @p xml, its start read
    static QString whereOf(const QXmlStreamReader& xml) {
        const QXmlStreamAttributes attributes = xml.attributes();
        return QStringLiteral("%1:%2: ").arg(attributes.value(QLatin1StringView("filename")),
                                              attributes.value(QLatin1StringView("line")));
    }

    /// Failure @p text reported, with the messages that went with it
    void fail(const QString& text) {
        QStringList lines = m_infos;
        lines << text.trimmed();
        FAIL_CHECK(lines.join(QLatin1Char('\n')).toStdString());
        m_infos.clear();
        ++m_failures;
    }

    QStringList m_infos;  ///< The messages (INFO) of the assertion that comes
    int m_failures = 0;   ///< The failures reported
};

}  // namespace

CATCH_REGISTER_LISTENER(StartedCases)

bool processIsNew() {
    return startedCases() == 1;
}

bool ranInOwnProcess() {
    if (processIsNew()) {
        return false;
    }
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const QString report = folder.filePath(QStringLiteral("report.xml"));
    const QString output = folder.filePath(QStringLiteral("output.txt"));
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.setStandardOutputFile(output);
    const QString name = QString::fromStdString(Catch::getResultCapture().getCurrentTestName());
    process.start(QCoreApplication::applicationFilePath(),
                  {specOf(name), QStringLiteral("--reporter"), QStringLiteral("xml"),
                   QStringLiteral("--out"), report});
    REQUIRE(process.waitForStarted());
    static_cast<void>(process.waitForFinished(-1));

    const int failures = ReportedResults().reportFrom(report);
    const bool endedWell = process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    if (failures <= 0 && !endedWell) {
        QFile shown(output);
        const QString end = shown.open(QIODevice::ReadOnly)
                                ? QString::fromLocal8Bit(shown.readAll()).right(OUTPUT_END)
                                : QString();
        FAIL_CHECK("The test case in a process of its own ended with code "
                   << process.exitCode() << (failures < 0 ? ", without its results" : "")
                   << ":\n"
                   << end.toStdString());
    }
    return true;
}

}  // namespace kalahari::test
