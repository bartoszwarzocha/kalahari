// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_panel_awards.cpp
/// @brief The view Achievements of the Statistics panel: the badges won, the badge nearest to
///        be won, the challenges going on and the badge won last

#include "kalahari/gui/panels/writing_stats_panel.h"

#include "kalahari/core/writing_awards.h"
#include "kalahari/gui/panels/detail/writing_stats_internal.h"
#include "kalahari/gui/widgets/badge_painter.h"
#include "kalahari/gui/widgets/stats_painter.h"
#include "kalahari/gui/writing_awards_tracker.h"

#include <optional>
#include <utility>

namespace kalahari::gui {

using writing_stats::Context;
using writing_stats::ViewData;

namespace {

/// @brief A challenge going on (not done and not over), with how far it is
using OpenChallenge = std::pair<core::WritingChallenge, core::ChallengeProgress>;

QList<OpenChallenge> openChallenges(const WritingAwardsTracker& tracker)
{
    QList<OpenChallenge> open;
    for (const core::WritingChallenge& challenge : tracker.challenges()) {
        const core::ChallengeProgress progress = tracker.challengeProgress(challenge);
        if (!progress.done && !progress.over) {
            open.append({challenge, progress});
        }
    }
    return open;
}

/// @brief The badges won and the challenges going on: "3 badges · 1 challenge"
QString countsText(int badges, qsizetype open)
{
    QString counts = badges == 1
                         //: In Polish: 1 odznaka
                         ? WritingStatsPanel::tr("1 badge")
                         //: In Polish: %n odznaki / %n odznak
                         : WritingStatsPanel::tr("%n badges", nullptr, badges);
    if (open == 0) {
        return counts;
    }
    //: Two counts side by side. In Polish: %1 · %2
    return WritingStatsPanel::tr("%1 · %2").arg(
        counts, open == 1
                    //: A challenge going on. In Polish: 1 wyzwanie
                    ? WritingStatsPanel::tr("1 challenge")
                    //: In Polish: %n wyzwania / %n wyzwań
                    : WritingStatsPanel::tr("%n challenges", nullptr, static_cast<int>(open)));
}

/// @brief The badge nearest to be won, and how far it is (0 to 1); none when every badge is won
std::optional<std::pair<core::BadgeProgress, double>> nearestBadge(
    const WritingAwardsTracker& tracker)
{
    std::optional<std::pair<core::BadgeProgress, double>> nearest;
    for (const core::BadgeKind kind : core::BADGE_KINDS) {
        const core::BadgeProgress progress = tracker.progressOf(kind);
        const int level = progress.level();
        if (!progress.available || level >= core::BADGE_LEVELS) {
            continue;
        }
        const double share = progress.share(level);
        if (!nearest || share > nearest->second) {
            nearest = std::pair{progress, share};
        }
    }
    return nearest;
}

/// @brief The lines of the badge won last (@p last): its name, the day it was won and
/// @p counts; or why there is none yet
QStringList lastBadgeLines(const WritingAwardsTracker& tracker,
                           const std::optional<core::EarnedBadge>& last, const QString& counts)
{
    if (last) {
        const core::BadgeProgress progress = tracker.progressOf(last->kind);
        return {badge_painter::title(progress, last->level), badge_painter::wonOn(last->date),
                counts};
    }
    //: In Polish: Nie ma jeszcze odznak
    const QString none = WritingStatsPanel::tr("No badges yet");
    //: In Polish: Odznaki przychodzą z pisaniem: za słowa, dni z rzędu i osiągnięte cele.
    const QString how = WritingStatsPanel::tr("The badges come with the writing: for the words, "
                                              "the days in a row and the goals reached.");
    return {none, how, counts};
}

}  // namespace

void WritingStatsPanel::showAwards(const Context& /*context*/, ViewData& viewData) const
{
    viewData.graph.kind = GraphData::Kind::Trophy;
    if (m_tracker == nullptr) {
        //: In Polish: Nie ma jeszcze odznak.
        viewData.note = tr("No badges yet.");
        viewData.listText = viewData.note;
        return;
    }
    viewData.awards = true;
    // The graph is the badge won last, in its own button
    const int badges = static_cast<int>(m_tracker->shownBadges().size());
    const QList<OpenChallenge> open = openChallenges(*m_tracker);
    const QString counts = countsText(badges, open.size());
    viewData.listText = counts;

    // The numbers: the badges won of all, and the challenges going on
    const int allBadges = static_cast<int>(core::BADGE_KINDS.size()) * core::BADGE_LEVELS;
    //: The badges won. In Polish: Odznaki
    viewData.numbers.append({tr("Badges"), stats_painter::number(badges),
                             //: Under the number of the badges won: of all. In Polish: z %1
                             tr("of %1").arg(allBadges)});
    //: The challenges not done and not over. In Polish: Trwające wyzwania
    viewData.numbers.append({tr("Challenges going on"), stats_painter::number(open.size())});

    // The badge nearest to be won, with the bar of how far it is
    if (const auto nearest = nearestBadge(*m_tracker)) {
        const core::BadgeProgress& progress = nearest->first;
        viewData.progress = nearest->second;
        //: In Polish: Najbliższa odznaka
        viewData.details.append({tr("Nearest badge"),
                                 badge_painter::title(progress, progress.level()), QColor(),
                                 badge_painter::description(progress)});
        //: How far the nearest badge is. In Polish: Postęp
        viewData.details.append({tr("So far"), badge_painter::valueText(progress)});
    }
    // The challenges going on, each with how far it is and its last day
    for (const auto& [challenge, progress] : open) {
        viewData.details.append(
            {badge_painter::challengeTitle(challenge),
             tr("%1, %2").arg(badge_painter::challengeValue(challenge, progress.value),
                              badge_painter::challengePeriod(challenge))});
    }
    //: In Polish: Kliknij odznakę, aby zobaczyć wszystkie odznaki i wyzwania.
    viewData.note = tr("Click the badge to see all the badges and challenges.");

    const std::optional<core::EarnedBadge> last = m_tracker->lastBadge();
    viewData.badgeWon = last.has_value();
    if (last) {
        viewData.badgeKind = last->kind;
        viewData.badgeLevel = last->level;
    }
    viewData.badgeLines = lastBadgeLines(*m_tracker, last, counts);
}

}  // namespace kalahari::gui
