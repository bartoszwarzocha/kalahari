// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file import_book_dialog_division.cpp
/// @brief The tab Division of ImportBookDialog: where the texts of the files start, and the list
/// of the texts with their titles, kinds and words

#include "kalahari/core/art_provider.h"
#include "kalahari/editor/book_import.h"
#include "kalahari/editor/scrivener_import.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/dialogs/archive_dialogs.h"
#include "kalahari/gui/dialogs/detail/import_book_dialog_internal.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/import_book_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QRadioButton>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <utility>
#include <vector>

namespace kalahari::gui::dialogs {

using import_book::chooseData;
using import_book::KIND_COLUMN;
using import_book::newButton;
using import_book::newLabel;
using import_book::newTab;
using import_book::stretchRow;
using import_book::TITLE_COLUMN;
using import_book::WORDS_COLUMN;

namespace {

/// The row of the texts in the grid of the tab: the one that takes the rest of the height
constexpr int TEXTS_ROW = 5;
constexpr int ROW_ROLE = Qt::UserRole;  ///< The index of a row of the list of the texts
/// Rows the list of the texts shows at most (the others scroll in it): the window with the
/// result of the import fits 1366x768 at 150%
constexpr int TEXT_ROWS = 5;
/// The fewest empty lines that start a text of plain text
constexpr int MIN_EMPTY_LINES = 2;
/// The most empty lines that start a text of plain text
constexpr int MAX_EMPTY_LINES = 6;
/// The width of the start of the lines of the titles, in letters
constexpr int PREFIX_LETTERS = 16;

/// The name of a heading level in the lists of the division: "Heading 2 (6)"
QString levelName(int level, int count) {
    //: A level of the headings of the file, %1: its number, %2: how many headings it has. In
    //: Polish: Nagłówek %1 (%2)
    return ImportBookDialog::tr("Heading %1 (%2)").arg(level).arg(count);
}

/// The levels of the headings @p files have, with how many headings of each there are
std::map<int, int> headingLevels(const std::vector<ImportFile>& files) {
    std::map<int, int> counts;
    for (const ImportFile& file : files) {
        if (!file.isRead()) {
            continue;
        }
        for (const auto& [level, count] : editor::headingCounts(*file.document)) {
            counts[level] += count;
        }
    }
    return counts;
}

/// The first of @p files that was read; nullptr: none
const ImportFile* firstRead(const std::vector<ImportFile>& files) {
    const auto file =
        std::ranges::find_if(files, [](const ImportFile& each) { return each.isRead(); });
    return file != files.cend() ? &*file : nullptr;
}

/// The row of @p rows that @p item of the list of the texts shows; nullptr: none
ImportRow* rowOf(const QTreeWidgetItem* item, std::vector<ImportRow>& rows) {
    const int index = item != nullptr ? item->data(TITLE_COLUMN, ROW_ROLE).toInt() : -1;
    return index >= 0 && std::cmp_less(index, rows.size()) ? &rows[static_cast<size_t>(index)]
                                                            : nullptr;
}

/// @p item of the list of the texts shows kind @p kind (nullptr: a kind the book does not have)
void showKind(QTreeWidgetItem* item, const ImportKind* kind) {
    item->setText(KIND_COLUMN, kind != nullptr ? kind->name : QString());
    if (kind != nullptr) {
        item->setIcon(TITLE_COLUMN, core::ArtProvider::getInstance().getIcon(
                                        kind->iconId, core::IconContext::TreeView));
    }
}

/// @p item of the list of the texts shows the part of its row; it is checked with its texts
/// when the book has parts
void showPart(QTreeWidgetItem* item, const ImportKinds& kinds) {
    item->setText(KIND_COLUMN, kinds.part ? kinds.partName : QString());
    item->setIcon(TITLE_COLUMN, core::ArtProvider::getInstance().getIcon(
                                    QStringLiteral("structure.part"), core::IconContext::TreeView));
    if (kinds.part) {
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
    }
}

/// @p item of the list of the texts shows the text of @p row: its kind, its words and whether
/// it goes to the book
void showText(QTreeWidgetItem* item, const ImportRow& row, const ImportKinds& kinds) {
    showKind(item, kinds.find(row.kind));
    item->setText(WORDS_COLUMN, QLocale().toString(row.piece.words));
    item->setTextAlignment(WORDS_COLUMN, Qt::AlignRight | Qt::AlignVCenter);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(TITLE_COLUMN, row.checked ? Qt::Checked : Qt::Unchecked);
}

/// Each text of @p list gets @p state; the parts follow their texts
void checkTexts(QTreeWidget* list, Qt::CheckState state) {
    for (QTreeWidgetItemIterator it(list); *it != nullptr; ++it) {
        if ((*it)->flags().testFlag(Qt::ItemIsUserCheckable) &&
            !(*it)->flags().testFlag(Qt::ItemIsAutoTristate)) {
            (*it)->setCheckState(TITLE_COLUMN, state);
        }
    }
}

}  // namespace

void ImportBookDialog::buildDivisionTab() {
    // The division: where the texts start, and the list of the texts
    //: A tab of the window of the import: the texts the file becomes. In Polish: Po&dział
    QGridLayout* split = newTab(m_tabs, tr("&Division"));
    QWidget* splitPage = split->parentWidget();
    m_headingsButton = new QRadioButton(splitPage);
    m_pagesButton = new QRadioButton(splitPage);
    //: In Polish: Cały plik jako &jeden tekst
    m_wholeButton = new QRadioButton(tr("The whole file as &one text"), splitPage);
    auto* modes = new QHBoxLayout();
    modes->setSpacing(fontMetrics().averageCharWidth() * 3);
    modes->addWidget(m_headingsButton);
    modes->addWidget(m_pagesButton);
    modes->addWidget(m_wholeButton);
    modes->addStretch(1);
    split->addLayout(modes, 0, 0, 1, 2);
    // A format of a plugin: in the place of the division
    m_pluginNote = newRemark(
        splitPage,
        //: The division of a format of a plugin. In Polish: Teksty i ich tytuły daje wtyczka;
        //: rodzaj każdego tekstu zmienisz na liście.
        tr("The plugin gives the texts and their titles; change the kind of each text in the "
           "list."));
    m_pluginNote->hide();
    split->addWidget(m_pluginNote, 0, 0, 1, 2);
    buildProjectDivision(split);

    // The levels of the headings (DOCX, Markdown)
    m_levels = new QWidget(splitPage);
    auto* levels = new QHBoxLayout(m_levels);
    levels->setContentsMargins(0, 0, 0, 0);
    m_partLevelBox = new QComboBox(m_levels);
    m_textLevelBox = new QComboBox(m_levels);
    //: In Polish: &Część zaczyna:
    levels->addWidget(newLabel(tr("A pa&rt starts at:"), m_partLevelBox, m_levels));
    levels->addWidget(m_partLevelBox);
    levels->addSpacing(fontMetrics().averageCharWidth() * 3);
    //: In Polish: &Tekst zaczyna:
    levels->addWidget(newLabel(tr("A te&xt starts at:"), m_textLevelBox, m_levels));
    levels->addWidget(m_textLevelBox);
    levels->addStretch(1);
    split->addWidget(m_levels, 1, 0, 1, 2);
    buildTitlePatterns(split);

    m_emptyLines = new QWidget(splitPage);
    auto* emptyLines = new QHBoxLayout(m_emptyLines);
    emptyLines->setContentsMargins(0, 0, 0, 0);
    m_emptyLinesBox = new QSpinBox(m_emptyLines);
    m_emptyLinesBox->setRange(MIN_EMPTY_LINES, MAX_EMPTY_LINES);
    //: Before the number of empty lines. In Polish: Nowy tekst po co najmn&iej
    emptyLines->addWidget(
        newLabel(tr("A ne&w text after at least"), m_emptyLinesBox, m_emptyLines));
    emptyLines->addWidget(m_emptyLinesBox);
    //: After the number of empty lines. In Polish: pustych wierszach
    emptyLines->addWidget(new QLabel(tr("empty lines"), m_emptyLines));
    emptyLines->addStretch(1);
    split->addWidget(m_emptyLines, 3, 0, 1, 2);

    //: In Polish: Każdy p&lik jako jeden tekst
    m_wholeFilesBox = new QCheckBox(tr("Each fi&le as one text"), splitPage);
    //: In Polish: N&agłówek staje się tytułem w Nawigatorze i nie zostaje w tekście
    m_headingAsTitleBox = new QCheckBox(
        tr("The heading beco&mes the title in the Navigator and leaves the text"), splitPage);
    auto* boxes = new QHBoxLayout();
    boxes->setSpacing(fontMetrics().averageCharWidth() * 3);
    boxes->addWidget(m_wholeFilesBox);
    boxes->addWidget(m_headingAsTitleBox);
    boxes->addStretch(1);
    split->addLayout(boxes, 4, 0, 1, 2);
    split->addWidget(newTextList(splitPage), TEXTS_ROW, 0, 1, 2);
    stretchRow(split, TEXTS_ROW);
}

void ImportBookDialog::buildProjectDivision(QGridLayout* split) {
    // A project of Scrivener: its binder gives the texts; what of it, and how its scenes go
    m_projectDivision = new QWidget(split->parentWidget());
    auto* project = new QGridLayout(m_projectDivision);
    project->setContentsMargins(0, 0, 0, 0);
    project->setColumnStretch(2, 1);
    //: The documents of a project of Scrivener that its compilation takes. In Polish: Tylko to,
    //: co Scrivener &bierze do kompilacji („Include in Compile”)
    m_compiledOnlyBox = new QCheckBox(
        tr("&Only what Scrivener compiles (\"Include in Compile\")"), m_projectDivision);
    m_scenesBox = new QComboBox(m_projectDivision);
    //: What divides the scenes of a text. In Polish: podział sceny
    m_scenesBox->addItem(tr("a scene break"),
                         static_cast<int>(editor::ScrivenerDraftOptions::Scenes::Breaks));
    //: In Polish: tytuł sceny jako nagłówek
    m_scenesBox->addItem(tr("the title of the scene as a heading"),
                         static_cast<int>(editor::ScrivenerDraftOptions::Scenes::Titles));
    //: In Polish: nic (tekst ciągły)
    m_scenesBox->addItem(tr("nothing (one text)"),
                         static_cast<int>(editor::ScrivenerDraftOptions::Scenes::None));
    m_scenesBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    project->addWidget(m_compiledOnlyBox, 0, 0, 1, 3);
    //: Before what divides the scenes of a text. In Polish: Sceny tekstu oddziel&a:
    project->addWidget(newLabel(tr("Scenes divided b&y:"), m_scenesBox, m_projectDivision), 1, 0);
    project->addWidget(m_scenesBox, 1, 1);
    m_projectDivision->hide();
    split->addWidget(m_projectDivision, 0, 0, 1, 2);
}

void ImportBookDialog::buildTitlePatterns(QGridLayout* split) {
    // The titles of plain text
    m_patterns = new QWidget(split->parentWidget());
    auto* patterns = new QHBoxLayout(m_patterns);
    patterns->setContentsMargins(0, 0, 0, 0);
    m_titlePatternBox = new QComboBox(m_patterns);
    //: A pattern of the titles of plain text. In Polish: Rozdział 1, I, pierwszy
    m_titlePatternBox->addItem(tr("Rozdział 1, I, pierwszy"),
                               static_cast<int>(editor::TitlePattern::Polish));
    //: A pattern of the titles of plain text. In Polish: Chapter 1, I, One
    m_titlePatternBox->addItem(tr("Chapter 1, I, One"),
                               static_cast<int>(editor::TitlePattern::English));
    //: A pattern of the titles of plain text. In Polish: Sam numer: 1, 1., I, I.
    m_titlePatternBox->addItem(tr("A number alone: 1, 1., I, I."),
                               static_cast<int>(editor::TitlePattern::Number));
    //: A pattern of the titles of plain text. In Polish: Wiersz wielkimi literami
    m_titlePatternBox->addItem(tr("A line in capitals"),
                               static_cast<int>(editor::TitlePattern::Capitals));
    //: A pattern of the titles of plain text. In Polish: Wiersz zaczynający się od…
    m_titlePatternBox->addItem(tr("A line that starts with..."),
                               static_cast<int>(editor::TitlePattern::Prefix));
    m_prefixField = new QLineEdit(m_patterns);
    m_prefixField->setMaximumWidth(widthOfLetters(fontMetrics(), PREFIX_LETTERS));
    //: The start of the lines of the titles. In Polish: Początek wiersza tytułu
    m_prefixField->setAccessibleName(tr("Start of the title lines"));
    m_partPatternBox = new QComboBox(m_patterns);
    //: A pattern of the titles of the parts of plain text. In Polish: Część pierwsza, I
    m_partPatternBox->addItem(tr("Część pierwsza, I"),
                              static_cast<int>(editor::PartPattern::Polish));
    //: A pattern of the titles of the parts of plain text. In Polish: Part One, I
    m_partPatternBox->addItem(tr("Part One, I"), static_cast<int>(editor::PartPattern::English));
    //: No parts in plain text. In Polish: – bez części –
    m_partPatternBox->addItem(tr("– no parts –"), static_cast<int>(editor::PartPattern::None));
    //: In Polish: Tytuł te&kstu:
    patterns->addWidget(newLabel(tr("Text t&itle:"), m_titlePatternBox, m_patterns));
    patterns->addWidget(m_titlePatternBox);
    patterns->addWidget(m_prefixField);
    patterns->addSpacing(fontMetrics().averageCharWidth() * 3);
    //: In Polish: &Część:
    patterns->addWidget(newLabel(tr("Pa&rt:"), m_partPatternBox, m_patterns));
    patterns->addWidget(m_partPatternBox);
    patterns->addStretch(1);
    split->addWidget(m_patterns, 2, 0, 1, 2);
}

QWidget* ImportBookDialog::newTextList(QWidget* parent) {
    auto* texts = new QWidget(parent);
    auto* textsLayout = new QGridLayout(texts);
    textsLayout->setContentsMargins(0, 0, 0, 0);
    textsLayout->setColumnStretch(0, 1);
    m_textList = new RowList(texts);
    m_textList->setColumnCount(3);
    //: The columns of the list of the texts. In Polish: Tytuł
    m_textList->setHeaderLabels({tr("Title"),
                                 //: In Polish: Rodzaj
                                 tr("Kind"),
                                 //: In Polish: Słowa
                                 tr("Words")});
    m_textList->header()->setStretchLastSection(false);
    m_textList->header()->setSectionResizeMode(TITLE_COLUMN, QHeaderView::Stretch);
    m_textList->header()->setSectionResizeMode(KIND_COLUMN, QHeaderView::ResizeToContents);
    m_textList->header()->setSectionResizeMode(WORDS_COLUMN, QHeaderView::ResizeToContents);
    m_textList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_textList->setRootIsDecorated(true);
    m_textList->setItemsExpandable(true);
    m_textList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    //: The name of the list of the texts for screen readers. In Polish: Teksty importu
    m_textList->setAccessibleName(tr("Texts of the import"));
    m_textList->setRows(TEXT_ROWS);
    m_textList->installEventFilter(this);
    textsLayout->addWidget(m_textList, 0, 0);
    textsLayout->setRowStretch(0, 1);
    auto* textButtons = new QVBoxLayout();
    //: Checks every text of the list. In Polish: Zaznacz wszystki&e
    QPushButton* allButton = newButton(tr("Check &All"), texts);
    //: Unchecks every text of the list. In Polish: &Odznacz wszystkie
    QPushButton* noneButton = newButton(tr("&Uncheck All"), texts);
    //: Changes the title of the text chosen in the list (F2). In Polish: Zmień tyt&uł
    m_renameButton = newButton(tr("Re&name"), texts);
    m_kindBox = new QComboBox(texts);
    //: The kind of the text chosen in the list (F4). In Polish: Rodzaj tekstu
    m_kindBox->setAccessibleName(tr("Kind of the text"));
    m_kindBox->setToolTip(tr("The kind of the text chosen in the list (F4)"));
    for (QWidget* widget :
         {static_cast<QWidget*>(allButton), static_cast<QWidget*>(noneButton),
          static_cast<QWidget*>(m_renameButton), static_cast<QWidget*>(m_kindBox)}) {
        textButtons->addWidget(widget);
    }
    textButtons->addStretch(1);
    textsLayout->addLayout(textButtons, 0, 1);
    m_textsNote = newRemark(texts, QString());
    textsLayout->addWidget(m_textsNote, 1, 0, 1, 2);
    m_fullNote.widget = newNote(texts, &m_fullNote.icon, &m_fullNote.text);
    m_fullNote.widget->hide();
    textsLayout->addWidget(m_fullNote.widget, 2, 0, 1, 2);
    connect(allButton, &QPushButton::clicked, this, &ImportBookDialog::checkAll);
    connect(noneButton, &QPushButton::clicked, this, &ImportBookDialog::checkNone);
    return texts;
}

void ImportBookDialog::connectDivisionFields() {
    for (QRadioButton* button : {m_headingsButton, m_pagesButton, m_wholeButton}) {
        connect(button, &QRadioButton::toggled, this, [this](bool on) {
            // The plain text is read by its division; the other files only divided again
            if (on && format() == ImportFormat::PlainText) {
                readAgain();
            } else if (on) {
                splitAgain();
            }
        });
    }
    connect(m_partLevelBox, &QComboBox::currentIndexChanged, this, &ImportBookDialog::splitAgain);
    connect(m_textLevelBox, &QComboBox::currentIndexChanged, this, &ImportBookDialog::splitAgain);
    connect(m_titlePatternBox, &QComboBox::currentIndexChanged, this,
            &ImportBookDialog::readAgain);
    connect(m_partPatternBox, &QComboBox::currentIndexChanged, this, &ImportBookDialog::readAgain);
    connect(m_prefixField, &QLineEdit::editingFinished, this, &ImportBookDialog::readAgain);
    connect(m_emptyLinesBox, &QSpinBox::valueChanged, this, &ImportBookDialog::readAgain);
    connect(m_wholeFilesBox, &QCheckBox::toggled, this, &ImportBookDialog::splitAgain);
    // A project of Scrivener is made into texts as it is read
    connect(m_compiledOnlyBox, &QCheckBox::toggled, this, &ImportBookDialog::readAgain);
    connect(m_scenesBox, &QComboBox::currentIndexChanged, this, &ImportBookDialog::readAgain);
    connect(m_headingAsTitleBox, &QCheckBox::toggled, this, &ImportBookDialog::splitAgain);
    connect(m_textList, &QTreeWidget::itemChanged, this, &ImportBookDialog::rowChanged);
    connect(m_textList, &QTreeWidget::currentItemChanged, this,
            &ImportBookDialog::showKindOfCurrent);
    connect(m_textList, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        if (item != nullptr && item->flags().testFlag(Qt::ItemIsEditable)) {
            m_textList->editItem(item, TITLE_COLUMN);
        }
    });
    connect(m_renameButton, &QPushButton::clicked, this, [this]() {
        QTreeWidgetItem* item = m_textList->currentItem();
        if (item != nullptr && item->flags().testFlag(Qt::ItemIsEditable)) {
            m_textList->setFocus();
            m_textList->editItem(item, TITLE_COLUMN);
        }
    });
    connect(m_kindBox, &QComboBox::activated, this, &ImportBookDialog::kindChosen);
}

void ImportBookDialog::showDivisionFormat(ImportFormat now) {
    // A format of a plugin: the plugin gives the texts, as it wrote them; a project of
    // Scrivener: its binder
    const bool plugin = now == ImportFormat::Plugin;
    const bool project = now == ImportFormat::Scrivener;
    for (QWidget* mode : {static_cast<QWidget*>(m_headingsButton),
                          static_cast<QWidget*>(m_pagesButton),
                          static_cast<QWidget*>(m_wholeButton)}) {
        mode->setVisible(!plugin && !project);
    }
    m_pluginNote->setVisible(plugin);
    m_projectDivision->setVisible(project);
    m_headingAsTitleBox->setVisible(!plugin && !project);
    if (now == ImportFormat::PlainText) {
        //: The division of plain text. In Polish: Przy t&ytułach
        m_headingsButton->setText(tr("At the &titles"));
        //: The division of plain text. In Polish: Po pustych &wierszach
        m_pagesButton->setText(tr("After &empty lines"));
    } else {
        //: The division of a file. In Polish: Przy &nagłówkach
        m_headingsButton->setText(tr("At the &headings"));
        //: The division of a file. In Polish: Przy podziałach st&rony
        m_pagesButton->setText(tr("At the page &breaks"));
    }
    m_pagesButton->setVisible(now != ImportFormat::Markdown && !plugin && !project);
    if (now == ImportFormat::Markdown && m_pagesButton->isChecked()) {
        m_headingsButton->setChecked(true);
    }
}

void ImportBookDialog::splitAgain() {
    if (!m_filling) {
        dropFailure();
        splitFiles();
    }
}

void ImportBookDialog::splitFiles() {
    if (format() != ImportFormat::PlainText) {
        showLevels(headingLevels(m_files), firstRead(m_files));
    }
    const bool text = format() == ImportFormat::PlainText;
    const bool plugin = format() == ImportFormat::Plugin;
    const bool project = format() == ImportFormat::Scrivener;
    m_levels->setVisible(!text && !plugin && !project);
    m_levels->setEnabled(m_headingsButton->isChecked());
    m_patterns->setVisible(text);
    m_patterns->setEnabled(m_headingsButton->isChecked());
    m_prefixField->setVisible(m_titlePatternBox->currentData().toInt() ==
                              static_cast<int>(editor::TitlePattern::Prefix));
    m_emptyLines->setVisible(text);
    m_emptyLines->setEnabled(m_pagesButton->isChecked());
    m_wholeFilesBox->setVisible(m_files.size() > 1 && !plugin && !project);
    m_rows = importRows(m_files, splitOptions(), wholeFiles(), m_kinds);
    showRows();
}

void ImportBookDialog::showLevels(const std::map<int, int>& levels, const ImportFile* first) {
    const QScopedValueRollback<bool> filling(m_filling, true);
    const int part = m_partLevelBox->count() > 0 ? m_partLevelBox->currentData().toInt() : -1;
    const int text = m_textLevelBox->count() > 0 ? m_textLevelBox->currentData().toInt() : -1;
    m_partLevelBox->clear();
    m_textLevelBox->clear();
    //: No parts in the file. In Polish: – bez części –
    m_partLevelBox->addItem(tr("– no parts –"), 0);
    for (const auto& [level, count] : levels) {
        m_partLevelBox->addItem(levelName(level, count), level);
        m_textLevelBox->addItem(levelName(level, count), level);
    }
    if (m_textLevelBox->count() == 0) {
        m_textLevelBox->addItem(levelName(1, 0), 1);
    }
    // The division the file suggests, else the writer's choice of the same files
    const editor::SplitOptions suggested = first != nullptr
                                               ? editor::suggestedSplit(*first->document)
                                               : editor::SplitOptions();
    const bool suggest = m_suggestSplit || part < 0;
    chooseData(m_partLevelBox, suggest ? suggested.partLevel : part);
    chooseData(m_textLevelBox, suggest ? suggested.textLevel : text);
    if (m_suggestSplit && first != nullptr) {
        m_suggestSplit = false;
        chooseSplitMode(suggested.mode);
    }
    if (!m_headingsButton->isChecked() && !m_pagesButton->isChecked() &&
        !m_wholeButton->isChecked()) {
        m_headingsButton->setChecked(true);
    }
}

void ImportBookDialog::chooseSplitMode(editor::SplitMode mode) {
    switch (mode) {
        case editor::SplitMode::Headings:
        case editor::SplitMode::Marks:
            m_headingsButton->setChecked(true);
            break;
        case editor::SplitMode::PageBreaks:
            m_pagesButton->setChecked(true);
            break;
        case editor::SplitMode::Whole:
            m_wholeButton->setChecked(true);
            break;
    }
}

std::array<std::pair<QRadioButton*, const char*>, 3> ImportBookDialog::splitButtons() const {
    return {{{m_headingsButton, "titles"},
             {m_pagesButton, "emptyLines"},
             {m_wholeButton, "whole"}}};
}

bool ImportBookDialog::wholeFiles() const {
    return format() != ImportFormat::Plugin && format() != ImportFormat::Scrivener &&
           m_files.size() > 1 && m_wholeFilesBox->isChecked();
}

void ImportBookDialog::showRows() {
    {
        const QScopedValueRollback<bool> filling(m_filling, true);
        m_textList->clear();
        QTreeWidgetItem* part = nullptr;
        for (size_t i = 0; i < m_rows.size(); ++i) {
            const ImportRow& row = m_rows[i];
            if (!row.piece.inPart) {
                part = nullptr;
            }
            auto* item =
                part != nullptr ? new QTreeWidgetItem(part) : new QTreeWidgetItem(m_textList);
            item->setData(TITLE_COLUMN, ROW_ROLE, static_cast<int>(i));
            item->setText(TITLE_COLUMN, row.title);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
            if (row.piece.part) {
                showPart(item, m_kinds);
                part = item;
            } else {
                showText(item, row, m_kinds);
            }
        }
        m_textList->expandAll();
        if (m_textList->topLevelItemCount() > 0) {
            m_textList->setCurrentItem(m_textList->topLevelItem(0));
        }
    }
    if (!m_rows.empty()) {
        m_picker->setTitle(m_rows.front().title);
    }
    showKindOfCurrent();
    updateFields();
}

void ImportBookDialog::rowChanged(QTreeWidgetItem* item, int column) {
    ImportRow* row = rowOf(item, m_rows);
    if (m_filling || row == nullptr || column != TITLE_COLUMN) {
        return;
    }
    row->title = item->text(TITLE_COLUMN).trimmed();
    if (!row->piece.part) {
        row->checked = item->checkState(TITLE_COLUMN) == Qt::Checked;
        if (row->checked) {
            row->full = false;
        }
    }
    dropFailure();
    updateFields();
}

void ImportBookDialog::showKindOfCurrent() {
    const QTreeWidgetItem* item = m_textList->currentItem();
    const ImportRow* row = rowOf(item, m_rows);
    const bool text = row != nullptr && !row->piece.part;
    m_kindBox->setEnabled(text && m_kindBox->count() > 0);
    m_renameButton->setEnabled(item != nullptr);
    if (text) {
        const QScopedValueRollback<bool> filling(m_filling, true);
        chooseData(m_kindBox, row->kind);
    }
}

void ImportBookDialog::kindChosen() {
    QTreeWidgetItem* item = m_textList->currentItem();
    ImportRow* row = rowOf(item, m_rows);
    if (row == nullptr || row->piece.part) {
        return;
    }
    row->kind = m_kindBox->currentData().toString();
    {
        const QScopedValueRollback<bool> filling(m_filling, true);
        showKind(item, m_kinds.find(row->kind));
    }
    dropFailure();
    updateFields();
}

void ImportBookDialog::checkAll() {
    checkTexts(m_textList, Qt::Checked);
}

void ImportBookDialog::checkNone() {
    checkTexts(m_textList, Qt::Unchecked);
}

QTreeWidget* ImportBookDialog::textList() const {
    return m_textList;
}

void ImportBookDialog::showTextsNotes() {
    // The texts that go, and the kinds the book cannot have more of
    const auto all = static_cast<int>(
        std::ranges::count_if(m_rows, [](const ImportRow& row) { return !row.piece.part; }));
    const auto texts = static_cast<int>(std::ranges::count_if(
        m_rows, [](const ImportRow& row) { return !row.piece.part && row.checked; }));
    //: Under the list of the texts; %1: how many are checked, %n: how many there are, %2: their
    //: words. In Polish: Do książki trafią teksty: %1 z %n (słowa: %2).
    m_textsNote->setText(m_rows.empty()
                             ? QString()
                             : tr("%1 of %n texts go to the book (%2 words).", nullptr, all)
                                   .arg(texts)
                                   .arg(QLocale().toString(checkedWords(m_rows))));
    QStringList full;
    for (const QString& reference : fullKinds(m_rows, m_kinds)) {
        if (const ImportKind* kind = m_kinds.find(reference)) {
            //: A kind the book cannot have more of; %1: its name. In Polish: Książka nie może
            //: mieć więcej tekstów rodzaju „%1”: odznacz je albo zmień ich rodzaj.
            full << tr("The book cannot have more texts of the kind \"%1\": uncheck them or change "
                       "their kind.")
                        .arg(kind->name);
        }
    }
    const bool unchecked = std::ranges::any_of(m_rows, [](const ImportRow& row) {
        return row.full && !row.checked;
    });
    if (full.isEmpty() && unchecked) {
        //: Under the list of the texts. In Polish: Teksty rodzaju, którego książka nie może mieć
        //: więcej, są odznaczone; zmień ich rodzaj, żeby je dodać.
        full << tr("The texts of a kind the book cannot have more of are unchecked; change their "
                   "kind to add "
                   "them.");
    }
    showNote(m_fullNote, full.join(QLatin1Char('\n')), QStringLiteral("common.warning"));
}

QString ImportBookDialog::textsNote() const {
    QStringList lines{m_textsNote->text(), noteText(m_fullNote)};
    lines.removeAll(QString());
    return lines.join(QLatin1Char('\n'));
}

bool ImportBookDialog::eventFilter(QObject* watched, QEvent* event) {
    if (watched != m_textList || event->type() != QEvent::KeyPress) {
        return ArchiveDialog::eventFilter(watched, event);
    }
    // F2 renames the text chosen in the list, F4 opens the list of its kinds
    const auto* key = static_cast<QKeyEvent*>(event);
    if (key->key() == Qt::Key_F2 && key->modifiers() == Qt::NoModifier) {
        m_renameButton->click();
        return true;
    }
    if (key->key() == Qt::Key_F4 && key->modifiers() == Qt::NoModifier &&
        m_kindBox->isEnabled()) {
        m_kindBox->setFocus();
        m_kindBox->showPopup();
        return true;
    }
    return ArchiveDialog::eventFilter(watched, event);
}

}  // namespace kalahari::gui::dialogs
