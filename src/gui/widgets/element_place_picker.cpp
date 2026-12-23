// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file element_place_picker.cpp
/// @brief The place of an element in the book: options, and the list of the book with the
/// element in its place

#include "kalahari/gui/widgets/element_place_picker.h"

#include "kalahari/core/access_keys.h"
#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/element_tree.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/utils/layout_utils.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

constexpr int PLACE_ROLE = Qt::UserRole;  ///< Index of the place a click on the row chooses; -1:
                                          ///< none
constexpr int LIST_ROWS = 9;              ///< Rows the list shows when there is room for them
constexpr int WARNING_ICON_SIZE = 16;     ///< Size of the icon of the warnings
constexpr int WARNING_SPACING = 8;        ///< Between the icon of the warnings and their text
constexpr int ROW_TEXT_ROOM = 6;          ///< Over and under the text of a row of the list
constexpr int MOVED_ELEMENTS_ALPHA = 48;  ///< The elements the place takes inside it, marked

/// Id of the element in the copy of the book that warnings() makes; no element of a book has it
const QString PLACED_ID = QStringLiteral("<placed>");

/// The list of the book, as high as its rows (LIST_ROWS by default) when there is room for them
class PlaceList : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;

    /// Height of a row, before the list has rows to measure
    [[nodiscard]] int rowHeight() const
    {
        return qMax(fontMetrics().height() + ROW_TEXT_ROOM, iconSize().height() + 4);
    }

    /// Rows the list shows when there is room for them
    void setRows(int rows) {
        m_rows = rows;
        updateGeometry();
    }

    [[nodiscard]] QSize sizeHint() const override {
        return {QTreeWidget::sizeHint().width(), (rowHeight() * m_rows) + (2 * frameWidth())};
    }

private:
    int m_rows = LIST_ROWS;
};

/// ArtProvider id of the icon of the row of @p place
QString sectionIconId(core::BookPlace place) {
    switch (place) {
    case core::BookPlace::Front:
        return QStringLiteral("structure.frontmatter");
    case core::BookPlace::Main:
        return QStringLiteral("structure.body");
    case core::BookPlace::Back:
        return QStringLiteral("structure.backmatter");
    case core::BookPlace::Workshop:
        break;
    }
    return QStringLiteral("structure.otherfiles");
}

/// The list of group @p groupId in @p elements, at any depth; @p elements itself for no group
QList<core::ProjectElement>* listIn(QList<core::ProjectElement>& elements,
                                    const QString& groupId) {
    if (groupId.isEmpty()) {
        return &elements;
    }
    for (core::ProjectElement* element : core::allElementsIn(elements)) {
        if (element->id == groupId) {
            return &element->elements;
        }
    }
    return nullptr;
}

/// Ids of @p elements
QStringList idsOf(const QList<const core::ProjectElement*>& elements) {
    QStringList ids;
    for (const core::ProjectElement* element : elements) {
        ids << element->id;
    }
    return ids;
}

/// Titles of the elements of @p before that are not in @p after, but the placed one
QStringList titlesLost(const QList<const core::ProjectElement*>& before,
                       const QStringList& after) {
    QStringList titles;
    for (const core::ProjectElement* element : before) {
        if (element->id != PLACED_ID && !after.contains(element->id)) {
            titles << element->title;
        }
    }
    return titles;
}

} // anonymous namespace

ElementPlacePicker::ElementPlacePicker(QWidget* parent)
    : QWidget(parent)
    , m_label(new QLabel(this))
{
    auto& artProvider = core::ArtProvider::getInstance();
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    m_label->setTextFormat(Qt::PlainText);
    layout->addWidget(m_label);

    // The options: places the dialog offers, then any other place
    m_optionLayout = new QVBoxLayout();
    m_optionLayout->setSpacing(4);
    m_elsewhereButton = new QRadioButton(tr("Elsewhere: show the place in the list"), this);
    m_elsewhereButton->hide();
    connect(m_elsewhereButton, &QRadioButton::clicked, this, [this]() { m_list->setFocus(); });
    m_optionLayout->addWidget(m_elsewhereButton);
    layout->addLayout(m_optionLayout);

    // The list of the book with the element in its place, and the buttons that move it
    auto* listRow = new QHBoxLayout();
    listRow->setSpacing(utils::SMALL_SPACING);
    auto* list = new PlaceList(this);
    m_list = list;
    m_list->setHeaderHidden(true);
    m_list->setRootIsDecorated(false);
    m_list->setItemsExpandable(false);
    m_list->setMinimumHeight((list->rowHeight() * MINIMUM_LIST_ROWS) + (2 * m_list->frameWidth()));
    m_list->installEventFilter(this);
    connect(m_list, &QTreeWidget::itemClicked, this, &ElementPlacePicker::onItemClicked);
    listRow->addWidget(m_list, 1);
    m_label->setBuddy(m_list);
    setLabel(tr("Place"));

    auto* moveButtons = new QVBoxLayout();
    moveButtons->setSpacing(utils::SMALL_SPACING);
    m_upButton = new QPushButton(this);
    m_upButton->setIcon(artProvider.getIcon(QStringLiteral("navigation.up"),
                                            core::IconContext::Button));
    m_upButton->setAutoRepeat(true);
    m_upButton->setAutoDefault(false);
    m_downButton = new QPushButton(this);
    m_downButton->setIcon(artProvider.getIcon(QStringLiteral("navigation.down"),
                                              core::IconContext::Button));
    m_downButton->setAutoRepeat(true);
    m_downButton->setAutoDefault(false);
    connect(m_upButton, &QPushButton::clicked, this, [this]() { moveTo(nextPlace(-1)); });
    connect(m_downButton, &QPushButton::clicked, this, [this]() { moveTo(nextPlace(1)); });
    moveButtons->addWidget(m_upButton);
    moveButtons->addWidget(m_downButton);
    moveButtons->addStretch(1);
    listRow->addLayout(moveButtons);
    layout->addLayout(listRow, 1);

    // How to choose the place, in the words of the element's kind (updateHint())
    m_hint = new QLabel(this);
    m_hint->setTextFormat(Qt::PlainText);
    m_hint->setWordWrap(true);
    layout->addWidget(m_hint);

    // What the place changes
    m_warningBox = new QWidget(this);
    auto* warningLayout = new QHBoxLayout(m_warningBox);
    warningLayout->setContentsMargins(0, 0, 0, 0);
    warningLayout->setSpacing(WARNING_SPACING);
    m_warningIcon = new QLabel(m_warningBox);
    m_warningIcon->setPixmap(artProvider.getIcon(QStringLiteral("common.warning"))
                                 .pixmap(WARNING_ICON_SIZE, WARNING_ICON_SIZE));
    m_warningIcon->setAlignment(Qt::AlignTop);
    warningLayout->addWidget(m_warningIcon);
    m_warningText = new QLabel(m_warningBox);
    m_warningText->setTextFormat(Qt::PlainText);
    m_warningText->setWordWrap(true);
    warningLayout->addWidget(m_warningText, 1);
    m_warningBox->hide();
    layout->addWidget(m_warningBox);
    updateHint();
}

void ElementPlacePicker::setBook(const QList<PickerSection>& sections,
                                 const core::BookTypeRegistry& registry)
{
    const core::ElementPlace previous = place();
    m_sections = sections;
    m_registry = &registry;
    setElement(m_kind, m_title, m_inside);
    setPlace(previous);
}

void ElementPlacePicker::setElement(const core::KindRef& kind, const QString& title,
                                   const QList<core::ProjectElement>& inside)
{
    m_kind = kind;
    m_title = title;
    m_inside = inside;
    fillPlaces();
}

void ElementPlacePicker::fillPlaces()
{
    // A new element where its kind is offered; one that is moved, anywhere its kind can be (a
    // chapter also in the front section)
    m_places.clear();
    if (m_registry != nullptr && m_kind) {
        for (const PickerSection& section : std::as_const(m_sections)) {
            addPlacesIn(section.place, section.elements,
                        m_moved ? m_kind.kind->allows(section.place)
                                    : m_kind.offeredIn(section.place));
        }
    }
    m_place = m_places.isEmpty() ? -1 : 0;
    updateHint();
    showPlace();
    emit placeChanged();
}

void ElementPlacePicker::setTitle(const QString& title)
{
    m_title = title;
    if (m_elementItem != nullptr) {
        m_elementItem->setText(0, title);
    }
    m_warningText->setText(warnings().join(QLatin1Char('\n')));
}

void ElementPlacePicker::setLabel(const QString& text)
{
    m_label->setText(text);
    m_label->setVisible(!text.isEmpty());
    // A screen reader names the list also when the label is hidden or names the options
    m_list->setAccessibleName(text.isEmpty() ? tr("Place") : core::withoutAccessKey(text));
}

void ElementPlacePicker::setListRows(int rows)
{
    static_cast<PlaceList*>(m_list)->setRows(qMax(rows, MINIMUM_LIST_ROWS));
}

void ElementPlacePicker::setNote(const QString& text)
{
    m_note = text;
    updateHint();
}

void ElementPlacePicker::setOptions(const QList<PlaceOption>& options)
{
    qDeleteAll(m_optionButtons);
    m_optionButtons.clear();
    m_options = options;
    for (qsizetype i = 0; i < m_options.size(); ++i) {
        auto* button = new QRadioButton(m_options.at(i).text, this);
        m_optionLayout->insertWidget(static_cast<int>(i), button);
        connect(button, &QRadioButton::clicked, this,
                [this, i]() { setPlace(m_options.at(i).place); });
        m_optionButtons.append(button);
    }
    m_elsewhereButton->setVisible(!m_options.isEmpty() && !m_preview);
    m_label->setBuddy(m_optionButtons.isEmpty() ? static_cast<QWidget*>(m_list)
                                                : m_optionButtons.first());
    showPlace();
}

void ElementPlacePicker::setPlace(const core::ElementPlace& place)
{
    moveTo(m_places.indexOf(place));
}

void ElementPlacePicker::setMovedFrom(const core::ElementPlace& place)
{
    m_movedFrom = place;
    m_moved = true;
    fillPlaces();
}

void ElementPlacePicker::setMovedFromElsewhere()
{
    m_movedFrom.reset();
    m_moved = true;
    fillPlaces();
}

bool ElementPlacePicker::canBeAt(const core::ElementPlace& place) const
{
    return m_places.contains(place);
}

core::ElementPlace ElementPlacePicker::place() const
{
    return m_place >= 0 && m_place < m_places.size() ? m_places.at(m_place)
                                                     : core::ElementPlace{};
}

QStringList ElementPlacePicker::warnings() const
{
    if (m_registry == nullptr || !m_kind || m_place < 0) {
        return {};
    }
    const core::ElementPlace at = m_places.at(m_place);
    const auto section = std::find_if(m_sections.cbegin(), m_sections.cend(),
                                      [&at](const PickerSection& candidate) {
                                          return candidate.place == at.place;
                                      });
    if (section == m_sections.cend()) {
        return {};
    }

    // The part of the book with the element at its place
    core::ProjectElement placed;
    placed.id = PLACED_ID;
    placed.kind = {.packageId = m_kind.package->id, .kindId = m_kind.kind->id};
    placed.title = m_title;
    placed.elements = m_inside;
    QList<core::ProjectElement> after = section->elements;
    QList<core::ProjectElement>* list = listIn(after, at.groupId);
    if (list == nullptr) {
        return {};
    }
    list->insert(qBound(qsizetype(0), at.index, list->size()), placed);

    // The part as it is: without the element, or with it where it is moved from
    QList<core::ProjectElement> before = section->elements;
    if (m_movedFrom && m_movedFrom->place == at.place) {
        if (QList<core::ProjectElement>* from = listIn(before, m_movedFrom->groupId)) {
            from->insert(qBound(qsizetype(0), m_movedFrom->index, from->size()), placed);
        }
    }
    return warningsIn(*section, before, after);
}

QStringList ElementPlacePicker::warningsIn(const PickerSection& section,
                                           const QList<core::ProjectElement>& before,
                                           const QList<core::ProjectElement>& after) const
{
    QStringList sentences;
    // The elements that opened or closed it and no longer do, and the element itself
    using core::BookProject;
    const QStringList opening = idsOf(BookProject::openingElementsOf(*m_registry, after));
    const QStringList closing = idsOf(BookProject::closingElementsOf(*m_registry, after));
    const QStringList notFirst =
        titlesLost(BookProject::openingElementsOf(*m_registry, before), opening);
    const QStringList notLast =
        titlesLost(BookProject::closingElementsOf(*m_registry, before), closing);
    if (notFirst.size() == 1) {
        //: %1: the title of an element; %2: a part of the book with its preposition, "in the
        //: main section". In Polish: Element „%1” przestanie być pierwszy %2.
        sentences << tr("\"%1\" will no longer be the first element %2.")
                         .arg(notFirst.first(), section.words.inPart);
    } else if (notFirst.size() > 1) {
        //: %1: titles in quotes, "A" and "B"; %2: a part of the book with its preposition. In
        //: Polish: Elementy %1 przestaną być pierwsze %2.
        sentences << tr("%1 will no longer be the first elements %2.")
                         .arg(quoted(notFirst), section.words.inPart);
    }
    if (notLast.size() == 1) {
        //: In Polish: Element „%1” przestanie być ostatni %2.
        sentences << tr("\"%1\" will no longer be the last element %2.")
                         .arg(notLast.first(), section.words.inPart);
    } else if (notLast.size() > 1) {
        //: In Polish: Elementy %1 przestaną być ostatnie %2.
        sentences << tr("%1 will no longer be the last elements %2.")
                         .arg(quoted(notLast), section.words.inPart);
    }
    if (m_kind.kind->position == core::KindPosition::Start && !opening.contains(PLACED_ID)) {
        //: A prologue placed after a chapter. In Polish: Element „%1” nie będzie pierwszy %2.
        sentences << tr("\"%1\" will not be the first element %2.")
                         .arg(m_title, section.words.inPart);
    }
    if (m_kind.kind->position == core::KindPosition::End && !closing.contains(PLACED_ID)) {
        //: An epilogue placed before a chapter. In Polish: Element „%1” nie będzie ostatni %2.
        sentences << tr("\"%1\" will not be the last element %2.")
                         .arg(m_title, section.words.inPart);
    }
    return sentences;
}

void ElementPlacePicker::setPreview(bool preview)
{
    m_preview = preview;
    for (QRadioButton* button : std::as_const(m_optionButtons)) {
        button->setVisible(!preview);
    }
    m_elsewhereButton->setVisible(!m_options.isEmpty() && !preview);
    m_upButton->setVisible(!preview);
    m_downButton->setVisible(!preview);
    m_hint->setVisible(!preview);
    m_list->setFocusPolicy(preview ? Qt::NoFocus : Qt::StrongFocus);
    updateHint();
    showPlace();
}

QString ElementPlacePicker::quoted(const QStringList& titles)
{
    QStringList quotedTitles;
    for (const QString& title : titles) {
        //: A title in quotes, in a sentence. In Polish: „%1”
        quotedTitles << tr("\"%1\"").arg(title);
    }
    if (quotedTitles.size() < 2) {
        return quotedTitles.value(0);
    }
    const QString last = quotedTitles.takeLast();
    //: Titles in a sentence, "A", "B" and "C": %1 is the titles but the last one, joined with
    //: commas; %2 is the last one. In Polish: %1 i %2
    return tr("%1 and %2").arg(quotedTitles.join(QStringLiteral(", ")), last);
}

bool ElementPlacePicker::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_list && event->type() == QEvent::KeyPress && !m_preview) {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->modifiers() == Qt::NoModifier &&
            (key->key() == Qt::Key_Up || key->key() == Qt::Key_Down)) {
            moveTo(nextPlace(key->key() == Qt::Key_Up ? -1 : 1));
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ElementPlacePicker::addPlacesIn(core::BookPlace part,
                                     const QList<core::ProjectElement>& elements, bool here)
{
    /// A list on the way through the part: its places, before each element and after the
    /// last, with those inside its groups between them
    struct OpenList {
        const QList<core::ProjectElement>* elements;
        QString groupId;      ///< Its group; empty: the list of the part
        bool here = true;     ///< Whether the places in the list itself count
        qsizetype next = 0;   ///< Its next place
    };
    std::vector<OpenList> open{{.elements = &elements, .groupId = QString(), .here = here}};
    while (!open.empty()) {
        OpenList& list = open.back();
        const qsizetype i = list.next++;
        if (i > list.elements->size()) {
            open.pop_back();
            continue;
        }
        // Nothing before the title page
        if (list.here && core::BookProject::canBeAt(*m_registry, *list.elements, m_kind, i)) {
            m_places.append({.place = part, .groupId = list.groupId, .index = i});
        }
        if (i < list.elements->size() && canBeInside(list.elements->at(i))) {
            const core::ProjectElement& group = list.elements->at(i);
            open.push_back({.elements = &group.elements, .groupId = group.id});
        }
    }
}

bool ElementPlacePicker::canBeInside(const core::ProjectElement& element) const
{
    return m_registry != nullptr && m_kind &&
           core::BookProject::formOf(*m_registry, element) == core::ElementForm::Group &&
           m_kind.kind->allowsInside(element.kind.kindId);
}

QTreeWidgetItem* ElementPlacePicker::sectionRow(const PickerSection& section)
{
    if (section.name.isEmpty()) {
        return nullptr;
    }
    // Its row puts the element first in it
    auto* row = new QTreeWidgetItem(m_list);
    row->setText(0, section.name);
    row->setIcon(0, core::ArtProvider::getInstance().getIcon(sectionIconId(section.place),
                                                             core::IconContext::TreeView));
    row->setForeground(0, m_list->palette().brush(QPalette::PlaceholderText));
    const auto first = std::ranges::find_if(
        std::as_const(m_places),
        [&section](const core::ElementPlace& place) { return place.place == section.place; });
    row->setData(0, PLACE_ROLE,
                 first != m_places.cend() ? static_cast<qlonglong>(first - m_places.cbegin())
                                          : static_cast<qlonglong>(-1));
    row->setFlags(Qt::ItemIsEnabled);
    return row;
}

void ElementPlacePicker::showPlace()
{
    m_list->clear();
    m_elementItem = nullptr;

    if (m_registry != nullptr) {
        for (const PickerSection& section : std::as_const(m_sections)) {
            if (!isShown(section)) {
                continue;
            }
            addItems(sectionRow(section), section.place, section.elements);
        }
    }
    m_list->expandAll();
    if (m_elementItem != nullptr) {
        m_list->setCurrentItem(m_elementItem);
        m_list->scrollToItem(m_elementItem);
    }
    showChosenPlace();
}

void ElementPlacePicker::showChosenPlace()
{
    // The option of the place: one of those offered, or any other place
    const core::ElementPlace chosen = place();
    bool offered = false;
    for (qsizetype i = 0; i < m_optionButtons.size(); ++i) {
        const QSignalBlocker blocker(m_optionButtons.at(i));
        if (m_place >= 0 && m_options.at(i).place == chosen && !offered) {
            m_optionButtons.at(i)->setChecked(true);
            offered = true;
        }
    }
    if (!offered && !m_optionButtons.isEmpty()) {
        const QSignalBlocker blocker(m_elsewhereButton);
        m_elsewhereButton->setChecked(true);
    }
    m_upButton->setEnabled(nextPlace(-1) >= 0);
    m_downButton->setEnabled(nextPlace(1) >= 0);

    const QStringList sentences = warnings();
    m_warningText->setText(sentences.join(QLatin1Char('\n')));
    m_warningBox->setVisible(!sentences.isEmpty() && !m_preview);
}

void ElementPlacePicker::addItems(QTreeWidgetItem* parent, core::BookPlace part,
                                  const QList<core::ProjectElement>& elements)
{
    /// A list on the way through the part: the rows of its elements, each followed by those
    /// of the elements inside it
    struct OpenRows {
        const QList<core::ProjectElement>* elements;
        QString groupId;          ///< Its group; empty: the list of the part
        QTreeWidgetItem* parent;  ///< The row its rows go under; nullptr: the top of the list
        qsizetype next = 0;       ///< Its next place
    };
    auto& artProvider = core::ArtProvider::getInstance();
    std::vector<OpenRows> open{{.elements = &elements, .groupId = QString(), .parent = parent}};
    while (!open.empty()) {
        OpenRows& rows = open.back();
        const qsizetype i = rows.next++;
        const core::ElementPlace before{.place = part, .groupId = rows.groupId, .index = i};
        if (m_place >= 0 && m_places.at(m_place) == before) {
            addElementItem(rows.parent);
        }
        if (i == rows.elements->size()) {
            open.pop_back();
            continue;
        }

        // An element of the book: a click puts the element before it, if it can go there
        const core::ProjectElement& element = rows.elements->at(i);
        auto* item = rows.parent != nullptr ? new QTreeWidgetItem(rows.parent)
                                            : new QTreeWidgetItem(m_list);
        item->setText(0, element.title);
        item->setIcon(0, artProvider.getIcon(NavigatorPanel::iconIdOf(*m_registry, element),
                                             core::IconContext::TreeView));
        item->setData(0, PLACE_ROLE, static_cast<qlonglong>(m_places.indexOf(before)));
        item->setFlags(Qt::ItemIsEnabled);
        open.push_back({.elements = &element.elements, .groupId = element.id, .parent = item});
    }
}

void ElementPlacePicker::addElementItem(QTreeWidgetItem* parent)
{
    auto& artProvider = core::ArtProvider::getInstance();
    auto* item = parent != nullptr ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_list);
    item->setText(0, m_title);
    const QString iconId = m_kind && !m_kind.kind->icon.isEmpty()
                               ? m_kind.kind->icon
                               : QStringLiteral("template.chapter");
    item->setIcon(0, artProvider.getIcon(iconId, core::IconContext::TreeView));
    QFont font = m_list->font();
    font.setBold(true);
    item->setFont(0, font);
    item->setData(0, PLACE_ROLE, qlonglong(-1));
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    m_elementItem = item;

    // The elements it takes inside it, marked
    QColor marked = m_list->palette().color(QPalette::Highlight);
    marked.setAlpha(MOVED_ELEMENTS_ALPHA);
    const std::function<void(QTreeWidgetItem*, const QList<core::ProjectElement>&)> addInside =
        [&](QTreeWidgetItem* in, const QList<core::ProjectElement>& elements) {
            for (const core::ProjectElement& element : elements) {
                auto* inside = new QTreeWidgetItem(in);
                inside->setText(0, element.title);
                inside->setIcon(0, artProvider.getIcon(
                                       NavigatorPanel::iconIdOf(*m_registry, element),
                                       core::IconContext::TreeView));
                inside->setBackground(0, marked);
                inside->setData(0, PLACE_ROLE, qlonglong(-1));
                inside->setFlags(Qt::ItemIsEnabled);
                addInside(inside, element.elements);
            }
        };
    addInside(item, m_inside);
}

void ElementPlacePicker::moveTo(qsizetype index)
{
    if (index < 0 || index >= m_places.size() || index == m_place) {
        return;
    }
    m_place = index;
    showPlace();
    emit placeChanged();
}

qsizetype ElementPlacePicker::nextPlace(int step) const
{
    if (m_place < 0) {
        return -1;
    }
    qsizetype index = m_place + step;
    while (index >= 0 && index < m_places.size() &&
           looksSame(m_places.at(m_place), m_places.at(index))) {
        index += step;
    }
    return index >= 0 && index < m_places.size() ? index : -1;
}

bool ElementPlacePicker::looksSame(const core::ElementPlace& a, const core::ElementPlace& b) const
{
    if (a.place == b.place || !a.groupId.isEmpty() || !b.groupId.isEmpty()) {
        return false;
    }
    const auto sectionOf = [this](core::BookPlace place) {
        return std::find_if(m_sections.cbegin(), m_sections.cend(),
                            [place](const PickerSection& section) {
                                return section.place == place;
                            }) -
               m_sections.cbegin();
    };
    const bool aFirst = sectionOf(a.place) < sectionOf(b.place);
    const core::ElementPlace& upper = aFirst ? a : b;
    const core::ElementPlace& lower = aFirst ? b : a;
    const qsizetype first = sectionOf(upper.place);
    const qsizetype last = sectionOf(lower.place);
    if (last >= m_sections.size() || upper.index != m_sections.at(first).elements.size() ||
        lower.index != 0) {
        return false;
    }

    // One list: no rows of the parts, and no elements between the two places
    for (qsizetype i = first; i <= last; ++i) {
        const PickerSection& section = m_sections.at(i);
        if (!section.name.isEmpty() || (i > first && i < last && !section.elements.isEmpty())) {
            return false;
        }
    }
    return true;
}

bool ElementPlacePicker::isShown(const PickerSection& section) const
{
    return section.name.isEmpty() ||
           std::any_of(m_places.cbegin(), m_places.cend(),
                       [&section](const core::ElementPlace& place) {
                           return place.place == section.place;
                       });
}

void ElementPlacePicker::updateHint()
{
    const QHash<QString, core::KindWords> nouns{
        {QStringLiteral("kind"), m_kind ? wordsOf(m_kind) : elementWords()}};
    //: In Polish: Przesuń {kind:accusative} w górę
    m_upButton->setToolTip(core::fillWords(tr("Move the {kind} up"), nouns));
    m_upButton->setAccessibleName(m_upButton->toolTip());
    //: In Polish: Przesuń {kind:accusative} w dół
    m_downButton->setToolTip(core::fillWords(tr("Move the {kind} down"), nouns));
    m_downButton->setAccessibleName(m_downButton->toolTip());
    //: The tooltip of the list of the book. In Polish: Kliknij element, przed którym
    //: {kind:s=ma|p=mają} się znaleźć {kind}
    const QString click =
        core::fillWords(tr("Click the element the {kind} {kind:s=is|p=are} to go before"), nouns);
    m_list->setToolTip(m_preview ? QString() : click);
    //: %1: the arrows of the buttons, kept together on a line. In Polish: Kliknij element, przed
    //: którym {kind:s=ma|p=mają} się znaleźć {kind}, albo przesuń {kind:m=go|f=ją|n=je|p=je}
    //: przyciskami %1.
    const QString hint = core::fillWords(tr("Click the element the {kind} {kind:s=is|p=are} to "
                                            "go before, or move {kind:s=it|p=them} with the "
                                            "buttons %1."),
                                         nouns)
                             .arg(QStringLiteral("↑\u00A0↓"));
    m_hint->setText(m_note.isEmpty() ? hint : m_note + QLatin1Char(' ') + hint);
}

void ElementPlacePicker::focusList()
{
    m_list->setFocus();
}

void ElementPlacePicker::onItemClicked(QTreeWidgetItem* item)
{
    if (!m_preview && item != nullptr && item != m_elementItem) {
        moveTo(item->data(0, PLACE_ROLE).toLongLong());
    }
}

} // namespace kalahari::gui
