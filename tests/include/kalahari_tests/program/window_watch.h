// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_watch.h
/// @brief The windows the program shows while a test of the whole program runs: each is
///        looked at once it is laid out, and then closed as the writer closes it

#ifndef KALAHARI_TESTS_PROGRAM_WINDOW_WATCH_H
#define KALAHARI_TESTS_PROGRAM_WINDOW_WATCH_H

#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>

namespace kalahari::test {

/// @brief A window that the program showed, and the way the test came to it
struct ShownWindow {
    /// @brief What became of the window before the test looked at it
    enum class Fate {
        Visited,  ///< The test looked at it, then it was closed
        Closed,   ///< It closed itself before (a window of progress)
        Widget,   ///< It went into another window: it was a window of its own for a moment
                  ///< only, as the program showed it before it put it in its place
    };

    QString className;         ///< The class of the window: "kalahari::gui::dialogs::FontDialog"
    QString title;             ///< Its title as it showed
    QStringList way;           ///< The steps to it: the command, then the buttons of the windows
    Fate fate = Fate::Closed;  ///< What became of it
};

/// @brief The class of @p window as ShownWindow has it
[[nodiscard]] QString classOf(const QWidget& window);

/// @brief The titles of @p shown, one after another, the class of one without a title: for a
///        finding
[[nodiscard]] QString titlesOf(const QList<ShownWindow>& shown);

/// @brief Whether one of @p shown has @p title in its title, in any case of the letters
[[nodiscard]] bool showed(const QList<ShownWindow>& shown, const QString& title);

/// @brief Class @p className without its namespaces ("kalahari::gui::SettingsDialog":
///        "SettingsDialog"), as the sources of the program name it
[[nodiscard]] QString bareName(const char* className);

/// @brief Watches the windows that the program shows while an action of a test runs: each
///        window, also one shown over another, a menu and a window that shows by itself
///        later, is given to the test once it is laid out, and then closed with Cancel (Esc)
///        unless the test closed it
///
/// The windows shown before the first action are not watched (the book window). A window
/// still open when its action ended is closed when nothing else happens any more; one that
/// does not close then is hidden, which ends its loop too.
class WindowWatch final : public QObject {
public:
    /// @brief What the test does with a window before the watch closes it: @p way is the way
    ///        to it. It may run() more actions in the window, which show more windows, and
    ///        answer the window itself (OK).
    using Visitor = std::function<void(QWidget& window, const QStringList& way)>;

    /// @brief Watch the windows, each given to @p visitor
    explicit WindowWatch(Visitor visitor);
    ~WindowWatch() override;
    WindowWatch(const WindowWatch&) = delete;
    WindowWatch& operator=(const WindowWatch&) = delete;
    WindowWatch(WindowWatch&&) = delete;
    WindowWatch& operator=(WindowWatch&&) = delete;

    /// @brief Do @p action, the step @p step of the way to the windows it shows, and give the
    ///        test each window it shows
    /// @return The windows it showed, also over its windows, in the order they showed
    QList<ShownWindow> run(const QString& step, const std::function<void()>& action);

    /// @brief Give the test @p window, which shows already (the window of a book), as the
    ///        step @p step of the way; it stays open
    void look(const QString& step, QWidget& window);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    /// Whether @p widget is a window to watch now
    [[nodiscard]] bool isNewWindow(const QWidget* widget) const;
    /// Give @p window to the test once what its showing set off is done, then close it
    void visitLater(const QPointer<QWidget>& window, int rounds);
    void visit(const QPointer<QWidget>& window);
    /// The windows that show before the first step of the way: not shown by it
    void noteWindowsBefore();
    /// Give @p window to the test, then close it
    void lookAt(QWidget& window);
    /// Give @p window, laid out, to the test, its title the last step of the way
    void showToTest(QWidget& window);
    /// Whether the windows of the actions that run at @p depth of the way and deeper are
    /// all visited and closed
    [[nodiscard]] bool settled(qsizetype depth) const;

    /// A window shown and not closed yet, and the depth of the way of the action that
    /// showed it
    struct Watched {
        QPointer<QWidget> window;
        qsizetype depth = 0;
        qsizetype shown = 0;  ///< In m_shown
    };

    Visitor m_visitor;
    QStringList m_way;                  ///< The steps of the actions that run now
    QList<ShownWindow> m_shown;         ///< Since the first action
    QList<Watched> m_open;              ///< Shown, and not visited and closed yet
    QSet<const QWidget*> m_before;      ///< Shown before the first action
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_WINDOW_WATCH_H
