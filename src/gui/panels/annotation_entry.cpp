// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file annotation_entry.cpp
/// @brief What the Annotations panel shows: its filters and orders

#include "kalahari/gui/panels/annotation_entry.h"

#include "kalahari/editor/annotation.h"

#include <algorithm>
#include <tuple>
#include <vector>

namespace kalahari::gui {

namespace {

/// The days the filters "Last 7 days" and "Last 30 days" look back
constexpr int LAST_WEEK_DAYS = 7;
constexpr int LAST_MONTH_DAYS = 30;

/// @brief Whether an annotation made at a time passes the date filter
bool matchesDate(const QDateTime& created, AnnotationDateFilter date, const QDateTime& now) {
    if (date == AnnotationDateFilter::Any) {
        return true;
    }
    if (!created.isValid()) {
        return false;  // made at an unknown time
    }
    switch (date) {
    case AnnotationDateFilter::Today:
        return created.toLocalTime().date() == now.toLocalTime().date();
    case AnnotationDateFilter::Last7Days:
        return created >= now.addDays(-LAST_WEEK_DAYS);
    case AnnotationDateFilter::Last30Days:
        return created >= now.addDays(-LAST_MONTH_DAYS);
    case AnnotationDateFilter::Any:
        break;
    }
    return true;
}

}  // namespace

bool matchesExceptKind(const AnnotationEntry& entry, const AnnotationFilter& filter,
                       const QDateTime& now) {
    const editor::Annotation& annotation = entry.annotation;
    if (filter.state == AnnotationStateFilter::Open && annotation.done) {
        return false;
    }
    if (filter.state == AnnotationStateFilter::Done && !annotation.done) {
        return false;
    }
    if (!matchesDate(annotation.created, filter.date, now)) {
        return false;
    }
    const QString text = filter.text.trimmed();
    return text.isEmpty() || annotation.text.contains(text, Qt::CaseInsensitive);
}

bool matches(const AnnotationEntry& entry, const AnnotationFilter& filter, const QDateTime& now) {
    bool kindShown = true;
    switch (entry.annotation.kind) {
    case editor::AnnotationKind::Comment:
        kindShown = filter.comments;
        break;
    case editor::AnnotationKind::Todo:
        kindShown = filter.todos;
        break;
    case editor::AnnotationKind::Note:
        kindShown = filter.notes;
        break;
    }
    return kindShown && matchesExceptKind(entry, filter, now);
}

void sortEntries(std::vector<AnnotationEntry>& entries, AnnotationSort sort) {
    const auto textOrder = [](const AnnotationEntry& a, const AnnotationEntry& b) {
        return std::tie(a.chapterOrder, a.textOrder) < std::tie(b.chapterOrder, b.textOrder);
    };
    if (sort == AnnotationSort::TextOrder) {
        std::ranges::stable_sort(entries, textOrder);
        return;
    }
    if (sort == AnnotationSort::ByKind) {
        // In the order of the kinds (comments, to-dos, notes), each in the order of the text
        std::ranges::stable_sort(entries,
                                 [&textOrder](const AnnotationEntry& a, const AnnotationEntry& b) {
                                     const auto kindA = static_cast<int>(a.annotation.kind);
                                     const auto kindB = static_cast<int>(b.annotation.kind);
                                     return kindA != kindB ? kindA < kindB : textOrder(a, b);
                                 });
        return;
    }

    // The newest first; those made at an unknown time last, in the order of the text
    std::ranges::stable_sort(entries,
                             [&textOrder](const AnnotationEntry& a, const AnnotationEntry& b) {
                                 const QDateTime& timeA = a.annotation.created;
                                 const QDateTime& timeB = b.annotation.created;
                                 if (timeA.isValid() != timeB.isValid()) {
                                     return timeA.isValid();
                                 }
                                 if (timeA.isValid() && timeA != timeB) {
                                     return timeA > timeB;
                                 }
                                 return textOrder(a, b);
                             });
}

}  // namespace kalahari::gui
