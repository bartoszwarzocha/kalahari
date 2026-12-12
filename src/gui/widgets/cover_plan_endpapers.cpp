// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file cover_plan_endpapers.cpp
/// @brief The plan of the cover: the endpapers - a spread of an endpaper (EndpaperSpread) and
/// its settings, its fill, picture, pattern and colors

#include "kalahari/core/art_provider.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/dialogs/color_dialog.h"
#include "kalahari/gui/material_file.h"
#include "kalahari/gui/widgets/cover_plan.h"
#include "kalahari/gui/widgets/flow_layout.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <optional>
#include <span>
#include <utility>

namespace kalahari::gui {

namespace {

using core::Endpaper;

/// Size of the button of a pattern, and of the cells of the pattern on it
constexpr int PATTERN_BUTTON = 38;
constexpr int PATTERN_BUTTON_CELL = 12;

/// Size of the picture of a color on its button
constexpr int SWATCH_WIDTH = 30;
constexpr int SWATCH_HEIGHT = 18;

/// The width a spread asks for, and the most it takes; its height is three fourths of it
constexpr int SPREAD_WIDTH = 330;
constexpr int SPREAD_MAX_WIDTH = 420;

/// The cells of a pattern across a spread: a cell is a part of its width (22 of 400)
constexpr double PATTERN_CELL_PART = 22.0 / 400.0;

/// The width of the fold between the pages of a spread, and how dark its middle is (of 255)
constexpr double FOLD_WIDTH = 18.0;
constexpr int FOLD_ALPHA = 56;

/// The marks of the patterns, in parts of a cell: a stripe, the line of the grid and of the
/// waves, a diagonal line and the radius of a dot
constexpr double STRIPE_PART = 0.4;
constexpr double LINE_PART = 0.08;
constexpr double DIAGONAL_PART = 0.12;
constexpr double DOT_PART = 0.18;

/// The darkest place of the shadow of the fold: in its middle
constexpr double FOLD_DARKEST = 0.5;

/// The small text of the plan, against the font of the program
constexpr double SMALL_TEXT = 0.9;

/// The endpapers: the room between the two, and between a spread and its settings
constexpr int ENDPAPERS_SPACING = 14;
constexpr int ENDPAPER_ROW_SPACING = 12;

/// The settings of an endpaper: their frame's margins and the room between their rows
constexpr int SETTINGS_MARGIN_X = 10;
constexpr int SETTINGS_MARGIN_Y = 8;
constexpr int SETTINGS_SPACING = 6;

/// The list of the pictures of an endpaper: the characters it shows at least
constexpr int PICTURE_CHARACTERS = 16;

/// The room around the icon of the button of a pattern
constexpr int PATTERN_ICON_ROOM = 6;

/// The room between the colors of a pattern
constexpr int COLORS_SPACING = 10;

/// The largest the picture of an endpaper is read for its spread
constexpr int ENDPAPER_PICTURE_SIZE = 1600;

/// The color "#RRGGBB" @p text, else @p fallback
QColor colorOrTheme(const QString& text, const char* themeKey, const QColor& fallback) {
    const QColor own(text);
    if (!text.isEmpty() && own.isValid()) {
        return own;
    }
    return core::ThemeManager::getInstance().editorColor(themeKey, fallback);
}

/// One cell of @p pattern, @p cell pixels large: the ink on the paper
QImage patternCell(const QString& pattern, const QColor& ink, const QColor& paper, int cell) {
    const int size = std::max(4, cell);
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(paper);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal s = size;
    const qreal h = s / 2;
    const auto pen = [&ink, s](qreal part) {
        QPen line(ink);
        line.setWidthF(std::max(1.0, s * part));
        line.setCapStyle(Qt::FlatCap);
        return line;
    };
    if (pattern == QLatin1String(Endpaper::STRIPES)) {
        painter.fillRect(QRectF(0, 0, s * STRIPE_PART, s), ink);
    } else if (pattern == QLatin1String(Endpaper::GRID)) {
        painter.setPen(pen(LINE_PART));
        painter.drawLine(QPointF(0, 0), QPointF(s, 0));
        painter.drawLine(QPointF(0, 0), QPointF(0, s));
    } else if (pattern == QLatin1String(Endpaper::DIAGONAL)) {
        painter.setPen(pen(DIAGONAL_PART));
        painter.drawLine(QPointF(0, s), QPointF(s, 0));
        painter.drawLine(QPointF(-h, h), QPointF(h, -h));
        painter.drawLine(QPointF(h, s + h), QPointF(s + h, h));
    } else if (pattern == QLatin1String(Endpaper::CHECKER)) {
        painter.fillRect(QRectF(0, 0, h, h), ink);
        painter.fillRect(QRectF(h, h, h, h), ink);
    } else if (pattern == QLatin1String(Endpaper::WAVES)) {
        QPainterPath wave(QPointF(0, h));
        wave.quadTo(QPointF(s / 4, s / 4), QPointF(h, h));
        wave.quadTo(QPointF(s * 3 / 4, s * 3 / 4), QPointF(s, h));
        painter.setPen(pen(LINE_PART));
        painter.drawPath(wave);
    } else {
        painter.setPen(Qt::NoPen);
        painter.setBrush(ink);
        painter.drawEllipse(QPointF(h, h), s * DOT_PART, s * DOT_PART);
    }
    return image;
}

/// Fill @p area with the cells of @p pattern, from its corner
void fillPattern(QPainter& painter, const QRect& area, const QString& pattern, const QColor& ink,
                 const QColor& paper, int cell) {
    QBrush brush(patternCell(pattern, ink, paper, cell));
    brush.setTransform(QTransform::fromTranslate(area.left(), area.top()));
    painter.fillRect(area, brush);
}

/// The picture of @p color on its button
QIcon swatchIcon(const QColor& color, const QColor& border) {
    QPixmap pixmap(SWATCH_WIDTH, SWATCH_HEIGHT);
    pixmap.fill(color);
    QPainter painter(&pixmap);
    painter.setPen(border);
    painter.drawRect(pixmap.rect().adjusted(0, 0, -1, -1));
    return {pixmap};
}

/// Add the heading of group @p group to @p box: an item in bold that cannot be chosen
void addGroupHeading(QComboBox* box, const QString& group) {
    box->addItem(group);
    const auto* model = qobject_cast<QStandardItemModel*>(box->model());
    if (model == nullptr) {
        return;
    }
    QStandardItem* heading = model->item(model->rowCount() - 1);
    heading->setFlags(Qt::NoItemFlags);
    QFont bold = box->font();
    bold.setBold(true);
    heading->setFont(bold);
}

}  // namespace

// =============================================================================
// A spread of an endpaper
// =============================================================================

EndpaperSpread::EndpaperSpread(QWidget* parent)
    : QWidget(parent) {
    setFocusPolicy(Qt::StrongFocus);
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    setMinimumWidth(SPREAD_WIDTH / 2);
    setMaximumWidth(SPREAD_MAX_WIDTH);
}

void EndpaperSpread::setEndpaper(const core::Endpaper& endpaper, const QImage& picture) {
    m_endpaper = endpaper;
    m_picture = picture;
    update();
}

void EndpaperSpread::setCurrent(bool current) {
    if (m_current != current) {
        m_current = current;
        update();
    }
}

int EndpaperSpread::heightForWidth(int width) const {
    return width * 3 / 4;
}

QSize EndpaperSpread::sizeHint() const {
    return {SPREAD_WIDTH, heightForWidth(SPREAD_WIDTH)};
}

void EndpaperSpread::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QPalette& colors = palette();
    const QRect area = rect().adjusted(1, 1, -1, -1);
    const QString& fill = m_endpaper.fill;
    const bool picture =
        fill == QLatin1String(Endpaper::PICTURE) || fill == QLatin1String(Endpaper::TILE);
    if (picture && m_picture.isNull()) {
        // No picture yet, or one that cannot be read
        painter.fillRect(area, CoverPlan::blankColor());
        painter.setPen(colors.color(QPalette::PlaceholderText));
        //: On the spread of an endpaper filled with a picture that is not chosen or cannot be
        //: read. In Polish: Brak obrazu
        painter.drawText(area, Qt::AlignCenter | Qt::TextWordWrap, CoverPlan::tr("No picture"));
    } else if (fill == QLatin1String(Endpaper::PICTURE)) {
        // One picture over both pages, cut to the shape of the spread
        const QSize scaled = m_picture.size().scaled(area.size(), Qt::KeepAspectRatioByExpanding);
        const QRect target(area.center().x() - (scaled.width() / 2),
                           area.center().y() - (scaled.height() / 2), scaled.width(),
                           scaled.height());
        painter.save();
        painter.setClipRect(area);
        painter.drawImage(target, m_picture);
        painter.restore();
    } else if (fill == QLatin1String(Endpaper::TILE)) {
        // The picture as wide as its part of a page, repeated like a wallpaper
        const int width =
            std::max(4, area.width() / 2 * std::clamp(m_endpaper.scale, Endpaper::MIN_SCALE,
                                                      Endpaper::MAX_SCALE) / 100);
        const int height = std::max(
            1, static_cast<int>(static_cast<qint64>(width) * m_picture.height() /
                                std::max(1, m_picture.width())));
        QBrush brush(m_picture.scaled(width, height, Qt::IgnoreAspectRatio,
                                      Qt::SmoothTransformation));
        brush.setTransform(QTransform::fromTranslate(area.left(), area.top()));
        painter.fillRect(area, brush);
    } else if (fill == QLatin1String(Endpaper::PATTERN)) {
        fillPattern(painter, area, m_endpaper.shownPattern(),
                    CoverPlan::patternColorOf(m_endpaper), CoverPlan::paperColorOf(m_endpaper),
                    static_cast<int>(area.width() * PATTERN_CELL_PART));
    } else if (fill == QLatin1String(Endpaper::COLOR)) {
        painter.fillRect(area, CoverPlan::colorOf(m_endpaper));
    } else {
        painter.fillRect(area, CoverPlan::blankColor());
    }

    // The fold between the pasted page and the free leaf
    QColor shadow = colors.color(QPalette::Shadow);
    QColor clear = shadow;
    clear.setAlpha(0);
    shadow.setAlpha(FOLD_ALPHA);
    const qreal middle = area.center().x() + 0.5;
    QLinearGradient fold(middle - (FOLD_WIDTH / 2), 0, middle + (FOLD_WIDTH / 2), 0);
    fold.setColorAt(0, clear);
    fold.setColorAt(FOLD_DARKEST, shadow);
    fold.setColorAt(1, clear);
    painter.fillRect(QRectF(middle - (FOLD_WIDTH / 2), area.top(), FOLD_WIDTH, area.height()),
                     fold);

    const bool marked = m_current || hasFocus();
    QPen border(marked ? colors.color(QPalette::Highlight) : colors.color(QPalette::Mid));
    border.setWidth(marked ? 2 : 1);
    painter.setPen(border);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(marked ? rect().adjusted(1, 1, -1, -1) : rect().adjusted(0, 0, -1, -1));
}

void EndpaperSpread::mousePressEvent(QMouseEvent* event) {
    setFocus(Qt::MouseFocusReason);
    if (event->button() == Qt::LeftButton) {
        emit clicked();
    }
    QWidget::mousePressEvent(event);
}

void EndpaperSpread::focusInEvent(QFocusEvent* event) {
    QWidget::focusInEvent(event);
    update();
}

void EndpaperSpread::focusOutEvent(QFocusEvent* event) {
    QWidget::focusOutEvent(event);
    update();
}

void CoverPlan::addEndpaperSheet(QVBoxLayout* layout) {
    // The endpapers: each spread with its settings
    m_endpaperSheet = new QWidget(this);
    m_endpaperSheet->setObjectName(QStringLiteral("coverPlanEndpaperSheet"));
    auto* endpapersLayout = new QVBoxLayout(m_endpaperSheet);
    endpapersLayout->setContentsMargins(0, 0, 0, 0);
    endpapersLayout->setSpacing(ENDPAPERS_SPACING);
    endpapersLayout->addWidget(newEndpaperRow(QString::fromLatin1(FRONT_ENDPAPER)));
    endpapersLayout->addWidget(newEndpaperRow(QString::fromLatin1(BACK_ENDPAPER)));
    endpapersLayout->addStretch();
    layout->addWidget(m_endpaperSheet, 1);
}

QWidget* CoverPlan::newEndpaperRow(const QString& side) {
    auto* row = new QWidget(m_endpaperSheet);
    row->setObjectName(QStringLiteral("coverPlanEndpaper_") + side);
    auto* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(ENDPAPER_ROW_SPACING);
    // The spread: its name and where it is, the two pages; its settings beside it
    rowLayout->addWidget(newEndpaperSpread(side, row), 1);
    addEndpaperSettings(side, row);
    connectEndpaperControls(side);
    return row;
}

QWidget* CoverPlan::newEndpaperSpread(const QString& side, QWidget* row) {
    const bool front = side == QLatin1String(FRONT_ENDPAPER);
    EndpaperControls& controls = controlsOf(side);
    auto* spreadColumn = new QWidget(row);
    auto* spreadLayout = new QVBoxLayout(spreadColumn);
    spreadLayout->setContentsMargins(0, 0, 0, 0);
    spreadLayout->setSpacing(4);
    auto* heading = new QLabel(spreadColumn);
    heading->setWordWrap(true);
    const QString name = front
                             //: The endpaper between the cover and the first page. In Polish:
                             //: Wyklejka przednia
                             ? tr("Front endpaper")
                             //: The endpaper between the last page and the cover. In Polish:
                             //: Wyklejka tylna
                             : tr("Back endpaper");
    const QString where = front
                              //: Where the front endpaper is. In Polish: między okładką a
                              //: pierwszą stroną
                              ? tr("between the cover and the first page")
                              //: Where the back endpaper is. In Polish: między ostatnią stroną a
                              //: okładką
                              : tr("between the last page and the cover");
    heading->setText(QStringLiteral("<b>%1</b> &nbsp;<small>%2</small>")
                         .arg(name.toHtmlEscaped(), where.toHtmlEscaped()));
    spreadLayout->addWidget(heading);
    controls.spread = new EndpaperSpread(spreadColumn);
    controls.spread->setObjectName(QStringLiteral("coverPlanSpread_") + side);
    controls.spread->setAccessibleName(name);
    controls.spread->installEventFilter(this);
    spreadLayout->addWidget(controls.spread);
    spreadLayout->addWidget(newEndpaperPageNames(front, spreadColumn));
    spreadLayout->addStretch();
    connect(controls.spread, &EndpaperSpread::clicked, this,
            [this, side]() { chooseEndpaper(side, false); });
    return spreadColumn;
}

QWidget* CoverPlan::newEndpaperPageNames(bool front, QWidget* parent) {
    //: The page of an endpaper glued to the inside of the cover. In Polish: przyklejona do
    //: okładki
    const QString pasted = tr("pasted to the cover");
    //: The page of an endpaper that turns as a leaf. In Polish: wolna karta
    const QString free = tr("free leaf");
    auto* pages = new QWidget(parent);
    auto* pagesLayout = new QHBoxLayout(pages);
    pagesLayout->setContentsMargins(0, 0, 0, 0);
    for (const QString& page : front ? QStringList{pasted, free} : QStringList{free, pasted}) {
        auto* label = new QLabel(page, pages);
        label->setAlignment(Qt::AlignHCenter);
        label->setForegroundRole(QPalette::PlaceholderText);
        QFont small = label->font();
        small.setPointSizeF(small.pointSizeF() * SMALL_TEXT);
        label->setFont(small);
        pagesLayout->addWidget(label, 1);
    }
    return pages;
}

void CoverPlan::addEndpaperSettings(const QString& side, QWidget* row) {
    EndpaperControls& controls = controlsOf(side);
    auto* frame = new QFrame(row);
    frame->setObjectName(QStringLiteral("coverPlanEndpaperSettings_") + side);
    frame->setFrameShape(QFrame::StyledPanel);
    frame->setBackgroundRole(QPalette::Window);
    frame->setAutoFillBackground(true);
    controls.settings = frame;
    auto* settingsLayout = new QVBoxLayout(controls.settings);
    settingsLayout->setContentsMargins(SETTINGS_MARGIN_X, SETTINGS_MARGIN_Y, SETTINGS_MARGIN_X,
                                       SETTINGS_MARGIN_Y);
    settingsLayout->setSpacing(SETTINGS_SPACING);
    if (side != QLatin1String(FRONT_ENDPAPER)) {
        //: The back endpaper is filled as the front one. In Polish: Tak jak przednia
        controls.same = new QCheckBox(tr("Same as the front one"), controls.settings);
        controls.same->setObjectName(QStringLiteral("coverPlanSameAsFront"));
        settingsLayout->addWidget(controls.same);
        connect(controls.same, &QCheckBox::toggled, this, [this, side](bool on) {
            changeEndpaper(side, [on](Endpaper& endpaper) { endpaper.sameAsFront = on; });
        });
    }
    controls.form = new QFormLayout();
    controls.form->setContentsMargins(0, 0, 0, 0);
    controls.form->setSpacing(SETTINGS_SPACING);
    settingsLayout->addLayout(controls.form);
    settingsLayout->addStretch();

    controls.fill = new QComboBox(controls.settings);
    controls.fill->setObjectName(QStringLiteral("coverPlanFill_") + side);
    //: How an endpaper is filled. In Polish: Wypełnienie:
    controls.form->addRow(tr("Fill:"), controls.fill);
    addEndpaperPictureRow(controls, side);
    addEndpaperScaleRow(controls, side);
    addEndpaperPatterns(controls, side);
    addEndpaperColors(controls, side);
}

void CoverPlan::addEndpaperPictureRow(EndpaperControls& controls, const QString& side) {
    auto* pictureRow = new QWidget(controls.settings);
    auto* pictureLayout = new QVBoxLayout(pictureRow);
    pictureLayout->setContentsMargins(0, 0, 0, 0);
    pictureLayout->setSpacing(4);
    controls.picture = new QComboBox(pictureRow);
    controls.picture->setObjectName(QStringLiteral("coverPlanPicture_") + side);
    controls.picture->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    controls.picture->setMinimumContentsLength(PICTURE_CHARACTERS);
    //: Adds a picture from the disk to the materials of the cover and puts it on the endpaper.
    //: In Polish: Obraz z dysku...
    controls.fromDisk = new QPushButton(tr("Picture from Disk..."), pictureRow);
    controls.fromDisk->setObjectName(QStringLiteral("coverPlanFromDisk_") + side);
    controls.fromDisk->setIcon(
        core::ArtProvider::getInstance().getIcon("common.image", core::IconContext::Button));
    pictureLayout->addWidget(controls.picture);
    pictureLayout->addWidget(controls.fromDisk, 0, Qt::AlignLeft);
    //: The picture an endpaper is filled with. In Polish: Obraz:
    controls.form->addRow(tr("Picture:"), pictureRow);
}

void CoverPlan::addEndpaperScaleRow(EndpaperControls& controls, const QString& side) {
    auto* scaleRow = new QWidget(controls.settings);
    auto* scaleLayout = new QHBoxLayout(scaleRow);
    scaleLayout->setContentsMargins(0, 0, 0, 0);
    controls.scale = new QSpinBox(scaleRow);
    controls.scale->setObjectName(QStringLiteral("coverPlanScale_") + side);
    controls.scale->setRange(Endpaper::MIN_SCALE, Endpaper::MAX_SCALE);
    //: After the size of a picture repeated on an endpaper. In Polish: % szerokości strony
    auto* scaleUnit = new QLabel(tr("% of the page width"), scaleRow);
    scaleUnit->setForegroundRole(QPalette::PlaceholderText);
    scaleLayout->addWidget(controls.scale);
    scaleLayout->addWidget(scaleUnit, 1);
    //: The size of a picture repeated on an endpaper. In Polish: Wielkość:
    controls.form->addRow(tr("Size:"), scaleRow);
}

void CoverPlan::addEndpaperPatterns(EndpaperControls& controls, const QString& side) {
    controls.patterns = new QWidget(controls.settings);
    auto* patternsLayout = new FlowLayout(controls.patterns, 4, 4);
    patternsLayout->setContentsMargins(0, 0, 0, 0);
    controls.patternButtons = new QButtonGroup(controls.patterns);
    controls.patternButtons->setExclusive(true);
    for (const QString& pattern : Endpaper::patterns()) {
        auto* button = new QToolButton(controls.patterns);
        button->setObjectName(QStringLiteral("coverPlanPattern_%1_%2").arg(side, pattern));
        button->setCheckable(true);
        button->setProperty("pattern", pattern);
        button->setFixedSize(PATTERN_BUTTON, PATTERN_BUTTON);
        button->setIconSize(
            QSize(PATTERN_BUTTON - PATTERN_ICON_ROOM, PATTERN_BUTTON - PATTERN_ICON_ROOM));
        button->setToolTip(CoverNames::patternName(pattern));
        button->setAccessibleName(CoverNames::patternName(pattern));
        controls.patternButtons->addButton(button);
        patternsLayout->addWidget(button);
        connect(button, &QToolButton::clicked, this, [this, side, pattern]() {
            changeEndpaper(side, [&pattern](Endpaper& endpaper) { endpaper.pattern = pattern; });
        });
    }
    //: The pattern of an endpaper. In Polish: Wzór:
    controls.form->addRow(tr("Pattern:"), controls.patterns);
}

QToolButton* CoverPlan::newEndpaperSwatch(const EndpaperSwatch& swatch, QWidget* parent) {
    auto* button = new QToolButton(parent);
    button->setObjectName(QStringLiteral("%1_%2").arg(QLatin1String(swatch.id), swatch.side));
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setIconSize(QSize(SWATCH_WIDTH, SWATCH_HEIGHT));
    button->setText(swatch.text);
    button->setAutoRaise(true);
    connect(button, &QToolButton::clicked, this,
            [this, side = swatch.side, field = swatch.field, shown = swatch.shown]() {
                pickColor(side, field, shown(endpaperOf(side)));
            });
    return button;
}

void CoverPlan::addEndpaperColors(EndpaperControls& controls, const QString& side) {
    controls.colors = new QWidget(controls.settings);
    auto* colorsLayout = new QHBoxLayout(controls.colors);
    colorsLayout->setContentsMargins(0, 0, 0, 0);
    colorsLayout->setSpacing(COLORS_SPACING);
    //: The color of the pattern of an endpaper, on its button. In Polish: wzór
    controls.patternColor = newEndpaperSwatch({.side = side,
                                               .id = "coverPlanPatternColor",
                                               .text = tr("pattern"),
                                               .field = &Endpaper::patternColor,
                                               .shown = &patternColorOf},
                                              controls.colors);
    //: The color under the pattern of an endpaper, on its button. In Polish: tło
    controls.paperColor = newEndpaperSwatch({.side = side,
                                             .id = "coverPlanPaperColor",
                                             .text = tr("background"),
                                             .field = &Endpaper::paperColor,
                                             .shown = &paperColorOf},
                                            controls.colors);
    colorsLayout->addWidget(controls.patternColor);
    colorsLayout->addWidget(controls.paperColor);
    colorsLayout->addStretch();
    //: The colors of the pattern of an endpaper. In Polish: Kolory:
    controls.form->addRow(tr("Colors:"), controls.colors);
    controls.color = newEndpaperSwatch({.side = side,
                                        .id = "coverPlanColor",
                                        .text = QString(),
                                        .field = &Endpaper::color,
                                        .shown = &colorOf},
                                       controls.settings);
    //: The one color of an endpaper. In Polish: Kolor:
    controls.form->addRow(tr("Color:"), controls.color);
}

void CoverPlan::connectEndpaperControls(const QString& side) {
    const EndpaperControls& controls = controlsOf(side);
    connect(controls.fill, &QComboBox::activated, this, [this, side]() {
        const QString fill = controlsOf(side).fill->currentData().toString();
        changeEndpaper(side, [this, &fill](Endpaper& endpaper) { applyFill(endpaper, fill); });
    });
    connect(controls.picture, &QComboBox::activated, this, [this, side]() {
        const QString id = controlsOf(side).picture->currentData().toString();
        if (!id.isEmpty()) {
            changeEndpaper(side, [&id](Endpaper& endpaper) { endpaper.picture = id; });
        }
    });
    connect(controls.fromDisk, &QPushButton::clicked, this,
            [this, side]() { emit endpaperPictureRequested(side); });
    connect(controls.scale, &QSpinBox::valueChanged, this, [this, side](int value) {
        if (!m_updating) {
            changeEndpaper(side, [value](Endpaper& endpaper) { endpaper.scale = value; });
        }
    });
}

void CoverPlan::applyFill(Endpaper& endpaper, const QString& fill) const {
    endpaper.fill = fill;
    // A new pattern and a new color take the theme's, kept with the book from then on
    if (fill == QLatin1String(Endpaper::PATTERN)) {
        if (endpaper.patternColor.isEmpty()) {
            endpaper.patternColor = patternColorOf(endpaper).name();
        }
        if (endpaper.paperColor.isEmpty()) {
            endpaper.paperColor = paperColorOf(endpaper).name();
        }
        return;
    }
    if (fill == QLatin1String(Endpaper::COLOR)) {
        if (endpaper.color.isEmpty()) {
            endpaper.color = colorOf(endpaper).name();
        }
        return;
    }
    const bool pictured =
        fill == QLatin1String(Endpaper::PICTURE) || fill == QLatin1String(Endpaper::TILE);
    if (pictured && endpaper.picture.isEmpty() && !m_pictures.isEmpty()) {
        endpaper.picture = m_pictures.constFirst().id;
    }
}

CoverPlan::EndpaperControls& CoverPlan::controlsOf(const QString& side) {
    return m_endpaperControls.at(side == QLatin1String(BACK_ENDPAPER) ? 1 : 0);
}

const CoverPlan::EndpaperControls& CoverPlan::controlsOf(const QString& side) const {
    return m_endpaperControls.at(side == QLatin1String(BACK_ENDPAPER) ? 1 : 0);
}

core::Endpaper& CoverPlan::endpaperOf(const QString& side) {
    return side == QLatin1String(BACK_ENDPAPER) ? m_parts.back : m_parts.front;
}

EndpaperSpread* CoverPlan::spread(const QString& side) const {
    return controlsOf(side).spread;
}

QComboBox* CoverPlan::fillBox(const QString& side) const {
    return controlsOf(side).fill;
}

QComboBox* CoverPlan::pictureBox(const QString& side) const {
    return controlsOf(side).picture;
}

QSpinBox* CoverPlan::scaleBox(const QString& side) const {
    return controlsOf(side).scale;
}

QToolButton* CoverPlan::patternButton(const QString& side, const QString& pattern) const {
    for (QAbstractButton* button : controlsOf(side).patternButtons->buttons()) {
        if (button->property("pattern").toString() == pattern) {
            return static_cast<QToolButton*>(button);
        }
    }
    return nullptr;
}

QCheckBox* CoverPlan::sameAsFrontBox() const {
    return controlsOf(QString::fromLatin1(BACK_ENDPAPER)).same;
}

QColor CoverPlan::patternColorOf(const core::Endpaper& endpaper) {
    return colorOrTheme(endpaper.patternColor, PATTERN_COLOR_KEY,
                        QApplication::palette().color(QPalette::Text));
}

QColor CoverPlan::paperColorOf(const core::Endpaper& endpaper) {
    return colorOrTheme(endpaper.paperColor, PAPER_COLOR_KEY,
                        QApplication::palette().color(QPalette::Base));
}

QColor CoverPlan::colorOf(const core::Endpaper& endpaper) {
    return colorOrTheme(endpaper.color, PAPER_COLOR_KEY,
                        QApplication::palette().color(QPalette::Base));
}

QColor CoverPlan::blankColor() {
    return core::ThemeManager::getInstance().editorColor(
        BLANK_COLOR_KEY, QApplication::palette().color(QPalette::Base));
}

void CoverPlan::changeEndpaper(const QString& side,
                               const std::function<void(core::Endpaper&)>& change) {
    if (m_updating) {
        return;
    }
    Endpaper& endpaper = endpaperOf(side);
    const Endpaper before = endpaper;
    change(endpaper);
    if (endpaper == before) {
        return;
    }
    updateEndpapers();
    emit partsChanged(m_parts);
}

void CoverPlan::pickColor(const QString& side, QString core::Endpaper::*field,
                          const QColor& shown) {
    const QString title = side == QLatin1String(FRONT_ENDPAPER)
                              //: The heading of the window of a color of the front endpaper.
                              //: In Polish: Wyklejka przednia
                              ? tr("Front endpaper")
                              //: In Polish: Wyklejka tylna
                              : tr("Back endpaper");
    const std::optional<QColor> color = dialogs::ColorDialog::getColor(shown, this, title);
    if (!color) {
        return;
    }
    const QString name = color->name();
    changeEndpaper(side, [field, &name](Endpaper& endpaper) { endpaper.*field = name; });
}

void CoverPlan::chooseEndpaper(const QString& side, bool focus) {
    m_currentEndpaper = side;
    for (const char* each : {FRONT_ENDPAPER, BACK_ENDPAPER}) {
        controlsOf(QString::fromLatin1(each))
            .spread->setCurrent(side == QLatin1String(each));
    }
    if (focus) {
        controlsOf(side).spread->setFocus(Qt::OtherFocusReason);
    }
    emit endpaperChosen(side);
}

void CoverPlan::updateEndpapers() {
    if (m_updating) {
        return;
    }
    m_updating = true;
    for (const char* each : {FRONT_ENDPAPER, BACK_ENDPAPER}) {
        const QString side = QString::fromLatin1(each);
        const bool back = side == QLatin1String(BACK_ENDPAPER);
        const Endpaper& shown = back ? m_parts.backShown() : m_parts.front;
        controlsOf(side).spread->setEndpaper(
            shown, shown.picture.isEmpty()
                       ? QImage()
                       : pictureOf(shown.picture,
                                   QSize(ENDPAPER_PICTURE_SIZE, ENDPAPER_PICTURE_SIZE)));
        showEndpaperSettings(side);
    }
    m_updating = false;
}

void CoverPlan::showEndpaperSettings(const QString& side) {
    EndpaperControls& controls = controlsOf(side);
    const Endpaper& endpaper = endpaperOf(side);
    const bool same = side == QLatin1String(BACK_ENDPAPER) && endpaper.sameAsFront;
    if (controls.same != nullptr) {
        const QSignalBlocker blocker(controls.same);
        controls.same->setChecked(endpaper.sameAsFront);
        controls.same->setEnabled(m_editable);
    }
    // Of the back endpaper as the front one: its own settings wait, greyed out
    for (QWidget* field : {static_cast<QWidget*>(controls.fill),
                           static_cast<QWidget*>(controls.picture),
                           static_cast<QWidget*>(controls.fromDisk),
                           static_cast<QWidget*>(controls.scale), controls.patterns,
                           controls.colors, static_cast<QWidget*>(controls.color)}) {
        field->setEnabled(m_editable && !same);
    }
    showEndpaperFills(controls, endpaper);
    showEndpaperPictures(controls, endpaper);
    controls.scale->setValue(endpaper.scale);
    showEndpaperColors(controls, endpaper);
    showEndpaperFillRows(controls, endpaper.fill);

    // The spread says how it is filled
    const Endpaper& shown = side == QLatin1String(BACK_ENDPAPER) ? m_parts.backShown()
                                                                 : m_parts.front;
    controls.spread->setAccessibleDescription(
        CoverNames::fillSummary(shown, pictureTitleOf(shown.picture)));
}

void CoverPlan::showEndpaperFills(const EndpaperControls& controls, const Endpaper& endpaper) {
    const QSignalBlocker fillBlocker(controls.fill);
    controls.fill->clear();
    for (const QString& fill : Endpaper::fills()) {
        controls.fill->addItem(CoverNames::fillName(fill), fill);
    }
    if (controls.fill->findData(endpaper.fill) < 0) {
        // A fill a later version adds is kept as it is
        controls.fill->addItem(CoverNames::fillName(endpaper.fill), endpaper.fill);
    }
    controls.fill->setCurrentIndex(controls.fill->findData(endpaper.fill));
}

void CoverPlan::showEndpaperPictures(const EndpaperControls& controls,
                                     const Endpaper& endpaper) const {
    const QSignalBlocker pictureBlocker(controls.picture);
    controls.picture->clear();
    if (endpaper.picture.isEmpty() || pictureTitleOf(endpaper.picture).isEmpty()) {
        controls.picture->addItem(
            endpaper.picture.isEmpty()
                //: The box of the picture of an endpaper before a picture is chosen. In
                //: Polish: Wybierz obraz
                ? tr("Choose a picture")
                //: The box of the picture of an endpaper whose material is gone. In Polish:
                //: Obraz usunięty z materiałów
                : tr("Picture removed from the materials"),
            endpaper.picture);
    }
    // The pictures of the book in the groups of their lists
    QString group;
    for (const CoverPlanPicture& picture : m_pictures) {
        if (picture.group != group) {
            group = picture.group;
            addGroupHeading(controls.picture, group);
        }
        controls.picture->addItem(QStringLiteral("    ") + picture.title, picture.id);
    }
    controls.picture->setCurrentIndex(controls.picture->findData(endpaper.picture));
}

void CoverPlan::showEndpaperColors(const EndpaperControls& controls,
                                   const Endpaper& endpaper) const {
    for (QAbstractButton* button : controls.patternButtons->buttons()) {
        const QString pattern = button->property("pattern").toString();
        button->setChecked(pattern == endpaper.shownPattern());
        QPixmap pixmap(button->iconSize());
        QPainter painter(&pixmap);
        fillPattern(painter, pixmap.rect(), pattern, patternColorOf(endpaper),
                    paperColorOf(endpaper), PATTERN_BUTTON_CELL);
        painter.end();
        button->setIcon(QIcon(pixmap));
    }
    const QColor border = palette().color(QPalette::Mid);
    controls.patternColor->setIcon(swatchIcon(patternColorOf(endpaper), border));
    controls.paperColor->setIcon(swatchIcon(paperColorOf(endpaper), border));
    controls.color->setIcon(swatchIcon(colorOf(endpaper), border));
    //: The accessible name of the button of the one color of an endpaper. In Polish: Kolor
    //: wyklejki
    controls.color->setAccessibleName(tr("Color of the endpaper"));
}

void CoverPlan::showEndpaperFillRows(const EndpaperControls& controls, const QString& fill) {
    const bool picture =
        fill == QLatin1String(Endpaper::PICTURE) || fill == QLatin1String(Endpaper::TILE);
    controls.form->setRowVisible(controls.picture->parentWidget(), picture);
    controls.form->setRowVisible(controls.scale->parentWidget(),
                                 fill == QLatin1String(Endpaper::TILE));
    controls.form->setRowVisible(controls.patterns, fill == QLatin1String(Endpaper::PATTERN));
    controls.form->setRowVisible(controls.colors, fill == QLatin1String(Endpaper::PATTERN));
    controls.form->setRowVisible(controls.color, fill == QLatin1String(Endpaper::COLOR));
}

}  // namespace kalahari::gui
