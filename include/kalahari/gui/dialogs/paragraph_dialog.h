// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file paragraph_dialog.h
/// @brief Format > Paragraph...: the alignment, indents, spacing, line spacing and the breaks
///        of lines and pages of the selected paragraphs

#ifndef KALAHARI_GUI_DIALOGS_PARAGRAPH_DIALOG_H
#define KALAHARI_GUI_DIALOGS_PARAGRAPH_DIALOG_H

#include "kalahari/editor/paragraph_format.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"

#include <QList>
#include <QRectF>
#include <QWidget>

#include <optional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPaintEvent;
class QTabWidget;

namespace kalahari::gui {

class LengthSpinBox;

namespace dialogs {

/// @brief A page in small: a paragraph in a formatting between grey ones before and after it
class ParagraphPreview : public QWidget {
    Q_OBJECT

public:
    /// @brief A page in small, in @p parent
    explicit ParagraphPreview(QWidget* parent = nullptr);

    /// @brief Show a paragraph with a formatting and an alignment
    void showParagraph(const editor::ParagraphFormat& format, Qt::Alignment alignment);

    /// @brief The lines of the paragraph as drawn, in the widget (for tests)
    [[nodiscard]] QList<QRectF> paragraphLines() const;

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    /// @brief The page, without its frame
    [[nodiscard]] QRectF pageRect() const;

    editor::ParagraphFormat m_format;
    Qt::Alignment m_alignment = Qt::AlignLeft;
};

/// @brief Format > Paragraph...: the formatting of the paragraph at the cursor, given to the
///        paragraph or to the selected ones; their style stays as it is
///
/// The tab Indents and Spacing has the alignment, the left and right indents, the first
/// line or hanging indent, the space before and after and the line spacing; the tab Line
/// and Page Breaks the widow and orphan control, keep with next, keep lines together and
/// page break before. Only what the writer changes is given to the paragraphs, so selected
/// paragraphs in other formats keep the rest of theirs. The indents of a list item are those
/// of its level (Bullets and Numbering): their fields are greyed out for one.
class ParagraphDialog : public KalahariDialog {
    Q_OBJECT

public:
    /// @brief The rows of the list of line spacings, in its order
    enum LineSpacingRow {
        Single,      ///< Single
        OneAndHalf,  ///< 1.5 lines
        Double,      ///< Double
        AtLeast,     ///< At least so many points
        Exactly,     ///< Exactly so many points
        Multiple     ///< A multiple of a line
    };

    /// @brief The rows of the list of special indents, in its order
    enum SpecialRow {
        NoSpecial,  ///< No special indent
        FirstLine,  ///< The first line is indented
        Hanging     ///< The lines after the first are indented
    };

    /// @brief The window for a paragraph
    /// @param shown Its formatting (BookEditor::shownParagraphFormat())
    /// @param alignment Its alignment (BookEditor::currentAlignment())
    /// @param listItem Whether it is a list item: the left and special indents are its level's
    /// @param parent Parent widget
    ParagraphDialog(const editor::ParagraphFormat& shown, Qt::Alignment alignment,
                    bool listItem = false, QWidget* parent = nullptr);

    /// @brief The parts the writer changed, for BookEditor::applyParagraphFormat(): the
    ///        others have no value
    [[nodiscard]] editor::ParagraphFormat changes() const;

    /// @brief The alignment, if the writer changed it
    [[nodiscard]] std::optional<Qt::Alignment> alignmentChange() const;

    /// @brief Make it the window of the paragraphs of a paragraph style (opened from the
    ///        window of a style): a style has its line spacing in lines, so At least and
    ///        Exactly cannot be chosen
    /// @param styleName The name of the style, for the heading
    void showForStyle(const QString& styleName);

    /// @brief The formatting as the window shows it now
    [[nodiscard]] editor::ParagraphFormat shownFormat() const;

    /// @brief The alignment as the window shows it now
    [[nodiscard]] Qt::Alignment shownAlignment() const;

    // The parts of the window (for tests)

    /// @brief The tabs: Indents and Spacing, Line and Page Breaks
    [[nodiscard]] QTabWidget* tabs() const { return m_tabs; }
    /// @brief The list of alignments
    [[nodiscard]] QComboBox* alignmentBox() const { return m_alignmentBox; }
    /// @brief The field of the left indent
    [[nodiscard]] LengthSpinBox* leftField() const { return m_left; }
    /// @brief The field of the right indent
    [[nodiscard]] LengthSpinBox* rightField() const { return m_right; }
    /// @brief The list of special indents (SpecialRow)
    [[nodiscard]] QComboBox* specialBox() const { return m_specialBox; }
    /// @brief The field of the special indent
    [[nodiscard]] LengthSpinBox* specialField() const { return m_special; }
    /// @brief The field of the space before the paragraph
    [[nodiscard]] QDoubleSpinBox* beforeField() const { return m_before; }
    /// @brief The field of the space after the paragraph
    [[nodiscard]] QDoubleSpinBox* afterField() const { return m_after; }
    /// @brief The list of line spacings (LineSpacingRow)
    [[nodiscard]] QComboBox* lineSpacingBox() const { return m_lineSpacingBox; }
    /// @brief The field of the line spacing: points or lines, by its row
    [[nodiscard]] QDoubleSpinBox* lineSpacingField() const { return m_lineSpacing; }
    /// @brief The box of widow and orphan control
    [[nodiscard]] QCheckBox* widowControlBox() const { return m_widowControl; }
    /// @brief The box of keeping the paragraph with the next one
    [[nodiscard]] QCheckBox* keepWithNextBox() const { return m_keepWithNext; }
    /// @brief The box of keeping the lines of the paragraph together
    [[nodiscard]] QCheckBox* keepTogetherBox() const { return m_keepTogether; }
    /// @brief The box of a page break before the paragraph
    [[nodiscard]] QCheckBox* pageBreakBeforeBox() const { return m_pageBreakBefore; }
    /// @brief The preview on the tab Indents and Spacing
    [[nodiscard]] ParagraphPreview* preview() const { return m_preview; }
    /// @brief The preview on the tab Line and Page Breaks
    [[nodiscard]] ParagraphPreview* breaksPreview() const { return m_breaksPreview; }

private:
    /// @brief Build the tab Indents and Spacing, and the tab Line and Page Breaks
    QWidget* createIndentsTab();
    QWidget* createBreaksTab();

    /// @brief The field of the line spacing for its row: greyed out for the fixed ones, in
    ///        points or lines
    void showLineSpacingRow(int row, bool keepValue);

    /// @brief The field of the special indent for its row
    void showSpecialRow(int row);

    /// @brief Show the formatting in the previews
    void updatePreviews();

    editor::ParagraphFormat m_shown;
    Qt::Alignment m_alignment;
    bool m_listItem;
    bool m_updating = false;
    QTabWidget* m_tabs = nullptr;
    QComboBox* m_alignmentBox = nullptr;
    LengthSpinBox* m_left = nullptr;
    LengthSpinBox* m_right = nullptr;
    QComboBox* m_specialBox = nullptr;
    LengthSpinBox* m_special = nullptr;
    QDoubleSpinBox* m_before = nullptr;
    QDoubleSpinBox* m_after = nullptr;
    QComboBox* m_lineSpacingBox = nullptr;
    QDoubleSpinBox* m_lineSpacing = nullptr;
    QLabel* m_lineSpacingNote = nullptr;
    QCheckBox* m_widowControl = nullptr;
    QCheckBox* m_keepWithNext = nullptr;
    QCheckBox* m_keepTogether = nullptr;
    QCheckBox* m_pageBreakBefore = nullptr;
    ParagraphPreview* m_preview = nullptr;
    ParagraphPreview* m_breaksPreview = nullptr;
};

} // namespace dialogs
} // namespace kalahari::gui

#endif  // KALAHARI_GUI_DIALOGS_PARAGRAPH_DIALOG_H
