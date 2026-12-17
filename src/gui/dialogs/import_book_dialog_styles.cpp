// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file import_book_dialog_styles.cpp
/// @brief The tabs Styles and Cleanup of ImportBookDialog: how the text of the files is written
/// in the book – the formatting it keeps, the book's style of each style of the files, the
/// paragraphs of plain text and the cleanups

#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_import.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/dialogs/detail/import_book_dialog_internal.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/import_book_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QRadioButton>
#include <QScopedValueRollback>
#include <QTreeWidget>

#include <algorithm>
#include <string>
#include <vector>

namespace kalahari::gui::dialogs {

using import_book::chooseData;
using import_book::DIALOGUE_STYLE;
using import_book::endTab;
using import_book::newLabel;
using import_book::newLine;
using import_book::newTab;

namespace {

/// Rows the list of the styles shows at most (the others scroll in it): the window with the
/// result of the import fits 1366x768 at 150%
constexpr int STYLE_ROWS = 5;

/// The paragraph styles of @p styles as the items of @p box
void addBookStyles(QComboBox* box, const editor::ParagraphStyleSet& styles) {
    for (const editor::ParagraphStyle& style : styles.styles()) {
        box->addItem(style.name.isEmpty() ? style.id : style.name, style.id);
    }
}

/// The style of @p bookStyles the program suggests for @p style of @p files; empty: none
QString suggestedStyle(const std::vector<ImportFile>& files, const ImportFileStyle& style,
                       const editor::ParagraphStyleSet& bookStyles) {
    const auto file = std::ranges::find_if(files, [&style](const ImportFile& each) {
        return each.isRead() && each.document->style(style.key) == style.style;
    });
    return file != files.cend() ? editor::suggestedBookStyle(*file->document, style.key, bookStyles)
                                : QString();
}

}  // namespace

void ImportBookDialog::buildStylesTab() {
    // The styles: the formatting of the file and the book's style of each of its styles
    //: A tab of the window of the import: the styles. In Polish: &Style
    QGridLayout* styles = newTab(m_tabs, tr("&Styles"));
    QWidget* stylesPage = styles->parentWidget();
    m_stylesTab = stylesPage;
    m_fileStyles = new QWidget(stylesPage);
    auto* fileStyles = new QGridLayout(m_fileStyles);
    fileStyles->setContentsMargins(0, 0, 0, 0);
    fileStyles->setColumnStretch(1, 1);
    m_formattingBox = new QComboBox(m_fileStyles);
    //: How much of the formatting of the file the texts keep. In Polish: Całe formatowanie
    m_formattingBox->addItem(tr("All the formatting"),
                             static_cast<int>(editor::ImportFormatting::All));
    //: In Polish: Wyróżnienia i wyrównanie
    m_formattingBox->addItem(tr("Emphasis and alignment"),
                             static_cast<int>(editor::ImportFormatting::Emphasis));
    //: In Polish: Tylko style
    m_formattingBox->addItem(tr("Only the styles"),
                             static_cast<int>(editor::ImportFormatting::StylesOnly));
    m_formattingBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    //: In Polish: &Formatowanie z pliku:
    fileStyles->addWidget(newLine(m_fileStyles, {newLabel(tr("Fo&rmatting of the file:"),
                                                          m_formattingBox, m_fileStyles),
                                                 m_formattingBox}),
                          0, 0, 1, 2);
    m_styleList = new RowList(m_fileStyles);
    m_styleList->setColumnCount(2);
    //: The columns of the list of the styles. In Polish: Styl w pliku
    m_styleList->setHeaderLabels({tr("Style of the file"),
                                  //: In Polish: Styl w książce
                                  tr("Style of the book")});
    m_styleList->setRootIsDecorated(false);
    m_styleList->setSelectionMode(QAbstractItemView::NoSelection);
    m_styleList->setFocusPolicy(Qt::NoFocus);
    m_styleList->header()->setStretchLastSection(true);
    m_styleList->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    //: The name of the list of the styles for screen readers. In Polish: Style pliku
    m_styleList->setAccessibleName(tr("Styles of the file"));
    m_styleList->setRows(STYLE_ROWS);
    fileStyles->addWidget(m_styleList, 1, 0, 1, 2);
    fileStyles->setRowStretch(1, 1);
    styles->addWidget(m_fileStyles, 0, 0, 1, 2);
    m_stylesLayout = styles;
    styles->addWidget(newTextParagraphs(stylesPage), 1, 0, 1, 2);
    //: In Polish: Akapity zaczynające się od pauzy albo półpauzy w stylu Dia&log
    m_dialogueBox = new QCheckBox(tr("Paragraphs that start &with a dash in the style Dialogue"),
                                  stylesPage);
    styles->addWidget(m_dialogueBox, 2, 0, 1, 2);
    endTab(styles);
    stretchStyles();
}

QWidget* ImportBookDialog::newTextParagraphs(QWidget* parent) {
    // Plain text: what makes its paragraphs, and their style
    m_textParagraphs = new QWidget(parent);
    auto* textParagraphs = new QGridLayout(m_textParagraphs);
    textParagraphs->setContentsMargins(0, 0, 0, 0);
    textParagraphs->setColumnStretch(1, 1);
    //: In Polish: Każdy &wiersz to akapit
    m_linesButton = new QRadioButton(tr("Each &line is a paragraph"), m_textParagraphs);
    //: In Polish: Akapity &oddziela pusty wiersz
    m_emptyLineButton = new QRadioButton(tr("An &empty line separates the paragraphs"),
                                         m_textParagraphs);
    auto* paragraphs = new QHBoxLayout();
    paragraphs->setSpacing(fontMetrics().averageCharWidth() * 3);
    paragraphs->addWidget(m_linesButton);
    paragraphs->addWidget(m_emptyLineButton);
    paragraphs->addStretch(1);
    textParagraphs->addLayout(paragraphs, 0, 0, 1, 2);
    m_paragraphsNote = newRemark(m_textParagraphs, QString());
    textParagraphs->addWidget(m_paragraphsNote, 1, 0, 1, 2);
    m_textStyleBox = new QComboBox(m_textParagraphs);
    //: In Polish: St&yl akapitów:
    textParagraphs->addWidget(newLabel(tr("Paragraph st&yle:"), m_textStyleBox, m_textParagraphs),
                              2, 0);
    textParagraphs->addWidget(newLine(m_textParagraphs, {m_textStyleBox}), 2, 1);
    return m_textParagraphs;
}

void ImportBookDialog::stretchStyles() {
    // The list of the styles takes the height of the tab; plain text, without it, has its
    // paragraphs at the top
    const bool list = !m_fileStyles->isHidden();
    m_stylesLayout->setRowStretch(0, list ? 1 : 0);
    m_stylesLayout->setRowStretch(m_stylesLayout->rowCount() - 1, list ? 0 : 1);
}

void ImportBookDialog::buildCleanupTab() {
    // The cleanups of the text
    //: A tab of the window of the import: the cleanups of the text. In Polish: Por&ządki
    QGridLayout* cleanup = newTab(m_tabs, tr("&Cleanup"));
    QWidget* cleanupPage = cleanup->parentWidget();
    m_cleanupTab = cleanupPage;
    //: In Polish: Cudzysłowy, apostrofy, półpauzy i wielokropki jak w &autokorekcie
    m_typographyBox = new QCheckBox(
        tr("Quotation marks, apostrophes, dashes and ellipses as in &auto-correct"), cleanupPage);
    cleanup->addWidget(
        withRemark(m_typographyBox,
                   newRemark(cleanupPage,
                             //: Under the typography. In Polish: Według języka
                             //: książki i rodzaju pauzy dialogowej z Ustawień ›
                             //: Edytor › Autokorekta.
                             tr("By the language of the book and the dialogue dash of Settings › "
                                "Editor › Auto-correct."))),
        0, 0, 1, 2);
    //: In Polish: Podwójne spacje jako &jedna
    m_doubleSpacesBox = new QCheckBox(tr("Double spaces as &one"), cleanupPage);
    cleanup->addWidget(m_doubleSpacesBox, 1, 0, 1, 2);
    //: In Polish: Bez spacji i tabulatorów na początku a&kapitu
    m_leadingSpacesBox = new QCheckBox(tr("No spaces and tabs at the s&tart of a paragraph"),
                                       cleanupPage);
    cleanup->addWidget(
        withRemark(m_leadingSpacesBox,
                   newRemark(cleanupPage,
                             //: Under the spaces at the start. In Polish: Wcięcie
                             //: pierwszego wiersza daje styl akapitu.
                             tr("The style of the paragraph gives the indent of its first line."))),
        2, 0, 1, 2);
    //: In Polish: Akapity „* * *”, „***”, „#”, „⁂” i „❦” jako podział sce&ny
    m_sceneMarkersBox = new QCheckBox(
        tr("Paragraphs \"* * *\", \"***\", \"#\", \"⁂\" and \"❦\" as scene brea&ks"), cleanupPage);
    cleanup->addWidget(m_sceneMarkersBox, 3, 0, 1, 2);
    m_emptyBox = new QComboBox(cleanupPage);
    //: What the empty paragraphs become. In Polish: usuń
    m_emptyBox->addItem(tr("remove"), static_cast<int>(editor::EmptyParagraphs::Remove));
    //: In Polish: zostaw
    m_emptyBox->addItem(tr("keep"), static_cast<int>(editor::EmptyParagraphs::Keep));
    //: In Polish: jako podział sceny
    m_emptyBox->addItem(tr("as a scene break"),
                        static_cast<int>(editor::EmptyParagraphs::SceneBreak));
    m_emptyBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    //: In Polish: P&uste akapity:
    addRow(cleanup, tr("E&mpty paragraphs:"), newLine(cleanupPage, {m_emptyBox}))
        ->setBuddy(m_emptyBox);
    cleanup->addWidget(
        newRemark(cleanupPage,
                  //: Under the cleanups. In Polish: Porządki nie zmieniają akapitów
                  //: w stylu Kod, tak jak autokorekta.
                  tr("The cleanups do not change the paragraphs in the style Code, as "
                     "auto-correct does not.")),
        cleanup->rowCount(), 0, 1, 2);
    endTab(cleanup);
}

void ImportBookDialog::connectStyleFields() {
    connect(m_linesButton, &QRadioButton::toggled, this, [this](bool on) {
        if (on) {
            readAgain();
        }
    });
    connect(m_emptyLineButton, &QRadioButton::toggled, this, [this](bool on) {
        if (on) {
            readAgain();
        }
    });
    for (QCheckBox* box : {m_dialogueBox, m_typographyBox, m_doubleSpacesBox, m_leadingSpacesBox,
                           m_sceneMarkersBox}) {
        connect(box, &QCheckBox::toggled, this, &ImportBookDialog::dropFailure);
    }
    for (QComboBox* box : {m_formattingBox, m_emptyBox, m_textStyleBox}) {
        connect(box, &QComboBox::currentIndexChanged, this, &ImportBookDialog::dropFailure);
    }
}

void ImportBookDialog::showStylesFormat(ImportFormat now) {
    const bool plugin = now == ImportFormat::Plugin;
    const bool text = now == ImportFormat::PlainText;
    m_tabs->setTabVisible(m_tabs->indexOf(m_stylesTab), !plugin);
    m_tabs->setTabVisible(m_tabs->indexOf(m_cleanupTab), !plugin);
    m_fileStyles->setVisible(!text);
    m_formattingBox->parentWidget()->setVisible(now == ImportFormat::Docx ||
                                                now == ImportFormat::Scrivener);
    m_textParagraphs->setVisible(text);
    stretchStyles();
}

void ImportBookDialog::showParagraphsFound(const ImportFile& first) {
    // The paragraphs of plain text: as the file looks, until the writer chooses
    QFile source(first.path);
    if (!source.open(QIODevice::ReadOnly)) {
        return;
    }
    const bool byEmptyLines =
        editor::paragraphsByEmptyLines(editor::decodeText(source.readAll(), first.encoding));
    m_paragraphsNote->setText(
        byEmptyLines
            //: Under the paragraphs of plain text. In Polish: Wykryto: puste wiersze
            //: oddzielają akapity, więc wiersze jednego akapitu się łączą.
            ? tr("Found: empty lines separate the paragraphs, so the lines of a paragraph "
                 "are joined.")
            //: Under the paragraphs of plain text. In Polish: Wykryto: nie ma pustych
            //: wierszy między akapitami, więc każdy wiersz to akapit. Drugi wariant łączy
            //: wiersze złamane w pliku ręcznie.
            : tr("Found: no empty lines between the paragraphs, so each line is a "
                 "paragraph. The "
                 "other choice joins the lines broken by hand in the file."));
}

void ImportBookDialog::showStyles() {
    const QScopedValueRollback<bool> filling(m_filling, true);
    // The choices the writer made stay for the styles of the same names
    QHash<QString, QString> chosen;
    for (auto it = m_styleChoices.cbegin(); it != m_styleChoices.cend(); ++it) {
        chosen.insert(it.key(), it.value()->currentData().toString());
    }
    m_styleList->clear();
    m_styleChoices.clear();
    for (const ImportFileStyle& style : importFileStyles(m_files)) {
        auto* item = new QTreeWidgetItem(m_styleList);
        //: A style of the file in the list of the styles; %1: its name, %2: its paragraphs. In
        //: Polish: %1 (%2)
        item->setText(0, tr("%1 (%2)").arg(style.name).arg(style.paragraphs));
        auto* box = new QComboBox(m_styleList);
        //: The name of the choice of the book's style for screen readers; %1: the file's style.
        //: In Polish: Styl w książce dla „%1”
        box->setAccessibleName(tr("Style of the book for \"%1\"").arg(style.name));
        addBookStyles(box, m_styles);
        box->insertSeparator(box->count());
        //: A choice of the list of the styles: a new style of the book; %1: the style of the file.
        //: In Polish: Nowy styl książki „%1”
        box->addItem(tr("New book style \"%1\"").arg(style.name),
                     QLatin1String(NEW_STYLE_PREFIX) + style.name);
        const QString suggested = suggestedStyle(m_files, style, m_styles);
        const QString wanted = chosen.value(style.name, suggested);
        chooseData(box, box->findData(wanted) >= 0 ? wanted : suggested);
        connect(box, &QComboBox::currentIndexChanged, this, &ImportBookDialog::dropFailure);
        m_styleList->setItemWidget(item, 1, box);
        m_styleChoices.insert(style.name, box);
    }
    m_styleList->resizeColumnToContents(0);

    // Plain text: its paragraphs in one style
    const QString textStyle = m_textStyleBox->count() > 0
                                  ? m_textStyleBox->currentData().toString()
                                  : QString::fromStdString(
                                        core::SettingsManager::getInstance().get<std::string>(
                                            "import.text.style"));
    m_textStyleBox->clear();
    addBookStyles(m_textStyleBox, m_styles);
    chooseData(m_textStyleBox, m_styles.contains(textStyle) ? textStyle : QStringLiteral("normal"));
    m_dialogueBox->setVisible(m_styles.contains(QLatin1String(DIALOGUE_STYLE)));
}

QTreeWidget* ImportBookDialog::styleList() const {
    return m_styleList;
}

QComboBox* ImportBookDialog::styleChoice(const QString& name) const {
    return m_styleChoices.value(name, nullptr);
}

}  // namespace kalahari::gui::dialogs
