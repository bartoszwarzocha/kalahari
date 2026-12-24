// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_settings_work.cpp
/// @brief Every option of the Settings window as the writer sets it: whether the program
///        keeps it, shows it again, shows its effect in the book window, and comes back as
///        it was when the option is set back

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/findings.h"
#include "kalahari_tests/program/look.h"
#include "kalahari_tests/program/options.h"
#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/program/program.h"
#include "kalahari_tests/program/qt_messages.h"
#include "kalahari_tests/program/sealed_system.h"
#include "kalahari_tests/program/settings_window.h"
#include "kalahari_tests/program/window_picture.h"
#include "kalahari_tests/program/window_views.h"
#include "kalahari_tests/program/window_watch.h"

#include <kalahari/editor/book_editor.h>
#include <kalahari/gui/dialogs/color_dialog.h>
#include <kalahari/gui/main_window.h>
#include <kalahari/gui/settings_dialog.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QLatin1StringView>
#include <QMap>
#include <QScrollBar>
#include <QSet>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using kalahari::test::BookWindow;
using kalahari::test::Finding;
using kalahari::test::Look;
using kalahari::test::Option;
using kalahari::test::SettingsWindow;
using kalahari::test::StoredSettings;
using kalahari::test::WindowPicture;

namespace {

/// The command of the Settings window
constexpr const char* SETTINGS_COMMAND = "window.settings";

/// The class of the Settings window, as the watch names it
constexpr QLatin1StringView SETTINGS_WINDOW("kalahari::gui::SettingsDialog");

/// The end of the class of a window in which the program asks a question
constexpr QLatin1StringView MESSAGE_WINDOW("MessageDialog");

/// The setting of the language of the program: when the Settings window applied it, the
/// program asks whether to restart once the window closes (settings_coordinator.cpp:141)
constexpr QLatin1StringView LANGUAGE_SETTING("ui.language");

/// The recent colors: the colors the writer chose last, which every color menu offers
/// (ColorDialog::addRecentColor(), color_dialog.cpp:60)
constexpr const char* RECENT_COLORS = "ui.recentColors";

/// The elements named of each part of the book window that is not as before
constexpr qsizetype DETAILS = 3;

/// After the name of an option set back
constexpr QLatin1StringView SET_BACK(", set back");

/// After the name of a page whose options are all set to another value
constexpr QLatin1StringView ALL_SET(", all set");

/// The value of an option that is not there
constexpr QLatin1StringView NOT_THERE("(not there)");

/// Between the columns of a line of the effects of the options
constexpr QLatin1StringView BETWEEN(" | ");

/// The keys of @p keys that are not under a key of @p under (a key is under itself and its
/// parents: "editor.colors" is under "editor")
QStringList notUnder(const QStringList& keys, const QStringList& under) {
    QStringList outside;
    for (const QString& key : keys) {
        const bool inside = std::ranges::any_of(under, [&key](const QString& each) {
            return key == each || key.startsWith(each + QLatin1Char('.')) ||
                   each.startsWith(key + QLatin1Char('.'));
        });
        if (!inside) {
            outside << key;
        }
    }
    return outside;
}

/// Option @p option of page @p page, by its name on the page (Option::name())
QString nameOf(const QString& page, const QString& option) {
    return page + QStringLiteral(" > ") + option;
}

/// The value each option shows, by its name (Option::name())
using Values = QMap<QString, QString>;

/// The value each of @p options shows
Values valuesOf(const std::vector<Option>& options) {
    Values values;
    for (const Option& option : options) {
        values.insert(option.name(), option.value());
    }
    return values;
}

/// The value each of @p options that the writer can set shows
Values settableValuesOf(const std::vector<Option>& options) {
    Values values;
    for (const Option& option : options) {
        if (option.settable()) {
            values.insert(option.name(), option.value());
        }
    }
    return values;
}

/// The first other value of each of @p options that the writer can set
Values otherValuesOf(const std::vector<Option>& options) {
    Values values;
    for (const Option& option : options) {
        const QStringList others = option.otherValues();
        if (option.settable() && !others.isEmpty()) {
            values.insert(option.name(), others.constFirst());
        }
    }
    return values;
}

/// A tour of the options of the Settings window in a look of the program: each value of
/// each option set, applied and set back, in the Settings window of a book window
class SettingsTour {
public:
    explicit SettingsTour(const Look& look)
        : m_look(look),
          m_findings(QStringLiteral("settings"), look.name()),
          m_watch([this](QWidget& window, const QStringList& way) { visit(window, way); }) {}

    /// Try each option of each page
    void run() {
        // The window and the book, as the writer makes a book and opens it
        noteMessages(QStringLiteral("a new book in a book window"));
        QStringList pages;
        inSettings([&pages](SettingsWindow& settings) { pages = settings.pages(); });
        for (const QString& page : pages) {
            INFO("The page " << page.toStdString());
            inSettings([this, &page](SettingsWindow& settings) { tryPage(settings, page); });
            tryAllSet(page);
        }
    }


    /// Report what the tour found; write what each option did where the environment names a
    /// file (KALAHARI_SETTING_EFFECTS)
    void report() {
        const QString file = qEnvironmentVariable("KALAHARI_SETTING_EFFECTS");
        if (!file.isEmpty()) {
            QFile list(file);
            REQUIRE(list.open(QIODevice::WriteOnly | QIODevice::Text));
            list.write((m_effects.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
        }
        m_findings.add(m_started.untranslatedTexts(), QString());
        m_findings.report();
    }

private:
    /// Open the Settings window of the book window of the tour, as the writer does, and do
    /// @p work in it
    void inSettings(const std::function<void(SettingsWindow&)>& work) {
        inSettings(m_book, work);
    }

    /// Open the Settings window of book window @p book, as the writer does, and do @p work in it
    void inSettings(const BookWindow& book, const std::function<void(SettingsWindow&)>& work) {
        m_work = work;
        m_languageApplied = false;
        const QList<kalahari::test::ShownWindow> shown = m_watch.run(
            QString::fromLatin1(SETTINGS_COMMAND), [&book]() { book.run(SETTINGS_COMMAND); });
        CHECK(!m_work);
        noteClosing(shown);
        noteMessages(QStringLiteral("Settings"));
    }

    /// The windows the program showed as the Settings window closed, of the windows of its
    /// command @p shown (those of its options show further on their way): the question
    /// whether to restart the program when the language was applied, and nothing else
    void noteClosing(const QList<kalahari::test::ShownWindow>& shown) {
        const QString closing = QStringLiteral("closing the Settings window");
        bool asked = false;
        for (const kalahari::test::ShownWindow& window : shown) {
            if (window.way.size() > 1 || window.className == SETTINGS_WINDOW) {
                continue;
            }
            if (m_languageApplied && !asked && window.className.endsWith(MESSAGE_WINDOW)) {
                asked = true;
            } else {
                note(QStringLiteral("window"), closing, window.className);
            }
        }
        if (m_languageApplied && !asked) {
            note(QStringLiteral("no question whether to restart"), closing,
                 QString(LANGUAGE_SETTING));
        }
    }

    /// The work in the Settings window, the answer to the color window, or nothing: the watch
    /// closes another window, which an option opened
    void visit(QWidget& window, const QStringList& /*way*/) {
        if (auto* settings = qobject_cast<kalahari::gui::SettingsDialog*>(&window);
            settings != nullptr && m_work) {
            SettingsWindow shown(*settings);
            std::exchange(m_work, {})(shown);
        } else if (qobject_cast<kalahari::gui::dialogs::ColorDialog*>(&window) != nullptr &&
                   !m_color.isEmpty()) {
            Option::answerColorWindow(window, std::exchange(m_color, {}));
        }
    }

    /// Each value of each option of page @p page; then the book window looks as before
    void tryPage(SettingsWindow& settings, const QString& page) {
        settings.showPage(page);
        const std::vector<Option> options = Option::in(settings.page());
        const Values values = valuesOf(options);
        kalahari::test::catchUp();
        const WindowPicture start = pictureOf(settings);
        tryEach(settings, page, options, values);
        kalahari::test::catchUp();
        noteChanges(QStringLiteral("look not set back"), page,
                    start.changesIn(pictureOf(settings), DETAILS));
    }

    /// Each value of each of @p options of page @p page, each set back to @p values after
    /// it; the recent colors then are as before: the colors chosen for the options went into
    /// them, as the colors the writer chose, and the look of the book window compares the
    /// options alone
    void tryEach(SettingsWindow& settings, const QString& page,
                 const std::vector<Option>& options, const Values& values) {
        const kalahari::test::KeptSetting<std::vector<std::string>> recentColors(RECENT_COLORS);
        for (const Option& option : options) {
            const QString name = nameOf(page, option.name());
            if (!option.settable()) {
                m_effects << QStringList{name, QStringLiteral("(does not work)")}.join(BETWEEN);
                continue;
            }
            for (const QString& value : option.otherValues()) {
                tryValue(settings, name, option, value);
                setBack(settings, name, options, values);
            }
        }
    }

    /// Option @p option, named @p name, set to @p value and applied
    void tryValue(SettingsWindow& settings, const QString& name, const Option& option,
                  const QString& value) {
        INFO("The option " << name.toStdString() << " set to " << value.toStdString());
        const QString was = option.value();
        QStringList row{name, value};
        // The program may ask before it takes the value: the tests answer Cancel, and the
        // option keeps its value
        if (const QStringList asked = set(option, value, name); !asked.isEmpty()) {
            if (option.value() != was) {
                note(QStringLiteral("set when cancelled"), name, asked.join(QStringLiteral(", ")));
            }
            m_effects << (row << QStringLiteral("(asks: %1)").arg(asked.join(QStringLiteral(", "))))
                             .join(BETWEEN);
            return;
        }
        if (option.value() != value) {
            note(QStringLiteral("not set"), name, QStringLiteral("shows ") + option.value());
            m_effects << (row << QStringLiteral("(not set)")).join(BETWEEN);
            return;
        }
        if (!settings.changed()) {
            m_effects << (row << QStringLiteral("(no change to apply)")).join(BETWEEN);
            return;
        }
        // What Apply changes at once; a panel that refreshes a moment later is in the look
        // after the page (tryPage())
        const WindowPicture before = pictureOf(settings);
        const StoredSettings stored = StoredSettings::inProgram();
        const QStringList told = apply(settings, name);
        const QStringList written = checkWritten(name, stored, told);
        const QStringList parts = before.partsChangedIn(pictureOf(settings));
        m_effects << (row << written.join(QStringLiteral(", ")) << parts.join(QStringLiteral(", ")))
                         .join(BETWEEN);
        m_tried = {.stored = stored, .written = written};
        if (!written.isEmpty()) {
            m_writing.insert(name);
        }
    }

    /// The settings that Apply of option @p name wrote since @p before, against those it told
    /// the windows of, @p told, and those in the file of the settings
    /// @return The keys of the settings written
    QStringList checkWritten(const QString& name, const StoredSettings& before,
                             const QStringList& told) {
        const StoredSettings file = StoredSettings::inFile();
        const StoredSettings program = StoredSettings::inProgram();
        const QStringList written = before.changedIn(program);
        if (written.isEmpty()) {
            note(QStringLiteral("writes nothing"), name, QString());
        }
        if (const QStringList untold = notUnder(written, told); !untold.isEmpty()) {
            note(QStringLiteral("written, not told"), name, untold.join(QStringLiteral(", ")));
        }
        if (const QStringList unwritten = notUnder(told, written); !unwritten.isEmpty()) {
            note(QStringLiteral("told, not written"), name, unwritten.join(QStringLiteral(", ")));
        }
        if (const QStringList unsaved = file.changedIn(program); !unsaved.isEmpty()) {
            note(QStringLiteral("not in the file"), name, unsaved.join(QStringLiteral(", ")));
        }
        return written;
    }

    /// The options of a page set back to @p values, and applied, after the value of option
    /// @p name tried: the settings it wrote as they were before it. A setting without a value
    /// before (a color of a theme, which the theme gives) keeps the value set back.
    void setBack(SettingsWindow& settings, const QString& name,
                 const std::vector<Option>& options, const Values& values) {
        setTo(options, values, name + SET_BACK);
        const std::optional<Tried> tried = std::exchange(m_tried, std::nullopt);
        if (!settings.changed() || !tried) {
            return;
        }
        apply(settings, name + SET_BACK);
        const StoredSettings now = StoredSettings::inProgram();
        QStringList kept;
        for (const QString& key : tried->written) {
            if (tried->stored.has(key) && tried->stored.valueOf(key) != now.valueOf(key)) {
                kept << QStringLiteral("%1: %2 > %3")
                            .arg(key, tried->stored.valueOf(key), now.valueOf(key));
            }
        }
        if (!kept.isEmpty()) {
            note(QStringLiteral("not set back"), name, kept.join(QStringLiteral(", ")));
        }
    }

    /// The options of page @p page each set to another value and applied in a book window
    /// opened for them: it looks as a book window opened after the change. The settings written
    /// and read again, as when the program closes and starts again: the Settings window opened
    /// again shows each value set. Then each is set back.
    void tryAllSet(const QString& page) {
        const BookWindow open;
        Values was;
        Values set;
        bool applied = false;
        inSettings(open, [this, &page, &was, &set, &applied](SettingsWindow& settings) {
            settings.showPage(page);
            const std::vector<Option> options = Option::in(settings.page());
            was = valuesOf(options);
            applied = setTo(settings, options, otherValuesOf(options), page + ALL_SET);
            set = settableValuesOf(options);
        });
        if (!applied) {
            return;
        }
        checkAsNew(open, page + ALL_SET);
        StoredSettings::readAgain();
        inSettings(open, [this, &page, &was, &set](SettingsWindow& settings) {
            settings.showPage(page);
            const std::vector<Option> options = Option::in(settings.page());
            noteNotKept(page, set, settableValuesOf(options));
            setTo(settings, options, was, page + SET_BACK);
        });
    }

    /// Book window @p open, which was open at step @p step, against a book window opened after
    /// it: each looks as when the writer brings it to the front, both open (each shows the
    /// books opened last, the book of the other among them), the text at the same zoom and
    /// at the same place (the zoom of a text changes only when the writer asks,
    /// editor_panel.cpp:325, and the place of the text only as the writer moves in it)
    void checkAsNew(const BookWindow& open, const QString& step) {
        const BookWindow opened;
        opened.text().setZoomFactor(open.text().zoomFactor());
        kalahari::test::catchUp();
        scrollAs(opened.text(), open.text());
        // The menus of both as the writer opens them, the open window in front: the list of
        // the windows of the program in each marks the same one
        kalahari::test::bringToFront(open.window());
        kalahari::test::openMenusOf(open.window());
        kalahari::test::openMenusOf(opened.window());
        const WindowPicture changed = inFront(open);
        noteChanges(QStringLiteral("not as in a new window"), step,
                    inFront(opened).changesIn(changed, DETAILS));
    }

    /// Text @p text scrolled as text @p model: each scroll bar of the one as that of the
    /// other
    static void scrollAs(const QWidget& text, const QWidget& model) {
        const auto bars = [](const QWidget& widget) {
            return widget.findChildren<QScrollBar*>(QString(), Qt::FindDirectChildrenOnly);
        };
        for (QScrollBar* bar : bars(text)) {
            for (const QScrollBar* modelBar : bars(model)) {
                if (modelBar->orientation() == bar->orientation()) {
                    bar->setValue(modelBar->value());
                }
            }
        }
        kalahari::test::catchUp();
    }

    /// A finding @p check at step @p step for each part of the book window in @p changes
    /// (WindowPicture::changesIn())
    void noteChanges(const QString& check, const QString& step,
                     const QMap<QString, QStringList>& changes) {
        for (auto part = changes.cbegin(); part != changes.cend(); ++part) {
            note(check, step + QStringLiteral(" > ") + part.key(),
                 part->join(QStringLiteral(", ")));
        }
    }

    /// The picture of book window @p book in front, as the writer sees it after a moment, the
    /// keys in none of its elements: the cursor of a text blinks
    static WindowPicture inFront(const BookWindow& book) {
        kalahari::test::bringToFront(book.window());
        if (QWidget* keys = book.window().focusWidget()) {
            keys->clearFocus();
        }
        kalahari::test::catchUp();
        return WindowPicture(book.window());
    }

    /// The options of page @p page that write settings and that do not show, @p shown, the
    /// value they were @p set to
    void noteNotKept(const QString& page, const Values& set, const Values& shown) {
        for (auto each = set.cbegin(); each != set.cend(); ++each) {
            const QString name = nameOf(page, each.key());
            const QString value =
                shown.contains(each.key()) ? shown.value(each.key()) : QString(NOT_THERE);
            if (m_writing.contains(name) && value != each.value()) {
                note(QStringLiteral("not kept"), name,
                     QStringLiteral("shows %1, set to %2").arg(value, each.value()));
            }
        }
    }

    /// Set each of @p options that the writer can set to its value in @p values, at step
    /// @p step, and apply what changed
    /// @return Whether the window had changes to apply
    bool setTo(SettingsWindow& settings, const std::vector<Option>& options,
               const Values& values, const QString& step) {
        setTo(options, values, step);
        if (!settings.changed()) {
            return false;
        }
        apply(settings, step);
        return true;
    }

    /// Set each of @p options that the writer can set to its value in @p values, where it
    /// shows another, at step @p step
    void setTo(const std::vector<Option>& options, const Values& values, const QString& step) {
        for (const Option& option : options) {
            const auto value = values.constFind(option.name());
            if (value != values.cend() && option.settable() && option.value() != *value) {
                set(option, *value, step);
            }
        }
    }

    /// Set @p option to @p value as the writer does, at step @p step
    /// @return The titles of the windows in which the program asked about it
    QStringList set(const Option& option, const QString& value, const QString& step) {
        if (option.kind() == Option::Kind::Color) {
            m_color = value;
        }
        QStringList asked;
        for (const kalahari::test::ShownWindow& window :
             m_watch.run(step, [&option, &value]() { option.set(value); })) {
            if (window.className.endsWith(MESSAGE_WINDOW)) {
                asked << window.title;
            } else if (!window.className.endsWith(QStringLiteral("ColorDialog"))) {
                note(QStringLiteral("window"), step, window.className);
            }
        }
        noteMessages(step);
        return asked;
    }

    /// The book window now, its menus as the writer opens them, the focus in the tree of the
    /// pages of @p settings
    WindowPicture pictureOf(SettingsWindow& settings) const {
        settings.focusPages();
        kalahari::test::openMenusOf(m_book.window());
        return WindowPicture(m_book.window());
    }

    /// Press Apply in @p settings, after option @p name set
    /// @return The keys of the settings the window told the program it wrote
    QStringList apply(SettingsWindow& settings, const QString& name) {
        QStringList told;
        for (const kalahari::test::ShownWindow& window :
             m_watch.run(QStringLiteral("Apply"), [&told, &settings]() {
                 told = settings.apply();
             })) {
            note(QStringLiteral("window"), name, window.className);
        }
        noteMessages(name);
        m_languageApplied = m_languageApplied || told.contains(LANGUAGE_SETTING);
        return told;
    }

    /// The warnings of Qt since the last note, at step @p step
    void noteMessages(const QString& step) {
        m_findings.add(m_messages.take(step), QStringLiteral("Settings"));
    }

    /// A finding @p check about @p option: @p detail
    void note(const QString& check, const QString& option, const QString& detail) {
        m_findings.add({Finding{.check = check,
                                .window = QString(SETTINGS_WINDOW),
                                .element = option,
                                .detail = detail}},
                       QStringLiteral("Settings"));
    }

    /// The settings before the value tried, and those it wrote
    struct Tried {
        StoredSettings stored;
        QStringList written;
    };

    Look m_look;
    kalahari::test::Program m_program;
    kalahari::test::StartedLook m_started{m_look};
    kalahari::test::SealedSystem m_system;
    kalahari::test::QtMessages m_messages;
    BookWindow m_book;
    kalahari::test::Findings m_findings;
    kalahari::test::WindowWatch m_watch;
    std::function<void(SettingsWindow&)> m_work;  ///< To do in the Settings window that shows
    QString m_color;   ///< The color to choose in the color window that shows
    std::optional<Tried> m_tried;  ///< The value tried, until it is set back
    QStringList m_effects;  ///< What each value of each option did
    QSet<QString> m_writing;  ///< The options that wrote settings, each by its name on its page
    bool m_languageApplied = false;  ///< The Settings window that shows applied the language
};

/// The tour of @p look, in a process of its own
void tour(const Look& look) {
    if (kalahari::test::ranInOwnProcess()) {
        return;
    }
    SettingsTour settings(look);
    settings.run();
    settings.report();
}

}  // namespace


TEST_CASE("Every option of the Settings window works: light theme, English",
          "[program][settings]") {
    tour({.theme = "Light", .language = "en"});
}
