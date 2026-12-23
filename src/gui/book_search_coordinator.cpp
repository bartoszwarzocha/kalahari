// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_search_coordinator.cpp
/// @brief Edit > Find in Book...: the search in all the texts of the book in the Search panel
///        (Replace All in Book with Undo: book_search_coordinator_replace.cpp)

#include "kalahari/gui/book_search_coordinator.h"

#include "kalahari/core/book_dictionary.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/card_names.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/editor/search_engine.h"
#include "kalahari/editor/text_footnotes.h"
#include "kalahari/gui/book_texts.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/search_panel.h"

#include <QApplication>
#include <QChar>
#include <QLocale>
#include <QStatusBar>
#include <QString>
#include <QTabWidget>
#include <QTextDocument>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// The command
constexpr const char* FIND_IN_BOOK_COMMAND = "edit.findInBook";

/// How long a short message stays in the status bar, in milliseconds
constexpr int MESSAGE_MS = 8000;

/// How often the panel shows the matches found while the search goes on, in milliseconds
constexpr int PUBLISH_MS = 200;

/// The most of the text before a match the panel shows, and of the text after it
constexpr int CONTEXT_BEFORE = 30;
constexpr int CONTEXT_AFTER = 80;

/// Where the text before a match may start later, to start with a whole word
constexpr int WORD_START_LOOKAHEAD = 12;

/// The character the panel shows where a context is cut
const QChar ELLIPSIS(0x2026);

/// A character of a paragraph the panel shows as a space: a line break, a tab, an object
bool shownAsSpace(QChar c) {
    return c == QChar::LineSeparator || c == QChar::ParagraphSeparator || c == u'\t' ||
           c == u'\n' || c == QChar::ObjectReplacementCharacter;
}

}  // namespace

// =============================================================================
// The line around a match
// =============================================================================

SearchPanelHit shownSearchHit(const QString& line, int offset, int length, const QString& note) {
    offset = std::clamp(offset, 0, static_cast<int>(line.size()));
    length = std::clamp(length, 0, static_cast<int>(line.size()) - offset);

    // Before the match: at most CONTEXT_BEFORE characters, from the start of a word
    int from = std::max(0, offset - CONTEXT_BEFORE);
    const bool cutBefore = from > 0;
    if (cutBefore) {
        for (int i = from; i < std::min(offset, from + WORD_START_LOOKAHEAD); ++i) {
            if (line.at(i).isSpace() || shownAsSpace(line.at(i))) {
                from = i + 1;
                break;
            }
        }
    }
    // After it: at most CONTEXT_AFTER characters
    const int end = offset + length;
    const int to = std::min(static_cast<int>(line.size()), end + CONTEXT_AFTER);
    const bool cutAfter = to < line.size();

    QString context = line.mid(from, to - from);
    for (QChar& c : context) {
        if (shownAsSpace(c)) {
            c = u' ';
        }
    }
    int start = offset - from;
    // Without the spaces it starts with (the match keeps its own)
    qsizetype leading = 0;
    while (leading < start && context.at(leading).isSpace()) {
        ++leading;
    }
    context.remove(0, leading);
    start -= static_cast<int>(leading);
    if (cutBefore) {
        context.prepend(ELLIPSIS);
        ++start;
    }
    if (cutAfter) {
        context.append(ELLIPSIS);
    }
    return {.context = context, .start = start, .length = length, .note = note};
}

namespace {

/// @brief The line of a note's text around a match in the note; the match alone when the
///        paragraph has the note no more
SearchPanelHit noteSearchHit(const editor::SearchableParagraph& paragraph,
                             const editor::SearchMatch& match, const QString& noteName) {
    const auto length = static_cast<int>(match.length);
    const auto note = std::ranges::find(paragraph.notes, match.noteId, &editor::SearchableNote::id);
    if (note == paragraph.notes.cend()) {
        return {.context = match.matchedText, .start = 0, .length = length, .note = QString()};
    }
    // The line of the note's text the match is in
    const int lineStart =
        match.noteOffset > 0
            ? static_cast<int>(note->text.lastIndexOf(u'\n', match.noteOffset - 1)) + 1
            : 0;
    qsizetype lineEnd = note->text.indexOf(u'\n', match.noteOffset);
    if (lineEnd < 0) {
        lineEnd = note->text.size();
    }
    return shownSearchHit(note->text.mid(lineStart, lineEnd - lineStart),
                          match.noteOffset - lineStart, length, noteName);
}

}  // namespace

// =============================================================================
// Construction
// =============================================================================

BookSearchCoordinator::BookSearchCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                                             const WindowParts& parts, PanelShower showPanel,
                                             BookTexts texts, NoticeShower showNotice,
                                             QObject* parent)
    : QObject(parent),
      m_book(book),
      m_commands(commands),
      m_centralTabs(parts.centralTabs),
      m_panel(parts.panel),
      m_showPanel(std::move(showPanel)),
      m_textWithKeys(std::move(texts.withKeys)),
      m_openChapter(std::move(texts.open)),
      m_noteContexts(std::move(texts.noteContexts)),
      m_showNotice(std::move(showNotice)),
      m_statusBar(parts.statusBar),
      m_window(parts.window)
{
    m_sliceTimer.setSingleShot(true);
    m_sliceTimer.setInterval(0);
    connect(&m_sliceTimer, &QTimer::timeout, this, &BookSearchCoordinator::searchSlice);
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(REFRESH_DELAY_MS);
    connect(&m_refreshTimer, &QTimer::timeout, this, &BookSearchCoordinator::refreshChanged);
    m_published.start();

    if (m_panel != nullptr) {
        connectPanel();
        updateMarkColor();
        publish();
    }

    // Another book, or none: what was found and read is of the old one; a series has the
    // option Whole Series, and the matches of the current volume follow it
    auto& projects = m_book;
    connect(&projects, &core::ProjectManager::projectOpened, this,
            &BookSearchCoordinator::showSeries);
    connect(&projects, &core::ProjectManager::projectChanged, this,
            &BookSearchCoordinator::showSeries);
    connect(&projects, &core::ProjectManager::projectClosed, this,
            &BookSearchCoordinator::showSeries);
    connect(&projects, &core::ProjectManager::currentBookChanged, this,
            &BookSearchCoordinator::onCurrentBookChanged);
    showSeries();
    connect(&projects, &core::ProjectManager::projectOpened, this, &BookSearchCoordinator::reset);
    connect(&projects, &core::ProjectManager::projectClosed, this, &BookSearchCoordinator::reset);
    // Format > Footnote Layout...: other numbers of the notes the matches are in
    connect(&projects, &core::ProjectManager::bookFootnotesChanged, this,
            &BookSearchCoordinator::searchAgain);

    // The open texts' changes are followed from when they open (in front of their window)
    if (m_centralTabs != nullptr) {
        const DocumentWindows& windows = DocumentWindows::of(*m_centralTabs);
        const auto followOpen = [this]() {
            const QHash<QString, editor::BookEditor*> open = openEditors();
            for (auto it = open.cbegin(); it != open.cend(); ++it) {
                follow(it.value(), it.key());
            }
        };
        connect(&windows, &DocumentWindows::windowsChanged, this, followOpen);
        connect(&windows, &DocumentWindows::frontChanged, this, followOpen);
    }

    // The color of the hits, as the editors show it
    auto& themes = core::ThemeManager::getInstance();
    connect(&themes, &core::ThemeManager::themeChanged, this,
            &BookSearchCoordinator::updateMarkColor);
    connect(&themes, &core::ThemeManager::editorColorsChanged, this,
            &BookSearchCoordinator::updateMarkColor);
}

void BookSearchCoordinator::connectPanel() {
    connect(m_panel, &SearchPanel::searchRequested, this, &BookSearchCoordinator::search);
    // Chosen with the keys staying in the panel: an open text shows it
    connect(m_panel, &SearchPanel::hitChosen, this, [this](int text, int match) {
        if (text >= 0 && std::cmp_less(text, m_found.size()) &&
            openEditors().contains(m_found[static_cast<size_t>(text)].elementId)) {
            goToMatch(text, match, false);
        }
    });
    connect(m_panel, &SearchPanel::hitActivated, this,
            [this](int text, int match, bool keys) { goToMatch(text, match, keys); });
    connect(m_panel, &SearchPanel::replaceAllRequested, this, [this]() { replaceAllInBook(); });
    connect(m_panel, &SearchPanel::editorFocusRequested, this, [this]() {
        if (m_centralTabs == nullptr) {
            return;
        }
        if (auto* front =
                qobject_cast<EditorPanel*>(DocumentWindows::of(*m_centralTabs).frontPage());
            front != nullptr && front->getBookEditor() != nullptr) {
            front->getBookEditor()->window()->activateWindow();
            front->getBookEditor()->setFocus(Qt::OtherFocusReason);
        }
    });
}

void BookSearchCoordinator::connectCommands() {
    auto& registry = m_commands;
    if (Command* command = registry.getCommand(FIND_IN_BOOK_COMMAND)) {
        command->execute = [this]() { findInBook(); };
        command->isEnabled = [this]() { return m_book.isProjectOpen(); };
        //: Why Edit > Find in Book... is greyed out. In Polish: Żadna książka nie jest otwarta
        command->disabledReason = []() { return tr("No book is open"); };
        registry.updateActionState(FIND_IN_BOOK_COMMAND);
    }
    auto& projects = m_book;
    const auto updateCommand = [this]() { m_commands.updateActionState(FIND_IN_BOOK_COMMAND); };
    connect(&projects, &core::ProjectManager::projectOpened, this, updateCommand);
    connect(&projects, &core::ProjectManager::projectClosed, this, updateCommand);
}

BookSearchCoordinator::~BookSearchCoordinator() {
    forgetUndo();
    for (const QPointer<editor::BookEditor>& editor : std::as_const(m_sharing)) {
        if (editor != nullptr && editor->sharedHistory() == this) {
            editor->setSharedHistory(nullptr);
        }
    }
}

// =============================================================================
// The search
// =============================================================================

void BookSearchCoordinator::findInBook() {
    if (m_panel == nullptr) {
        return;
    }
    m_card.reset();
    if (m_showPanel) {
        m_showPanel();
    }
    // What is selected in the text with the keys, else what its find bar searches for, with
    // the bar's options
    if (editor::BookEditor* text = m_textWithKeys ? m_textWithKeys() : nullptr) {
        const editor::SearchEngine* bar = text->searchEngine();
        const QString selected = text->searchTextFromSelection();
        if (!selected.isEmpty()) {
            m_panel->setSearchText(selected);
        } else if (bar != nullptr && bar->isActive()) {
            m_panel->setSearchText(bar->searchText());
        }
        if (bar != nullptr && bar->isActive()) {
            m_panel->setOptions(bar->options());
        }
    }
    m_panel->focusSearchField();
    search();
}

void BookSearchCoordinator::findInBook(const QString& text) {
    m_card.reset();
    findName(text, false);
}

void BookSearchCoordinator::findCardInBook(const QString& cardId) {
    const core::ProjectElement* card = m_book.findElement(cardId);
    if (card == nullptr) {
        return;
    }
    m_card = CardQuery{.text = card->title.trimmed(), .cardId = cardId};
    findName(card->title, m_book.bookDictionary().findNameOfCard(cardId) != nullptr);
}

void BookSearchCoordinator::findName(const QString& text, bool allForms) {
    if (m_panel == nullptr || text.trimmed().isEmpty()) {
        return;
    }
    if (m_showPanel) {
        m_showPanel();
    }
    m_panel->setSearchText(text.trimmed());
    editor::SearchOptions options;
    options.wholeWord = true;
    options.allForms = allForms;
    m_panel->setOptions(options);
    m_panel->focusSearchField();
    search();
}

QStringList BookSearchCoordinator::formsToFind(const QString& text) const {
    if (m_card && m_card->text == text) {
        if (const core::DictionaryName* name =
                m_book.bookDictionary().findNameOfCard(m_card->cardId)) {
            return core::cardForms(*name);
        }
    }
    return m_formsOf ? m_formsOf(text) : QStringList();
}

void BookSearchCoordinator::search() {
    m_sliceTimer.stop();
    m_refreshTimer.stop();
    m_changed.clear();
    m_queue.clear();
    m_next = 0;
    m_found.clear();
    m_query.reset();

    const QString text = m_panel != nullptr ? m_panel->searchText() : QString();
    if (m_panel == nullptr || !m_book.isProjectOpen() || text.isEmpty()) {
        publish();
        return;
    }
    m_query = Query{.text = text, .options = m_panel->options()};
    if (m_query->options.allForms) {
        m_query->options.forms = formsToFind(text);
    }
    m_engine.setSearchText(text);
    m_engine.setOptions(m_query->options);
    if (m_engine.canSearch()) {
        queueTexts();
    }
    m_published.restart();
    searchSlice();  // the first texts at once
}

void BookSearchCoordinator::queueTexts() {
    const bool wholeSeries = m_panel != nullptr && m_panel->wholeSeries();
    const QList<core::ProjectBook>& volumes = m_book.project()->books;
    for (qsizetype index = 0; index < volumes.size(); ++index) {
        const core::ProjectBook& volume = volumes.at(index);
        if (!wholeSeries && &volume != m_book.book()) {
            continue;
        }
        for (const BookTextElement& element : bookTextElements(m_book, &volume)) {
            const QString& title = element.element->title;
            //: A text among the matches of the whole series, with the number of its volume.
            //: In Polish: %1, tom %2
            m_queue.append(
                {.elementId = element.element->id,
                 .title = wholeSeries ? tr("%1, volume %2").arg(title).arg(index + 1) : title});
        }
    }
}

void BookSearchCoordinator::onCurrentBookChanged() {
    if (m_panel != nullptr && !m_panel->wholeSeries()) {
        searchAgain();
    }
}

void BookSearchCoordinator::showSeries() {
    if (m_panel == nullptr) {
        return;
    }
    const bool before = m_panel->wholeSeries();
    m_panel->setSeries(m_book.isProjectOpen() && m_book.isSeries());
    if (before && !m_panel->wholeSeries()) {
        searchAgain();
    }
}

void BookSearchCoordinator::searchAgain() {
    if (m_query) {
        search();
    }
}

void BookSearchCoordinator::finishSearch() {
    m_sliceTimer.stop();
    while (isSearching()) {
        searchSlice();
    }
    m_sliceTimer.stop();
}

void BookSearchCoordinator::searchSlice() {
    QElapsedTimer clock;
    clock.start();
    const QHash<QString, editor::BookEditor*> open = openEditors();
    const size_t before = m_found.size();
    while (isSearching()) {
        const QueuedText& text = m_queue.at(m_next++);
        TextMatches matches =
            searchText(text.elementId, text.title, open.value(text.elementId, nullptr));
        if (!matches.matches.empty()) {
            m_found.push_back(std::move(matches));
        }
        if (clock.elapsed() >= SLICE_MS) {
            break;
        }
    }
    if (isSearching()) {
        // The matches so far now and then, how far it is always
        if (m_found.size() != before && m_published.elapsed() >= PUBLISH_MS) {
            publish();
        } else if (m_panel != nullptr) {
            m_panel->setStatus(tr("Searching... %1 of %n texts", nullptr,
                                  static_cast<int>(m_queue.size()))
                                   .arg(m_next));
        }
        m_sliceTimer.start();
        return;
    }
    publish();
    // The texts changed while the search went on: their matches as they are now
    if (!m_changed.isEmpty()) {
        m_refreshTimer.start();
    }
    emit searchFinished();
}

const std::vector<editor::SearchableParagraph>&
BookSearchCoordinator::paragraphsOf(const QString& elementId, editor::BookEditor* editor) {
    ReadText& read = m_read[elementId];
    if (editor != nullptr && editor->textDocument() != nullptr) {
        follow(editor, elementId);
        if (!read.current) {
            read.paragraphs = editor::searchableParagraphs(*editor->textDocument());
            read.current = true;
            read.signature.clear();  // read as it is kept again, once it is closed
        }
        return read.paragraphs;
    }
    read.current = false;
    if (const std::optional<QString> kml = savedTextIfChanged(m_book, elementId, read.signature)) {
        read.paragraphs = editor::searchableParagraphsOfKml(*kml);
    }
    return read.paragraphs;
}

BookSearchCoordinator::TextMatches BookSearchCoordinator::searchText(const QString& elementId,
                                                                     const QString& title,
                                                                     editor::BookEditor* editor) {
    TextMatches result{.elementId = elementId, .title = title, .matches = {}, .hits = {}};
    const std::vector<editor::SearchableParagraph>& paragraphs = paragraphsOf(elementId, editor);
    result.matches = m_engine.findIn(paragraphs);
    if (result.matches.empty()) {
        return result;
    }

    // The names of its notes, with their numbers, for the matches in them
    QHash<QString, QString> noteNames;
    if (std::any_of(result.matches.cbegin(), result.matches.cend(),
                    [](const editor::SearchMatch& match) { return match.inNote(); })) {
        noteNames = noteNamesOf(paragraphs, footnoteContextOf(elementId, editor));
    }

    // The lines around the first matches
    const size_t listed = std::min(result.matches.size(), static_cast<size_t>(MAX_LISTED_MATCHES));
    result.hits.reserve(static_cast<qsizetype>(listed));
    for (size_t i = 0; i < listed; ++i) {
        const editor::SearchMatch& match = result.matches[i];
        const auto length = static_cast<int>(match.length);
        const auto number = static_cast<size_t>(match.paragraph);
        if (number >= paragraphs.size()) {
            break;
        }
        const editor::SearchableParagraph& paragraph = paragraphs[number];
        if (!match.inNote()) {
            result.hits.append(shownSearchHit(paragraph.text, match.paragraphOffset, length));
            continue;
        }
        result.hits.append(noteSearchHit(paragraph, match, noteNames.value(match.noteId)));
    }
    return result;
}

editor::FootnoteContext BookSearchCoordinator::footnoteContextOf(const QString& elementId,
                                                                 editor::BookEditor* editor) const {
    if (editor != nullptr) {
        return editor->footnoteContext();
    }
    return m_noteContexts ? m_noteContexts(elementId) : editor::FootnoteContext{};
}

QHash<QString, QString> BookSearchCoordinator::noteNamesOf(
    const std::vector<editor::SearchableParagraph>& paragraphs,
    const editor::FootnoteContext& context) {
    QHash<QString, QString> noteNames;
    int footnotes = context.footnotesBefore;
    int endnotes = context.endnotesBefore;
    for (const editor::SearchableParagraph& paragraph : paragraphs) {
        for (const editor::SearchableNote& note : paragraph.notes) {
            if (note.kind == editor::NoteKind::Endnote) {
                //: A match in an endnote in the Search panel. In Polish: przypis końcowy %1
                noteNames.insert(note.id, tr("endnote %1").arg(editor::noteNumberText(
                                              ++endnotes, context.endnoteFormat)));
            } else {
                //: A match in a footnote in the Search panel. In Polish: przypis dolny %1
                noteNames.insert(note.id, tr("footnote %1").arg(editor::noteNumberText(
                                              ++footnotes, context.footnoteFormat)));
            }
        }
    }
    return noteNames;
}

void BookSearchCoordinator::refreshChanged() {
    if (isSearching()) {
        m_refreshTimer.start();  // once the search is through
        return;
    }
    const QSet<QString> changed = std::exchange(m_changed, {});
    if (!m_query || changed.isEmpty()) {
        return;
    }
    // The texts in the order of the book: those changed searched again, and those with
    // matches in their notes (the numbers of their notes can follow those of a text before)
    const QHash<QString, editor::BookEditor*> open = openEditors();
    QHash<QString, size_t> before;
    for (size_t i = 0; i < m_found.size(); ++i) {
        before.insert(m_found[i].elementId, i);
    }
    const auto inNotes = [this, &before](const QString& elementId) {
        const auto it = before.constFind(elementId);
        return it != before.cend() &&
               std::any_of(m_found[it.value()].matches.cbegin(), m_found[it.value()].matches.cend(),
                           [](const editor::SearchMatch& match) { return match.inNote(); });
    };
    std::vector<TextMatches> found;
    for (const QueuedText& text : std::as_const(m_queue)) {
        if (changed.contains(text.elementId) || inNotes(text.elementId)) {
            TextMatches matches =
                searchText(text.elementId, text.title, open.value(text.elementId, nullptr));
            if (!matches.matches.empty()) {
                found.push_back(std::move(matches));
            }
        } else if (const auto it = before.constFind(text.elementId); it != before.cend()) {
            found.push_back(std::move(m_found[it.value()]));
        }
    }
    m_found = std::move(found);
    publish();
}

void BookSearchCoordinator::publish() {
    m_published.restart();
    if (m_panel == nullptr) {
        return;
    }
    QList<SearchPanelText> texts;
    int listed = 0;
    int total = 0;
    for (const TextMatches& text : m_found) {
        SearchPanelText shown{.key = text.elementId,
                              .title = text.title,
                              .count = static_cast<int>(text.matches.size()),
                              .hits = {}};
        shown.hits = text.hits.mid(0, std::max(0, MAX_LISTED_MATCHES - listed));
        listed += static_cast<int>(shown.hits.size());
        total += shown.count;
        texts.append(std::move(shown));
    }
    m_panel->setTexts(texts);

    QString status;
    if (!m_book.isProjectOpen()) {
        //: The Search panel without a book. In Polish: Żadna książka nie jest otwarta
        status = tr("No book is open");
    } else if (!m_query) {
        //: The Search panel before a search. In Polish: Wpisz, czego szukać we wszystkich
        //: tekstach książki.
        status = tr("Type what to find in all the texts of the book.");
    } else if (!m_engine.canSearch()) {
        //: In Polish: Wyrażenie regularne jest nieprawidłowe.
        status = tr("The regular expression is not valid.");
    } else if (isSearching()) {
        //: How far the search of the book is. In Polish: Szukanie... %1 z %n tekstu / z %n
        //: tekstów / z %n tekstów
        status = tr("Searching... %1 of %n texts", nullptr, static_cast<int>(m_queue.size()))
                     .arg(m_next);
    } else if (total == 0) {
        //: In Polish: W książce nie ma trafień.
        status = tr("No matches in the book.");
    } else {
        //: What the search of the book found: "12 matches" (%1) "in 4 texts" (%2). In Polish
        //: the same: %1 %2.
        status = tr("%1 %2.").arg(
            //: In Polish: %n trafienie / %n trafienia / %n trafień
            tr("%n matches", nullptr, total),
            //: In Polish: w %n tekście / w %n tekstach / w %n tekstach
            tr("in %n texts", nullptr, static_cast<int>(m_found.size())));
        if (listed < total) {
            //: In Polish: Lista pokazuje pierwsze %1.
            status += QLatin1Char(' ') +
                      tr("The list shows the first %1.").arg(QLocale().toString(listed));
        }
    }
    m_panel->setStatus(status);
    const QString whyNot = whyNotReplace();
    m_panel->setReplaceEnabled(whyNot.isEmpty(), whyNot);
}

// =============================================================================
// The texts
// =============================================================================

QHash<QString, editor::BookEditor*> BookSearchCoordinator::openEditors() const {
    QHash<QString, editor::BookEditor*> editors;
    if (m_centralTabs == nullptr) {
        return editors;
    }
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        auto* panel = qobject_cast<EditorPanel*>(page);
        const QString elementId = page->property("elementId").toString();
        if (panel != nullptr && panel->getBookEditor() != nullptr && !elementId.isEmpty()) {
            editors.insert(elementId, panel->getBookEditor());
        }
    }
    return editors;
}

EditorPanel* BookSearchCoordinator::panelOf(const editor::BookEditor* editor) const {
    if (m_centralTabs == nullptr || editor == nullptr) {
        return nullptr;
    }
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        auto* panel = qobject_cast<EditorPanel*>(page);
        if (panel != nullptr && panel->getBookEditor() == editor) {
            return panel;
        }
    }
    return nullptr;
}

void BookSearchCoordinator::follow(editor::BookEditor* editor, const QString& elementId) {
    if (editor == nullptr || elementId.isEmpty() || m_followed.contains(editor)) {
        return;
    }
    // Its document, and the next one it gets (another text read into it)
    const auto watchDocument = [this, editor, elementId]() {
        disconnect(m_followed.value(editor));
        QMetaObject::Connection connection;
        if (QTextDocument* document = editor->textDocument()) {
            connection = connect(document, &QTextDocument::contentsChanged, this,
                                 [this, elementId]() { onTextChanged(elementId); });
        }
        m_followed.insert(editor, connection);
    };
    m_followed.insert(editor, QMetaObject::Connection());
    connect(editor, &editor::BookEditor::documentChanged, this, [this, watchDocument, elementId]() {
        watchDocument();
        onTextChanged(elementId);
    });
    // Closed: its matches as the book keeps it (its changes saved or not)
    connect(editor, &QObject::destroyed, this, [this, editor, elementId]() {
        m_followed.remove(editor);
        onTextChanged(elementId);
    });
    watchDocument();
}

void BookSearchCoordinator::onTextChanged(const QString& elementId) {
    if (const auto it = m_read.find(elementId); it != m_read.end()) {
        it->current = false;
    }
    if (m_query) {
        m_changed.insert(elementId);
        m_refreshTimer.start();
    }
}

// =============================================================================
// Going to a match
// =============================================================================

bool BookSearchCoordinator::goToMatch(int text, int match, bool keys) {
    if (text < 0 || text >= static_cast<int>(m_found.size()) || match < 0 ||
        match >= static_cast<int>(m_found[static_cast<size_t>(text)].matches.size())) {
        return false;
    }
    const QString elementId = m_found[static_cast<size_t>(text)].elementId;
    // A click on a match leaves the keys in the panel (the text opening takes them)
    const bool panelHasKeys =
        m_panel != nullptr && m_panel->isAncestorOf(QApplication::focusWidget());

    // The text in front, opened if it is not
    editor::BookEditor* editor = editorInFront(elementId);
    if (editor == nullptr) {
        return false;
    }
    follow(editor, elementId);

    // A text changed since it was searched: its matches as they are now
    if (!showMatch(editor, text, match) && !showChangedMatch(editor, elementId, match)) {
        return false;
    }

    if (keys) {
        editor->window()->activateWindow();
        editor->setFocus(Qt::OtherFocusReason);
    } else if (panelHasKeys) {
        // Back to the widget of the panel they were in (the tree of the matches)
        m_panel->window()->activateWindow();
        QWidget* last = m_panel->focusWidget();
        (last != nullptr ? last : m_panel)->setFocus(Qt::OtherFocusReason);
    }
    return true;
}

editor::BookEditor* BookSearchCoordinator::editorInFront(const QString& elementId) {
    editor::BookEditor* editor = openEditors().value(elementId, nullptr);
    if (editor == nullptr && m_openChapter) {
        m_openChapter(elementId);
        return openEditors().value(elementId, nullptr);
    }
    if (editor != nullptr && m_centralTabs != nullptr) {
        if (EditorPanel* const panel = panelOf(editor); panel != nullptr) {
            DocumentWindows::of(*m_centralTabs).showPage(panel);
        }
    }
    return editor;
}

bool BookSearchCoordinator::showMatch(editor::BookEditor* editor, int text, int match) const {
    const TextMatches& found = m_found[static_cast<size_t>(text)];
    return match >= 0 && std::cmp_less(match, found.matches.size()) &&
           editor->goToSearchMatch(found.matches[static_cast<size_t>(match)]);
}

bool BookSearchCoordinator::showChangedMatch(editor::BookEditor* editor,
                                             const QString& elementId, int match) {
    finishSearch();  // refreshChanged() waits for the search otherwise
    m_changed.insert(elementId);
    m_read[elementId].current = false;
    refreshChanged();
    const auto it = std::ranges::find(m_found, elementId, &TextMatches::elementId);
    if (it == m_found.end()) {
        //: In Polish: Tekst zmienił się i nie ma już tego trafienia.
        say(tr("The text changed and does not have this match any more."));
        return false;
    }
    const auto text = static_cast<int>(it - m_found.begin());
    match = std::min(match, static_cast<int>(it->matches.size()) - 1);
    if (m_panel != nullptr) {
        m_panel->setCurrentHit({.text = text, .hit = match});
    }
    return showMatch(editor, text, match);
}

// =============================================================================
// The rest
// =============================================================================

void BookSearchCoordinator::updateMarkColor() {
    if (m_panel == nullptr) {
        return;
    }
    const editor::EditorColors defaults;
    m_panel->setMarkColor(editor::underTextColor(
        core::ThemeManager::getInstance().editorColor(editor::SEARCH_MATCH_COLOR_KEY,
                                                      defaults.searchMatch),
        editor::SEARCH_MATCH_OPACITY));
}

void BookSearchCoordinator::reset() {
    forgetUndo();
    m_sliceTimer.stop();
    m_refreshTimer.stop();
    m_queue.clear();
    m_next = 0;
    m_found.clear();
    m_read.clear();
    m_changed.clear();
    m_query.reset();
    if (m_panel != nullptr && !m_panel->searchText().isEmpty() &&
        m_book.isProjectOpen()) {
        search();  // the new book
    } else {
        publish();
    }
}

void BookSearchCoordinator::say(const QString& message) const {
    if (m_statusBar != nullptr && !message.isEmpty()) {
        m_statusBar->showMessage(message, MESSAGE_MS);
    }
}

}  // namespace kalahari::gui
