// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file font_dialog.h
/// @brief Format > Font...: the font, style, size, colors, effects and letter spacing of the
///        selected text

#ifndef KALAHARI_GUI_DIALOGS_FONT_DIALOG_H
#define KALAHARI_GUI_DIALOGS_FONT_DIALOG_H

#include "kalahari/editor/character_format.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"

#include <QFont>
#include <QFrame>
#include <QList>
#include <QString>

#include <optional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGridLayout;
class QGroupBox;
class QKeyEvent;
class QLineEdit;
class QListWidget;
class QPaintEvent;
class QPushButton;
class QTabWidget;

namespace kalahari::gui {

class ColorMenu;

namespace dialogs {

/// @brief A sample of text in a character format, as the text would show it
class FontPreview : public QFrame {
    Q_OBJECT

public:
    /// @brief A sample of text, in @p parent
    explicit FontPreview(QWidget* parent = nullptr);

    /// @brief Show the sample in a format; a part without a value as the editor has it
    void showFormat(const editor::CharacterFormat& format, const QString& sample);

    /// @brief The text shown
    [[nodiscard]] const QString& sample() const { return m_sample; }

    /// @brief The font the sample is drawn in
    [[nodiscard]] QFont sampleFont() const;

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    editor::CharacterFormat m_format;
    QString m_sample;
};

/// @brief Format > Font... (Ctrl+D): the look of the selected text, the text typed next
///        without a selection; the paragraph style stays as it is
///
/// The tab Font has the font, its style and size, picked from their lists or typed, the
/// color of the letters and of the highlight in the submenus of the Format menu, and the
/// effects; the tab Advanced the letter spacing. A part not the same in all of the
/// selection is empty (a checkbox half checked): it stays as it is unless the writer changes
/// it. Both tabs show a preview.
class FontDialog : public KalahariDialog {
    Q_OBJECT

public:
    /// @brief The window for text with a formatting
    /// @param shown The formatting of the selected text (BookEditor::shownCharacterFormat())
    /// @param sample The text the preview shows (the start of the selection); empty: a
    ///        sentence
    /// @param parent Parent widget
    explicit FontDialog(const editor::CharacterFormat& shown, const QString& sample = QString(),
                        QWidget* parent = nullptr);

    /// @brief The parts the writer changed, for BookEditor::applyCharacterFormat(): the others
    ///        have no value
    [[nodiscard]] editor::CharacterFormat changes() const;

    /// @brief The formatting as the window shows it now
    [[nodiscard]] const editor::CharacterFormat& shownFormat() const { return m_format; }

    /// @brief The sizes offered in the list, in points
    static const QList<qreal>& offeredSizes();

    /// @brief Make it the window of the font of a paragraph style (opened from the window of
    ///        a style): only what a style sets, the font, its style and size and the underline;
    ///        no colors, other effects or tab Advanced
    /// @param styleName The name of the style, for the heading
    void showForStyle(const QString& styleName);

    // The parts of the window (for tests)

    /// @brief The tabs: Font and Advanced
    [[nodiscard]] QTabWidget* tabs() const { return m_tabs; }
    /// @brief The field of the font's family
    [[nodiscard]] QLineEdit* familyField() const { return m_familyField; }
    /// @brief The list of the fonts' families
    [[nodiscard]] QListWidget* familyList() const { return m_familyList; }
    /// @brief The field of the style (Regular, Bold, ...)
    [[nodiscard]] QLineEdit* styleField() const { return m_styleField; }
    /// @brief The list of the family's styles
    [[nodiscard]] QListWidget* styleList() const { return m_styleList; }
    /// @brief The field of the size
    [[nodiscard]] QLineEdit* sizeField() const { return m_sizeField; }
    /// @brief The list of sizes
    [[nodiscard]] QListWidget* sizeList() const { return m_sizeList; }
    /// @brief The button of the font's color
    [[nodiscard]] QPushButton* colorButton() const { return m_colorButton; }
    /// @brief The button of the highlight's color
    [[nodiscard]] QPushButton* highlightButton() const { return m_highlightButton; }
    /// @brief The menu of the font's colors
    [[nodiscard]] ColorMenu* colorMenu() const { return m_colorMenu; }
    /// @brief The menu of the highlight's colors
    [[nodiscard]] ColorMenu* highlightMenu() const { return m_highlightMenu; }
    /// @brief The box of underlining
    [[nodiscard]] QCheckBox* underlineBox() const { return m_underline; }
    /// @brief The box of striking through
    [[nodiscard]] QCheckBox* strikethroughBox() const { return m_strikethrough; }
    /// @brief The box of raising (superscript)
    [[nodiscard]] QCheckBox* superscriptBox() const { return m_superscript; }
    /// @brief The box of lowering (subscript)
    [[nodiscard]] QCheckBox* subscriptBox() const { return m_subscript; }
    /// @brief The box of small capitals
    [[nodiscard]] QCheckBox* smallCapsBox() const { return m_smallCaps; }
    /// @brief The box of all capitals
    [[nodiscard]] QCheckBox* allCapsBox() const { return m_allCaps; }
    /// @brief The list of letter spacings: Normal, Expanded, Condensed
    [[nodiscard]] QComboBox* spacingBox() const { return m_spacingBox; }
    /// @brief The field of how much the letters are expanded or condensed
    [[nodiscard]] QDoubleSpinBox* spacingField() const { return m_spacingField; }
    /// @brief The preview on the tab Font
    [[nodiscard]] FontPreview* preview() const { return m_preview; }
    /// @brief The preview on the tab Advanced
    [[nodiscard]] FontPreview* advancedPreview() const { return m_advancedPreview; }

protected:
    /// @brief Up and Down in the field of a list move in the list
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    /// @brief The styles of the list of styles, in its order
    enum StyleRow { Regular, Italic, Bold, BoldItalic };

    /// @brief Build the tab Font, and the tab Advanced
    QWidget* createFontTab();
    /// @brief A field over its list, in @p column of @p grid, under @p label
    void addFieldWithList(QGridLayout* grid, const QString& label, int column, QLineEdit*& field,
                          QListWidget*& list);
    /// @brief The fonts of the system in their list, the font of the selection chosen
    void fillFamilies();
    /// @brief The font typed: the one of the list with this name, else the name, else the font
    ///        shown at the start
    [[nodiscard]] std::optional<QString> typedFamily(const QString& typed) const;
    /// @brief The styles in their list, the style of the selection chosen
    void fillStyles();
    /// @brief The style in @p row of the list chosen
    void chooseStyle(int row);
    /// @brief The sizes in their list, the size of the selection chosen
    void fillSizes();
    /// @brief The size typed, or the size shown at the start when it is none or out of range
    [[nodiscard]] std::optional<qreal> typedSize(const QString& typed) const;
    /// @brief The colors of the font and of the highlight in the tab of the font
    void addColors(QGridLayout* grid);
    /// @brief The effects and the preview in the tab of the font
    void addEffects(QGridLayout* grid);
    /// @brief The effects change the format; an index takes the other off, as a kind of
    ///        capitals does
    void connectEffects();
    /// @brief @p box checked takes @p other off
    void connectExclusive(QCheckBox* box, QCheckBox* other);
    QWidget* createAdvancedTab();
    /// @brief The box and the field of the letter spacing, with a note
    QGroupBox* createSpacingGroup(QWidget* tab);
    /// @brief The range of the field of the letter spacing, condensed or expanded
    void setSpacingRange(bool condensed);
    /// @brief The kind of letter spacing in row @p index chosen
    void chooseSpacing(int index);
    /// @brief The list of the field @p field; none for another
    [[nodiscard]] QListWidget* listOf(const QObject* field) const;
    /// @brief Up, Down, Page Up and Page Down in a field move in its list
    /// @return The key moved in the list
    bool moveInList(QObject* field, const QKeyEvent& key) const;

    /// @brief A checkbox of an effect: half checked when the selection has it in part
    QCheckBox* createEffect(const QString& text, std::optional<bool> checked);

    /// @brief The writer typed in a field over a list: the first item that starts with the
    ///        text is chosen in the list
    void findInList(QListWidget* list, const QString& text);

    /// @brief The effects changed: the position and the capitals from their checkboxes
    void readEffects();

    /// @brief The letter spacing from its list and field
    void readSpacing();

    /// @brief Show a color on its button: its swatch and name
    void showColor(QPushButton* button, const std::optional<QColor>& color, bool highlight);

    /// @brief Show the format in the previews
    void updatePreviews();

    editor::CharacterFormat m_shown;   ///< As the text has it
    editor::CharacterFormat m_format;  ///< As the window shows it
    QString m_sample;
    bool m_updating = false;
    QTabWidget* m_tabs = nullptr;
    QLineEdit* m_familyField = nullptr;
    QListWidget* m_familyList = nullptr;
    QLineEdit* m_styleField = nullptr;
    QListWidget* m_styleList = nullptr;
    QLineEdit* m_sizeField = nullptr;
    QListWidget* m_sizeList = nullptr;
    QPushButton* m_colorButton = nullptr;
    QPushButton* m_highlightButton = nullptr;
    ColorMenu* m_colorMenu = nullptr;
    ColorMenu* m_highlightMenu = nullptr;
    QCheckBox* m_underline = nullptr;
    QCheckBox* m_strikethrough = nullptr;
    QCheckBox* m_superscript = nullptr;
    QCheckBox* m_subscript = nullptr;
    QCheckBox* m_smallCaps = nullptr;
    QCheckBox* m_allCaps = nullptr;
    QComboBox* m_spacingBox = nullptr;
    QDoubleSpinBox* m_spacingField = nullptr;
    FontPreview* m_preview = nullptr;
    FontPreview* m_advancedPreview = nullptr;
};

} // namespace dialogs
} // namespace kalahari::gui

#endif  // KALAHARI_GUI_DIALOGS_FONT_DIALOG_H
