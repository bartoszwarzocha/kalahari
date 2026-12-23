// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_style.h
/// @brief Custom QProxyStyle for dynamic icon sizing
///
/// OpenSpec #00026: KalahariStyle reads icon sizes from ArtProvider and
/// forces style refresh when sizes change via resourcesChanged() signal.

#ifndef KALAHARI_GUI_KALAHARI_STYLE_H
#define KALAHARI_GUI_KALAHARI_STYLE_H

#include <QProxyStyle>

namespace kalahari::gui {

/// @brief Custom style that reads icon sizes from ArtProvider
///
/// Overrides Qt pixel metrics (PM_SmallIconSize, PM_ToolBarIconSize, etc.)
/// to use sizes from ArtProvider. Automatically refreshes all widgets
/// when ArtProvider::resourcesChanged() is emitted.
class KalahariStyle : public QProxyStyle {
    Q_OBJECT

public:
    /// @brief Constructor - wraps Fusion style and connects to ArtProvider
    explicit KalahariStyle();

    /// @brief Override pixel metrics to return dynamic icon sizes from ArtProvider
    /// @param metric The pixel metric being queried
    /// @param option Style option (may be nullptr)
    /// @param widget Widget context (may be nullptr)
    /// @return Pixel value for the requested metric
    int pixelMetric(PixelMetric metric,
                    const QStyleOption* option = nullptr,
                    const QWidget* widget = nullptr) const override;

    /// @brief Let grey menu items be active, as on Windows: the status bar then describes a
    /// command in preparation when the mouse is on it
    int styleHint(StyleHint hint,
                  const QStyleOption* option = nullptr,
                  const QWidget* widget = nullptr,
                  QStyleHintReturn* returnData = nullptr) const override;

    /// @brief Override standard icons to provide theme-aware icons
    ///
    /// Used to replace default Qt icons (like toolbar extension button chevron)
    /// with theme-appropriate icons from ArtProvider.
    ///
    /// @param standardIcon The standard icon being requested
    /// @param option Style option (may be nullptr)
    /// @param widget Widget context (may be nullptr)
    /// @return Theme-appropriate icon
    QIcon standardIcon(StandardPixmap standardIcon,
                       const QStyleOption* option = nullptr,
                       const QWidget* widget = nullptr) const override;

    /// @brief The arrow of a toolbar whose buttons do not all fit takes the icon of the theme
    ///        in use
    ///
    /// Qt gives that button (QToolBarExtension) its icon only as it makes it and as its
    /// toolbar turns: polished again after a change of the theme or of the icons
    /// (onResourcesChanged()), it takes the icon standardIcon() gives now.
    void polish(QWidget* widget) override;
    using QProxyStyle::polish;

    /// @brief Highlight also a grey menu item under the arrow keys or the mouse
    ///
    /// Fusion highlights only enabled items, so a grey one the arrow keys rest on showed no
    /// highlight: only the status bar changed. It gets a softer highlight with a frame, and
    /// keeps its grey text, as on Windows. The text of a checked button without an icon is in
    /// the highlighted text's color, on the highlight drawPrimitive() fills it with. The tab
    /// of the page in front has the page's color (drawTabShape()).
    void drawControl(ControlElement element,
                     const QStyleOption* option,
                     QPainter* painter,
                     const QWidget* widget = nullptr) const override;

    /// @brief Draw check boxes with a clear frame and a check mark in both themes, and checked
    ///        buttons clearly on
    ///
    /// Fusion's frame is barely visible on dark palettes; this draws the frame from
    /// the text color and, when checked, a check mark on the highlight color. A checked
    /// button (a tool button or a push button) is filled with the highlight color, or with an
    /// icon tinted with it and framed in it: Fusion's checked button is only a little darker.
    /// A page of tabs has the window's color, in a frame as Fusion draws it.
    void drawPrimitive(PrimitiveElement element,
                       const QStyleOption* option,
                       QPainter* painter,
                       const QWidget* widget = nullptr) const override;

private:
    /// @brief Draw the tab of @p option: the tab of the page in front in the window's color,
    ///        as its page, and the others as Fusion draws them
    void drawTabShape(const QStyleOption* option, QPainter* painter, const QWidget* widget) const;

    /// @brief Draw the check box of @p option: its frame from the text color and, when it is
    ///        checked or partly checked, the highlight with a check mark or a dash
    static void drawCheckBox(const QStyleOption* option, QPainter* painter);

private slots:
    /// @brief Slot called when ArtProvider resources change
    ///
    /// Forces all widgets to re-query style metrics by unpolish/polish cycle.
    /// This triggers repaint with new icon sizes for menus, buttons, etc.
    void onResourcesChanged();
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_KALAHARI_STYLE_H
