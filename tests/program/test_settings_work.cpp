// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_settings_work.cpp
/// @brief Every option of the Settings window as the writer sets it: whether the program
///        keeps it, shows it again, shows its effect in the book window, and comes back as
///        it was when the option is set back

#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/findings.h"
#include "kalahari_tests/program/look.h"
#include "kalahari_tests/program/options.h"
#include "kalahari_tests/program/program.h"
#include "kalahari_tests/program/qt_messages.h"
#include "kalahari_tests/program/sealed_system.h"
#include "kalahari_tests/program/settings_window.h"
#include "kalahari_tests/program/window_picture.h"
#include "kalahari_tests/program/window_views.h"
#include "kalahari_tests/program/window_watch.h"

#include <kalahari/core/settings_manager.h>
#include <kalahari/gui/dialogs/color_dialog.h>
#include <kalahari/gui/main_window.h>
#include <kalahari/gui/settings_dialog.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QLatin1StringView>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

using kalahari::test::Finding;
using kalahari::test::Look;
using kalahari::test::Option;
using kalahari::test::SettingsWindow;
using kalahari::test::StoredSettings;
using kalahari::test::WindowPicture;

namespace {

/// The command of the Settings window
constexpr const char* SETTINGS_COMMAND = "window.settings";

/// The elements named of each part of the book window that is not as before
constexpr qsizetype DETAILS = 3;

/// After the name of an option set back
constexpr QLatin1StringView SET_BACK(", set back");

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
        }
    }

    /// Report what the tour found; write what each option did where the environment names a
    /// file (KALAHARI_SETTING_EFFECTS)
    void report() const {
        const QString file = qEnvironmentVariable("KALAHARI_SETTING_EFFECTS");
        if (!file.isEmpty()) {
            QFile list(file);
            REQUIRE(list.open(QIODevice::WriteOnly | QIODevice::Text));
            list.write((m_effects.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
        }
        m_findings.report();
    }

private:
    /// Open the Settings window of the book window, as the writer does, and do @p work in it
    void inSettings(const std::function<void(SettingsWindow&)>& work) {
        m_work = work;
        m_watch.run(QString::fromLatin1(SETTINGS_COMMAND),
                    [this]() { m_book.run(SETTINGS_COMMAND); });
        CHECK(!m_work);
        noteMessages(QStringLiteral("Settings"));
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
        QStringList values;
        for (const Option& option : options) {
            values << option.value();
        }
        kalahari::test::catchUp();
        const WindowPicture start = pictureOf(settings);
        for (const Option& option : options) {
            const QString name = page + QStringLiteral(" > ") + option.name();
            if (!option.settable()) {
                m_effects << QStringList{name, QStringLiteral("(does not work)")}.join(BETWEEN);
                continue;
            }
            for (const QString& value : option.otherValues()) {
                tryValue(settings, name, option, value);
                setBack(settings, name, options, values);
            }
        }
        kalahari::test::catchUp();
        if (const QStringList changes = start.changesIn(pictureOf(settings), DETAILS);
            !changes.isEmpty()) {
            note(QStringLiteral("look not set back"), page, changes.join(QStringLiteral(", ")));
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
                 const std::vector<Option>& options, const QStringList& values) {
        for (std::size_t each = 0; each < options.size(); ++each) {
            const Option& option = options.at(each);
            if (option.settable() && option.value() != values.at(static_cast<qsizetype>(each))) {
                set(option, values.at(static_cast<qsizetype>(each)), name + SET_BACK);
            }
        }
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

    /// Set @p option to @p value as the writer does, at step @p step
    /// @return The titles of the windows in which the program asked about it
    QStringList set(const Option& option, const QString& value, const QString& step) {
        if (option.kind() == Option::Kind::Color) {
            m_color = value;
        }
        QStringList asked;
        for (const kalahari::test::ShownWindow& window :
             m_watch.run(step, [&option, &value]() { option.set(value); })) {
            if (window.className.endsWith(QStringLiteral("MessageDialog"))) {
                asked << window.title;
            } else if (!window.className.endsWith(QStringLiteral("ColorDialog"))) {
                note(QStringLiteral("window"), step, window.className);
            }
        }
        noteMessages(step);
        return asked;
    }

    /// The book window now, the focus in the tree of the pages of @p settings
    WindowPicture pictureOf(SettingsWindow& settings) const {
        settings.focusPages();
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
        return told;
    }

    /// The warnings of Qt since the last note, at step @p step
    void noteMessages(const QString& step) {
        m_findings.add(m_messages.take(step), QStringLiteral("Settings"));
    }

    /// A finding @p check about @p option: @p detail
    void note(const QString& check, const QString& option, const QString& detail) {
        m_findings.add({Finding{.check = check,
                                .window = QStringLiteral("kalahari::gui::SettingsDialog"),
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
    kalahari::test::BookWindow m_book;
    kalahari::test::Findings m_findings;
    kalahari::test::WindowWatch m_watch;
    std::function<void(SettingsWindow&)> m_work;  ///< To do in the Settings window that shows
    QString m_color;   ///< The color to choose in the color window that shows
    std::optional<Tried> m_tried;  ///< The value tried, until it is set back
    QStringList m_effects;  ///< What each value of each option did
};

/// The tour of @p look
void tour(const Look& look) {
    SettingsTour settings(look);
    settings.run();
    settings.report();
}

}  // namespace

TEST_CASE("Every option of the Settings window works: light theme, English",
          "[program][settings]") {
    tour({.theme = "Light", .language = "en"});
}
