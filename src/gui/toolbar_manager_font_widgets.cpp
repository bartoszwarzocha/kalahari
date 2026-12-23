// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file toolbar_manager_font_widgets.cpp
/// @brief ToolbarManager: the font field and the size field of the Format toolbar, which show
///        the font at the caret of the editor and give the text another one (OpenSpec #00042)

#include "kalahari/gui/toolbar_manager.h"

#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/gui/panels/editor_panel.h"

#include <QFontComboBox>
#include <QObject>
#include <QSpinBox>

#include <functional>
#include <utility>

namespace kalahari::gui {

namespace {

constexpr int FONT_COMBO_MIN_WIDTH = 100;  ///< The width of the font field, at least
constexpr int FONT_COMBO_MAX_WIDTH = 150;  ///< and at most
constexpr int FONT_SIZE_MIN_WIDTH = 60;    ///< The width of the size field, at least
constexpr int FONT_SIZE_MAX_WIDTH = 80;    ///< and at most
constexpr int MIN_FONT_SIZE = 6;           ///< The smallest size of the size field, in points
constexpr int MAX_FONT_SIZE = 72;          ///< and the largest

}  // namespace

QFontComboBox* ToolbarManager::createFontCombo(QToolBar* toolbar) {
    auto* fontCombo = new QFontComboBox(toolbar);
    fontCombo->setObjectName(QStringLiteral("formatFontCombo"));
    fontCombo->setToolTip(QObject::tr("Font Family"));
    fontCombo->setAccessibleName(fontCombo->toolTip());  // no label on the toolbar
    fontCombo->setMaximumWidth(FONT_COMBO_MAX_WIDTH);
    fontCombo->setMinimumWidth(FONT_COMBO_MIN_WIDTH);
    // Not at each letter typed, which put "F", "Fr"... on the text
    QObject::connect(fontCombo, &QComboBox::activated, &m_connectionContext,
                     [this, fontCombo](int index) {
                         if (editor::BookEditor* text = fontTarget()) {
                             text->setSelectionFontFamily(fontCombo->itemText(index));
                         }
                     });
    m_fontComboBox = fontCombo;
    return fontCombo;
}

QSpinBox* ToolbarManager::createFontSizeSpinner(QToolBar* toolbar) {
    auto* sizeSpinner = new QSpinBox(toolbar);
    sizeSpinner->setObjectName(QStringLiteral("formatFontSize"));
    sizeSpinner->setToolTip(QObject::tr("Font Size"));
    sizeSpinner->setAccessibleName(sizeSpinner->toolTip());  // no label on the toolbar
    sizeSpinner->setRange(MIN_FONT_SIZE, MAX_FONT_SIZE);
    sizeSpinner->setValue(editor::DEFAULT_TEXT_FONT_SIZE);
    sizeSpinner->setSuffix(QStringLiteral(" pt"));
    sizeSpinner->setMinimumWidth(FONT_SIZE_MIN_WIDTH);
    sizeSpinner->setMaximumWidth(FONT_SIZE_MAX_WIDTH);
    sizeSpinner->setKeyboardTracking(false);
    QObject::connect(sizeSpinner, &QSpinBox::valueChanged, &m_connectionContext,
                     [this](int size) {
                         if (editor::BookEditor* text = fontTarget()) {
                             text->setSelectionFontSize(size);
                         }
                     });
    m_fontSizeSpinner = sizeSpinner;
    return sizeSpinner;
}

editor::BookEditor* ToolbarManager::fontTarget() const {
    if (m_fontWidgetsSyncing || !m_getEditorCallback) {
        return nullptr;
    }
    EditorPanel* editor = m_getEditorCallback();
    return editor != nullptr ? editor->getBookEditor() : nullptr;
}

void ToolbarManager::connectFontWidgets(std::function<EditorPanel*()> getEditor) {
    m_getEditorCallback = std::move(getEditor);
}

void ToolbarManager::followLookOf(EditorPanel* editor) {
    editor::BookEditor* text = editor != nullptr ? editor->getBookEditor() : nullptr;
    if (text == m_lookFollowed) {
        return;
    }
    QObject::disconnect(m_lookFollowing);
    m_lookFollowed = text;
    if (text != nullptr) {
        // The editor is the text's parent: it is there while the text tells of its look
        m_lookFollowing = QObject::connect(text, &editor::BookEditor::appearanceChanged,
                                           &m_connectionContext,
                                           [this, editor]() { syncFontWidgetsToEditor(editor); });
    }
}

void ToolbarManager::syncFontWidgetsToEditor(EditorPanel* editor) {
    followLookOf(editor);
    // The font UNDER THE CARET, not just the editor's default: currentFontFamily() and
    // currentFontSize() read the format at the cursor, so moving into formatted text updates
    // the fields. A chapter of a book open read-only shows its font, but takes no other;
    // without an editor the fields show the default font, disabled
    const editor::BookEditor* text = editor != nullptr ? editor->getBookEditor() : nullptr;
    const QString family = text != nullptr
                               ? text->currentFontFamily()
                               : QString::fromLatin1(editor::DEFAULT_TEXT_FONT_FAMILY);
    const int size = text != nullptr ? text->currentFontSize() : editor::DEFAULT_TEXT_FONT_SIZE;
    const bool changes = text != nullptr && !text->isReadOnly();

    // The fields change without changing the text
    m_fontWidgetsSyncing = true;
    if (m_fontComboBox != nullptr) {
        m_fontComboBox->setCurrentFont(QFont(family, size));
        m_fontComboBox->setEnabled(changes);
    }
    if (m_fontSizeSpinner != nullptr) {
        m_fontSizeSpinner->setValue(size);
        m_fontSizeSpinner->setEnabled(changes);
    }
    m_fontWidgetsSyncing = false;
}

} // namespace kalahari::gui
