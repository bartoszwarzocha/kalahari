// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file card_page_portrait_drawing.cpp
/// @brief How the portrait of a card is drawn: its picture, a portrait put together from parts,
/// else the icon of its kind or its initials on its color; round or square

#include "kalahari/gui/panels/card_page.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/card_data.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/theme.h"
#include "kalahari/gui/avatar.h"
#include "kalahari/gui/avatar_art.h"
#include "kalahari/gui/material_file.h"

#include <QApplication>
#include <QColor>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QImage>
#include <QJsonDocument>
#include <QLatin1Char>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QString>
#include <QStringList>
#include <QToolButton>

#include <algorithm>

namespace kalahari::gui {

namespace {

/// Part of the side of a portrait that the height of the initials takes
constexpr qreal INITIALS_SCALE = 0.36;
/// Part of the side of a portrait that the icon of the kind takes
constexpr qreal ICON_SCALE = 0.56;
/// The picture of a portrait is read at most this many times as large as the portrait
constexpr int PICTURE_SCALE = 4;
/// Of the height a picture has over its width, the part above the portrait: a face is near
/// the top of a picture of a person
constexpr int ABOVE_FACE = 4;

/// The color that stands out more on @p background: the text or the base color of the theme
QColor inkOn(const QColor& background) {
    const QPalette palette = QApplication::palette();
    const QColor light = palette.color(QPalette::Base);
    const QColor dark = palette.color(QPalette::Text);
    return core::contrastRatio(light, background) >= core::contrastRatio(dark, background)
               ? light
               : dark;
}

/// The color of a portrait without a picture: that of the card, else a grey of the theme
QColor backgroundOf(const QColor& color) {
    return color.isValid() ? color : QApplication::palette().color(QPalette::Mid);
}

/// The initials of @p title on @p color, @p pixels on a side; in the text or the base color
/// of the theme, whichever stands out more
QPixmap initialsPortrait(const QString& title, const QColor& color, int pixels) {
    const QColor background = backgroundOf(color);
    QPixmap pixmap(pixels, pixels);
    pixmap.fill(background);
    const QString initials = CardPage::initialsOf(title);
    if (initials.isEmpty()) {
        return pixmap;
    }
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::TextAntialiasing);
    QFont font = QApplication::font();
    font.setBold(true);
    font.setPixelSize(std::max(1, qRound(pixels * INITIALS_SCALE)));
    painter.setFont(font);
    painter.setPen(inkOn(background));
    painter.drawText(QRect(0, 0, pixels, pixels), Qt::AlignCenter, initials);
    return pixmap;
}

/// The icon @p iconId of the kind of a card on @p color, @p pixels on a side, in one color: the
/// text or the base color of the theme, whichever stands out more
QPixmap iconPortrait(const QString& iconId, const QColor& color, int pixels) {
    const QColor background = backgroundOf(color);
    QPixmap pixmap(pixels, pixels);
    pixmap.fill(background);
    const int side = std::max(1, qRound(pixels * ICON_SCALE));
    const QPixmap icon = core::ArtProvider::getInstance()
                             .getIcon(iconId, core::IconContext::Toolbar)
                             .pixmap(QSize(side, side));
    if (icon.isNull()) {
        return pixmap;
    }
    // The shape of the icon, in the ink
    QImage glyph = icon.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    glyph.setDevicePixelRatio(1.0);
    QPainter tint(&glyph);
    tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
    tint.fillRect(glyph.rect(), inkOn(background));
    tint.end();
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRect target((pixels - side) / 2, (pixels - side) / 2, side, side);
    painter.drawImage(target, glyph);
    return pixmap;
}

/// @p square in a circle, the corners clear
QPixmap circleOf(const QPixmap& square) {
    QPixmap round(square.size());
    round.fill(Qt::transparent);
    QPainter painter(&round);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath circle;
    circle.addEllipse(QRectF(QPointF(0, 0), QSizeF(square.size())));
    painter.setClipPath(circle);
    painter.drawPixmap(0, 0, square);
    return round;
}

/// Portrait @p index of @p element, or its main one for an index it does not have; nullptr:
/// none
const core::CardPortrait* portraitAt(const core::ProjectElement& element, qsizetype index) {
    const QList<core::CardPortrait>& portraits = element.card.portraits;
    return index >= 0 && index < portraits.size() ? &portraits.at(index)
                                                  : element.card.mainPortrait();
}

/// Picture @p imageId of book @p book as a square of @p pixels across its middle, near the top,
/// where a face usually is; null without a picture
QPixmap pictureSquare(const core::ProjectManager& book, const QString& imageId, int pixels) {
    const core::ProjectElement* image = imageId.isEmpty() ? nullptr : book.findElement(imageId);
    if (image == nullptr || image->file.isEmpty()) {
        return {};
    }
    const QImage picture = readPicture(book.filePathOf(*image), image->rotation,
                                       QSize(pixels, pixels) * PICTURE_SCALE);
    if (picture.isNull()) {
        return {};
    }
    const int square = std::min(picture.width(), picture.height());
    const int left = (picture.width() - square) / 2;
    const int top = (picture.height() - square) / ABOVE_FACE;
    return QPixmap::fromImage(picture.copy(left, top, square, square)
                                  .scaled(pixels, pixels, Qt::IgnoreAspectRatio,
                                          Qt::SmoothTransformation));
}

/// What portrait @p shown of @p element in book @p book looks like at @p size, to draw it again
/// only after a change: the name, the color and the gender of the card, the parts of a portrait
/// of parts, the picture and when its file changed
QString portraitKey(const core::ProjectManager& book, const core::ProjectElement& element,
                    const core::CardPortrait* shown, const QString& size) {
    QString key = element.title + QLatin1Char('|') + element.card.color + QLatin1Char('|') +
                  size + QLatin1Char('|') + element.card.value(QStringLiteral("gender"));
    if (shown == nullptr) {
        return key;
    }
    if (shown->isComposed()) {
        key += QLatin1Char('|') + shown->style + QLatin1Char('|') +
               QString::fromUtf8(QJsonDocument(shown->avatar).toJson(QJsonDocument::Compact));
    }
    if (const core::ProjectElement* image =
            shown->image.isEmpty() ? nullptr : book.findElement(shown->image)) {
        const QString path = book.filePathOf(*image);
        key += QLatin1Char('|') + path + QLatin1Char('|') + QString::number(image->rotation) +
               QLatin1Char('|') +
               QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch());
    }
    return key;
}

}  // namespace

void CardPage::showPortrait(const core::ProjectElement& element) {
    const qreal ratio = devicePixelRatioF();
    const int side = m_full ? FULL_PORTRAIT : SHORT_PORTRAIT;
    const QList<core::CardPortrait>& portraits = element.card.portraits;
    if (m_shownPortrait < 0 || m_shownPortrait >= portraits.size()) {
        m_shownPortrait = 0;
    }
    showPortraitArrows(element);
    // Drawn again only after a change of what it shows, of its size or of the colors
    const QString key = portraitKey(
        m_book, element, portraits.isEmpty() ? nullptr : &portraits.at(m_shownPortrait),
        QString::number(side) + QLatin1Char('|') + QString::number(ratio) + QLatin1Char('|') +
            palette().color(QPalette::Base).name());
    if (key == m_portraitKey) {
        return;
    }
    m_portraitKey = key;
    m_portrait->setIcon(QIcon(portraitOf(m_book, element, side, ratio, m_shownPortrait)));
    m_portrait->setIconSize(QSize(side, side));
}

QPixmap CardPage::portraitOf(const core::ProjectManager& book, const core::ProjectElement& element,
                             int side, qreal pixelRatio, qsizetype index) {
    const int pixels = std::max(1, qRound(side * pixelRatio));
    QPixmap portrait;
    const core::CardPortrait* shown = portraitAt(element, index);
    if (shown != nullptr && shown->isComposed()) {
        portrait = QPixmap::fromImage(Avatar::imageOf(
            *shown, AvatarFrame::Bust, backgroundOf(QColor(element.card.color)),
            element.card.value(QStringLiteral("gender")), QSize(pixels, pixels)));
    } else if (shown != nullptr) {
        portrait = pictureSquare(book, shown->image, pixels);
    }
    if (portrait.isNull()) {
        const core::KindRef kind = core::ProjectManager::kindOf(element);
        portrait = kindIconWithoutPicture() && kind
                       ? iconPortrait(kind.kind->icon, QColor(element.card.color), pixels)
                       : initialsPortrait(element.title, QColor(element.card.color), pixels);
    }
    if (roundPortraits()) {
        portrait = circleOf(portrait);
    }
    portrait.setDevicePixelRatio(pixelRatio);
    return portrait;
}

QString CardPage::initialsOf(const QString& title) {
    QString initials;
    const QStringList words = title.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString& word : words) {
        const auto* const letter =
            std::ranges::find_if(word, [](QChar each) { return each.isLetterOrNumber(); });
        if (letter == word.cend()) {
            continue;
        }
        initials += letter->toUpper();
        if (initials.size() == 2) {
            break;
        }
    }
    return initials;
}

}  // namespace kalahari::gui
