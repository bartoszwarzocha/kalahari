// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_panel_auto_correct.cpp
/// @brief EditorPanel: autocorrect as the settings have it, and the exceptions it learns

#include "kalahari/gui/panels/editor_panel.h"

#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/auto_correct.h"
#include "kalahari/editor/book_editor.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <QString>
#include <QStringList>

#include <array>
#include <string>
#include <vector>

namespace kalahari::gui {

namespace {

/// @brief The languages with lists of abbreviations of their own in the settings
/// (editor.autoCorrect.abbreviations.pl); another language has the English one
constexpr std::array<const char*, 2> ABBREVIATION_LANGUAGES = {"pl", "en"};

/// @brief The key of the abbreviations of a language
std::string abbreviationsKey(const QString& language) {
    return "editor.autoCorrect.abbreviations." + language.toStdString();
}

/// @brief The texts of a list of the settings
QStringList textsOf(const nlohmann::json& list) {
    QStringList texts;
    if (list.is_array()) {
        for (const nlohmann::json& item : list) {
            if (item.is_string()) {
                texts << QString::fromStdString(item.get<std::string>());
            }
        }
    }
    return texts;
}

/// @brief The pairs of the replacement table turned on; a pair without "enabled" is on
std::vector<editor::Replacement> replacementsOf(const nlohmann::json& pairs) {
    std::vector<editor::Replacement> replacements;
    if (!pairs.is_array()) {
        return replacements;
    }
    for (const nlohmann::json& pair : pairs) {
        if (!pair.is_object() || !pair.value("enabled", true) ||
            !pair.value("from", nlohmann::json()).is_string() ||
            !pair.value("to", nlohmann::json()).is_string()) {
            continue;
        }
        const QString from = QString::fromStdString(pair.at("from").get<std::string>()).trimmed();
        if (!from.isEmpty()) {
            replacements.push_back(
                {.from = from, .to = QString::fromStdString(pair.at("to").get<std::string>())});
        }
    }
    return replacements;
}

}  // namespace

editor::AutoCorrectOptions EditorPanel::autoCorrectSettings() {
    // Nothing while it is off as a whole (Tools > Auto-correct as You Type), each replacement
    // keeping its choice
    const auto& settings = core::SettingsManager::getInstance();
    const bool autoCorrecting = settings.get<bool>("editor.autoCorrect.enabled");
    const auto replaces = [&settings, autoCorrecting](const char* key) {
        return autoCorrecting && settings.get<bool>(key);
    };
    editor::AutoCorrectOptions autoCorrect;
    autoCorrect.quotes = replaces("editor.autoCorrect.quotes");
    autoCorrect.apostrophe = replaces("editor.autoCorrect.apostrophe");
    autoCorrect.dialogueDash = replaces("editor.autoCorrect.dialogueDash");
    autoCorrect.dash = settings.get<std::string>("editor.autoCorrect.dialogueDashType") == "enDash"
                           ? editor::DialogueDash::En
                           : editor::DialogueDash::Em;
    autoCorrect.ellipsis = replaces("editor.autoCorrect.ellipsis");
    autoCorrect.dashBetweenWords = replaces("editor.autoCorrect.dashBetweenWords");
    autoCorrect.wordDash =
        settings.get<std::string>("editor.autoCorrect.dashBetweenWordsType") == "emDash"
            ? editor::DialogueDash::Em
            : editor::DialogueDash::En;
    autoCorrect.dialogueDashInDialogue = settings.get<bool>("editor.autoCorrect.dashInDialogue");
    autoCorrect.doubleHyphen = replaces("editor.autoCorrect.doubleHyphen");
    if (replaces("editor.autoCorrect.replacementTable")) {
        autoCorrect.replacements =
            replacementsOf(settings.get<nlohmann::json>("editor.autoCorrect.replacements"));
    }
    autoCorrect.sentenceCapitals = replaces("editor.autoCorrect.sentenceCapitals");
    for (const char* language : ABBREVIATION_LANGUAGES) {
        const QString code = QString::fromLatin1(language);
        autoCorrect.languageAbbreviations[code] =
            textsOf(settings.get<nlohmann::json>(abbreviationsKey(code)));
    }
    autoCorrect.twoInitialCapitals = replaces("editor.autoCorrect.twoInitialCapitals");
    autoCorrect.twoCapitalsExceptions =
        textsOf(settings.get<nlohmann::json>("editor.autoCorrect.twoCapitalsExceptions"));
    autoCorrect.capsLock = replaces("editor.autoCorrect.capsLock");
    autoCorrect.sceneBreak = replaces("editor.autoCorrect.sceneBreak");
    autoCorrect.horizontalRule = replaces("editor.autoCorrect.horizontalRule");
    autoCorrect.bulletedLists = replaces("editor.autoCorrect.bulletedLists");
    autoCorrect.numberedLists = replaces("editor.autoCorrect.numberedLists");
    autoCorrect.links = replaces("editor.autoCorrect.links");
    return autoCorrect;
}

void EditorPanel::learnAutoCorrectException(editor::LearnedException list,
                                            const QString& exception) {
    auto& settings = core::SettingsManager::getInstance();
    if (exception.isEmpty() || !settings.get<bool>("editor.autoCorrect.learnExceptions")) {
        return;
    }
    std::string key;
    QString message;
    switch (list) {
        case editor::LearnedException::Abbreviation: {
            // The list of the text's language, the one autocorrect looked at
            const QString language = editor::abbreviationsLanguage(
                textLanguage(), m_bookEditor->autoCorrect().languageAbbreviations);
            if (language.isEmpty()) {
                return;
            }
            key = abbreviationsKey(language);
            //: %1 is an abbreviation with its period, as "godz."
            message = tr("After “%1” auto-correct no longer starts a sentence with a capital: "
                         "it is among the exceptions now.")
                          .arg(exception);
            break;
        }
        case editor::LearnedException::TwoCapitals:
            key = "editor.autoCorrect.twoCapitalsExceptions";
            //: %1 is a word with two capitals at its start, as "PCs"
            message = tr("Auto-correct no longer changes “%1”: it is among the exceptions now.")
                          .arg(exception);
            break;
        case editor::LearnedException::None:
            return;
    }
    nlohmann::json words = settings.get<nlohmann::json>(key);
    if (!words.is_array()) {
        words = nlohmann::json::array();
    }
    const Qt::CaseSensitivity sensitivity = list == editor::LearnedException::Abbreviation
                                                ? Qt::CaseInsensitive
                                                : Qt::CaseSensitive;
    if (textsOf(words).contains(exception, sensitivity)) {
        return;
    }
    words.push_back(exception.toStdString());
    settings.set<nlohmann::json>(key, words);
    showStatusMessage(message);
}

}  // namespace kalahari::gui
