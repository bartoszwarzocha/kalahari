// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_file_dialog_tiles.cpp
/// @brief New File: the tiles of the kinds in groups of the parts of the book, and at the top of
/// Add Element the choice of what the tiles are – a section of the book or the Workshop, or the
/// whole book or the Workshop

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/gui/add_target.h"
#include "kalahari/gui/dialogs/detail/new_file_kind_list.h"
#include "kalahari/gui/dialogs/new_file_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/widgets/element_place_picker.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QFont>
#include <QFontInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLatin1Char>
#include <QLineEdit>
#include <QListWidget>
#include <QShortcut>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace kalahari::gui::dialogs {

namespace {

using new_file::EMPTY_FILE_ROLE;
using new_file::HEADING_ROLE;
using new_file::KIND_ROLE;
using new_file::KindDelegate;
using new_file::KindList;

constexpr qreal TILE_WIDTH_EMS = 7.5;      ///< Room for a name of two short words in a line
constexpr int TILE_TEXT_LINES = 2;         ///< Lines of a name the tiles have room for at least
constexpr int MAXIMUM_TEXT_LINES = 3;      ///< Lines of the longest name the tiles make room for
constexpr int TILE_PADDING = 8;            ///< Around the icon and the name of a tile

/// The icon of an empty text file, as the Navigator shows a file of the book outside its text
constexpr const char* EMPTY_FILE_ICON = "common.file";

/// The icons of the buttons at the top of Add Element, as the Navigator shows their nodes
constexpr const char* BOOK_ICON = "structure.book";
constexpr const char* WORKSHOP_ICON = "structure.workshop";

/// The choices of the book at the top of Add Element (AddChooser::Book)
constexpr int BOOK_CHOICE = 0;
constexpr int WORKSHOP_CHOICE = 1;

/// The icon of the node of part @p place of the book in the Navigator
QString sectionIconOf(core::BookPlace place)
{
    switch (place) {
    case core::BookPlace::Front:
        return QStringLiteral("structure.frontmatter");
    case core::BookPlace::Back:
        return QStringLiteral("structure.backmatter");
    case core::BookPlace::Workshop:
        return QString::fromLatin1(WORKSHOP_ICON);
    case core::BookPlace::Main:
        break;
    }
    return QStringLiteral("structure.body");
}

/// A button at the top of Add Element: its name and its icon
struct Choice {
    QString name;    ///< As the Navigator names it
    QString iconId;  ///< As the Navigator shows it
};

/// The buttons at the top of Add Element of @p book: the sections of the book and the Workshop,
/// or the book, named as the Navigator names it, and the Workshop
QList<Choice> choicesOf(const NewFileDialog::Book& book)
{
    QList<Choice> choices;
    if (book.chooser == AddChooser::Sections) {
        for (qsizetype index = 0; index < book.sections.size(); ++index) {
            choices.append(Choice{.name = book.groupNames.value(index),
                                  .iconId = sectionIconOf(book.sections.at(index).place)});
        }
        return choices;
    }
    choices.append(Choice{.name = book.bookName, .iconId = QString::fromLatin1(BOOK_ICON)});
    choices.append(Choice{.name = book.groupNames.value(book.sections.size() - 1),
                          .iconId = QString::fromLatin1(WORKSHOP_ICON)});
    return choices;
}

/// The button at the top of Add Element of @p book that the window starts with
int startChoiceOf(const NewFileDialog::Book& book)
{
    if (book.chooser != AddChooser::Sections) {
        return book.start == core::BookPlace::Workshop ? WORKSHOP_CHOICE : BOOK_CHOICE;
    }
    const auto start = std::ranges::find(book.sections, book.start, &PickerSection::place);
    return start != book.sections.cend() ? static_cast<int>(start - book.sections.cbegin()) : 0;
}

/// Add to @p list a row of its own with @p name, the name of a group of tiles
void addHeading(QListWidget* list, const QString& name)
{
    auto* heading = new QListWidgetItem(name, list);
    heading->setData(HEADING_ROLE, true);
    heading->setFlags(Qt::NoItemFlags);
}

/// Add to @p list the tiles of @p kinds of part @p place of the book, named in @p language; a
/// greyed one says why in its tooltip
void addTiles(QListWidget* list, const QList<NewFileKind>& kinds, core::BookPlace place,
              const QString& language)
{
    for (qsizetype index = 0; index < kinds.size(); ++index) {
        const NewFileKind& entry = kinds.at(index);
        if (entry.section != place) {
            continue;
        }
        auto* tile = new QListWidgetItem(entry.kind.kind->name.text(language), list);
        tile->setData(KIND_ROLE, static_cast<int>(index));
        tile->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
        if (entry.unavailable.isEmpty()) {
            tile->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        } else {
            tile->setFlags(Qt::NoItemFlags);
            tile->setToolTip(entry.unavailable);
        }
    }
}

} // anonymous namespace

QWidget* NewFileDialog::createKindsGroup(QWidget* parent)
{
    //: The tiles of the kinds of elements of the book. In Polish: Rodzaje
    auto* group = new QGroupBox(tr("Kinds"), parent);
    auto* layout = new QVBoxLayout(group);
    m_kindList = new KindList(group);
    m_kindList->setItemDelegate(new KindDelegate(m_kindList));
    layout->addWidget(m_kindList);
    return group;
}

void NewFileDialog::fillKinds()
{
    m_kindList->clear();
    const QString language = programLanguage();
    // The parts of the book of the choice at the top; the buttons name a part shown alone
    const QList<core::BookPlace> shown = placesOf(m_shownChoice);
    const bool headings = m_chooser == nullptr || shown.size() > 1;
    const QList<NewFileKind>& kinds = m_book.kinds;
    for (qsizetype section = 0; section < m_book.sections.size(); ++section) {
        const core::BookPlace place = m_book.sections.at(section).place;
        if (shown.contains(place) &&
            std::ranges::find(kinds, place, &NewFileKind::section) != kinds.cend()) {
            // The name of the part of the book, in a row of its own, then its tiles
            if (headings) {
                addHeading(m_kindList, m_book.groupNames.value(section));
            }
            addTiles(m_kindList, kinds, place, language);
        }
    }

    // The files that are no kind of the book, after the parts of the book
    if (!m_book.untitled.isEmpty()) {
        //: The group of the tiles of files that are no kind of the book, after the parts of
        //: the book. In Polish: Inne pliki
        addHeading(m_kindList, tr("Other Files"));
        auto* tile = new QListWidgetItem(emptyFileName(), m_kindList);
        tile->setData(EMPTY_FILE_ROLE, true);
        tile->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
        tile->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
    }
    sizeTiles();
}

void NewFileDialog::sizeTiles()
{
    auto& artProvider = core::ArtProvider::getInstance();
    const int iconSize = artProvider.getIconSize(core::IconContext::Dialog);
    m_kindList->setIconSize(QSize(iconSize, iconSize));

    // As wide as two short words of the font of the list, and as high as the longest name
    // needs, two lines at least and three at most
    const QFont font = m_kindList->font();
    const QFontMetrics metrics(font);
    const int width = qRound(TILE_WIDTH_EMS * QFontInfo(font).pixelSize());
    int lines = TILE_TEXT_LINES;
    for (int row = 0; row < m_kindList->count(); ++row) {
        QListWidgetItem* item = m_kindList->item(row);
        if (item->data(HEADING_ROLE).toBool()) {
            continue;
        }
        const QString iconId = iconIdOf(item->data(EMPTY_FILE_ROLE).toBool()
                                            ? nullptr
                                            : &m_book.kinds.at(item->data(KIND_ROLE).toInt()));
        item->setIcon(artProvider.getIcon(iconId, core::IconContext::Dialog));
        const QRect text = metrics.boundingRect(
            QRect(0, 0, width - TILE_PADDING, std::numeric_limits<int>::max() / 2),
            Qt::TextWordWrap | Qt::AlignHCenter, item->text());
        lines = std::max(lines, (text.height() + metrics.lineSpacing() - 1) /
                                    std::max(1, metrics.lineSpacing()));
    }
    lines = std::min(lines, MAXIMUM_TEXT_LINES);
    const QSize tile(width, iconSize + (lines * metrics.lineSpacing()) + (2 * TILE_PADDING));
    for (int row = 0; row < m_kindList->count(); ++row) {
        QListWidgetItem* item = m_kindList->item(row);
        if (!item->data(HEADING_ROLE).toBool()) {
            item->setSizeHint(tile);
        }
    }

    // At least the name of a part of the book and a row of its tiles in view
    m_kindList->setMinimumHeight(KindDelegate::headingHeight(font) + tile.height() +
                                 (3 * m_kindList->spacing()) + (2 * m_kindList->frameWidth()));
}

QString NewFileDialog::iconIdOf(const NewFileKind* entry)
{
    return entry != nullptr ? NavigatorPanel::iconIdOf(entry->kind)
                            : QString::fromLatin1(EMPTY_FILE_ICON);
}

const NewFileKind* NewFileDialog::chosen() const
{
    const QListWidgetItem* item = m_kindList != nullptr ? m_kindList->currentItem() : nullptr;
    if (item == nullptr || !item->data(KIND_ROLE).isValid()) {
        return nullptr;
    }
    const int index = item->data(KIND_ROLE).toInt();
    if (index < 0 || index >= m_book.kinds.size() ||
        !m_book.kinds.at(index).unavailable.isEmpty()) {
        return nullptr;
    }
    return &m_book.kinds.at(index);
}

QString NewFileDialog::emptyFileName()
{
    //: The tile of an empty text file in the New File window, and its name above its
    //: description. In Polish: Pusty plik tekstowy
    return tr("Empty Text File");
}

bool NewFileDialog::emptyFileChosen() const
{
    const QListWidgetItem* item = m_kindList != nullptr ? m_kindList->currentItem() : nullptr;
    return item != nullptr && item->data(EMPTY_FILE_ROLE).toBool();
}

bool NewFileDialog::workshopShown() const
{
    return placesOf(m_shownChoice).contains(core::BookPlace::Workshop);
}

void NewFileDialog::chooseTile(int index)
{
    QListWidgetItem* tile = nullptr;
    for (int row = 0; row < m_kindList->count() && tile == nullptr; ++row) {
        QListWidgetItem* item = m_kindList->item(row);
        if (item->data(KIND_ROLE).isValid() && item->data(KIND_ROLE).toInt() == index) {
            tile = item;
        }
    }
    if (tile != nullptr) {
        m_kindList->setCurrentItem(tile);
    } else {
        onKindChanged();
    }
}

QWidget* NewFileDialog::createChooser(QWidget* parent)
{
    auto* bar = new QWidget(parent);
    auto* layout = new QHBoxLayout(bar);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(ROW_SPACING);
    m_chooser = new QButtonGroup(bar);

    // The sections of the book and the Workshop, or the book and the Workshop; the Workshop
    // apart from the book
    const QList<Choice> choices = choicesOf(m_book);
    for (qsizetype index = 0; index < choices.size(); ++index) {
        if (choices.at(index).iconId == QLatin1String(WORKSHOP_ICON) && index > 0) {
            auto* line = new QFrame(bar);
            line->setFrameShape(QFrame::VLine);
            line->setFrameShadow(QFrame::Sunken);
            layout->addWidget(line);
        }
        auto* button = new QToolButton(bar);
        button->setCheckable(true);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setProperty("choiceName", choices.at(index).name);
        button->setProperty("iconId", choices.at(index).iconId);
        button->setIcon(core::ArtProvider::getInstance().getIcon(choices.at(index).iconId,
                                                                 core::IconContext::Menu));
        // Named for now; the underlined letter comes once the window has all its words
        button->setText(QString(choices.at(index).name).replace(QLatin1Char('&'),
                                                                QStringLiteral("&&")));
        m_chooser->addButton(button, static_cast<int>(index));
        layout->addWidget(button);
    }
    layout->addStretch(1);

    // Of each choice the kind it shows first: the one the window starts with, elsewhere the
    // main text kind of the book, else the first that can be made
    const int start = startChoiceOf(m_book);
    m_shownChoice = start;
    for (qsizetype choice = 0; choice < choices.size(); ++choice) {
        m_choices.append(choice == start ? m_book.current
                                         : m_book.startIndexOf({m_book.mainKind},
                                                               placesOf(static_cast<int>(choice))));
    }
    m_chooser->button(start)->setChecked(true);
    connect(m_chooser, &QButtonGroup::idToggled, this, [this](int choice, bool checked) {
        if (checked) {
            showChoice(choice);
        }
    });
    // New icon colors or sizes redraw the icons
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, bar,
            [this]() {
                for (QAbstractButton* button : m_chooser->buttons()) {
                    button->setIcon(core::ArtProvider::getInstance().getIcon(
                        button->property("iconId").toString(), core::IconContext::Menu));
                }
            });

    // Ctrl+Tab and Ctrl+Shift+Tab go to the next and to the previous choice, as between tabs
    const auto step = [this](int by) {
        const int count = static_cast<int>(m_chooser->buttons().size());
        m_chooser->button((m_shownChoice + by + count) % count)->setChecked(true);
    };
    auto* next = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Tab), this);
    connect(next, &QShortcut::activated, this, [step]() { step(1); });
    auto* previous = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab), this);
    connect(previous, &QShortcut::activated, this, [step]() { step(-1); });
    return bar;
}

QList<core::BookPlace> NewFileDialog::placesOf(int choice) const
{
    QList<core::BookPlace> places;
    for (qsizetype index = 0; index < m_book.sections.size(); ++index) {
        const core::BookPlace place = m_book.sections.at(index).place;
        const bool shown =
            m_chooser == nullptr || choice < 0 ||
            (m_book.chooser == AddChooser::Sections
                 ? index == choice
                 : (place == core::BookPlace::Workshop) == (choice == WORKSHOP_CHOICE));
        if (shown) {
            places.append(place);
        }
    }
    return places;
}

void NewFileDialog::showChoice(int choice)
{
    // The kind chosen in the tiles shown so far is chosen there again when they come back
    if (m_shownChoice >= 0 && m_shownChoice < m_choices.size()) {
        const QListWidgetItem* item = m_kindList->currentItem();
        m_choices[m_shownChoice] =
            item != nullptr && item->data(KIND_ROLE).isValid() ? item->data(KIND_ROLE).toInt() : -1;
    }
    m_shownChoice = choice;
    {
        const QSignalBlocker blocker(m_kindList);
        fillKinds();
    }
    chooseTile(m_choices.value(choice, -1));

    // Typing replaces the proposed title
    m_titleEdit->setFocus(Qt::OtherFocusReason);
    if (!m_titleChanged) {
        m_titleEdit->selectAll();
    }
}

} // namespace kalahari::gui::dialogs
