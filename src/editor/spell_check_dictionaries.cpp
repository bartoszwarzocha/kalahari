// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spell_check_dictionaries.cpp
/// @brief The spelling dictionaries: their files, and the one a service checks with, made
///        on a thread of its own

#include "kalahari/editor/detail/spell_check_internal.h"

#include <kalahari/editor/spell_check_service.h>

#include <kalahari/core/logger.h>
#include <kalahari/core/resource_paths.h>

#include <hunspell/hunspell.hxx>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace kalahari::editor {

namespace {

/// @brief The folders dictionaries are looked for in, the first first
QStringList dictionaryFolders() {
    QStringList folders;

    // The dictionaries shipped with Kalahari, in its resources
    const QString resourcesDir = core::ResourcePaths::getInstance().getResourcesDir();
    if (!resourcesDir.isEmpty()) {
        folders.append(resourcesDir + QStringLiteral("/dictionaries"));
    }
    const QString appDir = QCoreApplication::applicationDirPath();
    folders.append(appDir + QStringLiteral("/dictionaries"));
    folders.append(appDir + QStringLiteral("/resources/dictionaries"));

    // The writer's own: AppData/Kalahari/dictionaries
    folders.append(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                   QStringLiteral("/dictionaries"));

#ifdef Q_OS_WIN
    // LibreOffice's and Hunspell's
    folders.append(QStringLiteral("C:/Program Files/LibreOffice/share/extensions/dict-pl"));
    folders.append(QStringLiteral("C:/Program Files/LibreOffice/share/extensions/dict-en"));
    folders.append(QStringLiteral("C:/Program Files (x86)/LibreOffice/share/extensions/dict-pl"));
    folders.append(QStringLiteral("C:/Program Files (x86)/LibreOffice/share/extensions/dict-en"));
    folders.append(QStringLiteral("C:/Program Files/hunspell/share/hunspell"));
    folders.append(QStringLiteral("C:/hunspell"));
#else
    // The system's
    folders.append(QStringLiteral("/usr/share/hunspell"));
    folders.append(QStringLiteral("/usr/share/myspell"));
    folders.append(QStringLiteral("/usr/share/myspell/dicts"));
    folders.append(QStringLiteral("/usr/local/share/hunspell"));
    folders.append(QStringLiteral("/usr/share/libreoffice/share/extensions/dict-pl"));
    folders.append(QStringLiteral("/usr/share/libreoffice/share/extensions/dict-en"));
    folders.append(QStringLiteral("/Library/Spelling"));
    folders.append(QDir::homePath() + QStringLiteral("/Library/Spelling"));
#endif
    return folders;
}

}  // namespace

namespace spell_check {

QString folderOf(const QString& dictionary) {
    if (dictionary.isEmpty()) {
        return {};
    }
    for (const QString& folder : dictionaryFolders()) {
        const QDir dir(folder);
        if (dir.exists(dictionary + QStringLiteral(".aff")) &&
            dir.exists(dictionary + QStringLiteral(".dic"))) {
            return folder;
        }
    }
    return {};
}

QByteArray hunspellPath(const QString& path) {
#ifdef _MSC_VER
    // A UTF-8 path after the long path prefix opens whatever the system's code page
    return QByteArrayLiteral("\\\\?\\") +
           QDir::toNativeSeparators(QDir::cleanPath(QFileInfo(path).absoluteFilePath())).toUtf8();
#else
    return QFile::encodeName(path);
#endif
}

std::mutex& hunspellMutex() {
    static std::mutex mutex;
    return mutex;
}

std::string encodedFor(const QString& word, bool latin1) {
    return latin1 ? word.toLatin1().toStdString() : word.toStdString();
}

QString decodedFrom(const std::string& word, bool latin1) {
    return latin1 ? QString::fromLatin1(word.data(), static_cast<qsizetype>(word.size()))
                  : QString::fromStdString(word);
}

}  // namespace spell_check

using spell_check::folderOf;
using spell_check::hunspellMutex;
using spell_check::hunspellPath;

QStringList SpellCheckService::availableDictionaries()
{
    QStringList dictionaries;
    for (const QString& folder : dictionaryFolders()) {
        const QDir dir(folder);
        if (!dir.exists()) {
            continue;
        }
        const QStringList affixFiles = dir.entryList({QStringLiteral("*.aff")}, QDir::Files);
        for (const QString& affixFile : affixFiles) {
            const QString dictionary = QFileInfo(affixFile).completeBaseName();
            if (dir.exists(dictionary + QStringLiteral(".dic")) &&
                !dictionaries.contains(dictionary)) {
                dictionaries.append(dictionary);
            }
        }
    }
    dictionaries.sort();
    return dictionaries;
}

QString SpellCheckService::dictionaryFor(const QString& language)
{
    QString code = language.trimmed();
    code.replace(QLatin1Char('-'), QLatin1Char('_'));
    if (code.isEmpty()) {
        return {};
    }
    const QStringList dictionaries = availableDictionaries();

    // A full code such as pl_PL or en_GB names the dictionary itself
    for (const QString& dictionary : dictionaries) {
        if (dictionary.compare(code, Qt::CaseInsensitive) == 0) {
            return dictionary;
        }
    }

    // A language such as "pl" or "en": its main dictionary (pl_PL, en_US), else any of it
    const QString lang = code.section(QLatin1Char('_'), 0, 0).toLower();
    const QString mainDictionary =
        lang + QLatin1Char('_') +
        (lang == QLatin1String("en") ? QStringLiteral("US") : lang.toUpper());
    if (const qsizetype main = dictionaries.indexOf(mainDictionary); main >= 0) {
        return dictionaries.at(main);
    }
    for (const QString& dictionary : dictionaries) {
        if (dictionary.section(QLatin1Char('_'), 0, 0).compare(lang, Qt::CaseInsensitive) == 0) {
            return dictionary;
        }
    }
    return {};
}

bool SpellCheckService::loadDictionary(const QString& dictionary)
{
    const QString folder = folderOf(dictionary);
    if (folder.isEmpty()) {
        const QString error = tr("No dictionary %1 was found").arg(dictionary);
        core::Logger::getInstance().warn("SpellCheckService: {}", error.toStdString());
        emit dictionaryError(error);
        return false;
    }

    dropLoader();
    m_wantedDictionary = dictionary;
    std::unique_ptr<Hunspell> hunspell;
    {
        // After the one being made for another service, if any
        const std::scoped_lock lock(hunspellMutex());
        hunspell = std::make_unique<Hunspell>(
            hunspellPath(folder + QLatin1Char('/') + dictionary + QStringLiteral(".aff"))
                .constData(),
            hunspellPath(folder + QLatin1Char('/') + dictionary + QStringLiteral(".dic"))
                .constData());
    }
    install(std::move(hunspell), dictionary);
    return true;
}

void SpellCheckService::loadDictionaryInBackground(const QString& dictionary)
{
    m_wantedDictionary = dictionary;
    startLoader();
}

bool SpellCheckService::isLoading() const
{
    return m_loader != nullptr;
}

void SpellCheckService::unloadDictionary()
{
    // The dictionary stays made until another one is, unused
    m_wantedDictionary.clear();
    if (m_inUse) {
        m_inUse = false;
        core::Logger::getInstance().info("SpellCheckService: No dictionary checks the words");
        emit wordsChanged();
    }
}

void SpellCheckService::releaseDictionary()
{
    unloadDictionary();
    m_dictionary.clear();
    retire(std::move(m_hunspell));
}

QString SpellCheckService::currentDictionary() const
{
    return m_inUse ? m_dictionary : QString();
}

bool SpellCheckService::isDictionaryLoaded() const
{
    return m_inUse;
}

void SpellCheckService::startLoader()
{
    if (m_loader != nullptr || m_wantedDictionary.isEmpty()) {
        return;  // after the one being loaded (onLoaderFinished())
    }
    if (m_hunspell && m_dictionary == m_wantedDictionary) {
        if (!m_inUse) {
            m_inUse = true;  // made before
            emit wordsChanged();
        }
        return;
    }

    const QString dictionary = m_wantedDictionary;
    const QString folder = folderOf(dictionary);
    if (folder.isEmpty()) {
        const QString error = tr("No dictionary %1 was found").arg(dictionary);
        core::Logger::getInstance().warn("SpellCheckService: {}", error.toStdString());
        emit dictionaryError(error);
        return;
    }

    const QByteArray affixPath =
        hunspellPath(folder + QLatin1Char('/') + dictionary + QStringLiteral(".aff"));
    const QByteArray wordsPath =
        hunspellPath(folder + QLatin1Char('/') + dictionary + QStringLiteral(".dic"));
    m_loadingDictionary = dictionary;
    m_loader = QThread::create([this, affixPath, wordsPath]() {
        const std::scoped_lock lock(hunspellMutex());
        m_loaded = std::make_unique<Hunspell>(affixPath.constData(), wordsPath.constData());
    });
    connect(m_loader, &QThread::finished, this, &SpellCheckService::onLoaderFinished);
    m_loader->start(QThread::LowPriority);
}

void SpellCheckService::onLoaderFinished()
{
    // The notice of a loader dropped before (loadDictionary()) finds nothing to take
    if (m_loader == nullptr || !m_loader->isFinished()) {
        return;
    }
    m_loader->wait();
    delete m_loader;
    m_loader = nullptr;
    std::unique_ptr<Hunspell> loaded = std::move(m_loaded);
    const QString dictionary = std::exchange(m_loadingDictionary, QString());

    if (dictionary == m_wantedDictionary) {
        install(std::move(loaded), dictionary);
    } else {
        // Another dictionary is wanted now, or none: this one goes
        retire(std::move(loaded));
        startLoader();
    }
}

void SpellCheckService::dropLoader()
{
    if (m_loader == nullptr) {
        return;
    }
    m_loader->wait();
    delete m_loader;
    m_loader = nullptr;
    m_loadingDictionary.clear();
    retire(std::move(m_loaded));
}

void SpellCheckService::retire(std::unique_ptr<Hunspell> hunspell)
{
    if (hunspell) {
        m_retired.push_back(std::move(hunspell));
    }
    destroyRetired();
}

void SpellCheckService::destroyRetired()
{
    if (m_retired.empty()) {
        return;
    }
    const std::unique_lock<std::mutex> lock(hunspellMutex(), std::try_to_lock);
    if (!lock.owns_lock()) {
        m_retireTimer->start();  // after the dictionary being made
        return;
    }
    m_retired.clear();
}

void SpellCheckService::install(std::unique_ptr<Hunspell> hunspell, const QString& dictionary)
{
    // Words go to the dictionary in its encoding: UTF-8 (the shipped ones) or ISO 8859-1
    const std::string encoding = hunspell->get_dict_encoding();
    m_latin1 = encoding == "ISO8859-1";
    if (encoding != "UTF-8" && !m_latin1) {
        core::Logger::getInstance().warn(
            "SpellCheckService: Dictionary {} is in {}; words with letters outside ASCII will "
            "be reported as misspelled",
            dictionary.toStdString(), encoding);
    }

    retire(std::exchange(m_hunspell, std::move(hunspell)));
    m_dictionary = dictionary;
    m_knownSuggestions.clear();  // those of the dictionary used before
    m_inUse = true;
    core::Logger::getInstance().info("SpellCheckService: Dictionary {} loaded",
                                     dictionary.toStdString());
    emit dictionaryLoaded(dictionary);
    emit wordsChanged();
}

}  // namespace kalahari::editor
