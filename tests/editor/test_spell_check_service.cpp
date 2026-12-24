// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_spell_check_service.cpp
/// @brief The spelling dictionary: loading (also in the background, also for two services
///        at a time), what is checked and the writer's own words (also shared)

#include "kalahari/editor/spell_check_service.h"
#include "kalahari_tests/editor/editor_test_utils.h"

#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QObject>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>

#include <memory>
#include <optional>

namespace kalahari::editor {

using kalahari::test::DICTIONARY_WAIT_MS;
using kalahari::test::runEventLoop;
using kalahari::test::waitUntil;

namespace {

/// What a service tells: changes of the words, dictionaries loaded and errors
class ServiceSignals {
public:
    explicit ServiceSignals(const SpellCheckService& service) {
        QObject::connect(&service, &SpellCheckService::wordsChanged, &m_context,
                         [this]() { ++m_changed; });
        QObject::connect(&service, &SpellCheckService::dictionaryLoaded, &m_context,
                         [this](const QString& dictionary) { m_loaded.append(dictionary); });
        QObject::connect(&service, &SpellCheckService::dictionaryError, &m_context,
                         [this](const QString& error) { m_errors.append(error); });
    }

    /// How many times the words changed (wordsChanged())
    [[nodiscard]] int changed() const { return m_changed; }
    /// The dictionaries loaded (dictionaryLoaded())
    [[nodiscard]] const QStringList& loaded() const { return m_loaded; }
    /// The errors of the dictionaries (dictionaryError())
    [[nodiscard]] const QStringList& errors() const { return m_errors; }

private:
    int m_changed = 0;
    QStringList m_loaded;
    QStringList m_errors;
    QObject m_context;  ///< Gone first: no signal reaches the counts after them
};

/// The misspelled words of a text, as written
QStringList misspelled(const SpellCheckService& service, const QString& text) {
    QStringList words;
    for (const SpellErrorInfo& error : service.checkParagraph(text)) {
        CHECK(text.mid(error.startPos, error.length) == error.word);
        words.append(error.word);
    }
    return words;
}

/// A service checking with the shipped English dictionary
std::unique_ptr<SpellCheckService> english() {
    auto service = std::make_unique<SpellCheckService>();
    REQUIRE(service->loadDictionary(QStringLiteral("en_US")));
    return service;
}

/// The lines of a text file, as UTF-8
QStringList linesOf(const QString& path) {
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly | QIODevice::Text));
    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);
    QStringList lines;
    while (!in.atEnd()) {
        lines.append(in.readLine());
    }
    return lines;
}

}  // namespace

// ============================================================================
// Dictionaries
// ============================================================================

TEST_CASE("SpellCheckService: without a dictionary every word is right", "[editor][spell_check]") {
    const SpellCheckService service;
    CHECK(service.isEnabled());
    CHECK_FALSE(service.isDictionaryLoaded());
    CHECK_FALSE(service.isActive());
    CHECK_FALSE(service.isLoading());
    CHECK(service.currentDictionary().isEmpty());

    CHECK(service.isCorrect(QStringLiteral("errrors")));
    CHECK(service.suggestions(QStringLiteral("errrors")).isEmpty());
    CHECK(service.checkParagraph(QStringLiteral("This is a tset with errrors.")).isEmpty());
}

TEST_CASE("SpellCheckService: the shipped dictionaries", "[editor][spell_check]") {
    const QStringList dictionaries = SpellCheckService::availableDictionaries();
    REQUIRE(dictionaries.contains(QStringLiteral("pl_PL")));
    REQUIRE(dictionaries.contains(QStringLiteral("en_US")));

    // A language picks its main dictionary
    CHECK(SpellCheckService::dictionaryFor(QStringLiteral("pl")) == QStringLiteral("pl_PL"));
    CHECK(SpellCheckService::dictionaryFor(QStringLiteral("en")) == QStringLiteral("en_US"));
    CHECK(SpellCheckService::dictionaryFor(QStringLiteral("pl-PL")) == QStringLiteral("pl_PL"));
    CHECK(SpellCheckService::dictionaryFor(QStringLiteral(" en_US ")) == QStringLiteral("en_US"));

    // A language without a dictionary has none
    CHECK(SpellCheckService::dictionaryFor(QStringLiteral("xx")).isEmpty());
    CHECK(SpellCheckService::dictionaryFor(QString()).isEmpty());
}

TEST_CASE("SpellCheckService: a dictionary loaded now", "[editor][spell_check]") {
    SpellCheckService service;
    const ServiceSignals told(service);

    REQUIRE(service.loadDictionary(QStringLiteral("en_US")));
    CHECK(service.isDictionaryLoaded());
    CHECK(service.isActive());
    CHECK(service.currentDictionary() == QStringLiteral("en_US"));
    CHECK(told.loaded() == QStringList{"en_US"});
    CHECK(told.changed() == 1);

    // A dictionary that is not there: the one loaded before stays
    CHECK_FALSE(service.loadDictionary(QStringLiteral("xx_YY")));
    CHECK(told.errors().size() == 1);
    CHECK(service.currentDictionary() == QStringLiteral("en_US"));
    CHECK(told.changed() == 1);
}

TEST_CASE("SpellCheckService: a dictionary loaded in the background", "[editor][spell_check]") {
    SpellCheckService service;
    const ServiceSignals told(service);

    service.loadDictionaryInBackground(QStringLiteral("pl_PL"));
    CHECK(service.isLoading());
    CHECK_FALSE(service.isDictionaryLoaded());
    REQUIRE(waitUntil([&told]() { return !told.loaded().isEmpty(); }, DICTIONARY_WAIT_MS));
    CHECK_FALSE(service.isLoading());
    CHECK(service.currentDictionary() == QStringLiteral("pl_PL"));
    CHECK(told.loaded() == QStringList{"pl_PL"});
    CHECK(told.changed() == 1);
    CHECK(misspelled(service, QStringLiteral("Ta ksi\u0105\u017cka ma b\u0142\u0105d: "
                                             "ksi\u0105rzka.")) ==
          QStringList{QStringLiteral("ksi\u0105rzka")});

    SECTION("the last dictionary asked for is the one loaded") {
        // The Polish one checks the words until another is ready; asked for again while
        // the English one loads, it stays and the English one is dropped
        service.loadDictionaryInBackground(QStringLiteral("en_US"));
        CHECK(service.currentDictionary() == QStringLiteral("pl_PL"));
        service.loadDictionaryInBackground(QStringLiteral("pl_PL"));
        REQUIRE(waitUntil([&service]() { return !service.isLoading(); }, DICTIONARY_WAIT_MS));
        CHECK(service.currentDictionary() == QStringLiteral("pl_PL"));
        CHECK(told.loaded() == QStringList{"pl_PL"});
        CHECK(told.changed() == 1);

        service.loadDictionaryInBackground(QStringLiteral("en_US"));
        REQUIRE(waitUntil([&told]() { return told.loaded().size() == 2; }, DICTIONARY_WAIT_MS));
        CHECK(service.currentDictionary() == QStringLiteral("en_US"));
        CHECK(told.changed() == 2);
    }

    SECTION("a dictionary that is not there is an error, and the one in use stays") {
        service.loadDictionaryInBackground(QStringLiteral("xx_YY"));
        CHECK_FALSE(service.isLoading());
        REQUIRE(told.errors().size() == 1);
        CHECK(told.errors().front().contains(QStringLiteral("xx_YY")));
        CHECK(service.currentDictionary() == QStringLiteral("pl_PL"));
        CHECK(told.changed() == 1);
    }

    SECTION("a language without a dictionary checks nothing") {
        service.unloadDictionary();
        CHECK_FALSE(service.isDictionaryLoaded());
        CHECK(service.currentDictionary().isEmpty());
        CHECK(told.changed() == 2);
        CHECK(service.checkParagraph(QStringLiteral("ksi\u0105rzka")).isEmpty());

        // The dictionary kept is checked with again at once
        service.loadDictionaryInBackground(QStringLiteral("pl_PL"));
        CHECK_FALSE(service.isLoading());
        CHECK(service.currentDictionary() == QStringLiteral("pl_PL"));
        CHECK(told.changed() == 3);
    }
}

TEST_CASE("SpellCheckService: a dictionary released", "[editor][spell_check]") {
    auto service = english();
    const ServiceSignals told(*service);

    service->releaseDictionary();
    CHECK_FALSE(service->isDictionaryLoaded());
    CHECK(service->currentDictionary().isEmpty());
    CHECK(told.changed() == 1);
    CHECK(service->checkParagraph(QStringLiteral("errrors")).isEmpty());

    // Its memory is gone: the dictionary is loaded again, not checked with at once
    service->loadDictionaryInBackground(QStringLiteral("en_US"));
    CHECK(service->isLoading());
    REQUIRE(waitUntil([&told]() { return told.loaded() == QStringList{"en_US"}; },
                      DICTIONARY_WAIT_MS));
    CHECK(misspelled(*service, QStringLiteral("errrors")) == QStringList{"errrors"});

    // Released while it loads: it is not checked with when it is ready
    service->releaseDictionary();
    service->loadDictionaryInBackground(QStringLiteral("pl_PL"));
    service->releaseDictionary();
    REQUIRE(waitUntil([&service]() { return !service->isLoading(); }, DICTIONARY_WAIT_MS));
    CHECK_FALSE(service->isDictionaryLoaded());
    CHECK(told.loaded() == QStringList{"en_US"});
}

TEST_CASE("SpellCheckService: dictionaries of two services loaded at the same time",
          "[editor][spell_check]") {
    // Hunspell's tables shared by its dictionaries: they are made and destroyed one at a time
    SpellCheckService polish;
    SpellCheckService english;
    polish.loadDictionaryInBackground(QStringLiteral("pl_PL"));
    english.loadDictionaryInBackground(QStringLiteral("en_US"));
    REQUIRE(waitUntil([&polish, &english]() { return !polish.isLoading() && !english.isLoading(); },
                      DICTIONARY_WAIT_MS));
    CHECK(polish.currentDictionary() == QStringLiteral("pl_PL"));
    CHECK(english.currentDictionary() == QStringLiteral("en_US"));
    CHECK(misspelled(polish, QStringLiteral("To jest b\u0142\u0105d: ksi\u0105rzka.")) ==
          QStringList{QStringLiteral("ksi\u0105rzka")});
    CHECK(misspelled(english, QStringLiteral("This is an errror.")) == QStringList{"errror"});

    // One is released and another destroyed while a dictionary is being made: they go once
    // it is made, and the one made checks the words
    english.loadDictionaryInBackground(QStringLiteral("pl_PL"));
    polish.releaseDictionary();
    auto third = std::make_unique<SpellCheckService>();
    REQUIRE(third->loadDictionary(QStringLiteral("en_US")));
    third->loadDictionaryInBackground(QStringLiteral("pl_PL"));
    third.reset();
    REQUIRE(waitUntil([&english]() { return !english.isLoading(); }, DICTIONARY_WAIT_MS));
    runEventLoop(100);
    CHECK_FALSE(polish.isDictionaryLoaded());
    CHECK(english.currentDictionary() == QStringLiteral("pl_PL"));
    CHECK(misspelled(english, QStringLiteral("To jest b\u0142\u0105d: ksi\u0105rzka.")) ==
          QStringList{QStringLiteral("ksi\u0105rzka")});
}

TEST_CASE("SpellCheckService: closed while a dictionary loads", "[editor][spell_check]") {
    // The loading thread is waited for: nothing is left behind (sanitizers)
    auto service = std::make_unique<SpellCheckService>();
    service->loadDictionaryInBackground(QStringLiteral("pl_PL"));
    CHECK(service->isLoading());
    service.reset();

    // And a dictionary loaded now drops the one loading
    SpellCheckService other;
    other.loadDictionaryInBackground(QStringLiteral("pl_PL"));
    REQUIRE(other.loadDictionary(QStringLiteral("en_US")));
    CHECK_FALSE(other.isLoading());
    runEventLoop(50);
    CHECK(other.currentDictionary() == QStringLiteral("en_US"));
}

TEST_CASE("SpellCheckService: turning the checking off", "[editor][spell_check]") {
    auto service = english();
    const ServiceSignals told(*service);

    service->setEnabled(false);
    CHECK_FALSE(service->isActive());
    CHECK(service->checkParagraph(QStringLiteral("errrors")).isEmpty());
    CHECK(told.changed() == 1);
    service->setEnabled(false);
    CHECK(told.changed() == 1);

    service->setEnabled(true);
    CHECK(service->isActive());
    CHECK(misspelled(*service, QStringLiteral("errrors")) == QStringList{"errrors"});
    CHECK(told.changed() == 2);
}

// ============================================================================
// What is checked
// ============================================================================

TEST_CASE("SpellCheckService: the words checked", "[editor][spell_check]") {
    auto service = english();

    SECTION("misspelled words where they are") {
        const QString text = QStringLiteral("The chaptre is reddy.");
        const QList<SpellErrorInfo> errors = service->checkParagraph(text);
        REQUIRE(errors.size() == 2);
        CHECK(errors[0] == SpellErrorInfo(4, 7, QStringLiteral("chaptre")));
        CHECK(errors[1] == SpellErrorInfo(15, 5, QStringLiteral("reddy")));
        CHECK(service->suggestions(QStringLiteral("chaptre")).contains("chapter"));
    }

    SECTION("apostrophes, also the typographic one") {
        CHECK(misspelled(*service, QStringLiteral("Don't stop, it isn\u2019t over.")).isEmpty());
        CHECK(misspelled(*service, QStringLiteral("It isn\u2019tt over.")) ==
              QStringList{QStringLiteral("isn\u2019tt")});
    }

    SECTION("a hyphenated word by its wrong parts") {
        CHECK(misspelled(*service, QStringLiteral("A well-known self-aware writer.")).isEmpty());
        const QString text = QStringLiteral("A well-knwon writer.");
        const QList<SpellErrorInfo> errors = service->checkParagraph(text);
        REQUIRE(errors.size() == 1);
        CHECK(errors[0] == SpellErrorInfo(7, 5, QStringLiteral("knwon")));
    }

    SECTION("words left out") {
        // One letter, capitals, words touching digits or underscores, addresses
        CHECK(misspelled(*service, QStringLiteral("x y z q")).isEmpty());
        CHECK(misspelled(*service, QStringLiteral("NATO XYZZY QWRT")).isEmpty());
        CHECK(misspelled(*service, QStringLiteral("abc123 x2y 3rd v1_beta snake_cse")).isEmpty());
        CHECK(misspelled(*service, QStringLiteral("See https://exampel.com/pathh, "
                                                  "www.exampel.org or jhon@exampel.com."))
                  .isEmpty());
        // But not the words around them
        CHECK(misspelled(*service, QStringLiteral("Errror at www.exampel.org")) ==
              QStringList{"Errror"});
    }

    SECTION("Polish") {
        SpellCheckService polish;
        REQUIRE(polish.loadDictionary(QStringLiteral("pl_PL")));
        // Words with Polish letters: the dictionary is UTF-8, like the text
        CHECK(polish.isCorrect(QStringLiteral("ksi\u0105\u017cka")));
        CHECK(polish.isCorrect(QStringLiteral("\u017b\u00f3\u0142w")));
        CHECK_FALSE(polish.isCorrect(QStringLiteral("ksi\u0105rzka")));
        CHECK(polish.suggestions(QStringLiteral("ksi\u0105rzka"))
                  .contains(QStringLiteral("ksi\u0105\u017cka")));
        CHECK(misspelled(polish, QStringLiteral("Bia\u0142o-czerwona flaga, \u017c\u00f3\u0142w i "
                                                "\u017c\u00f3\u0142f.")) ==
              QStringList{QStringLiteral("\u017c\u00f3\u0142f")});
    }
}

TEST_CASE("SpellCheckService: the suggestions, the likeliest first", "[editor][spell_check]") {
    SECTION("a word typed without its accents: the word with them first") {
        SpellCheckService polish;
        REQUIRE(polish.loadDictionary(QStringLiteral("pl_PL")));
        CHECK(polish.suggestions(QStringLiteral("ktory")).value(0) ==
              QStringLiteral("kt\u00f3ry"));
        // Also at the start of a sentence, where the dictionary offers names first (Kory, Tory)
        CHECK(polish.suggestions(QStringLiteral("Ktory")).value(0) ==
              QStringLiteral("Kt\u00f3ry"));
        CHECK(polish.suggestions(QStringLiteral("Dzis")).value(0) == QStringLiteral("Dzi\u015b"));
        CHECK(polish.suggestions(QStringLiteral("Zolw")).value(0) ==
              QStringLiteral("\u017b\u00f3\u0142w"));
        // Each of the words with the same letters before any other (Lod, Lodzi)
        const QStringList lodz = polish.suggestions(QStringLiteral("Lodz"));
        REQUIRE(lodz.size() >= 3);
        CHECK(lodz.mid(0, 3).contains(QStringLiteral("\u0141\u00f3d\u017a")));
    }

    SECTION("a word starting a sentence: the word written small, with its capital") {
        auto service = english();
        CHECK(service->suggestions(QStringLiteral("teh")).value(0) == QStringLiteral("the"));
        CHECK(service->suggestions(QStringLiteral("Teh")).value(0) == QStringLiteral("The"));
        CHECK(service->suggestions(QStringLiteral("Thier")).value(0) == QStringLiteral("Their"));
    }

    SECTION("a misspelled name: the name first") {
        auto service = english();
        CHECK(service->suggestions(QStringLiteral("Amercia")).value(0) ==
              QStringLiteral("America"));
        CHECK(service->suggestions(QStringLiteral("Sarha")).value(0) == QStringLiteral("Sarah"));
    }

    SECTION("never the word itself, never twice, no more than asked for") {
        auto service = english();
        QStringList suggestions = service->suggestions(QStringLiteral("Teh"), 3);
        CHECK(suggestions.size() == 3);
        CHECK_FALSE(suggestions.contains(QStringLiteral("Teh")));
        CHECK(suggestions.removeDuplicates() == 0);
        suggestions = service->suggestions(QStringLiteral("Teh"), 50);
        CHECK(suggestions.size() > 5);
        CHECK_FALSE(suggestions.contains(QStringLiteral("Teh")));
        CHECK(suggestions.removeDuplicates() == 0);
    }

    SECTION("the writer's own words close to the word") {
        auto service = english();
        service->addToUserDictionary(QStringLiteral("Ysolde"));
        service->addToUserDictionary(QStringLiteral("zorblax"));
        service->addToUserDictionary(QStringLiteral("Tehk"));

        // Before the dictionary's words farther from the word typed (Soled)
        CHECK(service->suggestions(QStringLiteral("Ysoled")).value(0) ==
              QStringLiteral("Ysolde"));
        // A word written small with a capital at the start of a sentence
        CHECK(service->suggestions(QStringLiteral("Zorbalx")).value(0) ==
              QStringLiteral("Zorblax"));
        CHECK(service->suggestions(QStringLiteral("zorbalx")).value(0) ==
              QStringLiteral("zorblax"));
        // But after the dictionary's words closer to it
        const QStringList teh = service->suggestions(QStringLiteral("Teh"));
        CHECK(teh.value(0) == QStringLiteral("The"));
        CHECK(teh.contains(QStringLiteral("Tehk")));
        // And not at all when far from it
        CHECK_FALSE(service->suggestions(QStringLiteral("Ysoled")).contains(
            QStringLiteral("zorblax"), Qt::CaseInsensitive));
    }
}

TEST_CASE("SpellCheckService: the suggestions found on a thread of their own, and those kept",
          "[editor][spell_check]") {
    auto service = english();
    QObject context;
    const auto find = [&service, &context](const QString& word) {
        std::optional<QStringList> found;
        service->findSuggestions(word, 5, &context,
                                 [&found](const QStringList& words) { found = words; });
        REQUIRE(waitUntil([&found]() { return found.has_value(); }, DICTIONARY_WAIT_MS));
        return *found;
    };

    // Found, and kept for the next question about the word
    const QStringList wrong = find(QStringLiteral("wrnog"));
    CHECK(wrong.value(0) == QStringLiteral("wrong"));
    CHECK(service->knownSuggestions(QStringLiteral("wrnog")).value_or(QStringList()) == wrong);

    // At the priority of the window's thread: the writer waits for the words with the menu
    // open. Hunspell stops looking at a time limit of clock(), which on Windows runs on also
    // while a thread waits for the processor, so on a busy computer a thread of a lower
    // priority can come back with no words for a word that has some
    const auto* thread = service->findChild<QThread*>(QStringLiteral("Spelling suggestions"));
    REQUIRE(thread != nullptr);
    CHECK(thread->priority() == QThread::InheritPriority);

    // A word with no suggestions is looked up again the next time, on the thread and without
    // it, as Hunspell may have stopped looking for lack of time
    CHECK(find(QStringLiteral("qqqqqqqq")).isEmpty());
    CHECK_FALSE(service->knownSuggestions(QStringLiteral("qqqqqqqq")).has_value());
    CHECK(service->suggestions(QStringLiteral("qqqqqqqq")).isEmpty());
    CHECK_FALSE(service->knownSuggestions(QStringLiteral("qqqqqqqq")).has_value());
    CHECK(service->suggestions(QStringLiteral("teh")).value(0) == QStringLiteral("the"));
    CHECK(service->knownSuggestions(QStringLiteral("teh")).has_value());

    // Those kept, and none for an empty word or without a dictionary: given at once
    const auto answeredAtOnce = [&context](SpellCheckService& asked, const QString& word) {
        // Shared: an answer that came later would not find the variable gone
        auto found = std::make_shared<std::optional<QStringList>>();
        asked.findSuggestions(word, 5, &context,
                              [found](const QStringList& words) { *found = words; });
        return *found;
    };
    CHECK(answeredAtOnce(*service, QStringLiteral("wrnog")) == wrong);
    CHECK(answeredAtOnce(*service, QString()) == QStringList());
    SpellCheckService without;
    CHECK(answeredAtOnce(without, QStringLiteral("wrnog")) == QStringList());
    CHECK(without.knownSuggestions(QStringLiteral("wrnog")) == QStringList());

    // The dictionary changed while the thread looked for them: asked again with the one in use
    std::optional<QStringList> polish;
    service->findSuggestions(QStringLiteral("ktory"), 5, &context,
                             [&polish](const QStringList& words) { polish = words; });
    REQUIRE(service->loadDictionary(QStringLiteral("pl_PL")));
    REQUIRE(waitUntil([&polish]() { return polish.has_value(); }, DICTIONARY_WAIT_MS));
    CHECK(polish->value(0) == QStringLiteral("kt\u00f3ry"));
}

// ============================================================================
// The writer's own words
// ============================================================================

TEST_CASE("SpellCheckService: the writer's own words", "[editor][spell_check]") {
    auto service = english();
    const ServiceSignals told(*service);

    SECTION("a word in lower case is right in any case, also with an ending") {
        REQUIRE(misspelled(*service, QStringLiteral("glorptik")) == QStringList{"glorptik"});
        service->addToUserDictionary(QStringLiteral(" glorptik "));
        CHECK(service->isInUserDictionary(QStringLiteral("glorptik")));
        CHECK(told.changed() == 1);
        CHECK(misspelled(*service, QStringLiteral("glorptik Glorptik Glorptik's "
                                                  "Glorptik\u2019s")).isEmpty());

        // Added twice: nothing changes
        service->addToUserDictionary(QStringLiteral("glorptik"));
        CHECK(told.changed() == 1);
        CHECK(service->userDictionaryWords() == QStringList{"glorptik"});

        service->removeFromUserDictionary(QStringLiteral("glorptik"));
        CHECK(told.changed() == 2);
        CHECK(misspelled(*service, QStringLiteral("Glorptik")) == QStringList{"Glorptik"});
    }

    SECTION("a word with capitals is right only with them") {
        REQUIRE(misspelled(*service, QStringLiteral("McGlorp")) == QStringList{"McGlorp"});
        service->addToUserDictionary(QStringLiteral("McGlorp"));
        CHECK(misspelled(*service, QStringLiteral("McGlorp McGlorp's mcglorp")) ==
              QStringList{"mcglorp"});
    }

    SECTION("ignored words, until the application closes") {
        service->ignoreWord(QStringLiteral("Zorblax"));
        CHECK(service->isIgnored(QStringLiteral("Zorblax")));
        CHECK_FALSE(service->isInUserDictionary(QStringLiteral("Zorblax")));
        CHECK(told.changed() == 1);
        CHECK(misspelled(*service, QStringLiteral("Zorblax zorblax")) == QStringList{"zorblax"});
        service->ignoreWord(QStringLiteral("Zorblax"));
        CHECK(told.changed() == 1);
    }

    SECTION("all the words at once") {
        service->setUserDictionaryWords({QStringLiteral("zorblax"), QStringLiteral(" "),
                                         QStringLiteral("Quuxly")});
        CHECK(service->userDictionaryWords() == QStringList({"Quuxly", "zorblax"}));
        CHECK(told.changed() == 1);
        service->setUserDictionaryWords({QStringLiteral("Quuxly"), QStringLiteral("zorblax")});
        CHECK(told.changed() == 1);
        service->setUserDictionaryWords({});
        CHECK(service->userDictionaryWords().isEmpty());
        CHECK(told.changed() == 2);
    }
}

TEST_CASE("SpellCheckService: the user dictionary is kept in a file", "[editor][spell_check]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    // In a folder that is not there yet
    const QString path = folder.filePath(QStringLiteral("settings/user_dictionary.txt"));

    {
        SpellCheckService service;
        const ServiceSignals told(service);
        service.setUserDictionaryFile(path);
        CHECK(service.userDictionaryFile() == path);
        CHECK(told.changed() == 0);

        service.addToUserDictionary(QStringLiteral("\u017b\u00f3\u0142wik"));
        service.addToUserDictionary(QStringLiteral("kalahari"));
        const QStringList lines = linesOf(path);
        REQUIRE(lines.size() == 3);
        CHECK(lines[0].startsWith(QLatin1Char('#')));
        CHECK(lines.mid(1) == QStringList({"kalahari", QStringLiteral("\u017b\u00f3\u0142wik")}));
    }

    // Read by the next session, comments and empty lines left out
    {
        QFile file(path);
        REQUIRE(file.open(QIODevice::Append | QIODevice::Text));
        file.write("\n# a comment\n  Quuxly  \n");
    }
    SpellCheckService service;
    const ServiceSignals told(service);
    service.setUserDictionaryFile(path);
    CHECK(told.changed() == 1);
    CHECK(service.userDictionaryWords() ==
          QStringList({"Quuxly", "kalahari", QStringLiteral("\u017b\u00f3\u0142wik")}));

    // Without a file the words are kept only while the application runs
    service.setUserDictionaryFile(QString());
    CHECK(service.userDictionaryWords().isEmpty());
    service.addToUserDictionary(QStringLiteral("zorblax"));
    CHECK(linesOf(path).size() == 6);
}

TEST_CASE("SpellCheckService: services of two languages share the writer's own words",
          "[editor][spell_check]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const QString path = folder.filePath(QStringLiteral("user_dictionary.txt"));
    auto english = std::make_unique<SpellCheckService>();
    REQUIRE(english->loadDictionary(QStringLiteral("en_US")));
    english->setUserDictionaryFile(path);
    english->addToUserDictionary(QStringLiteral("glorptik"));
    SpellCheckService polish;
    REQUIRE(polish.loadDictionary(QStringLiteral("pl_PL")));
    polish.addToUserDictionary(QStringLiteral("zorblax"));
    const ServiceSignals toldEnglish(*english);
    const ServiceSignals toldPolish(polish);

    // The words it had before are dropped
    polish.shareOwnWordsWith(*english);
    CHECK(toldPolish.changed() == 1);
    CHECK(toldEnglish.changed() == 0);
    CHECK(polish.userDictionaryFile() == path);
    CHECK(polish.userDictionaryWords() == QStringList{"glorptik"});
    CHECK(misspelled(polish, QStringLiteral("glorptik zorblax")) == QStringList{"zorblax"});
    polish.shareOwnWordsWith(*english);
    CHECK(toldPolish.changed() == 1);

    // A word added in one is right in both, and kept in the file once
    polish.addToUserDictionary(QStringLiteral("Quuxly"));
    CHECK(toldPolish.changed() == 2);
    CHECK(toldEnglish.changed() == 1);
    CHECK(misspelled(*english, QStringLiteral("Quuxly glorptik")).isEmpty());
    CHECK(linesOf(path).mid(1) == QStringList({"Quuxly", "glorptik"}));

    // A word ignored in one is ignored in both; the words of the settings go to both
    english->ignoreWord(QStringLiteral("Zorblax"));
    CHECK(polish.isIgnored(QStringLiteral("Zorblax")));
    CHECK(toldPolish.changed() == 3);
    polish.setUserDictionaryWords({QStringLiteral("glorptik")});
    CHECK(english->userDictionaryWords() == QStringList{"glorptik"});
    CHECK(toldEnglish.changed() == 3);
    english->removeFromUserDictionary(QStringLiteral("glorptik"));
    CHECK(polish.userDictionaryWords().isEmpty());
    CHECK(toldPolish.changed() == 5);

    // The service gone, the other keeps the words
    english->addToUserDictionary(QStringLiteral("kalahari"));
    english.reset();
    polish.addToUserDictionary(QStringLiteral("Quuxly"));
    CHECK(polish.userDictionaryWords() == QStringList({"Quuxly", "kalahari"}));
    CHECK(polish.isIgnored(QStringLiteral("Zorblax")));
    CHECK(linesOf(path).mid(1) == QStringList({"Quuxly", "kalahari"}));
}

TEST_CASE("SpellErrorInfo", "[editor][spell_check]") {
    const SpellErrorInfo empty;
    CHECK(empty.startPos == 0);
    CHECK(empty.length == 0);
    CHECK(empty.word.isEmpty());

    const SpellErrorInfo info(5, 7, QStringLiteral("misspel"));
    CHECK(info.startPos == 5);
    CHECK(info.length == 7);
    CHECK(info.word == QStringLiteral("misspel"));
    CHECK(info == SpellErrorInfo(5, 7, QStringLiteral("misspel")));
    CHECK_FALSE(info == SpellErrorInfo(6, 7, QStringLiteral("misspel")));
}

}  // namespace kalahari::editor
