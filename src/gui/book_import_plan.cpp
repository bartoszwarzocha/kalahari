// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_plan.cpp
/// @brief What an import will add to a book: the files read, their texts and parts with the
///        kinds and titles they get, and the new styles of the book made of the files' styles
///
/// This file reads the files; book_import_plan_plugins.cpp has the formats of the plugins,
/// book_import_plan_project.cpp the projects of Scrivener, book_import_plan_kinds.cpp the
/// kinds of the texts, book_import_plan_texts.cpp the texts and the parts, and
/// book_import_plan_styles.cpp the styles.

#include "kalahari/gui/book_import_plan.h"

#include "kalahari/core/typographic_characters.h"
#include "kalahari/editor/book_import.h"
#include "kalahari/gui/detail/book_import_plan_internal.h"

#include <QByteArray>
#include <QChar>
#include <QFile>
#include <QFileInfo>
#include <QLatin1Char>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <algorithm>
#include <memory>

namespace kalahari::gui {

namespace {

/// The most bytes of a file its preview reads
constexpr qint64 PREVIEW_BYTES = 64 * 1024;
/// The most characters of a line of the preview
constexpr int PREVIEW_LINE = 160;

/// Read the Markdown or plain text file @p path into @p document, in the encoding of
/// @p reading or its own (ImportFile::encoding); false: @p file says why it could not
bool readTextFile(const QString& path, const ImportReading& reading,
                  editor::ImportDocument* document, ImportFile* file) {
    QFile source(path);
    if (!source.open(QIODevice::ReadOnly)) {
        file->problem.kind = editor::ImportProblem::Kind::CannotOpen;
        file->problem.detail = QStringLiteral("%1: %2").arg(path, source.errorString());
        return false;
    }
    const QByteArray data = source.readAll();
    file->encoding = reading.encoding.value_or(editor::detectTextEncoding(data));
    const QString text = editor::decodeText(data, file->encoding);
    *document = reading.format == ImportFormat::Markdown
                    ? editor::readMarkdown(text, QFileInfo(path).absolutePath())
                    : editor::readPlainText(text, reading.text);
    return true;
}

/// The digits of @p text from @p at (@p digits; false: the characters that are no digits),
/// the index after them in @p at
QStringView runAt(const QString& text, qsizetype* at, bool digits) {
    const qsizetype from = *at;
    while (*at < text.size() && text.at(*at).isDigit() == digits) {
        ++*at;
    }
    return QStringView(text).mid(from, *at - from);
}

/// Two numbers written in digits in the order of their values, without their leading zeros
int compareNumbers(QStringView first, QStringView second) {
    while (first.size() > 1 && first.front() == QLatin1Char('0')) {
        first = first.mid(1);
    }
    while (second.size() > 1 && second.front() == QLatin1Char('0')) {
        second = second.mid(1);
    }
    if (first.size() != second.size()) {
        return first.size() < second.size() ? -1 : 1;
    }
    return first.compare(second);
}

/// Two names of files in the order of their letters, the numbers in them as numbers ("2"
/// before "10"), in any letter case; QCollator's numeric mode needs ICU, which a build may not
/// have
int compareNames(const QString& a, const QString& b) {
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < a.size() && j < b.size()) {
        const bool numbers = a.at(i).isDigit() && b.at(j).isDigit();
        const int order =
            numbers ? compareNumbers(runAt(a, &i, true), runAt(b, &j, true))
                    : QString::localeAwareCompare(runAt(a, &i, false).toString().toLower(),
                                                  runAt(b, &j, false).toString().toLower());
        if (order != 0) {
            return order;
        }
    }
    if (i < a.size()) {
        return 1;
    }
    return j < b.size() ? -1 : 0;
}

}  // namespace

QStringList importExtensions(ImportFormat format, const QString& plugin) {
    switch (format) {
        case ImportFormat::Docx:
            return {QStringLiteral(".docx")};
        case ImportFormat::Markdown:
            return {QStringLiteral(".md"), QStringLiteral(".markdown")};
        case ImportFormat::PlainText:
            return {QStringLiteral(".txt")};
        case ImportFormat::Scrivener:
            return {QStringLiteral(".scrivx")};
        case ImportFormat::Plugin:
            for (const PluginImportFormat& each : pluginImportFormats()) {
                if (each.id == plugin) {
                    return each.extensions;
                }
            }
            break;
    }
    return {};
}

ImportFile readImportFile(const QString& path, const ImportReading& reading) {
    ImportFile file;
    file.path = path;
    auto document = std::make_shared<editor::ImportDocument>();
    bool read = false;
    switch (reading.format) {
        case ImportFormat::Plugin:
            // The plugin divides the file into its texts
            read = import_plan::readPluginFile(path, reading.plugin, document.get(),
                                               &file.problem);
            break;
        case ImportFormat::Docx:
            read = editor::readDocx(path, document.get(), &file.problem);
            break;
        case ImportFormat::Scrivener:
            read = import_plan::readProject(path, reading.scrivener, document.get(), &file);
            break;
        case ImportFormat::Markdown:
        case ImportFormat::PlainText:
            read = readTextFile(path, reading, document.get(), &file);
            break;
    }
    if (!read) {
        return file;
    }
    file.read = document;
    resolveChanges(file, reading.rejectChanges);
    return file;
}

void resolveChanges(ImportFile& file, bool reject) {
    if (!file.read) {
        return;
    }
    file.document = file.read->trackedChanges > 0
                        ? std::make_shared<const editor::ImportDocument>(
                              editor::withChangesResolved(*file.read, reject))
                        : file.read;
}

QString textPreview(const QString& path, editor::TextEncoding encoding, int lines) {
    QFile source(path);
    if (!source.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QString text = editor::decodeText(source.read(PREVIEW_BYTES), encoding);
    QStringList shown;
    for (const QString& line : text.split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty()) {
            continue;
        }
        shown << (trimmed.size() > PREVIEW_LINE ? trimmed.left(PREVIEW_LINE) + core::ELLIPSIS
                                                : trimmed);
        if (shown.size() >= lines) {
            break;
        }
    }
    return shown.join(QLatin1Char('\n'));
}

QStringList sortedByName(QStringList paths) {
    std::stable_sort(paths.begin(), paths.end(), [](const QString& a, const QString& b) {
        return compareNames(QFileInfo(a).fileName(), QFileInfo(b).fileName()) < 0;
    });
    return paths;
}

}  // namespace kalahari::gui
