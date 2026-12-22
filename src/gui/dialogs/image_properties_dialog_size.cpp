// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file image_properties_dialog_size.cpp
/// @brief The page Size and Rotation of Image Properties: the image's width and height in their
///        units, its turn and its mirroring

#include "kalahari/gui/dialogs/image_properties_dialog.h"

#include "kalahari/editor/render_context.h"
#include "kalahari/editor/text_images.h"
#include "kalahari/gui/dialogs/detail/image_properties_dialog_internal.h"
#include "kalahari/gui/widgets/length_spin_box.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace kalahari::gui::dialogs {

namespace {

using editor::ImageWidthUnit;
using editor::POINTS_PER_CENTIMETRE;
using image_properties::NUMBER_FIELD_WIDTH;

/// The units of the width: a percent of the text's width, a percent of the original, a length
enum WidthUnit { WidthOfText, WidthOfOriginal, WidthLength };

/// The units of the height: a percent of the original, a length
enum HeightUnit { HeightOfOriginal, HeightLength };

/// The most percents the fields of the size offer (of the text's width the page offers at most
/// editor::MAX_IMAGE_PERCENT)
constexpr double MAX_SIZE_PERCENT = 1000.0;

/// The degrees of a quarter of a turn
constexpr int QUARTER_DEGREES = 90;

/// The frame the editor shows for an image without its file: its height in parts of its width
constexpr double MISSING_FILE_HEIGHT_RATIO = 0.25;

/// A width this close to the original's, in points, is the original's
constexpr double ORIGINAL_WIDTH_ROOM = 0.5;

/// The scales of the width and of the height this close, in percents, are one scale
constexpr double ONE_SCALE_ROOM = 0.5;

/// The fields of a percent: from 1% up to MAX_SIZE_PERCENT, in whole percents
QDoubleSpinBox* percentField(QWidget* parent)
{
    auto* field = new QDoubleSpinBox(parent);
    field->setRange(1.0, MAX_SIZE_PERCENT);
    field->setDecimals(0);
    field->setSuffix(QStringLiteral(" %"));
    field->setFixedWidth(NUMBER_FIELD_WIDTH);
    return field;
}

/// Offer the unit @p item of @p combo, a percent of the original, only when @p offered
void offerUnit(QComboBox* combo, int item, bool offered)
{
    combo->setItemData(item, offered ? QVariant() : QVariant(0), Qt::UserRole - 1);
}

}  // namespace

// -----------------------------------------------------------------------------
// Sizes
// -----------------------------------------------------------------------------

QSizeF ImagePropertiesDialog::originalSize() const
{
    if (m_data.filePixels.isEmpty()) {
        return {};
    }
    return QSizeF(editor::shownPixels(m_data.filePixels, m_image)) * editor::IMAGE_POINTS_PER_PIXEL;
}

QSizeF ImagePropertiesDialog::pointSize() const
{
    const QSizeF original = originalSize();
    double width = 0.0;
    switch (m_image.unit) {
        case ImageWidthUnit::Natural:
            width = original.isEmpty() ? m_data.shownWidth : original.width();
            break;
        case ImageWidthUnit::Percent:
            width = m_data.lineWidth * m_image.width / 100.0;
            break;
        case ImageWidthUnit::Centimeters:
            width = m_image.width * POINTS_PER_CENTIMETRE;
            break;
    }
    double height = 0.0;
    if (m_image.height > 0.0) {
        height = m_image.height * POINTS_PER_CENTIMETRE;
    } else if (!original.isEmpty()) {
        height = width * original.height() / original.width();
    } else {
        height = width * MISSING_FILE_HEIGHT_RATIO;
    }
    return {width, height};
}

void ImagePropertiesDialog::setPointWidth(double points)
{
    const double before = pointSize().width();
    points = std::max(points, 1.0);
    const QSizeF original = originalSize();
    switch (m_widthUnit->currentIndex()) {
        case WidthOfText:
            m_image.unit = ImageWidthUnit::Percent;
            m_image.width = m_data.lineWidth > 0.0 ? points / m_data.lineWidth * 100.0 : 100.0;
            break;
        case WidthOfOriginal:
            if (!original.isEmpty() && std::abs(points - original.width()) < ORIGINAL_WIDTH_ROOM) {
                m_image.unit = ImageWidthUnit::Natural;
                m_image.width = 0.0;
                break;
            }
            [[fallthrough]];
        default:
            m_image.unit = ImageWidthUnit::Centimeters;
            m_image.width = points / POINTS_PER_CENTIMETRE;
            break;
    }
    // An own height in proportion: it changes with the width
    if (m_keepProportions->isChecked() && m_image.height > 0.0 && before > 0.0) {
        m_image.height *= points / before;
    }
    m_image = editor::normalizedImage(m_image);
}

void ImagePropertiesDialog::setPointHeight(double points)
{
    const QSizeF size = pointSize();
    points = std::max(points, 1.0);
    if (m_keepProportions->isChecked()) {
        if (size.height() > 0.0) {
            setPointWidth(size.width() * points / size.height());
        }
        return;
    }
    m_image.height = points / POINTS_PER_CENTIMETRE;
    m_image = editor::normalizedImage(m_image);
}

void ImagePropertiesDialog::turn(int quarters)
{
    const QSizeF before = pointSize();
    m_image.rotation = (((m_image.rotation + quarters) % 4) + 4) % 4;
    // An image of its own shape turns with it: its width becomes its height
    if (m_image.height > 0.0 && quarters % 2 != 0) {
        const bool kept = m_keepProportions->isChecked();
        m_keepProportions->setChecked(false);
        setPointWidth(before.height());
        m_image.height = before.width() / POINTS_PER_CENTIMETRE;
        m_keepProportions->setChecked(kept);
    }
    m_image = editor::normalizedImage(m_image);
}

// -----------------------------------------------------------------------------
// The page
// -----------------------------------------------------------------------------

QWidget* ImagePropertiesDialog::createSizePage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(createSizeGroup(page));
    layout->addWidget(createTurnGroup(page));
    layout->addStretch(1);

    // The unit the image has: a percent of the text, its own size, a length
    m_widthUnit->setCurrentIndex(widthUnitOfImage());
    m_heightUnit->setCurrentIndex(m_image.height > 0.0 || m_data.filePixels.isEmpty()
                                      ? HeightLength
                                      : HeightOfOriginal);
    setSizeBuddies();
    connectSizeFields();
    return page;
}

QGroupBox* ImagePropertiesDialog::createSizeGroup(QWidget* page)
{
    //: In Polish: Rozmiar
    auto* sizeGroup = new QGroupBox(tr("Size"), page);
    auto* grid = new QGridLayout(sizeGroup);
    m_widthPercent = percentField(sizeGroup);
    m_widthLength = new LengthSpinBox(LengthUnit::Centimeters, editor::MIN_IMAGE_CENTIMETERS,
                                      editor::MAX_IMAGE_CENTIMETERS, sizeGroup);
    m_widthLength->setFixedWidth(NUMBER_FIELD_WIDTH);
    m_widthUnit = new QComboBox(sizeGroup);
    //: The units of an image's width. In Polish: % szerokości tekstu
    m_widthUnit->addItem(tr("% of the text width"));
    //: In Polish: % oryginału
    m_widthUnit->addItem(tr("% of the original"));
    //: The width of an image as a length (cm, mm, in...). In Polish: Długość
    m_widthUnit->addItem(tr("Length"));
    //: In Polish: Jednostka szerokości
    m_widthUnit->setAccessibleName(tr("Unit of the width"));
    m_heightPercent = percentField(sizeGroup);
    m_heightLength = new LengthSpinBox(LengthUnit::Centimeters, editor::MIN_IMAGE_CENTIMETERS,
                                       editor::MAX_IMAGE_CENTIMETERS, sizeGroup);
    m_heightLength->setFixedWidth(NUMBER_FIELD_WIDTH);
    m_heightUnit = new QComboBox(sizeGroup);
    m_heightUnit->addItem(tr("% of the original"));
    m_heightUnit->addItem(tr("Length"));
    //: In Polish: Jednostka wysokości
    m_heightUnit->setAccessibleName(tr("Unit of the height"));

    //: In Polish: S&zerokość
    m_widthLabel = new QLabel(tr("&Width"), sizeGroup);
    //: In Polish: Wy&sokość
    m_heightLabel = new QLabel(tr("&Height"), sizeGroup);
    auto* widthFields = new QHBoxLayout();
    widthFields->addWidget(m_widthPercent);
    widthFields->addWidget(m_widthLength);
    widthFields->addWidget(m_widthUnit);
    widthFields->addStretch(1);
    auto* heightFields = new QHBoxLayout();
    heightFields->addWidget(m_heightPercent);
    heightFields->addWidget(m_heightLength);
    heightFields->addWidget(m_heightUnit);
    heightFields->addStretch(1);
    grid->addWidget(m_widthLabel, 0, 0);
    grid->addLayout(widthFields, 0, 1);
    grid->addWidget(m_heightLabel, 1, 0);
    grid->addLayout(heightFields, 1, 1);
    //: In Polish: Zac&howaj proporcje
    m_keepProportions = new QCheckBox(tr("&Keep proportions"), sizeGroup);
    m_keepProportions->setChecked(m_image.height <= 0.0);
    m_scale = new QLabel(sizeGroup);
    auto* proportions = new QHBoxLayout();
    proportions->addWidget(m_keepProportions);
    proportions->addStretch(1);
    proportions->addWidget(m_scale);
    grid->addLayout(proportions, 2, 1);
    //: In Polish: Rozmiar ory&ginalny
    m_originalButton = new QPushButton(tr("Original Si&ze"), sizeGroup);
    m_originalButton->setAutoDefault(false);
    m_originalInfo = new QLabel(sizeGroup);
    m_originalInfo->setForegroundRole(QPalette::PlaceholderText);
    m_originalInfo->setWordWrap(true);
    auto* originalRow = new QHBoxLayout();
    originalRow->addWidget(m_originalButton);
    originalRow->addWidget(m_originalInfo, 1);
    grid->addLayout(originalRow, 3, 0, 1, 2);
    grid->setColumnStretch(1, 1);
    return sizeGroup;
}

QGroupBox* ImagePropertiesDialog::createTurnGroup(QWidget* page)
{
    //: In Polish: Obrót i odbicie
    auto* turnGroup = new QGroupBox(tr("Rotation and Flip"), page);
    auto* turnGrid = new QGridLayout(turnGroup);
    m_angle = new QComboBox(turnGroup);
    for (int quarter = 0; quarter < 4; ++quarter) {
        //: An angle of an image's rotation: "90°". In Polish: %1°
        m_angle->addItem(tr("%1°").arg(QLocale().toString(quarter * QUARTER_DEGREES)));
    }
    //: In Polish: Ką&t
    auto* angleLabel = new QLabel(tr("&Angle"), turnGroup);
    angleLabel->setBuddy(m_angle);
    //: In Polish: Obróć w &lewo o 90°
    auto* left = new QPushButton(tr("Rotate &Left 90°"), turnGroup);
    left->setAutoDefault(false);
    //: In Polish: Obróć w pr&awo o 90°
    auto* right = new QPushButton(tr("Rotate &Right 90°"), turnGroup);
    right->setAutoDefault(false);
    //: In Polish: Odbij w poziomi&e
    m_flipHorizontal = new QCheckBox(tr("Flip Horizo&ntally"), turnGroup);
    //: In Polish: Odbij w pio&nie
    m_flipVertical = new QCheckBox(tr("Flip &Vertically"), turnGroup);
    auto* angleRow = new QHBoxLayout();
    angleRow->addWidget(m_angle);
    angleRow->addWidget(left);
    angleRow->addWidget(right);
    angleRow->addStretch(1);
    turnGrid->addWidget(angleLabel, 0, 0);
    turnGrid->addLayout(angleRow, 0, 1);
    auto* flips = new QHBoxLayout();
    flips->addWidget(m_flipHorizontal);
    flips->addWidget(m_flipVertical);
    flips->addStretch(1);
    turnGrid->addLayout(flips, 1, 1);
    turnGrid->setColumnStretch(1, 1);

    connect(m_angle, &QComboBox::activated, this, [this](int quarter) {
        turn(quarter - m_image.rotation);
        refresh();
    });
    connect(left, &QPushButton::clicked, this, [this]() {
        turn(-1);
        refresh();
    });
    connect(right, &QPushButton::clicked, this, [this]() {
        turn(1);
        refresh();
    });
    connect(m_flipHorizontal, &QCheckBox::toggled, this, [this](bool flip) {
        if (!m_updating) {
            m_image.flipHorizontal = flip;
            refresh();
        }
    });
    connect(m_flipVertical, &QCheckBox::toggled, this, [this](bool flip) {
        if (!m_updating) {
            m_image.flipVertical = flip;
            refresh();
        }
    });
    return turnGroup;
}

int ImagePropertiesDialog::widthUnitOfImage() const
{
    if (m_image.unit == ImageWidthUnit::Percent) {
        return WidthOfText;
    }
    if (m_image.unit == ImageWidthUnit::Natural && !m_data.filePixels.isEmpty()) {
        return WidthOfOriginal;
    }
    return WidthLength;
}

void ImagePropertiesDialog::setSizeBuddies()
{
    m_widthLabel->setBuddy(m_widthUnit->currentIndex() == WidthLength
                               ? static_cast<QWidget*>(m_widthLength)
                               : m_widthPercent);
    m_heightLabel->setBuddy(m_heightUnit->currentIndex() == HeightLength
                                ? static_cast<QWidget*>(m_heightLength)
                                : m_heightPercent);
}

void ImagePropertiesDialog::connectSizeFields()
{
    // Another unit of the width: the image keeps its width, now in that unit (a percent of
    // the text follows the text). The height's unit only shows it otherwise.
    connect(m_widthUnit, &QComboBox::currentIndexChanged, this, [this]() {
        setSizeBuddies();
        if (!m_updating) {
            setPointWidth(pointSize().width());
        }
        refresh();
    });
    connect(m_heightUnit, &QComboBox::currentIndexChanged, this, [this]() {
        setSizeBuddies();
        refresh();
    });
    connect(m_widthPercent, &QDoubleSpinBox::valueChanged, this,
            &ImagePropertiesDialog::widthEdited);
    connect(m_widthLength, &QDoubleSpinBox::valueChanged, this,
            &ImagePropertiesDialog::widthEdited);
    connect(m_heightPercent, &QDoubleSpinBox::valueChanged, this,
            &ImagePropertiesDialog::heightEdited);
    connect(m_heightLength, &QDoubleSpinBox::valueChanged, this,
            &ImagePropertiesDialog::heightEdited);
    connect(m_keepProportions, &QCheckBox::toggled, this,
            &ImagePropertiesDialog::keepProportions);
    connect(m_originalButton, &QPushButton::clicked, this, [this]() {
        m_image.unit = ImageWidthUnit::Natural;
        m_image.width = 0.0;
        m_image.height = 0.0;
        m_keepProportions->setChecked(true);
        refresh();
    });
}

void ImagePropertiesDialog::widthEdited()
{
    if (m_updating) {
        return;
    }
    const QSizeF original = originalSize();
    switch (m_widthUnit->currentIndex()) {
        case WidthOfText:
            setPointWidth(m_data.lineWidth * m_widthPercent->value() / 100.0);
            break;
        case WidthOfOriginal:
            setPointWidth(original.width() * m_widthPercent->value() / 100.0);
            break;
        default:
            setPointWidth(m_widthLength->storedValue() * POINTS_PER_CENTIMETRE);
            break;
    }
    refresh();
}

void ImagePropertiesDialog::heightEdited()
{
    if (m_updating) {
        return;
    }
    if (m_heightUnit->currentIndex() == HeightOfOriginal) {
        setPointHeight(originalSize().height() * m_heightPercent->value() / 100.0);
    } else {
        setPointHeight(m_heightLength->storedValue() * POINTS_PER_CENTIMETRE);
    }
    refresh();
}

void ImagePropertiesDialog::keepProportions(bool keep)
{
    if (m_updating) {
        return;
    }
    // Without proportions the height is the image's own: it stays when the width changes
    if (!keep && m_image.height <= 0.0) {
        m_image.height = pointSize().height() / POINTS_PER_CENTIMETRE;
        m_image = editor::normalizedImage(m_image);
    }
    refresh();
}

void ImagePropertiesDialog::refreshSizePage()
{
    const QSizeF size = pointSize();
    const QSizeF original = originalSize();
    const bool hasOriginal = !original.isEmpty();
    const int widthUnit = m_widthUnit->currentIndex();
    const int heightUnit = m_heightUnit->currentIndex();
    m_widthPercent->setVisible(widthUnit != WidthLength);
    m_widthLength->setVisible(widthUnit == WidthLength);
    m_heightPercent->setVisible(heightUnit == HeightOfOriginal);
    m_heightLength->setVisible(heightUnit == HeightLength);
    // A percent of the text up to the whole of it, of the original up to the longest length
    m_widthPercent->setMaximum(widthUnit == WidthOfText ? editor::MAX_IMAGE_PERCENT
                                                        : MAX_SIZE_PERCENT);
    if (widthUnit == WidthOfText) {
        m_widthPercent->setValue(m_data.lineWidth > 0.0 ? size.width() / m_data.lineWidth * 100.0
                                                        : 100.0);
    } else if (widthUnit == WidthOfOriginal) {
        m_widthPercent->setValue(hasOriginal ? size.width() / original.width() * 100.0 : 100.0);
    }
    m_widthLength->setStoredValue(size.width() / POINTS_PER_CENTIMETRE);
    m_heightPercent->setValue(hasOriginal ? size.height() / original.height() * 100.0 : 100.0);
    m_heightLength->setStoredValue(size.height() / POINTS_PER_CENTIMETRE);

    // The units of the original need its file
    offerUnit(m_widthUnit, WidthOfOriginal, hasOriginal);
    offerUnit(m_heightUnit, HeightOfOriginal, hasOriginal);
    m_originalButton->setEnabled(hasOriginal &&
                                 (m_image.unit != ImageWidthUnit::Natural || m_image.height > 0.0));
    showOriginal(size, original);
    m_angle->setCurrentIndex(m_image.rotation);
    m_flipHorizontal->setChecked(m_image.flipHorizontal);
    m_flipVertical->setChecked(m_image.flipVertical);
}

void ImagePropertiesDialog::showOriginal(const QSizeF& size, const QSizeF& original)
{
    if (original.isEmpty()) {
        m_scale->clear();
        m_originalInfo->setText(tr("Image file missing"));
        return;
    }
    const double byWidth = size.width() / original.width() * 100.0;
    const double byHeight = size.height() / original.height() * 100.0;
    //: The size of an image against its file's own. In Polish: Skala: %1% oryginału
    m_scale->setText(std::abs(byWidth - byHeight) < ONE_SCALE_ROOM
                         ? tr("Scale: %1% of the original").arg(QLocale().toString(qRound(byWidth)))
                         //: The width and the height of a stretched image against its file's.
                         //: In Polish: Skala: %1% × %2% oryginału
                         : tr("Scale: %1% × %2% of the original")
                               .arg(QLocale().toString(qRound(byWidth)),
                                    QLocale().toString(qRound(byHeight))));
    const QSize pixels = editor::shownPixels(m_data.filePixels, m_image);
    //: The file's own size of an image: its pixels and their length at 96 an inch; an
    //: image is never wider than its line. In Polish: %1 × %2 pikseli = %3 × %4 przy
    //: 96 dpi; w tekście nie szerzej niż wiersz
    m_originalInfo->setText(tr("%1 × %2 pixels = %3 × %4 at 96 dpi; in the text at most "
                               "its width")
                                .arg(pixels.width())
                                .arg(pixels.height())
                                .arg(lengthText(original.width() / POINTS_PER_CENTIMETRE,
                                                LengthUnit::Centimeters),
                                     lengthText(original.height() / POINTS_PER_CENTIMETRE,
                                                LengthUnit::Centimeters)));
}

}  // namespace kalahari::gui::dialogs
