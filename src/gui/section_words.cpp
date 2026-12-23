// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file section_words.cpp
/// @brief How the program's sentences name the front, main and back part of a book

#include "kalahari/gui/section_words.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"

namespace kalahari::gui {

SectionWords SectionWords::forPart(const core::ProjectBook* book, core::BookPlace place)
{
    using core::BookPlace;

    // A book without sections: the parts are named after their place in the book
    if (book != nullptr && !book->partsLayer) {
        switch (place) {
        case BookPlace::Front:
            //: A book without sections, its first elements (a title page, a dedication):
            //: "The item is added as the last one at the beginning of the book". In Polish:
            //: na początku książki
            return {.inPart = tr("at the beginning of the book"),
                    //: A book without sections, the first of its first elements. In Polish: na
                    //: samym początku książki
                    .atStart = tr("at the very beginning of the book"),
                    //: A book without sections, the last of its first elements: just before its
                    //: chapters. In Polish: przed treścią książki
                    .atEnd = tr("before the content of the book")};
        case BookPlace::Main:
            //: A book without sections, its chapters: "The chapter is added as the last one in
            //: the content of the book". In Polish: w treści książki
            return {.inPart = tr("in the content of the book"),
                    //: In Polish: na początku treści książki
                    .atStart = tr("at the start of the content of the book"),
                    //: In Polish: na końcu treści książki
                    .atEnd = tr("at the end of the content of the book")};
        case BookPlace::Back:
            //: A book without sections, its last elements (an afterword, notes). In Polish: na
            //: końcu książki
            return {.inPart = tr("at the end of the book"),
                    //: A book without sections, the first of its last elements: just after its
                    //: chapters. In Polish: za treścią książki
                    .atStart = tr("after the content of the book"),
                    //: In Polish: na samym końcu książki
                    .atEnd = tr("at the very end of the book")};
        case BookPlace::Workshop:
            return {};
        }
    }

    // The writer's own names, quoted after the word for a section
    if (book != nullptr && book->sectionSet == QLatin1String(core::ProjectBook::CUSTOM_SECTIONS)) {
        const QString own = book->sectionName(place);
        //: The writer's own name of a part of the book: "The chapter is added as the last one
        //: in the section "Story"". In Polish: w sekcji „%1”
        return {.inPart = tr("in the section \"%1\"").arg(own),
                //: In Polish: na początku sekcji „%1”
                .atStart = tr("at the start of the section \"%1\"").arg(own),
                //: In Polish: na końcu sekcji „%1”
                .atEnd = tr("at the end of the section \"%1\"").arg(own)};
    }

    // A set of names: the program's words for its names
    return forSet(book != nullptr ? book->sectionNameSet().id
                                  : core::ProjectBook::sectionNameSets().first().id,
                  place);
}

SectionWords SectionWords::forSet(const QString& set, core::BookPlace place)
{
    using core::BookPlace;

    if (set == QLatin1String("matter")) {
        switch (place) {
        case BookPlace::Front:
            //: Set "Front Matter, Body, Back Matter". In Polish (Strony początkowe): na
            //: stronach początkowych
            return {.inPart = tr("in the front matter"),
                    //: In Polish: na początku stron początkowych
                    .atStart = tr("at the start of the front matter"),
                    //: In Polish: na końcu stron początkowych
                    .atEnd = tr("at the end of the front matter")};
        case BookPlace::Main:
            //: Set "Front Matter, Body, Back Matter". In Polish (Tekst główny): w tekście
            //: głównym
            return {.inPart = tr("in the body"),
                    //: In Polish: na początku tekstu głównego
                    .atStart = tr("at the start of the body"),
                    //: In Polish: na końcu tekstu głównego
                    .atEnd = tr("at the end of the body")};
        case BookPlace::Back:
            //: Set "Front Matter, Body, Back Matter". In Polish (Strony końcowe): na stronach
            //: końcowych
            return {.inPart = tr("in the back matter"),
                    //: In Polish: na początku stron końcowych
                    .atStart = tr("at the start of the back matter"),
                    //: In Polish: na końcu stron końcowych
                    .atEnd = tr("at the end of the back matter")};
        case BookPlace::Workshop:
            return {};
        }
    }
    if (set == QLatin1String("fragments")) {
        switch (place) {
        case BookPlace::Front:
            //: Set "Opening Fragment, Main Fragment, Closing Fragment". In Polish: we
            //: fragmencie początkowym
            return {.inPart = tr("in the opening fragment"),
                    //: In Polish: na początku fragmentu początkowego
                    .atStart = tr("at the start of the opening fragment"),
                    //: In Polish: na końcu fragmentu początkowego
                    .atEnd = tr("at the end of the opening fragment")};
        case BookPlace::Main:
            //: Set "Opening Fragment, Main Fragment, Closing Fragment". In Polish: we
            //: fragmencie głównym
            return {.inPart = tr("in the main fragment"),
                    //: In Polish: na początku fragmentu głównego
                    .atStart = tr("at the start of the main fragment"),
                    //: In Polish: na końcu fragmentu głównego
                    .atEnd = tr("at the end of the main fragment")};
        case BookPlace::Back:
            //: Set "Opening Fragment, Main Fragment, Closing Fragment". In Polish: we
            //: fragmencie końcowym
            return {.inPart = tr("in the closing fragment"),
                    //: In Polish: na początku fragmentu końcowego
                    .atStart = tr("at the start of the closing fragment"),
                    //: In Polish: na końcu fragmentu końcowego
                    .atEnd = tr("at the end of the closing fragment")};
        case BookPlace::Workshop:
            return {};
        }
    }
    if (set == QLatin1String("arc")) {
        switch (place) {
        case BookPlace::Front:
            //: Set "Opening, Development, Closing". In Polish: w otwarciu
            return {.inPart = tr("in the opening"),
                    //: In Polish: na początku otwarcia
                    .atStart = tr("at the start of the opening"),
                    //: In Polish: na końcu otwarcia
                    .atEnd = tr("at the end of the opening")};
        case BookPlace::Main:
            //: Set "Opening, Development, Closing". In Polish: w rozwinięciu
            return {.inPart = tr("in the development"),
                    //: In Polish: na początku rozwinięcia
                    .atStart = tr("at the start of the development"),
                    //: In Polish: na końcu rozwinięcia
                    .atEnd = tr("at the end of the development")};
        case BookPlace::Back:
            //: Set "Opening, Development, Closing". In Polish: w zamknięciu
            return {.inPart = tr("in the closing"),
                    //: In Polish: na początku zamknięcia
                    .atStart = tr("at the start of the closing"),
                    //: In Polish: na końcu zamknięcia
                    .atEnd = tr("at the end of the closing")};
        case BookPlace::Workshop:
            return {};
        }
    }

    // The first set: sections
    switch (place) {
    case BookPlace::Front:
        //: Set "Front Section, Main Section, Back Section". In Polish: w sekcji początkowej
        return {.inPart = tr("in the front section"),
                //: In Polish: na początku sekcji początkowej
                .atStart = tr("at the start of the front section"),
                //: In Polish: na końcu sekcji początkowej
                .atEnd = tr("at the end of the front section")};
    case BookPlace::Main:
        //: Set "Front Section, Main Section, Back Section". In Polish: w sekcji głównej
        return {.inPart = tr("in the main section"),
                //: In Polish: na początku sekcji głównej
                .atStart = tr("at the start of the main section"),
                //: In Polish: na końcu sekcji głównej
                .atEnd = tr("at the end of the main section")};
    case BookPlace::Back:
        //: Set "Front Section, Main Section, Back Section". In Polish: w sekcji końcowej
        return {.inPart = tr("in the back section"),
                //: In Polish: na początku sekcji końcowej
                .atStart = tr("at the start of the back section"),
                //: In Polish: na końcu sekcji końcowej
                .atEnd = tr("at the end of the back section")};
    case BookPlace::Workshop:
        break;
    }
    return {};
}

QString SectionWords::groupName(core::BookPlace place)
{
    switch (place) {
    case core::BookPlace::Front:
        //: The group of the kinds of the first elements of a book without sections, e.g. a
        //: title page. In Polish: Początek książki
        return tr("Beginning of the Book");
    case core::BookPlace::Main:
        //: The group of the kinds of the content of a book without sections, e.g. a chapter.
        //: In Polish: Treść
        return tr("Content");
    case core::BookPlace::Back:
        //: The group of the kinds of the last elements of a book without sections, e.g. an
        //: afterword. In Polish: Koniec książki
        return tr("End of the Book");
    case core::BookPlace::Workshop:
        break;
    }
    return QString();
}

QString SectionWords::capitalized(const QString& phrase)
{
    if (phrase.isEmpty()) {
        return phrase;
    }
    return phrase.left(1).toUpper() + phrase.mid(1);
}

} // namespace kalahari::gui
