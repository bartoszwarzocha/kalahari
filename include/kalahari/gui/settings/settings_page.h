// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file settings_page.h
/// @brief Base class of the Settings dialog pages: controls bound to setting keys
///
/// A page binds each control to a setting key. The page then fills the controls from
/// the settings, tells whether anything was changed and writes only the changed
/// values: pages do not copy values by hand. A setting that takes effect only after
/// a restart (settings_schema::requiresRestart) is marked on the page automatically.

#ifndef KALAHARI_GUI_SETTINGS_SETTINGS_PAGE_H
#define KALAHARI_GUI_SETTINGS_SETTINGS_PAGE_H

#include <nlohmann/json.hpp>

#include <QColor>
#include <QString>
#include <QVariant>
#include <QWidget>

#include <deque>
#include <functional>
#include <string>
#include <vector>

class QAbstractButton;
class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLayout;
class QPushButton;
class QShowEvent;
class QToolButton;
class QVBoxLayout;

namespace kalahari {
namespace editor {
enum class TextIssueKind;
}  // namespace editor

namespace gui {

class ColorConfigWidget;

/// @brief One page of the Settings dialog
class SettingsPage : public QWidget {
    Q_OBJECT

public:
    /// @brief Constructor
    /// @param parent Parent widget
    explicit SettingsPage(QWidget* parent = nullptr);

    /// @brief Fill the controls from the current settings
    void load();

    /// @brief Whether any control differs from the value it was filled with
    [[nodiscard]] bool isChanged() const;

    /// @brief Write the changed values
    /// @return Keys of the settings written (session-only options have no key)
    virtual std::vector<std::string> apply();

    /// @brief A changed value that Apply and OK cannot write
    struct Problem {
        QString text;              ///< Why, in a sentence or two
        QWidget* field = nullptr;  ///< The control of the value
    };

    /// @brief Check the changed values before Apply or OK writes them
    ///
    /// For a value that cannot be written the dialog shows the page, puts the focus on the
    /// control of the value, says why and writes nothing.
    /// @return The first changed value that cannot be written; an empty text when all can be
    [[nodiscard]] virtual Problem problem() const;
    /// @brief The muted explanatory texts of the page (addNote())
    [[nodiscard]] const std::vector<QLabel*>& notes() const { return m_notes; }

    /// @brief The button that shows the advanced settings of addAdvancedGroup() (none: the page
    ///        has none)
    [[nodiscard]] QToolButton* advancedSettingsButton() const { return m_advancedToggle; }
    /// @brief The groups the button shows (none: the page has none)
    [[nodiscard]] QWidget* advancedSettings() const { return m_advanced; }

    /// @brief The color of the notes: the theme's muted one, darker or lighter as far as
    ///        the window needs to read it (WCAG AA, as normal text)
    [[nodiscard]] static QColor noteColor();

    /// @brief The color of the notes on another background (a list, a card): darker or
    ///        lighter as far as @p background needs to read it too
    [[nodiscard]] static QColor noteColorOn(const QColor& background);

    /// @brief A check box with this property set to true shows a setting that other pages show
    ///        too: the Settings dialog keeps all of them alike, applied or not (by object name)
    static constexpr const char* SHARED_CHECK_BOX = "sharedCheckBox";

protected:
    /// @brief How one control is bound to a setting
    struct Binding {
        std::function<std::string()> key;                      ///< Setting key (may follow other controls)
        std::function<nlohmann::json()> stored;                ///< Current value of the setting
        std::function<nlohmann::json()> shown;                 ///< Value the control shows
        std::function<void(const nlohmann::json&)> show;       ///< Put a value into the control
        std::function<void(const nlohmann::json&)> store;      ///< Write a changed value
        nlohmann::json loaded;                                 ///< Value shown after filling
    };

    /// @brief Bind a check box, spin box, combo box, font combo box, line edit or color widget
    ///
    /// Combo boxes compare their item data with the stored value. Spin boxes store
    /// shown / scale (e.g. 50 % shown for 0.5 stored with scale 100). A LengthSpinBox
    /// is compared and written in its stored unit, whatever unit it shows.
    /// @param field The control
    /// @param key Setting key
    /// @param scale Spin boxes only: shown value per stored unit
    /// @return The binding, to adjust its functions
    Binding& bind(QWidget* field, const std::string& key, double scale = 1.0);

    /// @brief Bind a value with custom functions (all of key, stored, shown, show, store)
    Binding& bindCustom(Binding binding);

    /// @brief The binding made last (by bind(), addField() or addCheckBox())
    [[nodiscard]] Binding& lastBinding() { return m_bindings.back(); }

    /// @brief Fill one binding again (e.g. its key follows another control)
    static void reload(Binding& binding);

    /// @brief Whether the control of a binding differs from the value it was filled with
    [[nodiscard]] static bool bindingChanged(const Binding& binding);

    /// @brief The page's top-level layout
    [[nodiscard]] QVBoxLayout* pageLayout() const { return m_layout; }

    /// @brief Add a titled group with a form to the page
    QFormLayout* addGroup(const QString& title);

    /// @brief Add a labelled control to a form and bind it
    /// @return The label (to grey it out with the control)
    QLabel* addField(QFormLayout* form, const QString& label, QWidget* field,
                     const std::string& key, double scale = 1.0);

    /// @brief Add a check box spanning the form and bind it
    QCheckBox* addCheckBox(QFormLayout* form, const QString& text, const std::string& key);

    /// @brief Add a muted explanatory text to a layout
    ///
    /// Muted, yet readable: it has at least the contrast of normal text (WCAG AA) with the
    /// window in every theme, also after the theme changes.
    QLabel* addNote(QLayout* layout, const QString& text);

    /// @brief Put @p note (a text, or a row of fields) under check box or radio button
    /// @p button in line with its text
    static void alignWithText(QWidget* note, const QAbstractButton* button);

    /// @brief Add a short muted explanation under the field of the row added last to @p form,
    ///        in line with the field (the label column stays empty)
    QLabel* addFieldNote(QFormLayout* form, const QString& text);

    /// @brief Add a short muted explanation under check box or radio button @p button of
    ///        @p layout, in line with its text
    QLabel* addOptionNote(QLayout* layout, const QAbstractButton* button, const QString& text);

    /// @brief One item of a list of choices (addChoice())
    struct Choice {
        QString text;    ///< In the list
        QVariant value;  ///< The value of the setting (the item data)
        QString note = {};  ///< Under the list while it is the chosen one: what it means (none:
                            ///< no note)
    };

    /// @brief Add a list of choices to a form, with the note of the chosen one under it, in
    ///        line with the list (instead of a column of radio buttons with a note under each)
    ///
    /// The note follows the choice, and is the list's accessible description too.
    /// @param key The setting, bound as bind() binds a combo box (its item data compared with
    ///            the stored value); empty: the page binds the list itself
    /// @return The list (its label: QFormLayout::labelForField())
    QComboBox* addChoice(QFormLayout* form, const QString& label,
                         const std::vector<Choice>& choices, const std::string& key);

    /// @brief Bind a list of choices (addChoice()) to a setting of words, the item data, that
    ///        has no default in settings_schema: @p fallback when the setting is not there; a
    ///        word the list does not have shows as its first item
    void bindChoice(QComboBox* list, const std::string& key, const std::string& fallback);

    /// @brief Add a titled group under the button "Advanced Settings" at the end of the page:
    ///        the settings changed seldom, hidden until the button is pressed (as on the page
    ///        Editor > Grammar)
    ///
    /// The first call adds the button where the page ends then; the groups of the page that
    /// are always shown come before it.
    QFormLayout* addAdvancedGroup(const QString& title);

    /// @brief The layout of the advanced settings, hidden until the button above it is
    ///        pressed, for groups of a layout of their own (as addAdvancedGroup(), which adds
    ///        to it)
    QVBoxLayout* advancedLayout();

    /// @brief Grey out an option the program does not use yet
    static void markNotUsedYet(QWidget* field, QLabel* label = nullptr);

    /// @brief Add an editor color of the theme (the underlines, the annotations), bound to its
    ///        setting
    ///
    /// The color is kept for the theme in use when the page is filled
    /// (ThemeManager::editorColorSetting()); once another theme is in use, the page shows its
    /// colors. A color equal to the theme's own is not kept, so the theme's color applies again.
    /// @param form The form of the group
    /// @param label What the color is for
    /// @param themeKey Name from the theme file's "editor" section
    ColorConfigWidget* addThemeColor(QFormLayout* form, const QString& label,
                                     const std::string& themeKey);

    /// @brief Add the color of a kind of issue: of its underline, which the frames of its cards
    ///        in the Spelling and Grammar panel have too ("Underline"; for the rules of the book
    ///        "Departure from a book rule", in the group of the spelling)
    void addIssueColor(QFormLayout* form, editor::TextIssueKind kind);

    /// @brief Add the check box "Optimize colors in themes": one setting, on every page with the
    ///        theme's editor colors (SHARED_CHECK_BOX)
    QCheckBox* addOptimizeColorsCheckBox(QFormLayout* form);

    /// @brief Add a button that shows the default colors of the colors added since the last
    ///        such button (Apply and OK store them, as any change)
    QPushButton* addRestoreColorsButton(QFormLayout* form);

    /// @brief Run a function after every load() (e.g. to grey out dependent controls)
    ///
    /// Signals like toggled() do not fire when a control already shows the loaded
    /// value, so states that follow a control are synced here as well.
    void whenLoaded(std::function<void()> sync);

    /// @brief Text explaining that an option needs a restart
    [[nodiscard]] static QString restartText();

    /// @brief Recolor the notes for the backgrounds they lie on
    void showEvent(QShowEvent* event) override;

private:
    /// @brief Give the notes the theme's muted color, readable on the window and on what each
    ///        lies on (a group, the page of a tab)
    void updateNoteColors();

    QVBoxLayout* m_layout;
    std::deque<Binding> m_bindings;  ///< A deque keeps references to bindings valid
    std::vector<std::function<void()>> m_afterLoad;
    std::vector<QLabel*> m_notes;    ///< The notes, widgets of the page as long as it lives
    std::vector<std::function<void()>> m_restoreColors;  ///< Show the default of each color
    std::size_t m_restoreButtonColors = 0;  ///< Colors a restore button was added for already
    QToolButton* m_advancedToggle = nullptr;  ///< Shows the advanced settings (addAdvancedGroup())
    QWidget* m_advanced = nullptr;            ///< The groups of the advanced settings
};

} // namespace gui
} // namespace kalahari

#endif  // KALAHARI_GUI_SETTINGS_SETTINGS_PAGE_H
