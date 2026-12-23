// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file find_replace_bar.cpp
/// @brief Inline find/replace bar widget implementation (OpenSpec #00044 Task 9.6)

#include "kalahari/editor/find_replace_bar.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/logger.h"
#include "kalahari/editor/search_engine.h"
#include "kalahari/editor/text_keys.h"
#include "kalahari/gui/widgets/flow_layout.h"

#include <QAbstractButton>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMargins>
#include <QPainter>
#include <QPushButton>
#include <QShortcut>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace kalahari::editor {

namespace {

/// @brief The fields' narrowest width: the bar fits a narrow text area (a small screen with
/// the panels shown)
constexpr int INPUT_MINIMUM_WIDTH = 120;

/// @brief The fields' widest width: in a wide text area the room left over stays at the end
/// of the rows, and the two fields are as wide
constexpr int INPUT_MAXIMUM_WIDTH = 360;

/// @brief The space between the field and the groups of buttons
constexpr int GROUP_SPACING = 8;

/// @brief The buttons' width (the narrowest one for the option of the forms) and height
constexpr int BUTTON_WIDTH = 28;
constexpr int BUTTON_HEIGHT = 24;

/// @brief The room around the rows of the bar
constexpr QMargins BAR_MARGINS{6, 4, 6, 4};

/// @brief The least width of the count of the matches
constexpr int MATCH_COUNT_MIN_WIDTH = 60;

} // anonymous namespace

// =============================================================================
// Construction / Destruction
// =============================================================================

FindReplaceBar::FindReplaceBar(QWidget* parent)
    : QWidget(parent)
{
    // The bar lies over the top of the text: its own background hides the text under it
    setAutoFillBackground(true);
    setupUi();
    createShortcuts();
    createConnections();

    // Start in find-only mode
    showFind();

    core::Logger::getInstance().debug("FindReplaceBar created");
}

FindReplaceBar::~FindReplaceBar()
{
    core::Logger::getInstance().debug("FindReplaceBar destroyed");
}

// =============================================================================
// UI Setup
// =============================================================================

void FindReplaceBar::setupUi()
{
    auto& art = core::ArtProvider::getInstance();

    // The bar is over the text: its background hides the lines scrolled under it
    setAutoFillBackground(true);

    // Main vertical layout
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(BAR_MARGINS);
    mainLayout->setSpacing(4);

    // =========================================================================
    // Row 1: Find row
    // =========================================================================
    // The field and the groups of buttons side by side; in a narrow text area (a small
    // screen) the groups go on in the next row, and Close stays at the end of the first
    QHBoxLayout* findRow = new QHBoxLayout();
    findRow->setSpacing(4);
    auto* findItems = new gui::FlowLayout(nullptr, GROUP_SPACING, GROUP_SPACING);
    findRow->addLayout(findItems, 1);

    // Search input
    m_searchInput = new QLineEdit(this);
    m_searchInput->setPlaceholderText(tr("Find..."));
    m_searchInput->setMinimumWidth(INPUT_MINIMUM_WIDTH);
    m_searchInput->setMaximumWidth(INPUT_MAXIMUM_WIDTH);
    m_searchInput->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_searchInput->setClearButtonEnabled(true);
    findItems->addWidget(m_searchInput);

    // Option toggle buttons
    // The tooltips, with the keys: createShortcuts()
    auto* options = new QWidget(this);
    auto* optionsLayout = new QHBoxLayout(options);
    optionsLayout->setContentsMargins(0, 0, 0, 0);
    optionsLayout->setSpacing(4);

    m_caseSensitiveBtn = new QToolButton(options);
    m_caseSensitiveBtn->setText(tr("Aa"));
    m_caseSensitiveBtn->setCheckable(true);
    m_caseSensitiveBtn->setFixedSize(BUTTON_WIDTH, BUTTON_HEIGHT);
    optionsLayout->addWidget(m_caseSensitiveBtn);

    m_wholeWordBtn = new QToolButton(options);
    m_wholeWordBtn->setText(tr("W"));
    m_wholeWordBtn->setCheckable(true);
    m_wholeWordBtn->setFixedSize(BUTTON_WIDTH, BUTTON_HEIGHT);
    optionsLayout->addWidget(m_wholeWordBtn);

    m_regexBtn = new QToolButton(options);
    m_regexBtn->setText(tr(".*"));
    m_regexBtn->setCheckable(true);
    m_regexBtn->setFixedSize(BUTTON_WIDTH, BUTTON_HEIGHT);
    optionsLayout->addWidget(m_regexBtn);

    m_allFormsBtn = new QToolButton(options);
    //: The option of the find bar that finds every form of a word or a name, short. In Polish:
    //: Odm
    m_allFormsBtn->setText(tr("Forms"));
    m_allFormsBtn->setCheckable(true);
    m_allFormsBtn->setMinimumWidth(BUTTON_WIDTH);
    m_allFormsBtn->setFixedHeight(BUTTON_HEIGHT);
    optionsLayout->addWidget(m_allFormsBtn);

    findItems->addWidget(options);

    // Navigation buttons, with the count of the matches
    auto* navigation = new QWidget(this);
    auto* navigationLayout = new QHBoxLayout(navigation);
    navigationLayout->setContentsMargins(0, 0, 0, 0);
    navigationLayout->setSpacing(4);

    m_prevBtn = new QToolButton(navigation);
    m_prevBtn->setIcon(art.getIcon("navigation.up", core::IconContext::Button));
    m_prevBtn->setToolTip(tr("Previous Match (Shift+Enter)"));
    m_prevBtn->setFixedSize(BUTTON_WIDTH, BUTTON_HEIGHT);
    navigationLayout->addWidget(m_prevBtn);

    m_nextBtn = new QToolButton(navigation);
    m_nextBtn->setIcon(art.getIcon("navigation.down", core::IconContext::Button));
    m_nextBtn->setToolTip(tr("Next Match (Enter)"));
    m_nextBtn->setFixedSize(BUTTON_WIDTH, BUTTON_HEIGHT);
    navigationLayout->addWidget(m_nextBtn);

    // Separator
    navigationLayout->addSpacing(GROUP_SPACING - navigationLayout->spacing());

    // Match count label
    m_matchCountLabel = new QLabel(tr("No results"), navigation);
    m_matchCountLabel->setMinimumWidth(MATCH_COUNT_MIN_WIDTH);
    navigationLayout->addWidget(m_matchCountLabel);

    findItems->addWidget(navigation);

    // The gear: the colors the hits are shown in, in the Settings
    m_settingsBtn = new QToolButton(this);
    m_settingsBtn->setObjectName(QStringLiteral("findColorSettings"));
    m_settingsBtn->setIcon(art.getIcon("dock.settings", core::IconContext::Button));
    //: The gear of the find bar: Settings > Editor > Colors, with the colors of the hits
    m_settingsBtn->setToolTip(tr("Colors of the Search Hits"));
    m_settingsBtn->setAccessibleName(m_settingsBtn->toolTip());
    m_settingsBtn->setFixedSize(BUTTON_HEIGHT, BUTTON_HEIGHT);
    m_settingsBtn->setAutoRaise(true);
    findRow->addWidget(m_settingsBtn, 0, Qt::AlignTop);

    // Close button
    m_closeBtn = new QToolButton(this);
    m_closeBtn->setIcon(art.getIcon("dock.close", core::IconContext::Button));
    m_closeBtn->setToolTip(tr("Close (Escape)"));
    m_closeBtn->setFixedSize(BUTTON_HEIGHT, BUTTON_HEIGHT);
    m_closeBtn->setAutoRaise(true);
    findRow->addWidget(m_closeBtn, 0, Qt::AlignTop);

    mainLayout->addLayout(findRow);

    // =========================================================================
    // Row 2: Replace row
    // =========================================================================
    // In a narrow text area the buttons go on in the next row
    m_replaceSection = new QWidget(this);
    auto* replaceRow = new gui::FlowLayout(m_replaceSection, GROUP_SPACING, GROUP_SPACING);

    // Replace input
    m_replaceInput = new QLineEdit(m_replaceSection);
    m_replaceInput->setPlaceholderText(tr("Replace..."));
    m_replaceInput->setMinimumWidth(INPUT_MINIMUM_WIDTH);
    m_replaceInput->setMaximumWidth(INPUT_MAXIMUM_WIDTH);
    m_replaceInput->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_replaceInput->setClearButtonEnabled(true);
    replaceRow->addWidget(m_replaceInput);

    // Replace buttons
    auto* replaceButtons = new QWidget(m_replaceSection);
    auto* replaceButtonsLayout = new QHBoxLayout(replaceButtons);
    replaceButtonsLayout->setContentsMargins(0, 0, 0, 0);
    replaceButtonsLayout->setSpacing(4);

    m_replaceBtn = new QPushButton(tr("Replace"), replaceButtons);
    m_replaceBtn->setToolTip(tr("Replace Current Match"));
    m_replaceBtn->setFixedHeight(BUTTON_HEIGHT);
    replaceButtonsLayout->addWidget(m_replaceBtn);

    m_replaceAllBtn = new QPushButton(tr("Replace All"), replaceButtons);
    m_replaceAllBtn->setToolTip(tr("Replace All Matches"));
    m_replaceAllBtn->setFixedHeight(BUTTON_HEIGHT);
    replaceButtonsLayout->addWidget(m_replaceAllBtn);

    replaceRow->addWidget(replaceButtons);

    mainLayout->addWidget(m_replaceSection);

    // Tab goes from the search text to the replacement and its buttons, then to the
    // options, the arrows, the gear and Close, as in Word's Find and Replace (the replace row
    // is skipped while it is hidden)
    const QList<QWidget*> tabOrder = {m_searchInput, m_replaceInput, m_replaceBtn,
                                      m_replaceAllBtn, m_caseSensitiveBtn, m_wholeWordBtn,
                                      m_regexBtn, m_allFormsBtn, m_prevBtn, m_nextBtn,
                                      m_settingsBtn, m_closeBtn};
    for (qsizetype i = 1; i < tabOrder.size(); ++i) {
        setTabOrder(tabOrder.at(i - 1), tabOrder.at(i));
    }

    // Initial button states
    updateButtonStates();
}

void FindReplaceBar::createShortcuts()
{
    // Escape to close
    m_escapeShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);

    // The options' keys: eventFilter(). The tooltips show them as the system writes them
    const QList<QKeyCombination> keys = optionKeys();
    const auto keysOf = [&keys](qsizetype option) {
        return QKeySequence(keys.at(option)).toString(QKeySequence::NativeText);
    };
    m_caseSensitiveBtn->setToolTip(tr("Match Case (%1)").arg(keysOf(0)));
    m_wholeWordBtn->setToolTip(tr("Match Whole Word (%1)").arg(keysOf(1)));
    m_regexBtn->setToolTip(tr("Use Regular Expression (%1)").arg(keysOf(2)));
    //: In Polish: Wszystkie odmiany (%1)
    m_allFormsBtn->setToolTip(tr("All Forms (%1)").arg(keysOf(3)));
}

QList<QKeyCombination> FindReplaceBar::optionKeys()
{
    const Qt::KeyboardModifiers modifiers =
        isMacOS() ? (Qt::ControlModifier | Qt::AltModifier) : Qt::AltModifier;
    return {QKeyCombination(modifiers, Qt::Key_C), QKeyCombination(modifiers, Qt::Key_W),
            QKeyCombination(modifiers, Qt::Key_R), QKeyCombination(modifiers, Qt::Key_M)};
}

QToolButton* FindReplaceBar::optionFor(const QKeyEvent* event) const
{
    // In the order of optionKeys()
    const QList<QToolButton*> options = {m_caseSensitiveBtn, m_wholeWordBtn, m_regexBtn,
                                         m_allFormsBtn};
    const qsizetype option = optionKeys().indexOf(event->keyCombination());
    return option >= 0 && option < options.size() ? options.at(option) : nullptr;
}

QList<QAbstractButton*> FindReplaceBar::enterButtons() const
{
    return {m_prevBtn, m_nextBtn, m_settingsBtn, m_closeBtn, m_replaceBtn, m_replaceAllBtn};
}

bool FindReplaceBar::takesOptionKeys(const QObject* watched) const
{
    if (!watched->isWidgetType()) {
        return false;
    }
    const auto* widget = static_cast<const QWidget*>(watched);
    return widget == this || isAncestorOf(widget) ||
           (parentWidget() != nullptr && widget == parentWidget());
}

void FindReplaceBar::createConnections()
{
    // Search input
    connect(m_searchInput, &QLineEdit::textChanged,
            this, &FindReplaceBar::onSearchTextChanged);
    // Enter: eventFilter()
    m_searchInput->installEventFilter(this);
    m_replaceInput->installEventFilter(this);
    for (QAbstractButton* button : enterButtons()) {
        button->installEventFilter(this);
    }

    // Option toggles
    connect(m_caseSensitiveBtn, &QToolButton::toggled,
            this, &FindReplaceBar::onOptionsChanged);
    connect(m_wholeWordBtn, &QToolButton::toggled,
            this, &FindReplaceBar::onOptionsChanged);
    connect(m_regexBtn, &QToolButton::toggled,
            this, &FindReplaceBar::onOptionsChanged);
    connect(m_allFormsBtn, &QToolButton::toggled,
            this, &FindReplaceBar::onOptionsChanged);

    // Navigation
    connect(m_prevBtn, &QToolButton::clicked,
            this, &FindReplaceBar::onFindPrevious);
    connect(m_nextBtn, &QToolButton::clicked,
            this, &FindReplaceBar::onFindNext);

    // The gear and Close
    connect(m_settingsBtn, &QToolButton::clicked, this, &FindReplaceBar::colorSettingsRequested);
    connect(m_closeBtn, &QToolButton::clicked,
            this, &FindReplaceBar::onClose);

    // Replace
    connect(m_replaceBtn, &QPushButton::clicked,
            this, &FindReplaceBar::onReplaceCurrent);
    connect(m_replaceAllBtn, &QPushButton::clicked,
            this, &FindReplaceBar::onReplaceAll);

    // Keyboard shortcuts
    connect(m_escapeShortcut, &QShortcut::activated,
            this, &FindReplaceBar::onClose);
}

// =============================================================================
// Public Interface
// =============================================================================

void FindReplaceBar::setFormsOf(FormsOf formsOf)
{
    m_formsOf = std::move(formsOf);
}

void FindReplaceBar::setSearchEngine(editor::SearchEngine* engine)
{
    // Disconnect from old engine
    if (m_searchEngine != nullptr) {
        disconnect(m_searchEngine, nullptr, this, nullptr);
    }

    m_searchEngine = engine;

    // Connect to new engine
    if (m_searchEngine != nullptr) {
        connect(m_searchEngine, &editor::SearchEngine::matchesChanged,
                this, &FindReplaceBar::onMatchesChanged);
        connect(m_searchEngine, &editor::SearchEngine::currentMatchChanged,
                this, [this](const editor::SearchMatch& match) {
                    updateMatchCountLabel();
                    emit navigateToMatch(match);
                });
    }

    updateButtonStates();
}

void FindReplaceBar::showFind()
{
    m_replaceSection->setVisible(false);
    adjustSize();
    searchAgain();
}

void FindReplaceBar::showFindReplace()
{
    m_replaceSection->setVisible(true);
    adjustSize();
    searchAgain();
}

void FindReplaceBar::searchAgain()
{
    // Closing the bar clears the search engine, while the field keeps its text: search
    // for it again, so the matches show and Enter finds them
    if (m_searchEngine != nullptr && m_searchEngine->searchText() != m_searchInput->text()) {
        onSearchTextChanged(m_searchInput->text());
    }
}

void FindReplaceBar::setSearchText(const QString& text)
{
    m_searchInput->setText(text);
}

QString FindReplaceBar::searchText() const
{
    return m_searchInput->text();
}

void FindReplaceBar::focusSearchInput()
{
    m_searchInput->setFocus();
    m_searchInput->selectAll();
}

bool FindReplaceBar::isReplaceMode() const
{
    // isVisible() would be false while the bar itself is hidden
    return !m_replaceSection->isHidden();
}

// =============================================================================
// Event Handlers
// =============================================================================

void FindReplaceBar::keyPressEvent(QKeyEvent* event)
{
    // Keys the fields and buttons leave unused (the arrows, Page Up) would go on to the
    // editor under the bar and move or change its text
    event->accept();
}

namespace {

/// Whether a key is Enter, of the keyboard or of the keypad
bool isEnter(const QKeyEvent& event)
{
    return event.key() == Qt::Key_Return || event.key() == Qt::Key_Enter;
}

}  // namespace

bool FindReplaceBar::takeOptionKey(QKeyEvent* event)
{
    QToolButton* option = optionFor(event);
    if (option == nullptr) {
        return false;
    }
    if (event->type() == QEvent::KeyPress && !event->isAutoRepeat()) {
        option->toggle();
    }
    event->accept();
    return true;
}

bool FindReplaceBar::pressButtonWithEnter(QObject* watched, const QKeyEvent& event)
{
    auto* button = qobject_cast<QAbstractButton*>(watched);
    if (!isEnter(event) ||
        (event.modifiers() != Qt::NoModifier && event.modifiers() != Qt::KeypadModifier) ||
        button == nullptr || !enterButtons().contains(button)) {
        return false;
    }
    if (!event.isAutoRepeat() && button->isEnabled()) {
        button->click();
    }
    return true;
}

bool FindReplaceBar::takeEnterInField(const QObject* watched, const QKeyEvent& event)
{
    if ((watched != m_searchInput && watched != m_replaceInput) || !isEnter(event)) {
        return false;
    }
    if (watched == m_replaceInput) {
        onReplaceCurrent();
    } else if (event.modifiers().testFlag(Qt::ShiftModifier)) {
        onFindPrevious();
    } else {
        onFindNext();
    }
    return true;
}

bool FindReplaceBar::eventFilter(QObject* watched, QEvent* event)
{
    // The options' keys, in the bar and in the text under it: the widget with the keys keeps
    // them from the shortcuts, so they come before the access keys of the menus with the
    // same letters (Pomo&c and &Widok in Polish), and the key press turns the option on or off
    const QEvent::Type type = event->type();
    if ((type == QEvent::ShortcutOverride || type == QEvent::KeyPress) &&
        takesOptionKeys(watched) && takeOptionKey(static_cast<QKeyEvent*>(event))) {
        return true;
    }
    // Enter presses the button with the keys, as Space does: Qt presses a button with Enter
    // only in a dialog, and the bar takes the keys its buttons leave unused. Enter is taken
    // before a field gets it: QLineEdit leaves it unused, so it went on to the editor, which
    // replaced the match just found with a new paragraph
    if (type == QEvent::KeyPress) {
        const auto& keyEvent = static_cast<const QKeyEvent&>(*event);
        if (pressButtonWithEnter(watched, keyEvent) || takeEnterInField(watched, keyEvent)) {
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void FindReplaceBar::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);

    QPainter painter(this);
    painter.setPen(palette().color(QPalette::Mid));
    painter.drawLine(0, height() - 1, width() - 1, height() - 1);
}

void FindReplaceBar::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    QCoreApplication::instance()->installEventFilter(this);
}

void FindReplaceBar::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    QCoreApplication::instance()->removeEventFilter(this);
}

// =============================================================================
// Private Slots
// =============================================================================

void FindReplaceBar::onSearchTextChanged(const QString& text)
{
    if (m_searchEngine != nullptr) {
        m_searchEngine->setSearchText(text);
        applySearchOptions();
        m_searchEngine->findAll();  // Trigger search
    }

    emit searchTextChanged(text);
    updateButtonStates();
}

void FindReplaceBar::onFindNext()
{
    if (m_searchEngine == nullptr || m_searchInput->text().isEmpty()) {
        return;
    }

    const editor::SearchMatch match = m_searchEngine->nextMatch();
    if (match.isValid()) {
        emit navigateToMatch(match);
    }

    updateMatchCountLabel();
}

void FindReplaceBar::onFindPrevious()
{
    if (m_searchEngine == nullptr || m_searchInput->text().isEmpty()) {
        return;
    }

    const editor::SearchMatch match = m_searchEngine->previousMatch();
    if (match.isValid()) {
        emit navigateToMatch(match);
    }

    updateMatchCountLabel();
}

void FindReplaceBar::onReplaceCurrent()
{
    if (m_searchEngine == nullptr) {
        return;
    }

    if (m_searchEngine->currentMatchIndex() < 0) {
        // No occurrence selected yet, or the text changed since: select one first, so
        // the user sees what the next click replaces
        onFindNext();
        return;
    }

    m_searchEngine->setReplaceText(m_replaceInput->text());

    // The document's native undo records the edit
    if (m_searchEngine->replaceCurrent()) {
        // replaceCurrent() has already moved to the match after the replaced text
        // (nextMatch() would skip it). Taken before textReplaced(), which clears the
        // editor's selection and with it the current match.
        const editor::SearchMatch next = m_searchEngine->currentMatch();
        emit textReplaced(1);
        if (next.isValid()) {
            emit navigateToMatch(next);
        }
        updateMatchCountLabel();
    }
}

void FindReplaceBar::onReplaceAll()
{
    if (m_searchEngine == nullptr) {
        return;
    }

    m_searchEngine->setReplaceText(m_replaceInput->text());
    int count = m_searchEngine->replaceAll();  // one undo step of the document
    if (count > 0) {
        emit textReplaced(count);
    }

    core::Logger::getInstance().info("Replaced {} occurrences", count);
    updateMatchCountLabel();
    updateButtonStates();
}

void FindReplaceBar::onMatchesChanged()
{
    updateMatchCountLabel();
    updateButtonStates();
}

void FindReplaceBar::onOptionsChanged()
{
    applySearchOptions();

    // Re-run search with new options
    if (m_searchEngine != nullptr && !m_searchInput->text().isEmpty()) {
        m_searchEngine->findAll();
    }
    updateButtonStates();
}

void FindReplaceBar::onClose()
{
    // Clear search highlights
    if (m_searchEngine != nullptr) {
        m_searchEngine->clear();
    }

    hide();
    emit closed();
}

// =============================================================================
// Private Methods
// =============================================================================

void FindReplaceBar::updateMatchCountLabel()
{
    if (m_searchEngine == nullptr || m_searchInput->text().isEmpty()) {
        m_matchCountLabel->setText(tr("No results"));
        return;
    }

    const int total = m_searchEngine->totalMatchCount();
    const int current = m_searchEngine->currentMatchIndex();

    if (total == 0) {
        m_matchCountLabel->setText(tr("No results"));
    } else if (current >= 0) {
        // Display as 1-based index: "1 of 5"
        m_matchCountLabel->setText(tr("%1 of %2").arg(current + 1).arg(total));
    } else {
        // No current match selected
        m_matchCountLabel->setText(tr("%n result(s)", "", total));
    }
}

void FindReplaceBar::updateButtonStates()
{
    const bool hasMatches = m_searchEngine != nullptr && m_searchEngine->totalMatchCount() > 0;
    const bool canReplace = hasMatches;
    // One replacement of every form would break the declension
    const bool allForms = m_allFormsBtn->isChecked();
    const bool canReplaceAll = canReplace && !allForms;

    // A button that turns off with the keys would give them to the next element of the
    // window, the font box of the toolbar: they go back to the text, where Undo takes back
    // the replacement just done
    QList<const QWidget*> turnedOff;
    if (!hasMatches) {
        turnedOff = {m_prevBtn, m_nextBtn, m_replaceBtn};
    }
    if (!canReplaceAll) {
        turnedOff.append(m_replaceAllBtn);
    }
    if (turnedOff.contains(window()->focusWidget())) {
        emit textFocusRequested();
    }

    // Navigation buttons
    m_prevBtn->setEnabled(hasMatches);
    m_nextBtn->setEnabled(hasMatches);

    // Replace buttons
    m_replaceBtn->setEnabled(canReplace);
    m_replaceAllBtn->setEnabled(canReplaceAll);
    m_replaceAllBtn->setToolTip(
        allForms
            //: The tooltip of Replace All of the find bar while it finds all forms
            ? tr("Replace All is off while all forms are found: one replacement of every form "
                 "would break the declension")
            : tr("Replace All Matches"));
}

void FindReplaceBar::applySearchOptions()
{
    if (m_searchEngine == nullptr) {
        return;
    }

    editor::SearchOptions options;
    options.caseSensitive = m_caseSensitiveBtn->isChecked();
    options.wholeWord = m_wholeWordBtn->isChecked();
    options.useRegex = m_regexBtn->isChecked();
    options.allForms = m_allFormsBtn->isChecked();
    if (options.allForms && m_formsOf) {
        options.forms = m_formsOf(m_searchInput->text());
    }
    options.wrapAround = true;  // Always wrap

    m_searchEngine->setOptions(options);
}

}  // namespace kalahari::editor
