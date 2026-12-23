// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_dialog.cpp
/// @brief The base of the program's own dialogs: one look for all of them

#include "kalahari/gui/dialogs/kalahari_dialog.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/gui/utils/access_keys.h"
#include "kalahari/gui/widgets/fitting_scroll_area.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QShowEvent>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <functional>
#include <utility>

namespace kalahari::gui::dialogs {

namespace {

constexpr int MARGIN = 20;                ///< Around the heading and around the content
constexpr int SPACING = 12;               ///< Between the parts of the content
constexpr int LABEL_SPACING = 4;          ///< Between a label and its field, a title and its sentence
constexpr int COMPACT_MARGIN = 8;         ///< Above and below a compact heading
constexpr int LINE_HEIGHT = 1;            ///< Of the line under the heading
constexpr int MINIMUM_WIDTH = 460;        ///< Room for a title in a field
constexpr qreal TITLE_SCALE = 1.3;        ///< Size of the heading's title against the dialog's font
constexpr qreal COMPACT_TITLE_SCALE = 1.1;

/// @brief How the gears open the Settings dialog (KalahariDialog::setSettingsOpener())
std::function<void(QWidget*, const QString&)>& settingsOpener()
{
    static std::function<void(QWidget*, const QString&)> opener;
    return opener;
}

} // anonymous namespace

void KalahariDialog::setSettingsOpener(std::function<void(QWidget*, const QString&)> opener)
{
    settingsOpener() = std::move(opener);
}

bool KalahariDialog::openSettings(QWidget* over, const QString& page)
{
    if (!settingsOpener()) {
        return false;
    }
    settingsOpener()(over, page);
    return true;
}

KalahariDialog::KalahariDialog(QWidget* parent)
    : QDialog(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    // At least this wide, and as wide as the buttons need: a minimum of the window's own would
    // let the layout squeeze them
    layout->addStrut(MINIMUM_WIDTH);

    // Heading: on the background of text fields, with a line under it
    m_heading = new QFrame(this);
    m_heading->setObjectName(QStringLiteral("kalahariDialogHeading"));
    m_heading->setAutoFillBackground(true);
    m_heading->setBackgroundRole(QPalette::Base);
    m_headingLayout = new QHBoxLayout(m_heading);
    m_headingLayout->setSpacing(SPACING + LABEL_SPACING);

    m_iconLabel = new QLabel(m_heading);
    m_iconLabel->hide();
    m_headingLayout->addWidget(m_iconLabel, 0, Qt::AlignTop);

    // Both texts in the color of text in fields: the description is read, not skimmed
    auto* headingTexts = new QVBoxLayout();
    headingTexts->setSpacing(LABEL_SPACING);
    m_titleLabel = new QLabel(m_heading);
    m_titleLabel->setTextFormat(Qt::PlainText);
    m_titleLabel->setWordWrap(true);
    m_titleLabel->setForegroundRole(QPalette::Text);
    headingTexts->addWidget(m_titleLabel);

    m_descriptionLabel = new QLabel(m_heading);
    m_descriptionLabel->setTextFormat(Qt::PlainText);
    m_descriptionLabel->setWordWrap(true);
    m_descriptionLabel->setForegroundRole(QPalette::Text);
    m_descriptionLabel->hide();
    headingTexts->addWidget(m_descriptionLabel);
    m_headingLayout->addLayout(headingTexts, 1);
    layout->addWidget(m_heading);

    auto* line = new QFrame(this);
    line->setFixedHeight(LINE_HEIGHT);
    line->setAutoFillBackground(true);
    line->setBackgroundRole(QPalette::Mid);
    layout->addWidget(line);

    // Content, which gets the room of a resized dialog, then the buttons
    auto* body = new QVBoxLayout();
    body->setContentsMargins(MARGIN, MARGIN, MARGIN, MARGIN);
    body->setSpacing(MARGIN);
    auto* content = new QWidget();
    m_contentLayout = new QVBoxLayout(content);
    m_contentLayout->setContentsMargins(0, 0, 0, 0);
    m_contentLayout->setSpacing(SPACING);
    m_contentArea = new FittingScrollArea(content, this);
    m_contentArea->viewport()->setAutoFillBackground(false);
    body->addWidget(m_contentArea, 1);

    m_buttonBox = new QDialogButtonBox(this);
    m_acceptButton = m_buttonBox->addButton(tr("OK"), QDialogButtonBox::AcceptRole);
    m_cancelButton = m_buttonBox->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
    m_applyButton = m_buttonBox->addButton(tr("Apply"), QDialogButtonBox::ApplyRole);
    m_applyButton->hide();
    m_acceptButton->setDefault(true);
    connect(m_buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_applyButton, &QPushButton::clicked, this, &KalahariDialog::applyClicked);
    // Buttons that do not close the dialog go at the left end, the button box on the rest
    auto* buttonRow = new QHBoxLayout();
    m_sideButtonLayout = new QHBoxLayout();
    buttonRow->addLayout(m_sideButtonLayout);
    buttonRow->addWidget(m_buttonBox, 1);
    body->addLayout(buttonRow);
    layout->addLayout(body);

    updateHeadingStyle();

    // New icon colors or sizes (a change of theme or icon settings) redraw the icon
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged,
            this, &KalahariDialog::updateHeadingIcon);
}

void KalahariDialog::setHeading(const QString& title, const QString& description)
{
    setWindowTitle(title);
    m_titleLabel->setText(title);
    m_descriptionLabel->setText(description);
    m_descriptionLabel->setVisible(!description.isEmpty());
}

QString KalahariDialog::headingDescription() const
{
    return m_descriptionLabel->text();
}

void KalahariDialog::setHeadingIcon(const QString& iconId)
{
    m_iconId = iconId;
    updateHeadingIcon();
}

void KalahariDialog::setCompactHeading(bool compact)
{
    m_compactHeading = compact;
    updateHeadingStyle();
}

void KalahariDialog::addField(const QString& label, QWidget* field)
{
    auto* fieldLabel = new QLabel(label, this);
    fieldLabel->setTextFormat(Qt::PlainText);
    setLabelOf(fieldLabel, field);

    auto* fieldLayout = new QVBoxLayout();
    fieldLayout->setSpacing(LABEL_SPACING);
    fieldLayout->addWidget(fieldLabel);
    fieldLayout->addWidget(field);
    m_contentLayout->addLayout(fieldLayout);
}

QToolButton* KalahariDialog::addSettingsButton(const QString& page, const QString& toolTip)
{
    if (!settingsOpener()) {
        return nullptr;
    }
    m_settingsButton = new QToolButton(m_heading);
    m_settingsButton->setAutoRaise(true);
    m_settingsButton->setToolTip(toolTip);
    m_settingsButton->setAccessibleName(toolTip);
    m_settingsButton->setFocusPolicy(Qt::StrongFocus);  // also from the keyboard
    m_headingLayout->addWidget(m_settingsButton, 0, Qt::AlignTop);
    connect(m_settingsButton, &QToolButton::clicked, this, [this, page]() {
        if (settingsOpener()) {
            settingsOpener()(this, page);
        }
    });
    updateHeadingIcon();
    return m_settingsButton;
}

void KalahariDialog::addHeadingWidget(QWidget* widget, bool beforeTitle)
{
    widget->setParent(m_heading);
    if (beforeTitle) {
        // After the icon, which a heading with a widget of its own before the title has not
        m_headingLayout->insertWidget(1, widget, 0, Qt::AlignVCenter);
    } else {
        m_headingLayout->addWidget(widget, 0, Qt::AlignVCenter);
    }
}

QPushButton* KalahariDialog::addSideButton(const QString& text)
{
    auto* button = new QPushButton(text, this);
    button->setAutoDefault(false);
    m_sideButtonLayout->addWidget(button);
    return button;
}

void KalahariDialog::addSideWidget(QWidget* widget)
{
    widget->setParent(this);
    m_sideButtonLayout->addWidget(widget);
}

void KalahariDialog::setAcceptText(const QString& text)
{
    m_acceptButton->setText(text);
}

void KalahariDialog::setApplyButtonVisible(bool visible)
{
    m_applyButton->setVisible(visible);
}

QSize KalahariDialog::sizeHint() const
{
    // The plain hint is narrower than the minimum width, and its height is for that
    // width: wrapped heading texts take more lines there, which would leave a gap
    // above the buttons of the wider dialog
    // The content's own wrapped texts are measured at its own, narrower hint: at the
    // dialog's width they take fewer lines
    QSize hint = QDialog::sizeHint().expandedTo(minimumSize());
    const int height = layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(hint.width())
                                                     : hint.height();
    const int contentWidth = hint.width() - (2 * MARGIN);
    hint.setHeight(height - m_contentArea->sizeHint().height() +
                   m_contentArea->contentHeightForWidth(contentWidth));
    return hint;
}

void KalahariDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    if (event->spontaneous()) {
        return;
    }
    // A dialog that was not given a size gets all its content asks for, where Qt would
    // stop at two thirds of the screen
    fitToScreen(testAttribute(Qt::WA_Resized) ? size() : sizeHint());
}

void KalahariDialog::fitToScreen(const QSize& wanted)
{
    // Content that changed just now (e.g. details hidden) has not told the area yet, and
    // the dialog would keep the minimum size of the old content
    m_contentArea->updateGeometry();
    layout()->activate();
    resizeOnScreen(wanted);
}

void KalahariDialog::growForContent()
{
    QTimer::singleShot(0, this, [this]() {
        if (isVisible()) {
            QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
            fitToScreen(sizeHint().expandedTo(size()));
        }
    });
}

void KalahariDialog::resizeOnScreen(const QSize& wanted)
{
    const QScreen* screen = this->screen();
    if (screen == nullptr) {
        resize(wanted);
        return;
    }
    // Room for the window's title bar and border, which the system adds around it
    const QRect available = screen->availableGeometry() - frameMargins();

    const QSize fitting = wanted.boundedTo(available.size()).expandedTo(minimumSize());
    if (fitting != size()) {
        resize(fitting);
    }
    QRect placed = geometry();
    placed.moveLeft(std::clamp(placed.left(), available.left(),
                               std::max(available.left(), available.right() - placed.width() + 1)));
    placed.moveTop(std::clamp(placed.top(), available.top(),
                              std::max(available.top(), available.bottom() - placed.height() + 1)));
    if (placed.topLeft() != geometry().topLeft()) {
        move(placed.topLeft() - (geometry().topLeft() - pos()));
    }
}

QMargins KalahariDialog::frameMargins() const
{
    // The system knows its frame once the window exists (a title bar of about 31 px and a
    // border of 8 px on Windows); before that, or without a frame, the style's guess
    const QWindow* window = windowHandle();
    if (window != nullptr) {
        const QMargins margins = window->frameMargins();
        if (!margins.isNull()) {
            return margins;
        }
    }
    const int border = style()->pixelMetric(QStyle::PM_DefaultFrameWidth, nullptr, this);
    const int titleBar = style()->pixelMetric(QStyle::PM_TitleBarHeight, nullptr, this);
    return {border, titleBar + border, border, border};
}

QSize KalahariDialog::withHeading(const QSize& size) const
{
    // The heading's texts wrap: at the width of the dialog they take the lines they will have
    const int heading = m_heading->hasHeightForWidth() ? m_heading->heightForWidth(size.width())
                                                       : m_heading->sizeHint().height();
    return {size.width(), size.height() + heading + LINE_HEIGHT};
}

void KalahariDialog::updateHeadingStyle()
{
    const int margin = m_compactHeading ? COMPACT_MARGIN : MARGIN;
    m_headingLayout->setContentsMargins(MARGIN, margin, MARGIN, margin);

    QFont titleFont = font();
    titleFont.setPointSizeF(titleFont.pointSizeF() *
                            (m_compactHeading ? COMPACT_TITLE_SCALE : TITLE_SCALE));
    titleFont.setWeight(QFont::DemiBold);
    m_titleLabel->setFont(titleFont);

    updateHeadingIcon();
}

void KalahariDialog::updateHeadingIcon()
{
    // The gear, in the colors and the size of the panels' gears
    if (m_settingsButton != nullptr) {
        m_settingsButton->setIcon(core::ArtProvider::getInstance().getIcon(
            QStringLiteral("dock.settings"), core::IconContext::Panel));
    }

    if (m_iconId.isEmpty()) {
        m_iconLabel->clear();
        m_iconLabel->hide();
        return;
    }

    auto& artProvider = core::ArtProvider::getInstance();
    const core::IconContext context =
        m_compactHeading ? core::IconContext::Panel : core::IconContext::Dialog;
    const int size = artProvider.getIconSize(context);
    const QIcon icon = artProvider.getIcon(m_iconId, context);
    // No gap before the title when the icon is not there (e.g. before the icons are
    // registered at startup)
    m_iconLabel->setPixmap(icon.pixmap(QSize(size, size), devicePixelRatioF()));
    m_iconLabel->setVisible(!icon.isNull());
}

} // namespace kalahari::gui::dialogs
