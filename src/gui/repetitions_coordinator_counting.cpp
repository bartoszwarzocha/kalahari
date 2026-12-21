// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file repetitions_coordinator_counting.cpp
/// @brief Counting the repetitions of words: of the text in front or of the whole book, again
///        when the text changes or another one comes to the front

#include "kalahari/gui/repetitions_coordinator.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/spell_check_service.h"
#include "kalahari/editor/word_repetitions.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/repetitions_panel.h"
#include "kalahari/gui/spelling_coordinator.h"

#include <QTimer>

#include <vector>

namespace kalahari::gui {

editor::RepetitionAnalysis RepetitionsCoordinator::analyze(const QList<Text>& texts,
                                                           editor::SpellCheckService* service) {
    QList<QStringList> paragraphs;
    paragraphs.reserve(texts.size());
    for (const Text& text : texts) {
        paragraphs.append(text.paragraphs);
    }
    // The language of the dictionary: its very common words
    const QString dictionary = service != nullptr ? service->currentDictionary() : QString();
    const QString language =
        !dictionary.isEmpty() ? dictionary : SpellingCoordinator::wantedLanguage(m_book);
    return editor::analyzeRepetitions(
        paragraphs, options(language),
        [this, service](const QString& word) { return baseFormOf(word, service); });
}

QString RepetitionsCoordinator::baseFormOf(const QString& word,
                                           editor::SpellCheckService* service) {
    if (service == nullptr) {
        return {};
    }
    // Asked once for each word of the dictionary
    const QString dictionary = service->currentDictionary();
    if (dictionary != m_baseFormsDictionary) {
        m_baseForms.clear();
        m_baseFormsDictionary = dictionary;
    }
    const auto known = m_baseForms.constFind(word);
    if (known != m_baseForms.constEnd()) {
        return known.value();
    }
    const QStringList stems = service->stems(word);
    const QString base =
        stems.isEmpty() ? QString() : editor::chooseBaseForm(word, stems, dictionary);
    m_baseForms.insert(word, base);
    return base;
}

void RepetitionsCoordinator::countChapter() {
    m_countTimer->stop();
    m_changedTexts.clear();
    EditorPanel* panel = currentEditorPanel();
    if (panel == nullptr) {
        m_texts.clear();
        m_analysis = {};
        m_stale = false;
        //: The panel Repetitions without a text in front. In Polish: Na wierzchu nie ma tekstu.
        //: Otwórz rozdział, żeby zobaczyć słowa, które wracają zbyt blisko.
        m_panel->setMessage(tr("No text is in front. Open a chapter to see the words that come "
                               "back too close."));
        updateMarks();
        return;
    }
    editor::BookEditor* editor = panel->getBookEditor();
    follow(editor);
    m_texts = {textOfPanel(*panel)};
    m_analysis = analyze(m_texts, editor->spellCheckService());
    // Counted for the marks while the panel is closed: the whole book when it shows, if chosen
    m_stale = m_panel->scope() == RepetitionsPanel::Scope::Book;
    showResults();
}

void RepetitionsCoordinator::countBook() {
    m_countTimer->stop();
    m_changedTexts.clear();
    m_texts = bookTexts();
    m_stale = false;
    if (m_texts.isEmpty()) {
        m_analysis = {};
        //: The panel Repetitions, the whole book, without texts. In Polish: Książka nie ma
        //: jeszcze tekstu.
        m_panel->setMessage(m_book.project() != nullptr
                                ? tr("The book has no text yet.")
                                : tr("No book is open."));
        updateMarks();
        return;
    }
    for (const Text& text : m_texts) {
        follow(text.editor);
    }
    m_analysis = analyze(m_texts, m_spelling != nullptr ? m_spelling->service() : nullptr);
    core::Logger::getInstance().debug("Repetitions: {} texts, {} words, {} close together",
                                      m_texts.size(), m_analysis.totalWords,
                                      m_analysis.clusters.size());
    showResults();
}

bool RepetitionsCoordinator::counts() const {
    return m_shown || core::SettingsManager::getInstance().get<bool>(HIGHLIGHT_KEY);
}

bool RepetitionsCoordinator::countsBook() const {
    return m_shown && m_panel->scope() == RepetitionsPanel::Scope::Book;
}

void RepetitionsCoordinator::onTextChanged(editor::BookEditor* editor) {
    const int text = textOf(editor);
    if (text < 0) {
        return;
    }
    // The marks of the paragraph written in move with its words: they go until it is counted
    // again; all of them when paragraphs came or went
    std::vector<editor::RepetitionMark> kept;
    if (static_cast<qsizetype>(editor->paragraphCount()) == m_texts.at(text).paragraphs.size()) {
        const int written = editor->cursorPosition().paragraph;
        for (const editor::RepetitionMark& mark : editor->repetitionMarks()) {
            if (mark.paragraph != written) {
                kept.push_back(mark);
            }
        }
    }
    if (kept.size() != editor->repetitionMarks().size()) {
        editor->setRepetitionMarks(kept, markStyle());
    }

    if (!countsBook()) {
        // Counted again when the writing stops, while the panel shows or the words are marked
        if (counts()) {
            m_countTimer->start();
        } else {
            m_stale = true;
        }
        return;
    }
    // The whole book: counted again when the writer asks
    if (!m_changedTexts.contains(text)) {
        m_changedTexts.insert(text);
        showResults();
    }
}

void RepetitionsCoordinator::onCurrentTabChanged() {
    if (countsBook()) {
        updateMarks();
        return;
    }
    if (counts()) {
        refresh();
    } else {
        m_stale = true;
    }
}

}  // namespace kalahari::gui
