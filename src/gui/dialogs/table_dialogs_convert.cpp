// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file table_dialogs_convert.cpp
/// @brief The windows of the Table menu that convert: Text to Table... and Table to Text...,
///        with the choice of the separator and the preview of the cells

#include "kalahari/gui/dialogs/table_dialogs.h"

#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/table_editing.h"
#include "kalahari/editor/text_tables.h"
#include "kalahari/gui/dialogs/detail/table_dialogs_internal.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QCheckBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSpinBox>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

namespace kalahari::gui::dialogs {

using table_dialogs::CELL_TEXT_PADDING;
using table_dialogs::radio;

namespace {

/// The preview of the cells: its width and the rows it shows at most
constexpr int PREVIEW_WIDTH = 320;
constexpr int PREVIEW_MAX_ROWS = 4;

/// The preview of the text of Table to Text...: the lines it shows, and the paragraphs it has
constexpr int PREVIEW_LINES = 6;
constexpr qsizetype PREVIEW_PARAGRAPHS = qsizetype{PREVIEW_LINES} * 4;

/// The columns of a table of paragraphs, at first
constexpr int DEFAULT_PARAGRAPH_COLUMNS = 2;

/// A cell's text in one line: its paragraphs joined by spaces
QString oneLine(QString text)
{
    text.replace(QChar(QChar::LineSeparator), QLatin1Char(' '));
    text.replace(QLatin1Char('\t'), QLatin1Char(' '));
    return text;
}

/// The separator of the character most of @p paragraphs have; a tab without one
SeparatorChoice::Kind likeliestKind(const QStringList& paragraphs)
{
    const QChar likeliest = editor::likeliestSeparator(paragraphs);
    if (likeliest == QLatin1Char(';')) {
        return SeparatorChoice::Semicolon;
    }
    if (likeliest == QLatin1Char(',')) {
        return SeparatorChoice::Comma;
    }
    return SeparatorChoice::Tab;
}

/// The rows of the paragraphs, @p columns paragraphs to a row
std::vector<QStringList> rowsOfParagraphs(const QStringList& paragraphs, int columns)
{
    std::vector<QStringList> rows;
    for (qsizetype i = 0; i < paragraphs.size(); i += columns) {
        rows.push_back(paragraphs.mid(i, columns));
    }
    return rows;
}

/// The paragraphs divided into cells at @p separator, a row each; the texts of the cells
/// trimmed, but for cells divided at tabs
std::vector<QStringList> dividedParagraphs(const QStringList& paragraphs, QChar separator)
{
    std::vector<QStringList> rows;
    rows.reserve(static_cast<size_t>(paragraphs.size()));
    for (const QString& paragraph : paragraphs) {
        QStringList texts = editor::cellTexts(paragraph, separator);
        if (separator != QLatin1Char('\t')) {
            for (QString& text : texts) {
                text = text.trimmed();
            }
        }
        rows.push_back(std::move(texts));
    }
    return rows;
}

/// Every row as long as the longest one, up to the columns a table can have
void evenOut(std::vector<QStringList>& rows)
{
    int columns = 1;
    for (const QStringList& texts : rows) {
        columns = std::max(columns, static_cast<int>(texts.size()));
    }
    columns = std::min(columns, editor::MAX_TABLE_SPAN);
    for (QStringList& texts : rows) {
        texts.resize(columns);
    }
}

/// The text of the first cell with @p separator, in one line; nothing when no cell has it
QString cellWith(const std::vector<QStringList>& rows, QChar separator)
{
    for (const QStringList& row : rows) {
        for (const QString& cell : row) {
            if (cell.contains(separator)) {
                return oneLine(cell);
            }
        }
    }
    return {};
}

/// What Table to Text says of the cells separated by @p separator, a character
QString separatorHint(const std::vector<QStringList>& rows, QChar separator)
{
    // A cell with the character: back to a table, it divides otherwise
    if (const QString found = cellWith(rows, separator); !found.isEmpty()) {
        //: Table to Text: %1 is the text of a cell with the separator chosen
        return TableToTextDialog::tr("Note: the character is also in the text of a cell "
                                     "(“%1”), so turning the text back into a table divides it "
                                     "otherwise.")
            .arg(found);
    }
    if (separator == QLatin1Char('\t')) {
        return TableToTextDialog::tr("The arrow in the preview stands for a tab.");
    }
    if (separator == QLatin1Char(';') || separator == QLatin1Char(',')) {
        return TableToTextDialog::tr("A space follows each semicolon and comma.");
    }
    return {};
}

} // namespace

// =============================================================================
// The preview of the cells
// =============================================================================

/// @brief A table with its texts: its first rows, the header row shaded
class CellsPreview : public QWidget {
public:
    explicit CellsPreview(QWidget* parent)
        : QWidget(parent)
    {
        setFixedSize(PREVIEW_WIDTH + 1, (PREVIEW_MAX_ROWS * rowHeight()) + 1);
    }

    void showCells(std::vector<QStringList> rows, bool headerRow)
    {
        m_rows = std::move(rows);
        m_headerRow = headerRow;
        update();
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter painter(this);
        const QPalette& colors = palette();
        const int rowHeight = this->rowHeight();
        const int shown = std::min(static_cast<int>(m_rows.size()), PREVIEW_MAX_ROWS);
        int columns = 1;
        for (const QStringList& row : m_rows) {
            columns = std::max(columns, static_cast<int>(row.size()));
        }
        const int height = shown * rowHeight;
        painter.fillRect(QRect(0, 0, PREVIEW_WIDTH, height), colors.base());
        if (m_headerRow && shown > 0) {
            painter.fillRect(QRect(0, 0, PREVIEW_WIDTH, rowHeight), colors.button());
        }
        const auto edge = [columns](int column) { return column * PREVIEW_WIDTH / columns; };
        painter.setPen(colors.text().color());
        for (int row = 0; row < shown; ++row) {
            const QStringList& texts = m_rows[static_cast<size_t>(row)];
            for (int column = 0; column < static_cast<int>(texts.size()); ++column) {
                const QRect cell(edge(column) + CELL_TEXT_PADDING, row * rowHeight,
                                 edge(column + 1) - edge(column) - (CELL_TEXT_PADDING * 2),
                                 rowHeight);
                if (cell.width() > 0) {
                    painter.drawText(cell, Qt::AlignLeft | Qt::AlignVCenter,
                                     fontMetrics().elidedText(oneLine(texts.at(column)),
                                                              Qt::ElideRight, cell.width()));
                }
            }
        }
        painter.setPen(colors.mid().color());
        for (int row = 0; row <= shown; ++row) {
            painter.drawLine(0, row * rowHeight, PREVIEW_WIDTH, row * rowHeight);
        }
        for (int column = 0; column <= columns && shown > 0; ++column) {
            painter.drawLine(edge(column), 0, edge(column), height);
        }
    }

private:
    [[nodiscard]] int rowHeight() const { return fontMetrics().height() + 4; }

    std::vector<QStringList> m_rows;
    bool m_headerRow = true;
};

// =============================================================================
// The separators
// =============================================================================

SeparatorChoice::SeparatorChoice(const QString& title, const QStringList& labels,
                                 QWidget* parent)
    : QObject(parent)
    , m_group(new QGroupBox(title, parent))
    , m_buttons(new QButtonGroup(this))
{
    // Two columns: tabs and semicolons, commas and paragraphs, and another character
    auto* layout = new QGridLayout(m_group);
    for (int kind = Tab; kind <= Other; ++kind) {
        auto* button = radio(labels.value(kind), m_buttons, kind, m_group);
        if (kind != Other) {
            layout->addWidget(button, kind / 2, kind % 2);
            continue;
        }
        m_other = new QLineEdit(QStringLiteral("|"), m_group);
        m_other->setMaxLength(1);
        m_other->setAccessibleName(labels.value(Other + 1));
        m_other->setFixedWidth((m_other->fontMetrics().averageCharWidth() * 4) +
                               m_other->fontMetrics().height());
        m_other->setEnabled(false);
        auto* row = new QHBoxLayout();
        row->addWidget(button);
        row->addWidget(m_other);
        row->addStretch(1);
        layout->addLayout(row, kind / 2, 0, 1, 2);
    }
    layout->setColumnStretch(2, 1);
    m_buttons->button(Tab)->setChecked(true);
    connect(m_buttons, &QButtonGroup::idToggled, this, [this](int id, bool checked) {
        if (id == Other) {
            m_other->setEnabled(checked);
            if (checked) {
                m_other->setFocus();
                m_other->selectAll();
            }
        }
    });
}

SeparatorChoice::Kind SeparatorChoice::kind() const
{
    return static_cast<Kind>(std::max(0, m_buttons->checkedId()));
}

void SeparatorChoice::setKind(Kind kind)
{
    if (QAbstractButton* button = m_buttons->button(kind)) {
        button->setChecked(true);
    }
}

QChar SeparatorChoice::separator() const
{
    switch (kind()) {
    case Tab:
        return QLatin1Char('\t');
    case Semicolon:
        return QLatin1Char(';');
    case Comma:
        return QLatin1Char(',');
    case Paragraphs:
        return {};
    case Other:
        return m_other->text().isEmpty() ? QChar() : m_other->text().at(0);
    }
    return {};
}

bool SeparatorChoice::isComplete() const
{
    return kind() != Other || !m_other->text().isEmpty();
}

void SeparatorChoice::onChanged(const std::function<void()>& changed)
{
    connect(m_buttons, &QButtonGroup::idToggled, this, [changed](int /*id*/, bool checked) {
        if (checked) {
            changed();
        }
    });
    connect(m_other, &QLineEdit::textChanged, this, [changed]() { changed(); });
}

// =============================================================================
// Text to Table...
// =============================================================================

TextToTableDialog::TextToTableDialog(const QStringList& paragraphs, QWidget* parent)
    : KalahariDialog(parent)
    , m_paragraphs(paragraphs)
    //: Text to Table: divide the text into cells at the tabs, semicolons...
    , m_separator(new SeparatorChoice(tr("Divide the text into cells at"),
                                      {tr("&Tabs"), tr("S&emicolons"), tr("Co&mmas"),
                                       tr("&Paragraphs"), tr("&Other character:"),
                                       tr("Other character")},
                                      this))
    , m_columns(new QSpinBox(this))
    , m_size(new QLabel(this))
    , m_headerRow(new QCheckBox(tr("&Header row"), this))
    , m_preview(new CellsPreview(this))
{
    setHeading(tr("Text to Table"), tr("The selected paragraphs become the rows of a table."));
    setHeadingIcon(QStringLiteral("table.textToTable"));
    setCompactHeading(true);
    setAcceptText(tr("Convert to Table"));
    contentLayout()->addWidget(m_separator->group());

    m_columns->setRange(1, editor::BookEditor::MAX_INSERTED_TABLE_COLUMNS);
    auto* columnsLabel = new QLabel(tr("&Columns"), this);
    columnsLabel->setBuddy(m_columns);
    m_size->setForegroundRole(QPalette::PlaceholderText);
    auto* row = new QHBoxLayout();
    row->addWidget(columnsLabel);
    row->addWidget(m_columns);
    row->addSpacing(fontMetrics().averageCharWidth() * 2);
    row->addWidget(m_size, 1);
    contentLayout()->addLayout(row);

    m_headerRow->setChecked(true);
    contentLayout()->addWidget(m_headerRow);

    auto* caption = new QLabel(tr("Preview"), this);
    caption->setForegroundRole(QPalette::PlaceholderText);
    contentLayout()->addWidget(caption);
    m_preview->setAccessibleName(tr("Preview of the table"));
    contentLayout()->addWidget(m_preview);
    contentLayout()->addStretch(1);

    m_separator->setKind(likeliestKind(paragraphs));
    m_separator->onChanged([this]() {
        if (m_separator->kind() == SeparatorChoice::Paragraphs) {
            m_columns->setValue(DEFAULT_PARAGRAPH_COLUMNS);
        }
        updateTable();
    });
    connect(m_columns, &QSpinBox::valueChanged, this, [this]() {
        if (m_separator->kind() == SeparatorChoice::Paragraphs) {
            updateTable();
        }
    });
    connect(m_headerRow, &QCheckBox::toggled, this, &TextToTableDialog::updateTable);
    updateTable();
}

QChar TextToTableDialog::separator() const
{
    return m_separator->separator();
}

int TextToTableDialog::columns() const
{
    return m_columns->value();
}

bool TextToTableDialog::headerRow() const
{
    return m_headerRow->isChecked();
}

std::vector<QStringList> TextToTableDialog::cells() const
{
    std::vector<QStringList> rows =
        m_separator->kind() == SeparatorChoice::Paragraphs
            ? rowsOfParagraphs(m_paragraphs, std::max(1, m_columns->value()))
            : dividedParagraphs(m_paragraphs, m_separator->separator());
    evenOut(rows);
    return rows;
}

void TextToTableDialog::updateTable()
{
    const bool paragraphs = m_separator->kind() == SeparatorChoice::Paragraphs;
    const std::vector<QStringList> rows = cells();
    const int columns = rows.empty() ? 1 : static_cast<int>(rows.front().size());
    // The columns of the longest row; given only for paragraphs
    if (!paragraphs) {
        const QSignalBlocker blocker(m_columns);
        m_columns->setRange(1, std::max(columns, editor::BookEditor::MAX_INSERTED_TABLE_COLUMNS));
        m_columns->setValue(columns);
    } else {
        m_columns->setRange(1, editor::BookEditor::MAX_INSERTED_TABLE_COLUMNS);
    }
    m_columns->setEnabled(paragraphs);
    const int rowCount = static_cast<int>(rows.size());
    //: Text to Table: the size of the table made, "3 × 5 (columns × rows)"
    m_size->setText(tr("The table: %1 × %2 (columns × rows)").arg(columns).arg(rowCount));
    m_preview->showCells(rows, headerRow());
    m_preview->setAccessibleDescription(m_size->text());
    acceptButton()->setEnabled(m_separator->isComplete() && rowCount > 0);
}

// =============================================================================
// Table to Text...
// =============================================================================

TableToTextDialog::TableToTextDialog(const std::vector<QStringList>& rows, QWidget* parent)
    : KalahariDialog(parent)
    , m_rows(rows)
    //: Table to Text: separate the cells with tabs, semicolons...
    , m_separator(new SeparatorChoice(tr("Separate the cells with"),
                                      {tr("&Tabs"), tr("S&emicolons"), tr("Co&mmas"),
                                       tr("&Paragraphs"), tr("&Other character:"),
                                       tr("Other character")},
                                      this))
    , m_hint(newRemark(this, QString()))
    , m_preview(new QPlainTextEdit(this))
{
    setHeading(tr("Table to Text"), tr("Each row of the table becomes a paragraph."));
    setHeadingIcon(QStringLiteral("table.tableToText"));
    setCompactHeading(true);
    setAcceptText(tr("Convert to Text"));
    contentLayout()->addWidget(m_separator->group());
    contentLayout()->addWidget(m_hint);

    auto* caption = new QLabel(tr("Preview"), this);
    caption->setForegroundRole(QPalette::PlaceholderText);
    contentLayout()->addWidget(caption);
    m_preview->setReadOnly(true);
    m_preview->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_preview->setFocusPolicy(Qt::TabFocus);
    m_preview->setAccessibleName(tr("Preview of the text"));
    m_preview->setFixedHeight((m_preview->fontMetrics().lineSpacing() * PREVIEW_LINES) +
                              (m_preview->frameWidth() * 2) +
                              static_cast<int>(m_preview->document()->documentMargin() * 2));
    contentLayout()->addWidget(m_preview);
    contentLayout()->addStretch(1);

    m_separator->onChanged([this]() { updateText(); });
    updateText();
}

QChar TableToTextDialog::separator() const
{
    return m_separator->separator();
}

QStringList TableToTextDialog::paragraphs() const
{
    QStringList paragraphs;
    const QChar separator = m_separator->separator();
    const bool spaced = separator == QLatin1Char(';') || separator == QLatin1Char(',');
    const QString between = spaced ? QString(separator) + QLatin1Char(' ') : QString(separator);
    for (const QStringList& row : m_rows) {
        if (m_separator->kind() == SeparatorChoice::Paragraphs) {
            for (const QString& cell : row) {
                paragraphs << cell.split(QChar(QChar::LineSeparator));
            }
            continue;
        }
        if (row.isEmpty()) {
            continue;
        }
        QStringList cells;
        for (const QString& cell : row) {
            cells << QString(cell).replace(QChar(QChar::LineSeparator), QLatin1Char(' '));
        }
        paragraphs << cells.join(between);
    }
    return paragraphs;
}

void TableToTextDialog::updateText()
{
    const QStringList paragraphs = this->paragraphs();
    const QChar separator = m_separator->separator();
    QString hint;
    if (m_separator->kind() == SeparatorChoice::Paragraphs) {
        //: Table to Text: %1 is the paragraphs ("12 paragraphs")
        hint = tr("Each cell becomes a paragraph: %1 in all.")
                   .arg(tr("%n paragraphs", nullptr, static_cast<int>(paragraphs.size())));
    } else if (!separator.isNull()) {
        hint = separatorHint(m_rows, separator);
    }
    m_hint->setText(hint);
    m_hint->setVisible(!hint.isEmpty());

    // A tab shown as an arrow; the first rows
    QStringList shown = paragraphs.mid(0, PREVIEW_PARAGRAPHS);
    for (QString& line : shown) {
        line.replace(QLatin1Char('\t'), QStringLiteral("→\t"));
    }
    m_preview->setPlainText(shown.join(QLatin1Char('\n')));
    acceptButton()->setEnabled(m_separator->isComplete());
}

} // namespace kalahari::gui::dialogs
