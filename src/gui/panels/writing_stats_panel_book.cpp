// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_panel_book.cpp
/// @brief The view Book of the Statistics panel: the words in the book day by day, its goal,
///        its deadlines and the forecast

#include "kalahari/gui/panels/writing_stats_panel.h"

#include "kalahari/core/writing_goals.h"
#include "kalahari/core/writing_statistics.h"
#include "kalahari/gui/panels/detail/writing_stats_internal.h"
#include "kalahari/gui/panels/detail/writing_stats_widgets.h"
#include "kalahari/gui/widgets/stats_painter.h"
#include "kalahari/gui/writing_stats_model.h"

#include <algorithm>

namespace kalahari::gui {

using stats_painter::number;
using writing_stats::Context;
using writing_stats::ViewData;

namespace {

/// @brief The graph of the book goes back at most 10 years
constexpr int BOOK_GRAPH_DAYS = 3650;
/// @brief The pace of the forecast is the one of the last 4 weeks
constexpr int PACE_DAYS = 28;

/// @brief What the view of the book counts from
struct BookFacts {
    int words = 0;   ///< In the book
    int target = 0;  ///< Its length; 0: none
    int left = 0;    ///< The words to its length
    QDate first;     ///< The first day of the graph
    QDate end;       ///< The last day of the graph: today, or the deadline after it
    QDate deadline;
    QDate forecast;  ///< When the length is reached at the present pace

    [[nodiscard]] bool hasTarget() const { return target > 0; }
};

BookFacts bookFacts(const Context& context, const core::WritingStatistics& statistics)
{
    const core::BookGoals& goals = context.model->goals();
    const QDate today = context.today;
    BookFacts book;
    book.words = context.model->bookWords();
    book.target = goals.targetWords;
    book.left = std::max(0, book.target - book.words);
    book.deadline = goals.deadline;
    book.first = statistics.firstDay();
    if (!book.first.isValid() || book.first > today) {
        book.first = today;
    }
    book.first = std::max(book.first, today.addDays(-BOOK_GRAPH_DAYS));
    book.end = book.deadline.isValid() && book.deadline > today ? book.deadline : today;
    if (book.end == book.first) {
        book.end = book.first.addDays(1);
    }
    if (book.hasTarget()) {
        const double average = statistics.averagePerWritingDay(today.addDays(1 - PACE_DAYS), today);
        book.forecast = core::forecastDate(context.rules, today, book.left, average);
    }
    return book;
}

/// @brief A day with its year: "7 December 2026"
QString fullDate(const Context& context, const QDate& day)
{
    return context.locale.toString(day, QStringLiteral("d MMMM yyyy"));
}

/// @brief The words in the book at the end of each day of the graph up to today: back from
/// today by the growth of each day
QList<double> wordsByDay(const core::WritingStatistics& statistics, const BookFacts& book,
                         const QDate& today)
{
    const auto days = book.first.daysTo(today) + 1;
    QList<double> values(days);
    double running = book.words;
    for (qint64 i = days - 1; i >= 0; --i) {
        values[i] = std::max(0.0, running);
        running -= statistics.day(book.first.addDays(i)).net();
    }
    return values;
}

void fillBook(GraphData& graph, const Context& context, const core::WritingStatistics& statistics,
              const BookFacts& book)
{
    graph.kind = GraphData::Kind::Book;
    graph.values = wordsByDay(statistics, book, context.today);
    graph.days = static_cast<int>(book.first.daysTo(book.end)) + 1;
    graph.goal = book.target;
    graph.deadline = book.deadline.isValid() && book.deadline >= book.first
                         ? static_cast<int>(book.first.daysTo(book.deadline))
                         : -1;
    graph.forecast = book.forecast.isValid() ? static_cast<int>(book.first.daysTo(book.forecast))
                                             : -1;
    graph.max = stats_painter::niceMax(std::max<double>(book.words, book.target));
    graph.topLeft = book.hasTarget() || book.deadline.isValid()
                        ? WritingStatsPanel::tr("Words in the book · lines: goal and deadline")
                        : WritingStatsPanel::tr("Words in the book");
    graph.topRight = number(static_cast<qint64>(graph.max));
    graph.bottomLeft = context.shortDate(book.first);
    graph.bottomRight = context.shortDate(book.end);
}

/// @brief The words of the whole series of @p model, a detail of the view of its volume; none
/// for one book
QList<StatsDetails::Detail> seriesDetails(const WritingStatsModel& model)
{
    const int words = model.seriesWords();
    if (words < 0) {
        return {};
    }
    //: A detail of the view Book of the statistics, in a series of books. In Polish: Słowa
    //: w całej serii
    return {{WritingStatsPanel::tr("Words in the whole series"), stats_painter::words(words)}};
}

/// @brief The big numbers: the words, the share of the length with its bar, and the days to
/// the deadline
void appendNumbers(ViewData& viewData, const Context& context, const BookFacts& book)
{
    viewData.numbers.append({WritingStatsPanel::tr("Words"), number(book.words)});
    if (book.hasTarget()) {
        const double share = static_cast<double>(book.words) / book.target;
        viewData.numbers.append({WritingStatsPanel::tr("Goal"), stats_painter::percent(share)});
        viewData.progress = share;
    }
    if (book.deadline.isValid() && book.deadline >= context.today) {
        const auto days = context.today.daysTo(book.deadline);
        viewData.numbers.append(
            {WritingStatsPanel::tr("To the deadline"), number(days),
             days == 1
                 //: The unit after 1. In Polish: dzień
                 ? WritingStatsPanel::tr("day")
                 //: The unit after a number of days. In Polish: dni
                 : WritingStatsPanel::tr("days", nullptr, static_cast<int>(days))});
    }
}

/// @brief The deadline, and while the book is short of its length the writing days to it and
/// the words needed on each
void appendDeadline(ViewData& viewData, const Context& context, const BookFacts& book)
{
    viewData.details.append({WritingStatsPanel::tr("Deadline"), fullDate(context, book.deadline)});
    if (book.hasTarget() && book.deadline >= context.today && book.left > 0) {
        const int writingDays = core::writingDaysBetween(context.rules, context.today,
                                                         book.deadline);
        viewData.details.append(
            {WritingStatsPanel::tr("Writing days to the deadline"), number(writingDays)});
        viewData.details.append(
            {WritingStatsPanel::tr("Needed on a writing day"),
             stats_painter::words(core::wordsPerWritingDay(book.left, writingDays))});
    }
}

/// @brief When the book reaches its length at the present pace, in the color of haste when
/// that is after the deadline
void appendForecast(ViewData& viewData, const Context& context, const BookFacts& book)
{
    const bool late = book.forecast.isValid() && book.deadline.isValid() &&
                      book.forecast > book.deadline;
    viewData.details.append(
        {WritingStatsPanel::tr("Forecast at the present pace"),
         book.forecast.isValid()
             ? WritingStatsPanel::tr("about %1").arg(fullDate(context, book.forecast))
             : WritingStatsPanel::tr("not known yet"),
         late ? context.colors.muchFast : QColor()});
}

/// @brief The next deadline of the book, with its name
void appendNextDeadline(ViewData& viewData, const Context& context)
{
    const core::BookGoals& goals = context.model->goals();
    const int next = goals.nextDeadline(context.today);
    if (next < 0) {
        return;
    }
    const core::WritingDeadline& deadline = goals.deadlines[next];
    viewData.details.append(
        {WritingStatsPanel::tr("Next deadline"),
         WritingStatsPanel::tr("%1, %2").arg(deadline.name, context.shortDate(deadline.date))});
}

}  // namespace

void WritingStatsPanel::showBook(const Context& context, ViewData& viewData) const
{
    const WritingStatsModel* model = context.model;
    if (!model->hasBook()) {
        viewData.subtitle = tr("No book is open");
        viewData.listText = tr("No book is open");
        viewData.note = tr("Open a book to see its words, its goal and its deadline.");
        return;
    }
    const QString bookTitle = m_bookTitle ? m_bookTitle() : QString();
    viewData.subtitle = bookTitle.isEmpty() ? QString() : tr("“%1”").arg(bookTitle);
    const core::WritingStatistics statistics = model->volumeStatistics();
    const BookFacts book = bookFacts(context, statistics);
    fillBook(viewData.graph, context, statistics, book);

    viewData.listText = book.hasTarget()
                            ? tr("%1 of %2 words").arg(number(book.words), number(book.target))
                            : stats_painter::words(book.words);
    appendNumbers(viewData, context, book);

    if (!book.hasTarget() && !book.deadline.isValid()) {
        viewData.note = tr("The book has no length or deadline yet. Set them on the tab Writing "
                           "Goals and Deadlines.");
    }
    viewData.details.append(seriesDetails(*model));
    if (book.hasTarget()) {
        viewData.details.append({tr("Length of the book"), stats_painter::words(book.target)});
        viewData.details.append(
            {tr("Left"), book.left == 0 ? tr("goal reached") : stats_painter::words(book.left),
             book.left == 0 ? context.colors.done : QColor()});
    }
    if (book.deadline.isValid()) {
        appendDeadline(viewData, context, book);
    }
    if (book.hasTarget() && book.left > 0) {
        appendForecast(viewData, context, book);
    }
    appendNextDeadline(viewData, context);
    viewData.goals = true;
}

}  // namespace kalahari::gui
