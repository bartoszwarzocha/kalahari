// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_objects.cpp
/// @brief The objects of a text (a horizontal line, a scene break, a page break, a list of
///        figures): their characters, their KML elements and the attributes of a scene

#include <kalahari/editor/paragraph_styles.h>

#include <QString>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QVariantMap>

namespace kalahari::editor {

TextObject textObjectOf(const QTextFormat& format) {
    switch (format.objectType()) {
        case HORIZONTAL_RULE_OBJECT: return TextObject::HorizontalRule;
        case SCENE_BREAK_OBJECT: return TextObject::SceneBreak;
        case PAGE_BREAK_OBJECT: return TextObject::PageBreak;
        case FIGURE_LIST_OBJECT: return TextObject::FigureList;
        default: return TextObject::None;
    }
}

QTextCharFormat objectCharFormat(TextObject object) {
    QTextCharFormat format;
    switch (object) {
        case TextObject::HorizontalRule: format.setObjectType(HORIZONTAL_RULE_OBJECT); break;
        case TextObject::SceneBreak: format.setObjectType(SCENE_BREAK_OBJECT); break;
        case TextObject::PageBreak: format.setObjectType(PAGE_BREAK_OBJECT); break;
        case TextObject::FigureList: format.setObjectType(FIGURE_LIST_OBJECT); break;
        case TextObject::None: break;
    }
    return format;
}

TextObject blockObject(const QTextBlock& block) {
    // The object's character and the paragraph separator
    if (!block.isValid() || block.length() != 2) {
        return TextObject::None;
    }
    const QTextBlock::iterator it = block.begin();
    if (it.atEnd()) {
        return TextObject::None;
    }
    const QTextFragment fragment = it.fragment();
    if (fragment.length() != 1 || fragment.text().at(0) != QChar::ObjectReplacementCharacter) {
        return TextObject::None;
    }
    return textObjectOf(fragment.charFormat());
}

QString sceneBreakLookName(SceneBreakLook look) {
    switch (look) {
        case SceneBreakLook::Asterisks: return QStringLiteral("asterisks");
        case SceneBreakLook::Asterism: return QStringLiteral("asterism");
        case SceneBreakLook::Fleuron: return QStringLiteral("fleuron");
        case SceneBreakLook::Line: return QStringLiteral("line");
        case SceneBreakLook::Blank: return QStringLiteral("blank");
    }
    return QStringLiteral("asterisks");
}

SceneBreakLook sceneBreakLookFromName(const QString& name) {
    for (const SceneBreakLook look : {SceneBreakLook::Asterisks, SceneBreakLook::Asterism,
                                      SceneBreakLook::Fleuron, SceneBreakLook::Line,
                                      SceneBreakLook::Blank}) {
        if (name == sceneBreakLookName(look)) {
            return look;
        }
    }
    return SceneBreakLook::Asterisks;
}

QString sceneBreakText(SceneBreakLook look) {
    switch (look) {
        // Spaced as wide as a letter M: a break, not three words
        case SceneBreakLook::Asterisks: return QStringLiteral("*\u2003*\u2003*");
        case SceneBreakLook::Asterism: return QStringLiteral("\u2042");  // ⁂
        case SceneBreakLook::Fleuron: return QStringLiteral("\u2766");  // ❦
        case SceneBreakLook::Line:
        case SceneBreakLook::Blank: break;
    }
    return {};
}

QString kmlElementOf(TextObject object) {
    switch (object) {
        case TextObject::HorizontalRule: return QStringLiteral("hr");
        case TextObject::SceneBreak: return QStringLiteral("scene-break");
        case TextObject::PageBreak: return QStringLiteral("page-break");
        case TextObject::FigureList: return QStringLiteral("list-of-figures");
        case TextObject::None: break;
    }
    return {};
}

TextObject textObjectOfElement(const QString& element) {
    if (element == QLatin1String("hr")) {
        return TextObject::HorizontalRule;
    }
    if (element == QLatin1String("scene-break")) {
        return TextObject::SceneBreak;
    }
    if (element == QLatin1String("page-break")) {
        return TextObject::PageBreak;
    }
    if (element == QLatin1String("list-of-figures")) {
        return TextObject::FigureList;
    }
    return TextObject::None;
}

const QStringList& sceneBreakAttributeNames() {
    static const QStringList NAMES{QStringLiteral("title"), QStringLiteral("description"),
                                   QStringLiteral("pov"),   QStringLiteral("place"),
                                   QStringLiteral("time"),  QStringLiteral("color"),
                                   QStringLiteral("status")};
    return NAMES;
}

SceneBreakAttributes sceneBreakAttributes(const QTextFormat& format) {
    SceneBreakAttributes attributes;
    if (textObjectOf(format) != TextObject::SceneBreak ||
        !format.hasProperty(SCENE_ATTRIBUTES_PROPERTY)) {
        return attributes;
    }
    const QVariantMap stored = format.property(SCENE_ATTRIBUTES_PROPERTY).toMap();
    for (const QString& name : sceneBreakAttributeNames()) {
        if (const QString value = stored.value(name).toString(); !value.isEmpty()) {
            attributes.insert(name, value);
        }
    }
    return attributes;
}

QTextBlock sceneBreakBlock(const QTextDocument& document, int scene) {
    int breaks = 0;
    for (QTextBlock block = document.begin(); block.isValid() && scene > 0;
         block = block.next()) {
        if (blockObject(block) == TextObject::SceneBreak &&
            QTextCursor(block).currentTable() == nullptr && ++breaks == scene) {
            return block;
        }
    }
    return {};
}

void setSceneBreakAttributes(QTextCharFormat& format, const SceneBreakAttributes& attributes) {
    QVariantMap stored;
    for (const QString& name : sceneBreakAttributeNames()) {
        if (const QString value = attributes.value(name); !value.isEmpty()) {
            stored.insert(name, value);
        }
    }
    if (stored.isEmpty()) {
        format.clearProperty(SCENE_ATTRIBUTES_PROPERTY);
    } else {
        format.setProperty(SCENE_ATTRIBUTES_PROPERTY, stored);
    }
}

}  // namespace kalahari::editor
