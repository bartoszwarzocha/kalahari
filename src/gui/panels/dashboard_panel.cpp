// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file dashboard_panel.cpp
/// @brief Dashboard panel implementation - native Qt widgets
///
/// Task #00015 - Central Tabbed Workspace
/// OpenSpec #00036 - Enhanced Dashboard with recent books
/// Redesign: Native Qt widgets (QGridLayout, QLabel, QFrame)

#include "kalahari/gui/panels/dashboard_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/package_card.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/recent_books_manager.h"
#include "kalahari/core/resource_paths.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/core/typographic_characters.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/annotation_colors.h"
#include "kalahari/gui/panels/dashboard_layouts.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/utils/layout_utils.h"
#include "kalahari/gui/widgets/loading_overlay.h"
#include "kalahari/gui/widgets/path_label.h"
#include "kalahari/gui/widgets/wrapping_label.h"

#include <QApplication>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QLabel>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

namespace kalahari::gui {

namespace {

constexpr double LOGO_SHARE_OF_HEIGHT = 0.4;  ///< The logo's share of the panel's height at most
constexpr int CORNER_INSET = 2;      ///< Between a card's corner button and its border
constexpr int REMOVE_ICON_SIZE = 12;  ///< The icon of the X that takes a book off the list
constexpr int REMOVE_TEXT_GAP = 4;    ///< Between the X and the texts of the card
constexpr int COLUMNS_GAP = 24;       ///< Between the columns, or between them one under the other

/// The room of the content: above and below it, and between its sections
constexpr int CONTENT_TOP = 48;
constexpr int CONTENT_BOTTOM = 32;
constexpr int SECTIONS_SPACING = 32;
constexpr int AUTO_LOAD_TOP = 24;  ///< Above the box "Open last book on startup"

/// The frame of the keyboard shortcuts: the room inside it and between its rows
constexpr int SHORTCUTS_PADDING = 16;
constexpr int SHORTCUTS_SPACING = 12;

/// A column (news, recent books): the room on the side of the other column, between its
/// cards, under its header and between the header's icon and title
constexpr int COLUMN_PADDING = 24;
constexpr int COLUMN_SPACING = 16;
constexpr int COLUMN_HEADER_BOTTOM = 16;
constexpr int COLUMN_HEADER_SPACING = 12;

/// The room of the icon of a book on its card, around the icon
constexpr int BOOK_ICON_PADDING = 8;

/// The room around the sentence of an empty column ("No recent books")
constexpr int EMPTY_COLUMN_PADDING = 12;

/// The sizes of the texts, in points
constexpr int TITLE_POINTS = 24;            ///< "Welcome to Kalahari"
constexpr int TAGLINE_POINTS = 12;          ///< The line under the title
constexpr int SHORTCUTS_TITLE_POINTS = 9;   ///< "KEYBOARD SHORTCUTS"
constexpr int COLUMN_TITLE_POINTS = 13;     ///< "Kalahari News", "Recent Books"
constexpr int BOOK_TITLE_POINTS = 12;       ///< On a card: the book's title
constexpr int BOOK_DESCRIPTION_POINTS = 11; ///< Its author and type
constexpr int BOOK_DETAIL_POINTS = 8;       ///< Its path and date

/// The space between the letters of the title of the shortcuts, in pixels
constexpr qreal SHORTCUTS_TITLE_LETTER_SPACING = 2.5;

/// @brief Clickable card widget with hover effect
class ClickableCard : public QFrame {
public:
    explicit ClickableCard(QWidget* parent = nullptr) : QFrame(parent) {
        setCursor(Qt::PointingHandCursor);
        setAutoFillBackground(true);
        // Allow card to expand vertically to fit content (wrapped path text)
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    }

    /// @brief Call @p handler when the card is clicked
    void setClickHandler(std::function<void()> handler) {
        m_clickHandler = std::move(handler);
    }

    /// @brief Set the hover background color
    void setHoverColor(const QColor& color) {
        m_hoverColor = color;
    }

    /// @brief Set the border color for the card
    void setBorderColor(const QColor& color) {
        m_borderColor = color;
        // Apply normal style with border initially
        applyNormalStyle();
    }

    /// @brief Put @p button, a child of the card, in its top right corner, over its contents
    void setCornerButton(QWidget* button) {
        m_cornerButton = button;
        placeCornerButton();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QFrame::resizeEvent(event);
        placeCornerButton();
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && m_clickHandler) {
            m_clickHandler();
        }
        QFrame::mousePressEvent(event);
    }

    void enterEvent(QEnterEvent* event) override {
        // Highlight on hover - keep border visible
        if (m_hoverColor.isValid()) {
            const QString borderStyle = m_borderColor.isValid()
                ? QString("border: 1px solid %1;").arg(m_borderColor.name())
                : QString();
            setStyleSheet(QString("QFrame#recentFileCard { background: %1; border-radius: 0px; %2 }")
                .arg(m_hoverColor.name(), borderStyle));
        }
        QFrame::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        // Return to normal with subtle border
        applyNormalStyle();
        QFrame::leaveEvent(event);
    }

private:
    void placeCornerButton() {
        if (m_cornerButton != nullptr) {
            m_cornerButton->move(width() - m_cornerButton->width() - CORNER_INSET, CORNER_INSET);
            m_cornerButton->raise();
        }
    }

    void applyNormalStyle() {
        const QString borderStyle = m_borderColor.isValid()
            ? QString("border: 1px solid %1;").arg(m_borderColor.name())
            : QString();
        setStyleSheet(QString("QFrame#recentFileCard { background: transparent; border-radius: 0px; %1 }")
            .arg(borderStyle));
    }

    QColor m_hoverColor;
    QColor m_borderColor;
    QWidget* m_cornerButton = nullptr;  ///< A child of the card, in its top right corner
    std::function<void()> m_clickHandler;  ///< Called when the card is clicked
};

} // namespace

DashboardPanel::DashboardPanel(CommandRegistry& commands, QWidget* parent)
    : QWidget(parent)
    , m_commands(commands)
{
    auto& logger = core::Logger::getInstance();
    logger.debug("DashboardPanel constructor called");

    setupUI();

    // Connect to RecentBooksManager for auto-refresh
    connect(&core::RecentBooksManager::getInstance(), &core::RecentBooksManager::recentFilesChanged,
            this, &DashboardPanel::refreshContent);

    // Connect to ThemeManager for theme changes
    connect(&core::ThemeManager::getInstance(), &core::ThemeManager::themeChanged,
            this, &DashboardPanel::onThemeChanged);

    // Connect to ArtProvider for icon theme/color changes
    // This ensures dashboard refreshes when user changes icon style or colors in Settings
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged,
            this, &DashboardPanel::onThemeChanged);

    logger.debug("DashboardPanel initialized with native Qt widgets");
}

DashboardPanel::~DashboardPanel()
{
    core::SettingsManager::getInstance().unsubscribe(m_autoLoadSubscription);
}

void DashboardPanel::setupUI()
{
    // Main layout for the panel
    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    // Scroll area for content
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    // The content wraps to the panel's width; only a panel narrower than its longest word
    // scrolls sideways, so that nothing is cut off
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    // Content widget inside scroll area
    m_contentWidget = new QWidget(m_scrollArea);
    m_scrollArea->setWidget(m_contentWidget);

    // Main layout - the content in the middle, at 75% of the width (more where it likes more,
    // and on a narrow panel all of it but a margin on each side)
    auto* centeringLayout = new DashboardContentLayout(m_contentWidget);

    // Content container
    auto* centeredContent = new QWidget(m_contentWidget);
    auto* contentLayout = new QVBoxLayout(centeredContent);
    contentLayout->setContentsMargins(0, CONTENT_TOP, 0, CONTENT_BOTTOM);
    contentLayout->setSpacing(SECTIONS_SPACING);

    // 1. Header section
    QWidget* headerWidget = createHeaderSection(centeredContent);
    contentLayout->addWidget(headerWidget);

    // 2. Shortcuts section
    QWidget* shortcutsWidget = createShortcutsSection(centeredContent);
    contentLayout->addWidget(shortcutsWidget);

    // 3. Main content (News + Recent Files)
    QWidget* mainContent = createMainContentSection(centeredContent);
    contentLayout->addWidget(mainContent, 1);

    // 4. Auto-load checkbox - with extra bottom padding for visibility. Its text is a label
    //    beside it, which wraps on a narrow panel (the text of a QCheckBox cannot)
    auto* checkboxContainer = new QWidget(centeredContent);
    auto* checkboxLayout = new QHBoxLayout(checkboxContainer);
    checkboxLayout->setContentsMargins(0, AUTO_LOAD_TOP, 0, CONTENT_BOTTOM);
    checkboxLayout->setSpacing(style()->pixelMetric(QStyle::PM_CheckBoxLabelSpacing));

    const QString autoLoadText = tr("Open last book on startup");
    const QString autoLoadTip =
        tr("Automatically open the most recently used book when Kalahari starts");
    m_autoLoadCheckbox = new QCheckBox(checkboxContainer);
    // The layout gives the box its whole rectangle: the margins macOS puts around it for
    // layouts would take it beyond the row on a narrow panel, which squeezes it
    m_autoLoadCheckbox->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    m_autoLoadCheckbox->setAccessibleName(autoLoadText);
    m_autoLoadCheckbox->setToolTip(autoLoadTip);
    m_autoLoadLabel = new WrappingLabel(autoLoadText, checkboxContainer);
    m_autoLoadLabel->setBuddy(m_autoLoadCheckbox);
    m_autoLoadLabel->setToolTip(autoLoadTip);
    m_autoLoadLabel->installEventFilter(this);

    checkboxLayout->addStretch();
    checkboxLayout->addWidget(m_autoLoadCheckbox, 0, Qt::AlignTop);
    checkboxLayout->addWidget(m_autoLoadLabel);
    checkboxLayout->addStretch();

    contentLayout->addWidget(checkboxContainer);

    centeringLayout->addWidget(centeredContent);

    outerLayout->addWidget(m_scrollArea);

    // Load current setting for auto-load checkbox
    // Note: SettingsManager::load() must be called before DashboardPanel is created (done in main.cpp)
    auto& settingsMgr = core::SettingsManager::getInstance();
    bool autoLoadSetting = settingsMgr.get<bool>("startup.autoLoadLastProject");
    core::Logger::getInstance().info("Dashboard: startup.autoLoadLastProject from settings = {}", autoLoadSetting);
    m_autoLoadCheckbox->setChecked(autoLoadSetting);
    core::Logger::getInstance().info("Dashboard: checkbox setChecked({}) done, isChecked() = {}",
                                     autoLoadSetting, m_autoLoadCheckbox->isChecked());

    // Connect checkbox to save setting
    connect(m_autoLoadCheckbox, &QCheckBox::toggled, this, [](bool checked) {
        auto& settings = core::SettingsManager::getInstance();
        settings.set("startup.autoLoadLastProject", checked);
    });

    // ... and the checkbox follows the setting, whoever changes it (the Settings window
    // too). A listener runs on the thread that changed the setting. The slot called by name
    // runs at once on the checkbox's own thread and is queued from any other one; the value
    // it writes back is the one the setting already has, so nothing changes
    QCheckBox* checkBox = m_autoLoadCheckbox;
    m_autoLoadSubscription = settingsMgr.subscribe([checkBox](const std::string& key) {
        if (key != "startup.autoLoadLastProject") {
            return;
        }
        const bool on = core::SettingsManager::getInstance().get<bool>(key);
        QMetaObject::invokeMethod(checkBox, "setChecked", Q_ARG(bool, on));
    });

    // Apply initial theme colors
    applyThemeColors();

    // Apply column visibility from settings (News/Recent Files show/hide)
    updateColumnVisibility();

    // Populate content
    populateNewsColumn();
    updateRecentFilesList();
}

QWidget* DashboardPanel::createHeaderSection(QWidget* parent)
{
    auto* headerWidget = new QWidget(parent);

    // Logo, as large as the header makes it (at most 256x256 logical pixels), drawn from the
    // whole image so that it is sharp at any size and scaling
    m_logoLabel = new QLabel(headerWidget);
    m_logoLabel->setAlignment(Qt::AlignCenter);
    // The header gives it its size, whatever the image's own
    m_logoLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    const QString logoPath = core::ResourcePaths::getInstance().getResourcesDir() +
                             "/images/app_logo.png";
    const QPixmap logoPixmap(logoPath);
    if (!logoPixmap.isNull()) {
        m_logoLabel->setScaledContents(true);
        m_logoLabel->setPixmap(logoPixmap);
    } else {
        core::Logger::getInstance().warn("DashboardPanel: Could not load logo from {}", logoPath.toStdString());
        m_logoLabel->setText(tr("Logo"));
    }

    // Title and tagline: beside the logo each fits in its line; under it they are centered
    // and wrap where the panel is narrower than their line
    m_titleLabel = new WrappingLabel(tr("Welcome to Kalahari"), headerWidget);
    QFont titleFont = m_titleLabel->font();
    titleFont.setPointSize(TITLE_POINTS);
    titleFont.setWeight(QFont::Light);
    m_titleLabel->setFont(titleFont);
    m_titleLabel->setAlignment(Qt::AlignCenter);

    m_taglineLabel = new WrappingLabel(tr("A Comprehensive Writer's IDE"), headerWidget);
    QFont taglineFont = m_taglineLabel->font();
    taglineFont.setPointSize(TAGLINE_POINTS);
    taglineFont.setWeight(QFont::Light);
    m_taglineLabel->setFont(taglineFont);
    m_taglineLabel->setAlignment(Qt::AlignCenter);

    // [Logo] | [Title / Tagline], or the logo above them
    m_headerLayout = new DashboardHeaderLayout(headerWidget);
    m_headerLayout->addWidget(m_logoLabel);
    m_headerLayout->addWidget(m_titleLabel);
    m_headerLayout->addWidget(m_taglineLabel);

    return headerWidget;
}

QWidget* DashboardPanel::createShortcutsSection(QWidget* parent)
{
    m_shortcutsFrame = new QFrame(parent);
    m_shortcutsFrame->setFrameShape(QFrame::StyledPanel);
    m_shortcutsFrame->setObjectName("shortcutsFrame");

    auto* layout = new QVBoxLayout(m_shortcutsFrame);
    layout->setContentsMargins(SHORTCUTS_PADDING, SHORTCUTS_PADDING, SHORTCUTS_PADDING,
                               SHORTCUTS_PADDING);
    layout->setSpacing(SHORTCUTS_SPACING);

    // Title
    m_shortcutsTitleLabel = new WrappingLabel(tr("KEYBOARD SHORTCUTS"), m_shortcutsFrame);
    QFont titleFont = m_shortcutsTitleLabel->font();
    titleFont.setPointSize(SHORTCUTS_TITLE_POINTS);
    titleFont.setWeight(QFont::Light);
    titleFont.setLetterSpacing(QFont::AbsoluteSpacing, SHORTCUTS_TITLE_LETTER_SPACING);
    m_shortcutsTitleLabel->setFont(titleFont);
    m_shortcutsTitleLabel->setAlignment(Qt::AlignCenter);

    layout->addWidget(m_shortcutsTitleLabel);

    // Shortcuts in a row, or one under another where the panel is narrow
    auto* shortcutsRow = new QWidget(m_shortcutsFrame);
    m_shortcutsLayout = new DashboardHintsLayout(shortcutsRow);
    layout->addWidget(shortcutsRow);

    updateShortcutLabels();
    // The keys the user gives the commands in Settings > Keyboard Shortcuts
    connect(&m_commands, &CommandRegistry::shortcutsChanged, this,
            &DashboardPanel::updateShortcutLabels);

    return m_shortcutsFrame;
}

void DashboardPanel::updateShortcutLabels()
{
    for (QLabel* label : m_shortcutLabels) {
        m_shortcutsLayout->removeWidget(label);
        delete label;
    }
    m_shortcutLabels.clear();

    // The commands to start with, named as in the menus and with the keys they have
    // (written here a second time, they drifted apart: Ctrl+N was shown as New Chapter), in
    // the order of the File menu
    const CommandRegistry& registry = m_commands;
    for (const char* id : {"file.open.file", "file.new.project", "file.open"}) {
        const Command* command = registry.getCommand(id);
        if (command == nullptr || command->shortcut.isEmpty()) {
            continue;
        }
        QString name = QString::fromStdString(command->label);
        if (name.endsWith(QStringLiteral("..."))) {
            name.chop(3);
        } else if (name.endsWith(core::ELLIPSIS)) {
            name.chop(1);
        }
        const QString keys = command->shortcut.toQKeySequence().toString(QKeySequence::NativeText);

        // The keys in bold and the command beside them, or under them on a narrow panel
        QWidget* row = m_shortcutsLayout->parentWidget();
        auto* keysLabel = new QLabel(row);
        keysLabel->setTextFormat(Qt::RichText);
        keysLabel->setText(
            QString("<span style='font-weight: bold;'>%1</span>").arg(keys.toHtmlEscaped()));
        QLabel* nameLabel = new WrappingLabel(name, row);
        nameLabel->setTextFormat(Qt::PlainText);
        nameLabel->setAlignment(Qt::AlignCenter);
        m_shortcutsLayout->addHint(keysLabel, nameLabel);
        m_shortcutLabels.push_back(keysLabel);
        m_shortcutLabels.push_back(nameLabel);
    }
    styleShortcutLabels();
    // Without a command with keys the section has nothing to show
    m_shortcutsFrame->setVisible(!m_shortcutLabels.empty());
}

void DashboardPanel::styleShortcutLabels()
{
    const auto& theme = core::ThemeManager::getInstance().getCurrentTheme();
    for (QLabel* label : m_shortcutLabels) {
        label->setStyleSheet(QString("color: %1; background: transparent;")
                                 .arg(theme.palette.windowText.name()));
    }
}

QWidget* DashboardPanel::createMainContentSection(QWidget* parent)
{
    m_columnsWidget = new QWidget(parent);

    // Use QGridLayout for reliable 50/50 split
    m_columnsGridLayout = new QGridLayout(m_columnsWidget);
    m_columnsGridLayout->setContentsMargins(0, 0, 0, 0);
    m_columnsGridLayout->setSpacing(0);
    // Set equal column stretch for 50/50 split
    m_columnsGridLayout->setColumnStretch(0, 1);  // News column
    m_columnsGridLayout->setColumnStretch(1, 0);  // Divider (fixed)
    m_columnsGridLayout->setColumnStretch(2, 1);  // Files column

    // News column (left)
    m_newsColumn = new QFrame(m_columnsWidget);
    m_newsColumn->setObjectName("newsColumn");
    m_newsColumn->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);  // Ignored allows grid to control width
    auto* newsLayout = new QVBoxLayout(m_newsColumn);
    newsLayout->setContentsMargins(0, 0, COLUMN_PADDING, 0);
    newsLayout->setSpacing(COLUMN_SPACING);
    newsLayout->setAlignment(Qt::AlignTop);

    // News header
    auto* newsHeader = new QWidget(m_newsColumn);
    auto* newsHeaderLayout = new QHBoxLayout(newsHeader);
    newsHeaderLayout->setContentsMargins(0, 0, 0, COLUMN_HEADER_BOTTOM);
    newsHeaderLayout->setSpacing(COLUMN_HEADER_SPACING);

    // News icon with background
    //int headerIconSize = 24;
    //int iconSize = getIconSize();
    //QFrame* newsIconFrame = new QFrame(newsHeader);
    //newsIconFrame->setObjectName("newsIconFrame");
    //newsIconFrame->setFixedSize(iconSize + 8, iconSize + 8);  // padding
    //QHBoxLayout* newsIconLayout = new QHBoxLayout(newsIconFrame);
    //newsIconLayout->setContentsMargins(0, 0, 0, 0);
    //newsIconLayout->setAlignment(Qt::AlignCenter);

    //m_newsIcon = new QLabel(newsIconFrame);
    //m_newsIcon->setFixedSize(headerIconSize, headerIconSize);
    //m_newsIcon->setScaledContents(true);  // NO SCALING - pixmap size = label size
    //m_newsIcon->setPixmap(bookIcon("book.newChapter").pixmap(headerIconSize, headerIconSize));
    //newsIconLayout->addWidget(m_newsIcon);
    const auto& currentTheme = core::ThemeManager::getInstance().getCurrentTheme();

    m_newsTitle = new WrappingLabel(tr("Kalahari News"), newsHeader);
    QFont newsTitleFont = m_newsTitle->font();
    newsTitleFont.setPointSize(COLUMN_TITLE_POINTS);
    newsTitleFont.setWeight(QFont::Medium);
    m_newsTitle->setFont(newsTitleFont);

    //newsHeaderLayout->addWidget(newsIconFrame);
    newsHeaderLayout->addWidget(m_newsTitle);
    newsHeaderLayout->addStretch();

    newsLayout->addWidget(newsHeader);

    // News list container
    m_newsListWidget = new QWidget(m_newsColumn);
    m_newsListLayout = new QVBoxLayout(m_newsListWidget);
    m_newsListLayout->setContentsMargins(0, 0, 0, 0);
    m_newsListLayout->setSpacing(4);
    // NOTE: Do NOT use setAlignment(Qt::AlignTop) here - it prevents items from expanding vertically

    newsLayout->addWidget(m_newsListWidget);
    newsLayout->addStretch();

    // Vertical divider - QWidget with background color from theme palette
    m_columnDivider = new QWidget(m_columnsWidget);
    m_columnDivider->setFixedWidth(1);
    m_columnDivider->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    m_columnDivider->setStyleSheet(QString("background-color: %1;").arg(currentTheme.palette.placeholderText.name()));
    m_columnDivider->setObjectName("columnDivider");

    // Recent files column (right)
    m_recentFilesColumn = new QFrame(m_columnsWidget);
    m_recentFilesColumn->setObjectName("recentFilesColumn");
    m_recentFilesColumn->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);  // Ignored allows grid to control width
    auto* filesLayout = new QVBoxLayout(m_recentFilesColumn);
    filesLayout->setContentsMargins(COLUMN_PADDING, 0, 0, 0);
    filesLayout->setSpacing(COLUMN_SPACING);
    filesLayout->setAlignment(Qt::AlignTop);

    // Files header
    auto* filesHeader = new QWidget(m_recentFilesColumn);
    auto* filesHeaderLayout = new QHBoxLayout(filesHeader);
    filesHeaderLayout->setContentsMargins(0, 0, 0, COLUMN_HEADER_BOTTOM);
    filesHeaderLayout->setSpacing(COLUMN_HEADER_SPACING);

    // Files icon with background
    //QFrame* filesIconFrame = new QFrame(filesHeader);
    //filesIconFrame->setObjectName("filesIconFrame");
    //filesIconFrame->setFixedSize(iconSize + 8, iconSize + 8);  // padding
    //QHBoxLayout* filesIconLayout = new QHBoxLayout(filesIconFrame);
    //filesIconLayout->setContentsMargins(0, 0, 0, 0);
    //filesIconLayout->setAlignment(Qt::AlignCenter);

    //m_filesIcon = new QLabel(filesIconFrame);
    //m_filesIcon->setFixedSize(headerIconSize, headerIconSize);
    //m_filesIcon->setScaledContents(true);  // NO SCALING - pixmap size = label size
    //m_filesIcon->setPixmap(bookIcon("file.open").pixmap(headerIconSize, headerIconSize));
    //filesIconLayout->addWidget(m_filesIcon);

    m_filesTitle = new WrappingLabel(tr("Recent Books"), filesHeader);
    QFont filesTitleFont = m_filesTitle->font();
    filesTitleFont.setPointSize(COLUMN_TITLE_POINTS);
    filesTitleFont.setWeight(QFont::Medium);
    m_filesTitle->setFont(filesTitleFont);

    //filesHeaderLayout->addWidget(filesIconFrame);
    filesHeaderLayout->addWidget(m_filesTitle);
    filesHeaderLayout->addStretch();

    filesLayout->addWidget(filesHeader);

    // Files list container
    m_filesListWidget = new QWidget(m_recentFilesColumn);
    m_filesListLayout = new QVBoxLayout(m_filesListWidget);
    m_filesListLayout->setContentsMargins(0, 0, 0, 0);
    m_filesListLayout->setSpacing(4);
    // NOTE: Do NOT use setAlignment(Qt::AlignTop) here - it prevents cards from expanding vertically

    filesLayout->addWidget(m_filesListWidget);
    filesLayout->addStretch();

    // Add to grid layout with 50/50 split (row 0, columns 0, 1, 2)
    m_columnsGridLayout->addWidget(m_newsColumn, 0, 0);
    m_columnsGridLayout->addWidget(m_columnDivider, 0, 1);
    m_columnsGridLayout->addWidget(m_recentFilesColumn, 0, 2);

    return m_columnsWidget;
}

namespace {

/// @brief What the card of a recent book shows of the book
struct RecentBook {
    QString title;        ///< Title; empty: the name of the file
    QString author;       ///< Author; empty: unknown
    QString type;         ///< Name of the type; empty: a novel
    QString iconId;       ///< Icon of the type
    bool typeMissing = false;  ///< The program does not have the type: it is greyed out
    QString cardFolder;   ///< Folder of the book's card of its type, which has the SVG file of
                          ///< its icon where the program has none (core::PackageCard)
};

/// @brief The title of @p project on its card: a series by its name, else by the title of its
/// first volume, as the Navigator has it
QString titleOf(const core::BookProject& project)
{
    const bool named = project.books.size() > 1 && !project.series.trimmed().isEmpty();
    return (named ? project.series : project.books.first().title).trimmed();
}

/// @brief Read the card's data of the .klh file @p json, in the folder @p projectDir
///
/// A book of format 2 has its type in its package: the name in the program's language and the
/// icon, from the installed package or, where the program does not have it, from the book's
/// card of it. A file of the earlier format has its data in "document", and its genre names it.
RecentBook readRecentBook(const QJsonObject& json, const QString& projectDir)
{
    RecentBook recent;
    const core::ArtProvider& art = core::ArtProvider::getInstance();
    if (json.contains(QLatin1String("document"))) {
        const QJsonObject document = json.value(QLatin1String("document")).toObject();
        recent.title = document.value(QLatin1String("title")).toString();
        recent.author = document.value(QLatin1String("author")).toString();
        const QString genre = document.value(QLatin1String("genre")).toString().toLower();
        if (!genre.isEmpty()) {
            // The genre with a capital letter, as the earlier format named the book's type
            recent.type = genre.at(0).toUpper() + genre.mid(1);
        }
        recent.iconId = art.getGenreIconId(genre);
        return recent;
    }

    QStringList problems;
    const std::optional<core::BookProject> project = core::BookProject::fromJson(json, problems);
    if (!project) {
        recent.iconId = art.getGenreIconId(QString());
        return recent;
    }
    // Another book than the open one: the installed packages
    const core::BookTypeRegistry& registry =
        core::ProjectManager::installedBookTypes();
    const core::ProjectBook& book = project->books.first();
    recent.title = titleOf(*project);
    recent.author = book.author.trimmed();
    if (!project->type) {
        // The icon of a user project in the New Book window
        recent.type = typeNameOf(registry, *project);
        recent.iconId = QStringLiteral("template.empty");
        return recent;
    }
    if (const core::BookTypePackage* package = registry.package(project->type->id)) {
        recent.type = typeNameOf(registry, *project);
        recent.iconId = !package->icon.isEmpty() ? package->icon : art.getGenreIconId(book.genre);
        return recent;
    }
    // The program does not have the type: its name and its icon from the book's card of it, and
    // the book opens read-only
    const std::optional<core::PackageCard> card =
        core::PackageCards::read(projectDir, project->type->id);
    const QString typeName = card && !card->name.isEmpty()
                                 ? card->name.text(programLanguage())
                                 : project->type->id;
    //: The type of a book that opens read-only, as the program does not have it; %1: its name.
    //: In Polish: %1 (tylko do odczytu)
    recent.type = DashboardPanel::tr("%1 (read-only)").arg(typeName);
    recent.typeMissing = true;
    recent.iconId = card && !card->icon.isEmpty() ? card->icon : art.getGenreIconId(book.genre);
    recent.cardFolder = card ? card->directory : QString();
    return recent;
}

/// @brief Show the description of a book card, "author | type", after the properties of
/// @p label; a type the program does not have is greyed out with @p grey
void showCardDescription(QLabel* label, const QColor& grey)
{
    const QString author = label->property("author").toString();
    const QString type = label->property("bookType").toString();
    if (!label->property("typeMissing").toBool()) {
        label->setTextFormat(Qt::PlainText);
        label->setText(QStringLiteral("%1 | %2").arg(author, type));
        return;
    }
    label->setTextFormat(Qt::RichText);
    label->setText(QStringLiteral("%1 | <span style=\"color: %2;\">%3</span>")
                       .arg(author.toHtmlEscaped(), grey.name(), type.toHtmlEscaped()));
}

/// @brief The book of a recent file as its card shows it: what its .klh file says, the name of
/// the file for a title it does not have, an unknown author and a novel (as for a file that
/// is not a book's or cannot be read)
RecentBook recentBookOf(const QString& filePath)
{
    const QFileInfo fileInfo(filePath);
    RecentBook shown;
    shown.title = fileInfo.completeBaseName();
    shown.author = DashboardPanel::tr("Unknown Author");
    shown.type = DashboardPanel::tr("Novel");
    shown.iconId = core::ArtProvider::getInstance().getGenreIconId(QString());
    if (!fileInfo.exists() || !filePath.endsWith(".klh", Qt::CaseInsensitive)) {
        return shown;
    }
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return shown;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!doc.isObject()) {
        return shown;
    }
    const RecentBook recent = readRecentBook(doc.object(), fileInfo.absolutePath());
    if (!recent.title.isEmpty()) {
        shown.title = recent.title;
    }
    if (!recent.author.isEmpty()) {
        shown.author = recent.author;
    }
    if (!recent.type.isEmpty()) {
        shown.type = recent.type;
    }
    shown.iconId = recent.iconId;
    shown.typeMissing = recent.typeMissing;
    shown.cardFolder = recent.cardFolder;
    return shown;
}

/// @brief The margins of a column of the panel, around its layout
void setColumnMargins(const QWidget* column, const QMargins& margins)
{
    if (auto* layout = qobject_cast<QVBoxLayout*>(column->layout()); layout != nullptr) {
        layout->setContentsMargins(margins);
    }
}

} // namespace

QWidget* DashboardPanel::createRecentFileCard(const QString& filePath, QWidget* parent)
{
    // The data of the book, from its .klh file
    const auto [title, author, bookType, iconActionId, typeMissing, cardFolder] =
        recentBookOf(filePath);
    const QFileInfo fileInfo(filePath);
    const QString dateStr = fileInfo.exists()
                                ? fileInfo.lastModified().toString("yyyy-MM-dd hh:mm")
                                : tr("File not found");

    // Create clickable card
    auto* card = new ClickableCard(parent);
    card->setObjectName("recentFileCard");
    card->setProperty("filePath", filePath);

    // Set colors from current theme
    const auto& theme = core::ThemeManager::getInstance().getCurrentTheme();
    card->setHoverColor(theme.palette.alternateBase);
    // Card border needs good contrast but not overwhelming
    // Blend mid with text color (30% text) for better visibility in all themes
    const QColor borderColor = theme.palette.button;
    //int r = borderColor.red() * 0.7 + theme.palette.text.red() * 0.3;
    //int g = borderColor.green() * 0.7 + theme.palette.text.green() * 0.3;
    //int b = borderColor.blue() * 0.7 + theme.palette.text.blue() * 0.3;
    //card->setBorderColor(QColor(r, g, b));
    card->setBorderColor(borderColor);

    // The icon beside the texts, or above them in a narrow card
    auto* cardLayout = new DashboardCardLayout(card);

    // Book icon - use auto_stories from twotone style
    const int iconSize = getIconSize();
    auto* iconFrame = new QFrame(card);
    iconFrame->setObjectName("fileIconFrame");
    iconFrame->setFixedSize(iconSize + BOOK_ICON_PADDING, iconSize + BOOK_ICON_PADDING);
    auto* iconLayout = new QHBoxLayout(iconFrame);
    iconLayout->setContentsMargins(0, 0, 0, 0);
    iconLayout->setAlignment(Qt::AlignCenter);

    auto* iconLabel = new QLabel(iconFrame);
    iconLabel->setObjectName("cardBookIcon");  // Named for theme refresh
    iconLabel->setFixedSize(iconSize, iconSize);
    iconLabel->setScaledContents(false);  // NO SCALING - pixmap size = label size

    // The icon of the book's type, kept for the theme refresh
    iconLabel->setProperty("iconId", iconActionId);
    iconLabel->setProperty("typeMissing", typeMissing);
    iconLabel->setProperty("cardFolder", cardFolder);

    iconLabel->setPixmap(bookIconPixmap(iconLabel, iconSize));
    iconLayout->addWidget(iconLabel);

    cardLayout->addWidget(iconFrame);

    // Content - MUST be transparent for hover to work!
    auto* contentWidget = new QWidget(card);
    contentWidget->setStyleSheet("background: transparent;");
    // Allow content to expand to fit wrapped text
    contentWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    auto* contentLayout = new QVBoxLayout(contentWidget);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(2);

    // Title
    auto* titleLabel = new QLabel(title, contentWidget);
    titleLabel->setObjectName("cardTitle");
    titleLabel->setTextFormat(Qt::PlainText);
    titleLabel->setWordWrap(true);
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(BOOK_TITLE_POINTS);
    titleFont.setWeight(QFont::DemiBold);
    titleLabel->setFont(titleFont);

    // Description (author | type); applyThemeColors() shows it, a type the program does not
    // have greyed out
    auto* descLabel = new QLabel(contentWidget);
    descLabel->setObjectName("cardDescription");
    descLabel->setProperty("author", author);
    descLabel->setProperty("bookType", bookType);
    descLabel->setProperty("typeMissing", typeMissing);
    descLabel->setWordWrap(true);
    QFont descFont = descLabel->font();
    descFont.setPointSize(BOOK_DESCRIPTION_POINTS);
    descLabel->setFont(descFont);

    // Path - it wraps after its separators, and inside a name longer than the line
    QLabel* pathLabel = new PathLabel(filePath, contentWidget);
    pathLabel->setObjectName("cardPath");
    QFont pathFont = pathLabel->font();
    pathFont.setPointSize(BOOK_DETAIL_POINTS);
    pathLabel->setFont(pathFont);

    // Date
    auto* dateLabel = new QLabel(dateStr, contentWidget);
    dateLabel->setObjectName("cardDate");
    dateLabel->setWordWrap(true);
    QFont dateFont = dateLabel->font();
    dateFont.setPointSize(BOOK_DETAIL_POINTS);
    dateLabel->setFont(dateFont);

    contentLayout->addWidget(titleLabel);
    contentLayout->addWidget(descLabel);
    contentLayout->addWidget(pathLabel);
    contentLayout->addWidget(dateLabel);

    cardLayout->addWidget(contentWidget);

    // A small X takes the book off the list; its file stays on the disk
    auto* removeButton = new QToolButton(card);
    removeButton->setObjectName("recentBookRemove");
    removeButton->setAutoRaise(true);
    removeButton->setIconSize(QSize(REMOVE_ICON_SIZE, REMOVE_ICON_SIZE));
    removeButton->setIcon(
        core::ArtProvider::getInstance().getIcon("dock.close", core::IconContext::Button));
    removeButton->resize(removeButton->sizeHint());
    // The texts keep clear of it
    contentLayout->setContentsMargins(
        0, 0,
        std::max(0, removeButton->width() + CORNER_INSET + REMOVE_TEXT_GAP -
                        DashboardCardLayout::MARGIN),
        0);
    //: The tooltip of the X on the card of a recent book. In Polish: Usuń z listy ostatnich
    //: książek (plik zostanie na dysku)
    removeButton->setToolTip(tr("Remove from the recent books (the file stays on the disk)"));
    removeButton->setAccessibleName(removeButton->toolTip());
    connect(removeButton, &QToolButton::clicked, this, [filePath]() {
        core::Logger::getInstance().info("DashboardPanel: Recent book removed from the list: {}",
                                         filePath.toStdString());
        core::RecentBooksManager::getInstance().removeRecentFile(filePath);
    });
    card->setCornerButton(removeButton);

    // Set click handler
    card->setClickHandler([this, filePath]() {
        core::Logger::getInstance().info("DashboardPanel: Recent book clicked: {}", filePath.toStdString());
        openRecentBook(filePath);
    });

    // Store card reference for later
    m_fileCards.emplace_back(card, filePath);

    return card;
}

void DashboardPanel::updateRecentFilesList()
{
    // Clear existing cards
    m_fileCards.clear();
    gui::utils::clearLayout(m_filesListLayout);

    // Get recent files
    const QStringList recentFiles = core::RecentBooksManager::getInstance().getRecentFiles();

    if (recentFiles.isEmpty()) {
        auto* noFilesLabel = new QLabel(tr("No recent books."), m_filesListWidget);
        noFilesLabel->setObjectName("noItemsLabel");
        noFilesLabel->setWordWrap(true);
        QFont font = noFilesLabel->font();
        font.setItalic(true);
        noFilesLabel->setFont(font);
        noFilesLabel->setContentsMargins(EMPTY_COLUMN_PADDING, EMPTY_COLUMN_PADDING,
                                         EMPTY_COLUMN_PADDING, EMPTY_COLUMN_PADDING);
        m_filesListLayout->addWidget(noFilesLabel);
    } else {
        int count = 0;
        const int maxItems = getMaxItems();
        for (const QString& filePath : recentFiles) {
            if (count >= maxItems) {
                break;
            }
            QWidget* card = createRecentFileCard(filePath, m_filesListWidget);
            m_filesListLayout->addWidget(card);
            ++count;
        }
    }

    // Apply theme colors to new widgets
    applyThemeColors();
}

void DashboardPanel::populateNewsColumn()
{
    // Clear existing items
    gui::utils::clearLayout(m_newsListLayout);

    // Placeholder for news
    auto* noNewsLabel = new QLabel(tr("No news yet."), m_newsListWidget);
    noNewsLabel->setObjectName("noItemsLabel");
    noNewsLabel->setWordWrap(true);
    QFont font = noNewsLabel->font();
    font.setItalic(true);
    noNewsLabel->setFont(font);
    noNewsLabel->setContentsMargins(EMPTY_COLUMN_PADDING, EMPTY_COLUMN_PADDING,
                                    EMPTY_COLUMN_PADDING, EMPTY_COLUMN_PADDING);
    m_newsListLayout->addWidget(noNewsLabel);
}

void DashboardPanel::applyThemeColors()
{
    const auto& theme = core::ThemeManager::getInstance().getCurrentTheme();

    // Background color
    const QString bgColor = theme.palette.window.name();
    const QString bgCard = theme.palette.base.name();
    const QString bgHover = theme.palette.alternateBase.name();
    const QString borderColor = theme.palette.mid.name();
    const QString primaryColor = theme.colors.infoHeader.name();
    const QString textColor = theme.palette.windowText.name();
    // Muted texts: the color of the notes, readable on what each of them lies on (the
    // window, the shortcuts frame, a file card under the mouse)
    const QColor mutedOnWindow = SettingsPage::noteColorOn(theme.palette.window);
    const QString mutedColor = mutedOnWindow.name();
    const QString mutedOnFrame = SettingsPage::noteColorOn(theme.palette.base).name();
    const QString mutedOnCard =
        readableColor(mutedOnWindow, theme.palette.alternateBase, MIN_TEXT_CONTRAST).name();

    // Apply to scroll area
    m_scrollArea->setStyleSheet(QString("QScrollArea { background: %1; border: none; }").arg(bgColor));
    m_contentWidget->setStyleSheet(QString("background: %1;").arg(bgColor));

    // Title styling
    if (m_titleLabel != nullptr) {
        m_titleLabel->setStyleSheet(QString("color: %1;").arg(primaryColor));
    }

    // Tagline styling
    if (m_taglineLabel != nullptr) {
        m_taglineLabel->setStyleSheet(QString("color: %1;").arg(mutedColor));
    }

    // Shortcuts frame styling - uniform background for entire frame
    if (m_shortcutsFrame != nullptr) {
        m_shortcutsFrame->setStyleSheet(QString(
            "QFrame#shortcutsFrame { background: %1; border: 0px solid %2; border-radius: 0px; }"
            "QFrame#shortcutsFrame QLabel { background: transparent; }"
            "QFrame#shortcutsFrame QWidget { background: transparent; }"
        ).arg(bgCard, borderColor));
    }

    // Shortcuts title
    if (m_shortcutsTitleLabel != nullptr) {
        m_shortcutsTitleLabel->setStyleSheet(QString("color: %1; background: transparent;").arg(mutedOnFrame));
    }

    // Shortcut labels - ensure transparent background
    styleShortcutLabels();

    // Column divider - simple vertical line with explicit background color
    if (m_columnDivider != nullptr) {
        // Use palette.placeholderText - visible in both light and dark themes
        const QString dividerColor = theme.palette.placeholderText.name();
        m_columnDivider->setStyleSheet(QString("background-color: %1;").arg(dividerColor));
    }

    // Column titles
    if (m_newsTitle != nullptr) {
        m_newsTitle->setStyleSheet(QString("color: %1;").arg(textColor));
    }
    if (m_filesTitle != nullptr) {
        m_filesTitle->setStyleSheet(QString("color: %1;").arg(textColor));
    }
    styleIconFrames();
    styleFileCards(theme, textColor, mutedOnCard);

    // No items labels
    const QString noItemsStyle = QString("color: %1;").arg(mutedColor);
    const QList<QLabel*> noItemsLabels = findChildren<QLabel*>("noItemsLabel");
    for (auto* label : noItemsLabels) {
        label->setStyleSheet(noItemsStyle);
    }

    // Checkbox text - only its color, Qt draws the indicator
    if (m_autoLoadLabel != nullptr) {
        m_autoLoadLabel->setStyleSheet(QString("color: %1;").arg(textColor));
    }
    refreshIcons();
}

void DashboardPanel::styleIconFrames()
{
    // Icon frames - NO background, icons use theme colors directly
    const QString transparentFrameStyle = "background: transparent; border: none;";

    // Apply transparent style to all icon frames
    const QList<QFrame*> newsIconFrames = m_newsColumn->findChildren<QFrame*>("newsIconFrame");
    for (auto* frame : newsIconFrames) {
        frame->setStyleSheet(transparentFrameStyle);
    }

    const QList<QFrame*> filesIconFrames = m_recentFilesColumn->findChildren<QFrame*>(
        "filesIconFrame");
    for (auto* frame : filesIconFrames) {
        frame->setStyleSheet(transparentFrameStyle);
    }

    // File cards - all children must have transparent background for hover to work
    const QList<QFrame*> fileIconFrames = m_filesListWidget->findChildren<QFrame*>("fileIconFrame");
    for (auto* frame : fileIconFrames) {
        frame->setStyleSheet(transparentFrameStyle);
    }
}

void DashboardPanel::styleFileCards(const core::Theme& theme, const QString& textColor,
                                    const QString& mutedOnCard)
{
    // Update card border colors on theme change
    // Note: We iterate over m_fileCards instead of using findChildren<ClickableCard*>()
    // because ClickableCard is defined in this .cpp file without Q_OBJECT macro,
    // and findChildren requires MOC-generated metadata.
    // Card border: blend mid with text color (30% text) for better visibility
    const QColor cardBorderColor = theme.palette.midlight;
    //int br = cardBorderColor.red() * 0.7 + theme.palette.text.red() * 0.3;
    //int bg = cardBorderColor.green() * 0.7 + theme.palette.text.green() * 0.3;
    //int bb = cardBorderColor.blue() * 0.7 + theme.palette.text.blue() * 0.3;
    //QColor blendedBorderColor(br, bg, bb);
    for (const auto& cardPair : m_fileCards) {
        if (auto* card = static_cast<ClickableCard*>(cardPair.first)) {
            card->setHoverColor(theme.palette.alternateBase);
            card->setBorderColor(cardBorderColor);
        }
    }

    // Card text styling - ALL must have transparent background for hover to work!
    const QString cardTitleStyle = QString("color: %1; background: transparent;").arg(textColor);
    const QString cardDescStyle = QString("color: %1; background: transparent;").arg(mutedOnCard);
    const QString cardPathStyle = QString("color: %1; background: transparent;").arg(mutedOnCard);
    const QString cardDateStyle = QString("color: %1; background: transparent;").arg(mutedOnCard);

    const QList<QLabel*> titles = m_filesListWidget->findChildren<QLabel*>("cardTitle");
    for (auto* label : titles) {
        label->setStyleSheet(cardTitleStyle);
    }

    const QList<QLabel*> descs = m_filesListWidget->findChildren<QLabel*>("cardDescription");
    for (auto* label : descs) {
        label->setStyleSheet(cardDescStyle);
        showCardDescription(label, theme.palette.placeholderText);
    }

    const QList<QLabel*> paths = m_filesListWidget->findChildren<QLabel*>("cardPath");
    for (auto* label : paths) {
        label->setStyleSheet(cardPathStyle);
    }

    const QList<QLabel*> dates = m_filesListWidget->findChildren<QLabel*>("cardDate");
    for (auto* label : dates) {
        label->setStyleSheet(cardDateStyle);
    }
}

void DashboardPanel::refreshIcons()
{
    // Refresh icons with current theme colors using getThemedIcon API
    const int iconSize = getIconSize();

    // The column icons, in the icon colors as the book icons
    if (m_newsIcon != nullptr) {
        m_newsIcon->setPixmap(bookIcon("book.newChapter").pixmap(iconSize, iconSize));
    }

    if (m_filesIcon != nullptr) {
        m_filesIcon->setPixmap(bookIcon("file.open").pixmap(iconSize, iconSize));
    }

    // Refresh book icons in file cards; each label keeps the icon of its book's type
    const QList<QLabel*> bookIcons = m_filesListWidget->findChildren<QLabel*>("cardBookIcon");
    for (auto* iconLabel : bookIcons) {
        iconLabel->setPixmap(bookIconPixmap(iconLabel, iconSize));
    }
    for (auto* removeButton : m_filesListWidget->findChildren<QToolButton*>("recentBookRemove")) {
        removeButton->setIcon(
            core::ArtProvider::getInstance().getIcon("dock.close", core::IconContext::Button));
    }
}

QPixmap DashboardPanel::bookIconPixmap(const QLabel* label, int size)
{
    const QString iconId = label->property("iconId").toString();
    if (!label->property("typeMissing").toBool()) {
        return bookIcon(iconId).pixmap(size, size);
    }
    // A type the program does not have: its icon, from the program or from the book's card
    // of the type, greyed out
    core::PackageCard card;
    card.directory = label->property("cardFolder").toString();
    const QIcon icon = core::ArtProvider::getInstance().getPackageIcon(iconId, &card);
    return icon.pixmap(QSize(size, size), QIcon::Disabled);
}

QIcon DashboardPanel::bookIcon(const QString& actionId)
{
    // The icon colors of the toolbars, so the Dashboard has no colors of its own
    auto& artProvider = core::ArtProvider::getInstance();
    return artProvider.getThemedIcon(actionId, artProvider.getPrimaryColor(),
                                     artProvider.getSecondaryColor());
}

void DashboardPanel::refreshContent()
{
    auto& logger = core::Logger::getInstance();
    logger.debug("DashboardPanel::refreshContent called");

    // The card of the book being opened stays, with its spinner, until the book is open
    if (!m_openingPath.isEmpty()) {
        m_refreshWaits = true;
        return;
    }
    updateRecentFilesList();
}

void DashboardPanel::openRecentBook(const QString& filePath)
{
    if (!m_openingPath.isEmpty()) {
        return;
    }
    QWidget* card = nullptr;
    for (const auto& [each, path] : m_fileCards) {
        if (path == filePath) {
            card = each;
        }
    }
    m_openingPath = filePath;
    // The card darkened, with a spinner turning on it, while the book loads (test of 23.11),
    // on the screen before the loading keeps the program busy
    if (card != nullptr) {
        m_loading = new LoadingOverlay(card);
    }
    QTimer::singleShot(0, this, [this, self = QPointer<DashboardPanel>(this), filePath]() {
        emit openRecentBookRequested(filePath);
        // The Dashboard may be gone once the book is open
        if (self.isNull()) {
            return;
        }
        delete m_loading;
        m_openingPath.clear();
        if (m_refreshWaits) {
            m_refreshWaits = false;
            updateRecentFilesList();
        }
    });
}

void DashboardPanel::onThemeChanged()
{
    auto& logger = core::Logger::getInstance();
    logger.debug("DashboardPanel::onThemeChanged - applying new theme colors");

    applyThemeColors();
}

void DashboardPanel::onSettingsChanged()
{
    auto& logger = core::Logger::getInstance();
    logger.debug("DashboardPanel::onSettingsChanged - refreshing content with updated settings");

    // The auto-load checkbox follows its setting by itself (setupUI())

    // Update column visibility based on settings (News/Recent Files show/hide)
    updateColumnVisibility();

    // Refresh recent files list (if visible)
    if (m_showRecentFiles) {
        updateRecentFilesList();
    }
}

void DashboardPanel::onRecentFileClicked()
{
    // This slot is kept for compatibility but actual clicks are handled
    // by the click handler of each ClickableCard
}

void DashboardPanel::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);

    // On a low screen the logo leaves room for the shortcuts and the recent books
    if (m_headerLayout != nullptr) {
        m_headerLayout->setLargestLogo(
            static_cast<int>(event->size().height() * LOGO_SHARE_OF_HEIGHT));
    }

    // Check if we need to switch layout mode based on width threshold
    const bool shouldBeSingleColumn = event->size().width() < SINGLE_COLUMN_THRESHOLD;

    if (shouldBeSingleColumn != m_singleColumnMode) {
        m_singleColumnMode = shouldBeSingleColumn;
        reorganizeLayout(m_singleColumnMode);
    }
}

void DashboardPanel::reorganizeLayout(bool singleColumn)
{
    if (m_columnsGridLayout == nullptr || m_newsColumn == nullptr ||
        m_recentFilesColumn == nullptr || m_columnDivider == nullptr) {
        return;
    }

    auto& logger = core::Logger::getInstance();
    logger.debug("DashboardPanel::reorganizeLayout - switching to {} column mode",
                 singleColumn ? "single" : "dual");

    // One column under the other is as wide as its cards need at least (a panel narrower
    // than that scrolls sideways instead of cutting them off); two share the width equally
    const QSizePolicy::Policy columnWidth =
        singleColumn ? QSizePolicy::Preferred : QSizePolicy::Ignored;
    m_newsColumn->setSizePolicy(columnWidth, QSizePolicy::Preferred);
    m_recentFilesColumn->setSizePolicy(columnWidth, QSizePolicy::Preferred);

    // Remove all widgets from grid layout first
    m_columnsGridLayout->removeWidget(m_newsColumn);
    m_columnsGridLayout->removeWidget(m_columnDivider);
    m_columnsGridLayout->removeWidget(m_recentFilesColumn);

    if (singleColumn) {
        showOneColumn();
    } else {
        showTwoColumns();
    }
}

void DashboardPanel::showOneColumn()
{
    // News on row 0, Files on row 1, without the divider; the column uses the full width, the
    // rows their natural height
    m_columnDivider->hide();
    m_columnsGridLayout->setColumnStretch(0, 1);
    m_columnsGridLayout->setColumnStretch(1, 0);
    m_columnsGridLayout->setColumnStretch(2, 0);
    m_columnsGridLayout->setRowStretch(0, 0);
    m_columnsGridLayout->setRowStretch(1, 0);
    m_columnsGridLayout->setVerticalSpacing(COLUMNS_GAP);
    setColumnMargins(m_newsColumn, QMargins());
    setColumnMargins(m_recentFilesColumn, QMargins());
    m_columnsGridLayout->addWidget(m_newsColumn, 0, 0);
    m_columnsGridLayout->addWidget(m_recentFilesColumn, 1, 0);
}

void DashboardPanel::showTwoColumns()
{
    // News left, the divider in the middle (only when both columns are visible), Files right;
    // the visible columns share the width
    m_columnDivider->setVisible(m_showNews && m_showRecentFiles);
    m_columnsGridLayout->setColumnStretch(0, m_showNews ? 1 : 0);
    m_columnsGridLayout->setColumnStretch(1, 0);
    m_columnsGridLayout->setColumnStretch(2, m_showRecentFiles ? 1 : 0);
    m_columnsGridLayout->setRowStretch(0, 0);
    m_columnsGridLayout->setRowStretch(1, 0);
    m_columnsGridLayout->setVerticalSpacing(0);
    setColumnMargins(m_newsColumn, QMargins(0, 0, COLUMNS_GAP, 0));
    setColumnMargins(m_recentFilesColumn, QMargins(COLUMNS_GAP, 0, 0, 0));
    m_columnsGridLayout->addWidget(m_newsColumn, 0, 0);
    m_columnsGridLayout->addWidget(m_columnDivider, 0, 1);
    m_columnsGridLayout->addWidget(m_recentFilesColumn, 0, 2);
}

bool DashboardPanel::eventFilter(QObject* watched, QEvent* event)
{
    // A click on the checkbox's text changes it, as on the text of a QCheckBox
    if (watched == m_autoLoadLabel && event->type() == QEvent::MouseButtonRelease) {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton &&
            m_autoLoadLabel->rect().contains(mouse->position().toPoint())) {
            m_autoLoadCheckbox->click();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void DashboardPanel::updateColumnVisibility()
{
    auto& logger = core::Logger::getInstance();
    auto& settings = core::SettingsManager::getInstance();

    // Read visibility settings from SettingsManager
    const bool showNews = settings.get<bool>("dashboard.showKalahariNews");
    const bool showRecentFiles = settings.get<bool>("dashboard.showRecentFiles");

    // Check if visibility changed
    const bool visibilityChanged = (showNews != m_showNews) ||
                                   (showRecentFiles != m_showRecentFiles);

    if (!visibilityChanged) {
        logger.debug("DashboardPanel::updateColumnVisibility - no visibility change");
        return;
    }

    // Update stored state
    m_showNews = showNews;
    m_showRecentFiles = showRecentFiles;

    logger.info("DashboardPanel::updateColumnVisibility - showNews={}, showRecentFiles={}",
                m_showNews, m_showRecentFiles);

    // Update column visibility
    if (m_newsColumn != nullptr) {
        m_newsColumn->setVisible(m_showNews);
    }
    if (m_recentFilesColumn != nullptr) {
        m_recentFilesColumn->setVisible(m_showRecentFiles);
    }

    // Update divider visibility:
    // - Show divider only when BOTH columns are visible AND we're in dual column mode
    // - Hide divider when only one column visible, or in single column mode
    if (m_columnDivider != nullptr) {
        bool showDivider = m_showNews && m_showRecentFiles && !m_singleColumnMode;
        m_columnDivider->setVisible(showDivider);
        logger.debug("DashboardPanel: Divider visibility set to {}", showDivider);
    }

    // Adjust grid layout column stretch based on visibility
    if (m_columnsGridLayout != nullptr) {
        // When both visible: equal stretch (1:0:1)
        // When only news visible: news gets all stretch (1:0:0)
        // When only recent files visible: files gets all stretch (0:0:1)
        // When neither visible: no stretch needed (0:0:0)
        const int newsStretch = m_showNews ? 1 : 0;
        const int filesStretch = m_showRecentFiles ? 1 : 0;

        m_columnsGridLayout->setColumnStretch(0, newsStretch);
        m_columnsGridLayout->setColumnStretch(1, 0);  // Divider always fixed
        m_columnsGridLayout->setColumnStretch(2, filesStretch);
    }
}


QPixmap DashboardPanel::loadThemedIcon(const QString& actionId)
{
    // Load icon using getThemedIcon API with default theme colors
    const QIcon icon = core::ArtProvider::getInstance().getThemedIcon(actionId);
    const int iconSize = getIconSize();
    return icon.pixmap(iconSize, iconSize);
}

int DashboardPanel::getMaxItems()
{
    const int maxItems = core::SettingsManager::getInstance().get<int>("dashboard.maxItems");
    return std::clamp(maxItems, MIN_ITEMS, MAX_ITEMS);
}

int DashboardPanel::getIconSize()
{
    const int iconSize = core::SettingsManager::getInstance().get<int>("dashboard.iconSize");
    return std::clamp(iconSize, MIN_ICON_SIZE, MAX_ICON_SIZE);
}

} // namespace kalahari::gui
