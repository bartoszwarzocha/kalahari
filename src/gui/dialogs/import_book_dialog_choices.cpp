// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file import_book_dialog_choices.cpp
/// @brief The choices of ImportBookDialog: how the files are read and divided, what the import
/// writes, and the choices the settings keep for the next import (import.*)

#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/annotation.h"
#include "kalahari/editor/auto_correct.h"
#include "kalahari/editor/book_import.h"
#include "kalahari/editor/scrivener_import.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/dialogs/detail/import_book_dialog_internal.h"
#include "kalahari/gui/dialogs/import_book_dialog.h"
#include "kalahari/gui/kind_names.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QRadioButton>
#include <QSpinBox>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

namespace kalahari::gui::dialogs {

using import_book::chooseData;
using import_book::DIALOGUE_STYLE;

namespace {

/// A value of a choice and its name in the settings
template <typename Value>
struct Key {
    Value value;       ///< The value
    const char* name;  ///< Its name in the settings
};

/// The formats that keep choices of their own, by the names of their groups of the settings
constexpr std::array<Key<ImportFormat>, 4> FORMAT_KEYS{{
    {.value = ImportFormat::Docx, .name = "docx"},
    {.value = ImportFormat::Markdown, .name = "markdown"},
    {.value = ImportFormat::PlainText, .name = "text"},
    {.value = ImportFormat::Scrivener, .name = "scrivener"},
}};

/// Where the texts go
constexpr std::array<Key<ImportBookDialog::Target>, 3> TARGET_KEYS{{
    {.value = ImportBookDialog::Target::Book, .name = "book"},
    {.value = ImportBookDialog::Target::NewBook, .name = "newBook"},
    {.value = ImportBookDialog::Target::OtherFiles, .name = "otherFiles"},
}};

/// How much of the formatting of the files the texts keep
constexpr std::array<Key<editor::ImportFormatting>, 3> FORMATTING_KEYS{{
    {.value = editor::ImportFormatting::Emphasis, .name = "emphasis"},
    {.value = editor::ImportFormatting::All, .name = "all"},
    {.value = editor::ImportFormatting::StylesOnly, .name = "styles"},
}};

/// What the empty paragraphs become
constexpr std::array<Key<editor::EmptyParagraphs>, 3> EMPTY_KEYS{{
    {.value = editor::EmptyParagraphs::Remove, .name = "remove"},
    {.value = editor::EmptyParagraphs::Keep, .name = "keep"},
    {.value = editor::EmptyParagraphs::SceneBreak, .name = "sceneBreak"},
}};

/// What divides the scenes of a text of a project of Scrivener
constexpr std::array<Key<editor::ScrivenerDraftOptions::Scenes>, 3> SCENES_KEYS{{
    {.value = editor::ScrivenerDraftOptions::Scenes::Breaks, .name = "breaks"},
    {.value = editor::ScrivenerDraftOptions::Scenes::Titles, .name = "titles"},
    {.value = editor::ScrivenerDraftOptions::Scenes::None, .name = "none"},
}};

/// The patterns of the titles of the texts of plain text
constexpr std::array<Key<editor::TitlePattern>, 5> TITLE_KEYS{{
    {.value = editor::TitlePattern::Polish, .name = "polish"},
    {.value = editor::TitlePattern::English, .name = "english"},
    {.value = editor::TitlePattern::Number, .name = "number"},
    {.value = editor::TitlePattern::Capitals, .name = "capitals"},
    {.value = editor::TitlePattern::Prefix, .name = "prefix"},
}};

/// The patterns of the titles of the parts of plain text
constexpr std::array<Key<editor::PartPattern>, 3> PART_KEYS{{
    {.value = editor::PartPattern::None, .name = "none"},
    {.value = editor::PartPattern::Polish, .name = "polish"},
    {.value = editor::PartPattern::English, .name = "english"},
}};

/// The name of @p value in @p keys; the first name when it has none
template <typename Value, size_t Count>
const char* nameOf(const std::array<Key<Value>, Count>& keys, Value value) {
    for (const Key<Value>& key : keys) {
        if (key.value == value) {
            return key.name;
        }
    }
    return keys.front().name;
}

/// The value named @p name in @p keys; @p otherwise when none has it
template <typename Value, size_t Count>
Value valueOf(const std::array<Key<Value>, Count>& keys, const std::string& name,
              Value otherwise) {
    for (const Key<Value>& key : keys) {
        if (name == key.name) {
            return key.value;
        }
    }
    return otherwise;
}

/// Choose in @p box the value named @p name in @p keys; nothing when none has it
template <typename Value, size_t Count>
void chooseNamed(QComboBox* box, const std::array<Key<Value>, Count>& keys,
                 const std::string& name) {
    for (const Key<Value>& key : keys) {
        if (name == key.name) {
            chooseData(box, static_cast<int>(key.value));
        }
    }
}

/// The value of @p box as @p Value
template <typename Value>
Value valueIn(const QComboBox* box) {
    return static_cast<Value>(box->currentData().toInt());
}

/// The choice @p key, on or off, the settings keep under @p prefix
bool savedFlag(const std::string& prefix, const char* key) {
    return core::SettingsManager::getInstance().get<bool>(prefix + key);
}

/// The choice @p key, a name, the settings keep under @p prefix
std::string savedName(const std::string& prefix, const char* key) {
    return core::SettingsManager::getInstance().get<std::string>(prefix + key);
}

/// The autocorrect the cleanup of the typography follows: the dashes of Settings > Editor >
/// Auto-correct, and what the writer turned on there
editor::AutoCorrectOptions autoCorrectOfSettings() {
    const auto& settings = core::SettingsManager::getInstance();
    editor::AutoCorrectOptions options;
    options.quotes = settings.get<bool>("editor.autoCorrect.quotes");
    options.apostrophe = settings.get<bool>("editor.autoCorrect.apostrophe");
    options.dialogueDash = settings.get<bool>("editor.autoCorrect.dialogueDash");
    options.dash = settings.get<std::string>("editor.autoCorrect.dialogueDashType") == "enDash"
                       ? editor::DialogueDash::En
                       : editor::DialogueDash::Em;
    options.ellipsis = settings.get<bool>("editor.autoCorrect.ellipsis");
    options.dashBetweenWords = settings.get<bool>("editor.autoCorrect.dashBetweenWords");
    options.wordDash = settings.get<std::string>("editor.autoCorrect.dashBetweenWordsType") ==
                               "emDash"
                           ? editor::DialogueDash::Em
                           : editor::DialogueDash::En;
    options.dialogueDashInDialogue = settings.get<bool>("editor.autoCorrect.dashInDialogue");
    options.doubleHyphen = settings.get<bool>("editor.autoCorrect.doubleHyphen");
    return options;
}

/// The words a comment of Word starts with that make it a to-do or a note: in the program's
/// language, and in English, as the export of Kalahari in English writes them
void addAnnotationLabels(editor::ImportKmlOptions& kml) {
    //: The word a comment of Word starts with that makes it a to-do. In Polish: Do zrobienia
    kml.annotationLabels.emplace_back(editor::AnnotationKind::Todo,
                                      ImportBookDialog::tr("To do"));
    //: The word a comment of Word starts with that makes it a note. In Polish: Notatka
    kml.annotationLabels.emplace_back(editor::AnnotationKind::Note, ImportBookDialog::tr("Note"));
    if (ImportBookDialog::tr("To do") != QLatin1String("To do")) {
        kml.annotationLabels.emplace_back(editor::AnnotationKind::Todo, QStringLiteral("To do"));
        kml.annotationLabels.emplace_back(editor::AnnotationKind::Note, QStringLiteral("Note"));
    }
}

}  // namespace

ImportBookDialog::Target ImportBookDialog::rememberedTarget() {
    return valueOf(TARGET_KEYS,
                   core::SettingsManager::getInstance().get<std::string>("import.target"),
                   Target::Book);
}

std::string ImportBookDialog::settingsPrefix() const {
    return std::string("import.") + nameOf(FORMAT_KEYS, format()) + ".";
}

editor::SplitOptions ImportBookDialog::splitOptions() const {
    editor::SplitOptions options;
    if (format() == ImportFormat::Plugin) {
        return options;  // the plugin's texts: at the headings of their titles, each a title
    }
    options.headingAsTitle = m_headingAsTitleBox->isChecked();
    if (m_wholeButton->isChecked()) {
        options.mode = editor::SplitMode::Whole;
        return options;
    }
    if (format() == ImportFormat::PlainText) {
        return textSplitOptions(options);
    }
    if (m_pagesButton->isChecked()) {
        options.mode = editor::SplitMode::PageBreaks;
        return options;
    }
    options.mode = editor::SplitMode::Headings;
    options.partLevel = m_partLevelBox->currentData().toInt();
    options.textLevel = std::max(1, m_textLevelBox->currentData().toInt());
    return options;
}

editor::SplitOptions ImportBookDialog::textSplitOptions(editor::SplitOptions options) const {
    if (m_pagesButton->isChecked()) {
        options.mode = editor::SplitMode::Marks;  // the empty lines mark the texts
        return options;
    }
    // At the titles: the parts are headings of level 1, the texts of level 2, of level 1 when
    // the text has no parts
    for (const ImportFile& file : m_files) {
        if (!file.isRead()) {
            continue;
        }
        editor::SplitOptions suggested = editor::suggestedSplit(*file.document);
        suggested.headingAsTitle = options.headingAsTitle;
        if (suggested.mode == editor::SplitMode::Headings) {
            return suggested;
        }
    }
    options.mode = editor::SplitMode::Headings;
    return options;
}

ImportReading ImportBookDialog::reading() const {
    ImportReading reading;
    reading.format = format();
    reading.plugin = pluginFormat();
    const int encoding = m_encodingBox->currentData().toInt();
    if (encoding >= 0) {
        reading.encoding = static_cast<editor::TextEncoding>(encoding);
    }
    reading.rejectChanges = m_rejectButton->isChecked();
    reading.scrivener.compiledOnly = m_compiledOnlyBox->isChecked();
    reading.scrivener.scenes = valueIn<editor::ScrivenerDraftOptions::Scenes>(m_scenesBox);
    if (reading.format != ImportFormat::PlainText) {
        return reading;
    }
    editor::TextReadOptions& text = reading.text;
    text.emptyLineParagraphs = m_emptyLineButton->isChecked();
    if (m_headingsButton->isChecked()) {
        text.titles = valueIn<editor::TitlePattern>(m_titlePatternBox);
        text.prefix = m_prefixField->text().trimmed();
        text.parts = valueIn<editor::PartPattern>(m_partPatternBox);
        for (const editor::KindTitle& kind : m_kinds.titles) {
            text.kindTitles += kind.titles;
        }
    } else if (m_pagesButton->isChecked()) {
        text.emptyLinesForText = m_emptyLinesBox->value();
    }
    return reading;
}

ImportBookDialog::Choice ImportBookDialog::choice() const {
    Choice choice;
    choice.format = format();
    for (const ImportFile& file : m_files) {
        choice.files << file.path;
    }
    choice.reading = reading();
    for (const auto& [button, target] : targetButtons()) {
        if (button->isChecked()) {
            choice.target = target;
        }
    }
    choice.place = m_picker->place();
    choice.newBook.title = m_titleField->text().trimmed();
    choice.newBook.author = m_authorField->text().trimmed();
    choice.newBook.language = m_languageBox->currentData().toString();
    choice.newBook.typeId = m_typeBox->currentData().toString();
    choice.newBook.folder = m_newBookFolder;
    choice.wholeFiles = wholeFiles();
    choice.split = splitOptions();
    const bool project = choice.format == ImportFormat::Scrivener;
    if (project) {
        choice.details.synopses = m_synopsesBox->isChecked();
        choice.details.notes = m_projectNotesBox->isChecked();
        choice.details.snapshots = m_snapshotsBox->isChecked();
    }
    choice.research = project && m_researchBox->isChecked();
    choice.kml = kmlOptions(choice.format, choice.target == Target::NewBook
                                               ? choice.newBook.language
                                               : m_book.language);

    // The styles: the plain text's paragraphs in the style chosen, the others as their list
    if (choice.format == ImportFormat::PlainText) {
        choice.styles.insert(QStringLiteral("normal"), m_textStyleBox->currentData().toString());
        return choice;
    }
    for (auto it = m_styleChoices.cbegin(); it != m_styleChoices.cend(); ++it) {
        choice.styles.insert(it.key(), it.value()->currentData().toString());
    }
    return choice;
}

editor::ImportKmlOptions ImportBookDialog::kmlOptions(ImportFormat format,
                                                      const QString& language) const {
    const bool project = format == ImportFormat::Scrivener;
    editor::ImportKmlOptions kml;
    kml.formatting = format == ImportFormat::Docx || project
                         ? valueIn<editor::ImportFormatting>(m_formattingBox)
                         : editor::ImportFormatting::Emphasis;
    kml.bookStyles = m_styles;
    kml.annotations = (format == ImportFormat::Docx && m_commentsBox->isChecked()) ||
                      (project && m_projectCommentsBox->isChecked());
    addAnnotationLabels(kml);
    if (format == ImportFormat::Plugin) {
        // The plugin's texts as it wrote them
        kml.cleanup.empty = editor::EmptyParagraphs::Keep;
        return kml;
    }
    kml.dialogueStyle =
        m_dialogueBox->isChecked() && m_styles.contains(QLatin1String(DIALOGUE_STYLE));
    kml.cleanup.typography = m_typographyBox->isChecked();
    kml.cleanup.autoCorrect = autoCorrectOfSettings();
    kml.cleanup.quoteMarks = editor::QuoteMarks::forLanguage(language);
    kml.cleanup.doubleSpaces = m_doubleSpacesBox->isChecked();
    kml.cleanup.leadingSpaces = m_leadingSpacesBox->isChecked();
    kml.cleanup.sceneMarkers = m_sceneMarkersBox->isChecked();
    kml.cleanup.empty = valueIn<editor::EmptyParagraphs>(m_emptyBox);
    return kml;
}

void ImportBookDialog::loadChoices() {
    const auto& settings = core::SettingsManager::getInstance();
    m_webImagesBox->setChecked(settings.get<bool>("import.webImages"));
    m_acceptChangesButton->setChecked(true);  // of Word documents: their own choice
    if (format() == ImportFormat::Plugin) {
        return;  // the plugin's texts: no choices of the program's formats
    }
    const std::string prefix = settingsPrefix();
    m_headingAsTitleBox->setChecked(savedFlag(prefix, "headingAsTitle"));
    m_dialogueBox->setChecked(savedFlag(prefix, "dialogueStyle"));
    m_typographyBox->setChecked(savedFlag(prefix, "typography"));
    m_doubleSpacesBox->setChecked(savedFlag(prefix, "doubleSpaces"));
    m_leadingSpacesBox->setChecked(savedFlag(prefix, "leadingSpaces"));
    m_sceneMarkersBox->setChecked(savedFlag(prefix, "sceneMarkers"));
    chooseNamed(m_emptyBox, EMPTY_KEYS, savedName(prefix, "emptyParagraphs"));
    m_wholeFilesBox->setChecked(settings.get<bool>("import.wholeFiles"));
    switch (format()) {
        case ImportFormat::Docx:
            chooseNamed(m_formattingBox, FORMATTING_KEYS, savedName(prefix, "formatting"));
            m_commentsBox->setChecked(savedFlag(prefix, "comments"));
            m_rejectButton->setChecked(savedFlag(prefix, "rejectChanges"));
            break;
        case ImportFormat::Scrivener:
            loadProjectChoices(prefix);
            break;
        case ImportFormat::PlainText:
            loadTextChoices(prefix);
            break;
        case ImportFormat::Markdown:
        case ImportFormat::Plugin:
            break;
    }
}

void ImportBookDialog::loadProjectChoices(const std::string& prefix) {
    chooseNamed(m_formattingBox, FORMATTING_KEYS, savedName(prefix, "formatting"));
    m_compiledOnlyBox->setChecked(savedFlag(prefix, "compiledOnly"));
    chooseNamed(m_scenesBox, SCENES_KEYS, savedName(prefix, "scenes"));
    m_synopsesBox->setChecked(savedFlag(prefix, "synopses"));
    m_projectNotesBox->setChecked(savedFlag(prefix, "notes"));
    m_projectCommentsBox->setChecked(savedFlag(prefix, "comments"));
    m_snapshotsBox->setChecked(savedFlag(prefix, "snapshots"));
    m_researchBox->setChecked(savedFlag(prefix, "research"));
}

void ImportBookDialog::loadTextChoices(const std::string& prefix) {
    const std::string split = savedName(prefix, "split");
    m_headingsButton->setChecked(true);  // also of a name the settings do not know
    for (const auto& [button, name] : splitButtons()) {
        if (split == name) {
            button->setChecked(true);
        }
    }
    // The patterns of the language of the book at first
    const bool polish =
        m_book.language.startsWith(QLatin1String("pl")) ||
        (m_book.language.isEmpty() && programLanguage().startsWith(QLatin1String("pl")));
    chooseData(m_titlePatternBox, static_cast<int>(polish ? editor::TitlePattern::Polish
                                                          : editor::TitlePattern::English));
    chooseNamed(m_titlePatternBox, TITLE_KEYS, savedName(prefix, "titles"));
    m_prefixField->setText(QString::fromStdString(savedName(prefix, "prefix")));
    chooseData(m_partPatternBox, static_cast<int>(polish ? editor::PartPattern::Polish
                                                         : editor::PartPattern::English));
    chooseNamed(m_partPatternBox, PART_KEYS, savedName(prefix, "parts"));
    m_emptyLinesBox->setValue(
        core::SettingsManager::getInstance().get<int>(prefix + "emptyLines"));
}

void ImportBookDialog::rememberChoices() const {
    auto& settings = core::SettingsManager::getInstance();
    const Choice now = choice();
    settings.set<std::string>("import.target", nameOf(TARGET_KEYS, now.target));
    if (m_webImages > 0) {
        settings.set<bool>("import.webImages", m_webImagesBox->isChecked());
    }
    if (now.format == ImportFormat::Plugin) {
        return;  // keeps no choices of its own
    }
    if (m_files.size() > 1) {
        settings.set<bool>("import.wholeFiles", m_wholeFilesBox->isChecked());
    }
    const std::string prefix = settingsPrefix();
    settings.set<bool>(prefix + "headingAsTitle", now.split.headingAsTitle);
    settings.set<bool>(prefix + "dialogueStyle", m_dialogueBox->isChecked());
    settings.set<bool>(prefix + "typography", now.kml.cleanup.typography);
    settings.set<bool>(prefix + "doubleSpaces", now.kml.cleanup.doubleSpaces);
    settings.set<bool>(prefix + "leadingSpaces", now.kml.cleanup.leadingSpaces);
    settings.set<bool>(prefix + "sceneMarkers", now.kml.cleanup.sceneMarkers);
    settings.set<std::string>(prefix + "emptyParagraphs",
                              nameOf(EMPTY_KEYS, now.kml.cleanup.empty));
    switch (now.format) {
        case ImportFormat::Docx:
            settings.set<std::string>(prefix + "formatting",
                                      nameOf(FORMATTING_KEYS, now.kml.formatting));
            settings.set<bool>(prefix + "comments", m_commentsBox->isChecked());
            settings.set<bool>(prefix + "rejectChanges", now.reading.rejectChanges);
            break;
        case ImportFormat::Scrivener:
            rememberProjectChoices(prefix, now);
            break;
        case ImportFormat::PlainText:
            rememberTextChoices(prefix);
            break;
        case ImportFormat::Markdown:
        case ImportFormat::Plugin:
            break;
    }
}

void ImportBookDialog::rememberProjectChoices(const std::string& prefix,
                                              const Choice& now) const {
    auto& settings = core::SettingsManager::getInstance();
    settings.set<std::string>(prefix + "formatting", nameOf(FORMATTING_KEYS, now.kml.formatting));
    settings.set<bool>(prefix + "compiledOnly", now.reading.scrivener.compiledOnly);
    settings.set<std::string>(prefix + "scenes", nameOf(SCENES_KEYS, now.reading.scrivener.scenes));
    settings.set<bool>(prefix + "synopses", now.details.synopses);
    settings.set<bool>(prefix + "notes", now.details.notes);
    settings.set<bool>(prefix + "comments", m_projectCommentsBox->isChecked());
    settings.set<bool>(prefix + "snapshots", now.details.snapshots);
    settings.set<bool>(prefix + "research", m_researchBox->isChecked());
}

void ImportBookDialog::rememberTextChoices(const std::string& prefix) const {
    auto& settings = core::SettingsManager::getInstance();
    std::string split = "titles";
    for (const auto& [button, name] : splitButtons()) {
        if (button->isChecked()) {
            split = name;
        }
    }
    settings.set<std::string>(prefix + "split", split);
    settings.set<std::string>(
        prefix + "titles", nameOf(TITLE_KEYS, valueIn<editor::TitlePattern>(m_titlePatternBox)));
    settings.set<std::string>(prefix + "prefix", m_prefixField->text().trimmed().toStdString());
    settings.set<std::string>(
        prefix + "parts", nameOf(PART_KEYS, valueIn<editor::PartPattern>(m_partPatternBox)));
    settings.set<int>(prefix + "emptyLines", m_emptyLinesBox->value());
    settings.set<std::string>(prefix + "style",
                              m_textStyleBox->currentData().toString().toStdString());
}

}  // namespace kalahari::gui::dialogs
