// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file plot_board_panel_chronology.cpp
/// @brief The tab of the plot board: the chronology - the scenes in the order of the time of the
/// story, and a scene changed in it

#include "kalahari/core/book_project.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/panels/plot_board_panel.h"
#include "kalahari/gui/plan_chronology.h"
#include "kalahari/gui/plot_board.h"
#include "kalahari/gui/widgets/plot_board_view.h"

#include <QList>
#include <QStackedWidget>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <optional>
#include <string>

namespace kalahari::gui {

void PlotBoardPanel::connectChronology() {
    if (m_chronology == nullptr) {
        return;
    }
    connect(m_chronology, &PlanChronology::currentChanged, this, [this]() {
        if (showsChronology()) {
            emit currentCardChanged(m_chronology->currentCard());
            emit editStatesChanged();
            updateHint();
        }
    });
    connect(m_chronology, &PlanChronology::openRequested, this, &PlotBoardPanel::openRequested);
    connect(m_chronology, &PlanChronology::cardEdited, this,
            &PlotBoardPanel::onChronologyEdited);
    connect(m_chronology, &PlanChronology::undoRequested, this, &PlotBoardPanel::undoRequested);
    connect(m_chronology, &PlanChronology::redoRequested, this, &PlotBoardPanel::redoRequested);
    connect(m_chronology, &PlanChronology::told, this,
            [this](const QString& message) { showMessage(message, false); });
}

bool PlotBoardPanel::showsChronology() const {
    return m_chronology != nullptr && m_stack != nullptr &&
           m_stack->currentWidget() == m_chronology;
}

QList<PlanChronologyCard> PlotBoardPanel::chronologyCards() const {
    const QList<PlotCard> all = PlotBoard::allCardsOf(m_bands);
    const QStringList povs = povsOf(all);
    const QString colorBy = QString::fromStdString(core::SettingsManager::getInstance().get<std::string>(
        PlotBoard::COLOR_SETTING, std::string()));
    const PlotColors palette = PlotColors::current();
    QList<PlanChronologyCard> cards;
    // A scene without a point of view, a place or a time of its own has those of its text
    const auto add = [&](const PlotCard& each, const PlotCard& text, const QString& number) {
        const auto orText = [](const QString& own, const QString& ofText) {
            return own.trimmed().isEmpty() ? ofText : own;
        };
        cards << PlanChronologyCard{
            .id = each.id,
            .number = number,
            .title = each.title.isEmpty() ? each.kindName : each.title,
            .description = each.description,
            .pov = orText(each.plot.pov, text.plot.pov),
            .place = orText(each.plot.place, text.plot.place),
            .time = orText(each.plot.time, text.plot.time),
            .textTitle = text.title,
            .color = palette.ofCard(each, colorBy, povs),
            .planned = each.planned,
            .textTime = each.isScene() && each.plot.time.trimmed().isEmpty() &&
                        !text.plot.time.trimmed().isEmpty()};
    };
    for (const PlotCard& text : PlotBoard::cardsOf(m_bands)) {
        const QString number = QString::number(text.number);
        // A text with scene breaks is its scenes; a text without them is one scene, before
        // the scenes of its plan; a text in the plan is the scenes of its plan, if it has any
        const bool written = std::ranges::any_of(
            text.scenes, [](const PlotCard& scene) { return !scene.planned; });
        if (text.scenes.isEmpty() || (!written && !text.planned)) {
            add(text, text, number);
        }
        for (qsizetype index = 0; index < text.scenes.size(); ++index) {
            add(text.scenes.at(index), text,
                QStringLiteral("%1.%2").arg(number).arg(index + 1));
        }
    }
    return cards;
}

void PlotBoardPanel::onChronologyEdited(const QString& cardId, const PlanChronologyEdit& edit) {
    const std::optional<PlotCard> found = card(cardId);
    if (!found) {
        return;
    }
    PlotCardEdit change{.title = edit.title, .description = edit.description,
                        .plot = found->plot};
    // A scene without a title of its own shows the name of its kind
    if (found->title.isEmpty() && edit.title.trimmed() == found->kindName) {
        change.title.clear();
    }
    // What a scene shows of its text stays its text's until the writer changes it
    const std::optional<PlotCard> text =
        found->isScene() ? card(PlotBoard::textOf(cardId)) : std::nullopt;
    const auto ownOf = [](const QString& edited, const QString& own, const QString& ofText) {
        return own.trimmed().isEmpty() && edited == ofText ? own : edited;
    };
    const core::ElementPlot ofText = text ? text->plot : core::ElementPlot();
    change.plot.pov = ownOf(edit.pov, found->plot.pov, ofText.pov);
    change.plot.place = ownOf(edit.place, found->plot.place, ofText.place);
    change.plot.time = ownOf(edit.time, found->plot.time, ofText.time);
    emit editFinished(cardId, change);
}

}  // namespace kalahari::gui
