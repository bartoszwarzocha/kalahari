// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_panel.cpp
/// @brief The Statistics panel

#include "kalahari/gui/panels/writing_stats_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/panels/detail/writing_stats_internal.h"
#include "kalahari/gui/panels/detail/writing_stats_widgets.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/writing_awards_tracker.h"
#include "kalahari/gui/writing_stats_model.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

namespace kalahari::gui {

namespace {

/// @brief The roles of the items of the list of views
constexpr int SUBTITLE_ROLE = Qt::UserRole + 1;
constexpr int VIEW_ROLE = Qt::UserRole + 2;
/// @brief The room around the small graph and the texts of an item of the list, and between
/// them
constexpr int ITEM_MARGIN = 5;
constexpr int ITEM_GAP = 8;
/// @brief The room around a view, and under it
constexpr int VIEW_MARGIN = 8;
constexpr int VIEW_BOTTOM_MARGIN = 12;
/// @brief The gap between the parts of a view
constexpr int VIEW_GAP = 6;
/// @brief The room around the box of the text pasted, and between the box and its text
constexpr int FOOT_MARGIN = 8;
constexpr int FOOT_GAP = 6;
/// @brief The room the list of views keeps under its items
constexpr int LIST_ROOM = 6;
/// @brief The title of a view, and its big numbers, this many times the panel's font
constexpr qreal TITLE_SCALE = 1.6;
constexpr qreal NUMBER_SCALE = 1.4;

/// @brief The text of a check box, wrapped when the panel is narrow: a click on it clicks the
/// box, and its mnemonic too (the box is its buddy)
class BoxText : public QLabel {
public:
    BoxText(QAbstractButton* box, QWidget* parent)
        : QLabel(parent)
        , m_box(box)
    {
        setWordWrap(true);
        setBuddy(box);
        setTextInteractionFlags(Qt::NoTextInteraction);
    }

protected:
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()) &&
            m_box->isEnabled()) {
            m_box->setFocus(Qt::MouseFocusReason);
            m_box->click();
            event->accept();
            return;
        }
        QLabel::mouseReleaseEvent(event);
    }

private:
    QAbstractButton* m_box;
};

/// @brief The items of the list of views: the small graph, the name in bold and a line of
/// numbers under it
class ViewDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& /*index*/) const override
    {
        const int lines = 2 * option.fontMetrics.height();
        return {WritingStatsPanel::MINI_WIDTH * 2,
                std::max(WritingStatsPanel::MINI_HEIGHT, lines) + ITEM_GAP};
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        QStyleOptionViewItem item = option;
        initStyleOption(&item, index);
        const QWidget* widget = option.widget;
        QStyle* style = widget != nullptr ? widget->style() : QApplication::style();
        // The background of the item as the style draws it: chosen, under the mouse, focused
        item.text.clear();
        item.icon = QIcon();
        style->drawControl(QStyle::CE_ItemViewItem, &item, painter, widget);

        const QRect area = option.rect.adjusted(ITEM_MARGIN, 4, -ITEM_MARGIN, -4);
        const auto graph = index.data(Qt::DecorationRole).value<QPixmap>();
        if (!graph.isNull()) {
            painter->drawPixmap(area.left(),
                                area.top() + ((area.height() - WritingStatsPanel::MINI_HEIGHT) / 2),
                                graph);
        }
        const QRect texts(area.left() + WritingStatsPanel::MINI_WIDTH + ITEM_GAP, area.top(),
                          std::max(0, area.right() - area.left() - WritingStatsPanel::MINI_WIDTH -
                                          ITEM_GAP),
                          area.height());
        paintTexts(painter, option, index, texts);
    }

private:
    /// @brief The name of the view in bold, and the line of its numbers under it
    static void paintTexts(QPainter* painter, const QStyleOptionViewItem& option,
                           const QModelIndex& index, const QRect& texts)
    {
        const bool chosen = (option.state & QStyle::State_Selected) != 0;
        const QPalette::ColorGroup group = (option.state & QStyle::State_Active) != 0
                                               ? QPalette::Active
                                               : QPalette::Inactive;
        const QColor text = option.palette.color(group, chosen ? QPalette::HighlightedText
                                                               : QPalette::Text);
        const QColor note = chosen ? text
                                   : SettingsPage::noteColorOn(option.palette.base().color());
        const QFontMetrics metrics(option.font);
        const int lineHeight = metrics.height();
        const int top = texts.top() + ((texts.height() - (2 * lineHeight)) / 2);
        const int width = texts.width();

        painter->save();
        QFont bold = option.font;
        bold.setBold(true);
        painter->setFont(bold);
        painter->setPen(text);
        const QString title = index.data(Qt::DisplayRole).toString();
        painter->drawText(QRect(texts.left(), top, width, lineHeight),
                          Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(bold).elidedText(title, Qt::ElideRight, width));
        painter->setFont(option.font);
        painter->setPen(note);
        const QString subtitle = index.data(SUBTITLE_ROLE).toString();
        painter->drawText(QRect(texts.left(), top + lineHeight, width, lineHeight),
                          Qt::AlignLeft | Qt::AlignVCenter,
                          metrics.elidedText(subtitle, Qt::ElideRight, width));
        painter->restore();
    }
};

/// @brief The title of a view
QString titleOf(WritingStatsPanel::View view)
{
    switch (view) {
    case WritingStatsPanel::View::Today:
        return WritingStatsPanel::tr("Today");
    case WritingStatsPanel::View::Week:
        return WritingStatsPanel::tr("Week");
    case WritingStatsPanel::View::Month:
        return WritingStatsPanel::tr("30 Days");
    case WritingStatsPanel::View::Book:
        return WritingStatsPanel::tr("Book");
    case WritingStatsPanel::View::Hours:
        //: The view of the hours and days the writer writes in. In Polish: Kiedy piszesz
        return WritingStatsPanel::tr("When You Write");
    case WritingStatsPanel::View::Awards:
        //: The view of the badges and the challenges. In Polish: Osiągnięcia
        return WritingStatsPanel::tr("Achievements");
    }
    return {};
}

}  // namespace

WritingStatsPanel::WritingStatsPanel(QWidget* parent)
    : QWidget(parent)
    , m_list(new QListWidget(this))
    , m_footer(new QWidget(this))
    , m_countPasted(new QCheckBox(m_footer))
    , m_countPastedText(new BoxText(m_countPasted, m_footer))
{
    setObjectName(QStringLiteral("writingStatsPanel"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_list->setObjectName(QStringLiteral("statsViewList"));
    m_list->setItemDelegate(new ViewDelegate(m_list));
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_list->setAccessibleName(tr("Views of the statistics"));
    root->addWidget(m_list);
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_filling || row < 0 || row >= m_listed.size()) {
            return;
        }
        setView(m_listed[row]);
    });

    auto* line = new QFrame(this);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    root->addWidget(line);

    auto* view = new QWidget(this);
    auto* layout = new QVBoxLayout(view);
    layout->setContentsMargins(VIEW_MARGIN, VIEW_MARGIN, VIEW_MARGIN, VIEW_BOTTOM_MARGIN);
    layout->setSpacing(VIEW_GAP);

    auto* header = new QHBoxLayout();
    header->setSpacing(2);
    m_title = new QLabel(view);
    m_title->setObjectName(QStringLiteral("statsViewTitle"));
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    header->addWidget(m_title, 1);
    const auto arrow = [view](const char* icon, const QString& tip) {
        auto* button = new QToolButton(view);
        button->setAutoRaise(true);
        button->setIcon(core::ArtProvider::getInstance().getIcon(QString::fromLatin1(icon)));
        button->setProperty("iconId", QString::fromLatin1(icon));
        button->setToolTip(tip);
        button->setAccessibleName(tip);
        return button;
    };
    m_previous = arrow("common.chevronLeft", tr("Earlier"));
    m_next = arrow("common.chevronRight", tr("Later"));
    header->addWidget(m_previous);
    header->addWidget(m_next);
    connect(m_previous, &QToolButton::clicked, this, [this]() { setPeriodOffset(m_offset - 1); });
    connect(m_next, &QToolButton::clicked, this, [this]() { setPeriodOffset(m_offset + 1); });
    layout->addLayout(header);

    m_subtitle = new QLabel(view);
    m_subtitle->setWordWrap(true);
    layout->addWidget(m_subtitle);

    // The achievements: Add Challenge on top, then the badge won last, large
    m_addChallenge = new QPushButton(view);
    m_addChallenge->setObjectName(QStringLiteral("statsAddChallenge"));
    m_addChallenge->setIcon(
        core::ArtProvider::getInstance().getIcon(QStringLiteral("tools.addChallenge")));
    m_addChallenge->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    connect(m_addChallenge, &QPushButton::clicked, this, &WritingStatsPanel::addChallengeRequested);
    layout->addWidget(m_addChallenge, 0, Qt::AlignLeft);
    m_awardsCaption = new QLabel(view);
    m_awardsCaption->setObjectName(QStringLiteral("statsLastBadgeCaption"));
    layout->addWidget(m_awardsCaption);
    m_bigBadge = new BigBadgeButton(view);
    m_bigBadge->setObjectName(QStringLiteral("statsLastBadge"));
    connect(m_bigBadge, &QAbstractButton::clicked, this, &WritingStatsPanel::awardsRequested);
    layout->addWidget(m_bigBadge);
    retranslateAwards();

    m_graph = new StatsGraph(view);
    m_graph->setObjectName(QStringLiteral("statsViewGraph"));
    layout->addWidget(m_graph);

    m_note = new QLabel(view);
    m_note->setWordWrap(true);
    layout->addWidget(m_note);

    m_numbers = new StatsKpiGrid(view);
    layout->addWidget(m_numbers);

    m_progress = new StatsProgress(view);
    layout->addWidget(m_progress);

    m_details = new StatsDetails(view);
    layout->addWidget(m_details);

    m_goals = new QPushButton(view);
    m_goals->setText(tr("&Goals and Deadlines"));
    m_goals->setIcon(
        core::ArtProvider::getInstance().getIcon(QStringLiteral("tools.writingGoals")));
    m_goals->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    connect(m_goals, &QPushButton::clicked, this, &WritingStatsPanel::goalsRequested);
    layout->addWidget(m_goals, 0, Qt::AlignLeft);

    root->addWidget(view);
    root->addStretch(1);

    // The foot: whether the text pasted counts, at hand in every view

    m_footer->setObjectName(QStringLiteral("statsPanelFooter"));
    auto* foot = new QVBoxLayout(m_footer);
    foot->setContentsMargins(0, 0, 0, 0);
    foot->setSpacing(0);
    auto* footLine = new QFrame(m_footer);
    footLine->setFrameShape(QFrame::HLine);
    footLine->setFrameShadow(QFrame::Sunken);
    foot->addWidget(footLine);
    auto* boxRow = new QHBoxLayout();
    boxRow->setContentsMargins(FOOT_MARGIN, FOOT_GAP, FOOT_MARGIN, FOOT_GAP);
    boxRow->setSpacing(FOOT_GAP);

    m_countPasted->setObjectName(QStringLiteral("statsCountPasted"));

    //: In Polish: &Wliczaj wklejony tekst do statystyk
    m_countPastedText->setText(tr("Count &pasted text in the statistics"));
    m_countPasted->setAccessibleName(tr("Count pasted text in the statistics"));
    m_countPasted->setToolTip(
        //: In Polish: To samo co Ustawienia > Statystyki i cele > Liczenie
        tr("The same as Settings > Statistics and Goals > Counting"));
    boxRow->addWidget(m_countPasted, 0, Qt::AlignTop);
    boxRow->addWidget(m_countPastedText, 1);
    foot->addLayout(boxRow);
    root->addWidget(m_footer);
    connect(m_countPasted, &QCheckBox::toggled, this, [](bool on) {
        auto& settings = core::SettingsManager::getInstance();
        if (settings.get<bool>("stats.countPasted", false) != on) {
            settings.set<bool>("stats.countPasted", on);
            core::Logger::getInstance().info("Statistics: pasted text {}",
                                             on ? "counted" : "not counted");
        }
    });
    showCountPasted();

    connect(&core::ThemeManager::getInstance(), &core::ThemeManager::themeChanged, this, [this]() {
        for (QToolButton* button : {m_previous, m_next}) {
            button->setIcon(
                core::ArtProvider::getInstance().getIcon(button->property("iconId").toString()));
        }
        m_goals->setIcon(
            core::ArtProvider::getInstance().getIcon(QStringLiteral("tools.writingGoals")));
        m_addChallenge->setIcon(
            core::ArtProvider::getInstance().getIcon(QStringLiteral("tools.addChallenge")));
        refresh();
    });
    connect(&core::ThemeManager::getInstance(), &core::ThemeManager::editorColorsChanged, this,
            &WritingStatsPanel::refresh);

    updateFonts();
    refresh();
}

WritingStatsPanel::~WritingStatsPanel() = default;

void WritingStatsPanel::setModel(WritingStatsModel* model)
{
    if (m_model != nullptr) {
        disconnect(m_model, nullptr, this, nullptr);
    }
    m_model = model;
    if (m_model != nullptr) {
        connect(m_model, &WritingStatsModel::changed, this, &WritingStatsPanel::refresh);
        connect(m_model, &WritingStatsModel::goalsChanged, this, &WritingStatsPanel::refresh);
        connect(m_model, &QObject::destroyed, this, [this]() { m_model = nullptr; });
    }
    m_dirty = true;
    refresh();
}

void WritingStatsPanel::setAwardsTracker(WritingAwardsTracker* tracker)
{
    if (m_tracker != nullptr) {
        disconnect(m_tracker, nullptr, this, nullptr);
    }
    m_tracker = tracker;
    if (m_tracker != nullptr) {
        connect(m_tracker, &WritingAwardsTracker::changed, this, &WritingStatsPanel::refresh);
        connect(m_tracker, &QObject::destroyed, this, [this]() { m_tracker = nullptr; });
    }
    m_dirty = true;
    refresh();
}

QAbstractButton* WritingStatsPanel::lastBadgeButton() const
{
    return m_bigBadge;
}

void WritingStatsPanel::retranslateAwards()
{
    //: In Polish: &Dodaj wyzwanie...
    m_addChallenge->setText(tr("&Add Challenge..."));
    //: In Polish: Ostatnio zdobyta odznaka
    m_awardsCaption->setText(tr("Last badge won"));
    //: In Polish: Otwórz kartę „Wyzwania i odznaki” w środku okna
    m_bigBadge->setToolTip(tr("Open the tab Challenges and Badges in the middle of the window"));
}

QWidget* WritingStatsPanel::takeFooter()
{
    if (m_footer != nullptr && m_footer->parentWidget() == this) {
        layout()->removeWidget(m_footer);
    }
    return m_footer;
}

void WritingStatsPanel::showCountPasted()
{
    const QSignalBlocker blocker(m_countPasted);
    m_countPasted->setChecked(
        core::SettingsManager::getInstance().get<bool>("stats.countPasted", false));
}

WritingStatsModel* WritingStatsPanel::model() const
{
    return m_model;
}

void WritingStatsPanel::setTitleSources(std::function<QString(const QString&)> textTitle,
                                        std::function<QString()> bookTitle)
{
    m_textTitle = std::move(textTitle);
    m_bookTitle = std::move(bookTitle);
    refresh();
}

void WritingStatsPanel::setView(View view)
{
    if (view != m_view) {
        m_view = view;
        m_offset = 0;
    }
    m_dirty = true;
    refresh();
}

void WritingStatsPanel::setPeriodOffset(int offset)
{
    m_offset = std::min(0, offset);
    m_dirty = true;
    refresh();
}

const char* WritingStatsPanel::settingOf(View view)
{
    switch (view) {
    case View::Today:
        return "stats.panel.today";
    case View::Week:
        return "stats.panel.week";
    case View::Month:
        return "stats.panel.month";
    case View::Book:
        return "stats.panel.book";
    case View::Hours:
        return "stats.panel.hours";
    case View::Awards:
        return "stats.panel.awards";
    }
    return "stats.panel.today";
}

QList<WritingStatsPanel::View> WritingStatsPanel::listedViews()
{
    auto& settings = core::SettingsManager::getInstance();
    QList<View> views;
    for (const View view :
         {View::Today, View::Week, View::Month, View::Book, View::Hours, View::Awards}) {
        if (settings.get<bool>(settingOf(view), true)) {
            views.append(view);
        }
    }
    return views;
}

QString WritingStatsPanel::titleText() const
{
    return m_title->text();
}

QString WritingStatsPanel::subtitleText() const
{
    return m_subtitle->text();
}

QStringList WritingStatsPanel::numbers() const
{
    return m_numberTexts;
}

QStringList WritingStatsPanel::details() const
{
    return m_detailTexts;
}

QStringList WritingStatsPanel::listTexts() const
{
    return m_listTexts;
}

void WritingStatsPanel::refresh()
{
    showCountPasted();
    // Not shown (under the tab of another panel): counted again when it shows
    if (!isVisible() && testAttribute(Qt::WA_WState_Created)) {
        m_dirty = true;
        return;
    }
    m_dirty = false;
    const Context now = context();
    fillList(now);
    fillView(now);
}

void WritingStatsPanel::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_dirty) {
        m_dirty = false;
        const Context now = context();
        fillList(now);
        fillView(now);
    }
}

void WritingStatsPanel::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::LanguageChange ||
        event->type() == QEvent::PaletteChange) {
        updateFonts();
        if (event->type() != QEvent::PaletteChange) {
            m_goals->setText(tr("&Goals and Deadlines"));
            m_countPastedText->setText(tr("Count &pasted text in the statistics"));
            m_countPasted->setAccessibleName(tr("Count pasted text in the statistics"));
            m_countPasted->setToolTip(tr("The same as Settings > Statistics and Goals > Counting"));
            m_previous->setToolTip(tr("Earlier"));
            m_next->setToolTip(tr("Later"));
            retranslateAwards();
        }
        m_dirty = true;
        refresh();
    }
}

void WritingStatsPanel::updateFonts()
{
    QFont title = statsFont(font(), TITLE_SCALE);
    title.setWeight(QFont::Light);
    m_title->setFont(title);
    m_subtitle->setStyleSheet(QStringLiteral("color: %1;").arg(SettingsPage::noteColor().name()));
    m_note->setStyleSheet(QStringLiteral("color: %1;").arg(SettingsPage::noteColor().name()));
}

WritingStatsPanel::Context WritingStatsPanel::context() const
{
    Context context;
    context.colors = StatsColors::current();
    auto& settings = core::SettingsManager::getInstance();
    context.pieceMinutes = settings.get<int>("stats.bar.pieceMinutes");
    context.fromHour = settings.get<int>("stats.bar.fromHour");
    context.toHour = settings.get<int>("stats.bar.toHour");
    if (m_model == nullptr) {
        context.today = QDate::currentDate();
        context.now = QDateTime::currentDateTime();
        return context;
    }
    context.model = m_model;
    context.rules = m_model->rules();
    context.statistics = m_model->goalStatistics();
    context.today = m_model->today();
    context.now = m_model->now();
    return context;
}

void WritingStatsPanel::fillList(const Context& context)
{
    const QList<View> listed = listedViews();
    m_filling = true;
    // The same views: their items change in place, so the keys and the focus stay on them
    if (listed != m_listed) {
        m_list->clear();
        for (const View view : listed) {
            auto* item = new QListWidgetItem(m_list);
            item->setData(VIEW_ROLE, static_cast<int>(view));
        }
        m_listed = listed;
    }
    m_listTexts.clear();
    const qreal ratio = devicePixelRatioF();
    int row = -1;
    for (int i = 0; i < m_listed.size(); ++i) {
        const View view = m_listed[i];
        ViewData viewData;
        viewOf(view, context, viewData);
        QListWidgetItem* item = m_list->item(i);
        const QString text = QStringLiteral("%1: %2").arg(viewData.title, viewData.listText);
        item->setData(Qt::DisplayRole, viewData.title);
        item->setData(SUBTITLE_ROLE, viewData.listText);
        item->setData(Qt::DecorationRole, miniGraph(viewData.graph, context.colors, ratio));
        item->setData(Qt::AccessibleTextRole, text);
        m_listTexts.append(text);
        if (view == m_view) {
            row = i;
        }
    }
    if (m_list->currentRow() != row) {
        m_list->setCurrentRow(row);
    }
    m_list->setVisible(!m_listed.isEmpty());
    int height = 0;
    for (int i = 0; i < m_list->count(); ++i) {
        height += m_list->sizeHintForRow(i);
    }
    m_list->setFixedHeight(height + (2 * m_list->frameWidth()) + LIST_ROOM);
    m_filling = false;
}

void WritingStatsPanel::fillView(const Context& context)
{
    ViewData viewData;
    viewOf(m_view, context, viewData);
    m_title->setText(viewData.title);
    m_subtitle->setText(viewData.subtitle);
    m_subtitle->setVisible(!viewData.subtitle.isEmpty());
    m_previous->setVisible(viewData.periods);
    m_next->setVisible(viewData.periods);
    m_next->setEnabled(viewData.later);
    // The trophy is the small graph of Achievements in the list; the view shows the badge
    m_graph->setVisible(viewData.graph.kind != GraphData::Kind::None &&
                        viewData.graph.kind != GraphData::Kind::Trophy);
    m_graph->setGraph(viewData.graph, context.colors);
    m_note->setText(viewData.note);
    m_note->setVisible(!viewData.note.isEmpty());
    QFont big = statsFont(font(), NUMBER_SCALE);
    big.setWeight(QFont::Light);
    m_numbers->setNumbers(viewData.numbers, big);
    m_numbers->setVisible(!viewData.numbers.isEmpty());
    m_progress->setVisible(viewData.progress >= 0.0);
    m_progress->setShare(viewData.progress, context.colors);
    m_details->setDetails(viewData.details);
    m_details->setVisible(!viewData.details.isEmpty());
    m_goals->setVisible(viewData.goals);
    m_addChallenge->setVisible(viewData.awards);
    m_awardsCaption->setVisible(viewData.awards && viewData.badgeWon);
    m_bigBadge->setVisible(viewData.awards);
    m_bigBadge->setBadge(viewData.badgeWon, viewData.badgeKind, viewData.badgeLevel,
                         viewData.badgeLines);

    m_numberTexts.clear();
    for (const StatsKpiGrid::Number& number : viewData.numbers) {
        m_numberTexts.append(
            QStringLiteral("%1: %2 %3").arg(number.caption, number.value, number.unit).trimmed());
    }
    m_detailTexts.clear();
    for (const StatsDetails::Detail& detail : viewData.details) {
        m_detailTexts.append(QStringLiteral("%1: %2").arg(detail.name, detail.value));
    }
}

void WritingStatsPanel::viewOf(View view, const Context& context, ViewData& viewData) const
{
    viewData.title = titleOf(view);
    if (context.model == nullptr) {
        viewData.note = tr("No statistics yet.");
        return;
    }
    switch (view) {
    case View::Today:
        showToday(context, viewData);
        break;
    case View::Week:
        showWeek(context, viewData);
        break;
    case View::Month:
        showMonth(context, viewData);
        break;
    case View::Book:
        showBook(context, viewData);
        break;
    case View::Hours:
        showHours(context, viewData);
        break;
    case View::Awards:
        showAwards(context, viewData);
        break;
    }
}

}  // namespace kalahari::gui
