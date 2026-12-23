// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file command.cpp
/// @brief Command Registry data structures implementation (Qt6)

#include "kalahari/gui/command.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/icon_registry.h"
#include "kalahari/gui/utils/access_keys.h"

#include <QApplication>
#include <QFile>
#include <QImageReader>
#include <QPainter>

#include <cctype>

namespace kalahari::gui {

// ============================================================================
// IconSet Implementation
// ============================================================================

IconSet::IconSet(const QString& path) {
    // Load image from file
    QImageReader reader(path);
    const QImage image = reader.read();

    if (image.isNull()) {
        return; // Failed to load, all pixmaps remain null
    }

    // Create 3 scaled versions
    // Note: Qt::SmoothTransformation handles aspect ratio and quality
    icon16 = QPixmap::fromImage(image.scaled(16, 16, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    icon24 = QPixmap::fromImage(image.scaled(24, 24, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    icon32 = QPixmap::fromImage(image.scaled(32, 32, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

QIcon IconSet::toQIcon() const {
    QIcon icon;

    if (!icon16.isNull()) {
        icon.addPixmap(icon16);
    }
    if (!icon24.isNull()) {
        icon.addPixmap(icon24);
    }
    if (!icon32.isNull()) {
        icon.addPixmap(icon32);
    }

    return icon;
}

IconSet IconSet::fromStandardIcon(QStyle::StandardPixmap icon) {
    IconSet iconSet;
    QStyle* style = QApplication::style();

    if (!style) {
        return iconSet;  // Empty IconSet if no style
    }

    const QIcon qIcon = style->standardIcon(icon);

    // Extract pixmaps in 3 sizes
    iconSet.icon16 = qIcon.pixmap(16, 16);
    iconSet.icon24 = qIcon.pixmap(24, 24);
    iconSet.icon32 = qIcon.pixmap(32, 32);

    return iconSet;
}

IconSet IconSet::createPlaceholder(const QString& letter, const QColor& color) {
    IconSet iconSet;

    // Helper lambda to create pixmap of given size
    auto createPixmap = [&](int size) {
        QPixmap pixmap(size, size);
        pixmap.fill(color);

        QPainter painter(&pixmap);
        painter.setPen(Qt::white);

        // Font configuration
        QFont font = painter.font();
        font.setPixelSize(static_cast<int>(size * 0.6));  // 60% of pixmap height
        font.setBold(true);
        painter.setFont(font);

        // Draw letter centered
        painter.drawText(pixmap.rect(), Qt::AlignCenter, letter);

        return pixmap;
    };

    iconSet.icon16 = createPixmap(16);
    iconSet.icon24 = createPixmap(24);
    iconSet.icon32 = createPixmap(32);

    return iconSet;
}

IconSet IconSet::fromRegistry(const QString& actionId, const QString& themeOverride) {
    // Use ArtProvider for current theme if not overridden
    const QString theme = themeOverride.isEmpty()
                              ? kalahari::core::ArtProvider::getInstance().getIconTheme()
                              : themeOverride;
    IconSet iconSet;

    // Get IconRegistry instance
    auto& registry = kalahari::core::IconRegistry::getInstance();

    // Get icon sizes from registry
    auto sizes = registry.getSizes();

    // Load icons in 3 sizes with current theme colors
    const QIcon icon16 = registry.getIcon(actionId, theme, sizes.menu);     // 16px (menu)
    const QIcon icon24 = registry.getIcon(actionId, theme, sizes.toolbar);  // 24px (toolbar)
    const QIcon icon32 = registry.getIcon(actionId, theme,
                                          sizes.dialog);  // 32px (large toolbar/dialog)

    // Convert QIcon → QPixmap for IconSet
    if (!icon16.isNull()) {
        iconSet.icon16 = icon16.pixmap(sizes.menu, sizes.menu);
    }
    if (!icon24.isNull()) {
        iconSet.icon24 = icon24.pixmap(sizes.toolbar, sizes.toolbar);
    }
    if (!icon32.isNull()) {
        iconSet.icon32 = icon32.pixmap(sizes.dialog, sizes.dialog);
    }

    return iconSet;
}

// ============================================================================
// KeyboardShortcut Implementation
// ============================================================================

namespace {

/// The printable characters of ASCII: from the space to the last one before Delete
constexpr int FIRST_PRINTABLE = 0x20;
constexpr int ASCII_DELETE = 0x7F;

/// The key of a shortcut as its text ends: "F5", "Enter", "A"
QString keyText(int keyCode) {
    // Special keys (F1-F12, Qt::Key_* constants)
    if (keyCode >= Qt::Key_F1 && keyCode <= Qt::Key_F12) {
        return QString("F%1").arg(keyCode - Qt::Key_F1 + 1);
    }
    switch (keyCode) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return QStringLiteral("Enter");
    case Qt::Key_Escape:
        return QStringLiteral("Esc");
    case Qt::Key_Tab:
        return QStringLiteral("Tab");
    case Qt::Key_Backspace:
        return QStringLiteral("Backspace");
    case Qt::Key_Delete:
        return QStringLiteral("Delete");
    case Qt::Key_Insert:
        return QStringLiteral("Insert");
    case Qt::Key_Home:
        return QStringLiteral("Home");
    case Qt::Key_End:
        return QStringLiteral("End");
    case Qt::Key_PageUp:
        return QStringLiteral("PageUp");
    case Qt::Key_PageDown:
        return QStringLiteral("PageDown");
    case Qt::Key_Up:
        return QStringLiteral("Up");
    case Qt::Key_Down:
        return QStringLiteral("Down");
    case Qt::Key_Left:
        return QStringLiteral("Left");
    case Qt::Key_Right:
        return QStringLiteral("Right");
    default:
        break;
    }
    if (keyCode >= FIRST_PRINTABLE && keyCode < ASCII_DELETE) {
        // Printable ASCII (convert to uppercase for display)
        return {QChar(std::toupper(keyCode))};
    }
    // Unknown key code - show as number
    return QString("Key%1").arg(keyCode);
}

}  // namespace

QString KeyboardShortcut::toString() const {
    if (isEmpty()) {
        return QString();
    }

    QString result;

    // Add modifiers
    if (modifiers & Qt::ControlModifier) {
        result += "Ctrl+";
    }
    if (modifiers & Qt::AltModifier) {
        result += "Alt+";
    }
    if (modifiers & Qt::ShiftModifier) {
        result += "Shift+";
    }
    if (modifiers & Qt::MetaModifier) {
        result += "Meta+";
    }

    return result + keyText(keyCode);
}

QKeyCombination KeyboardShortcut::toKeyCombination() const {
    const auto modifierBits = static_cast<unsigned>(modifiers.toInt());
    return QKeyCombination::fromCombined(
        static_cast<int>(static_cast<unsigned>(keyCode) | modifierBits));
}

KeyboardShortcut KeyboardShortcut::fromKeyCombination(QKeyCombination keys) {
    const auto modifierBits = static_cast<unsigned>(Qt::KeyboardModifierMask);
    return {static_cast<int>(static_cast<unsigned>(keys.toCombined()) & ~modifierBits),
            keys.keyboardModifiers()};
}

QKeySequence KeyboardShortcut::toQKeySequence() const {
    return isEmpty() ? QKeySequence() : QKeySequence(toKeyCombination());
}

QList<QKeySequence> KeyboardShortcut::toQKeySequences() const {
    if (isEmpty()) {
        return {};
    }
    QList<QKeySequence> keys{toQKeySequence()};
    // Qt matches a key of the keypad with the shortcut of the same key without the keypad
    if (keyCode == Qt::Key_Return) {
        keys.append(QKeySequence(QKeyCombination(modifiers, Qt::Key_Enter)));
    } else if (keyCode == Qt::Key_Enter) {
        keys.append(QKeySequence(QKeyCombination(modifiers, Qt::Key_Return)));
    }
    return keys;
}

KeyboardShortcut KeyboardShortcut::fromQKeySequence(const QKeySequence& seq) {
    return seq.isEmpty() ? KeyboardShortcut() : fromKeyCombination(seq[0]);
}

KeyboardShortcut KeyboardShortcut::fromString(const QString& str) {
    if (str.isEmpty()) {
        return KeyboardShortcut();
    }

    // Use QKeySequence parser (handles platform differences automatically)
    const QKeySequence seq = QKeySequence::fromString(str, QKeySequence::PortableText);

    if (seq.isEmpty()) {
        // Fallback to manual parsing
        return fromQKeySequence(QKeySequence(str));
    }

    return fromQKeySequence(seq);
}

// ============================================================================
// Command Implementation
// ============================================================================

QString Command::actionText() const {
    return menuText.empty() ? literalMenuText(QString::fromStdString(label))
                            : QString::fromStdString(menuText);
}

QAction* Command::toQAction(QObject* parent) const {
    QAction* action = new QAction(actionText(), parent);

    // Set tooltip
    if (!tooltip.empty()) {
        action->setToolTip(QString::fromStdString(tooltip));
        action->setStatusTip(QString::fromStdString(tooltip));
    }

    // Set icon
    if (!icons.isEmpty()) {
        action->setIcon(icons.toQIcon());
    }

    // Set keyboard shortcut
    if (!shortcut.isEmpty()) {
        action->setShortcuts(shortcut.toQKeySequences());
    }

    // Set enabled state
    if (isEnabled) {
        action->setEnabled(isEnabled());
    }

    // Set checkable state
    if (isChecked) {
        action->setCheckable(true);
        action->setChecked(isChecked());
    }

    // Note: execute callback NOT connected here
    // Connect externally: QObject::connect(action, &QAction::triggered, ...)

    return action;
}

} // namespace kalahari::gui
