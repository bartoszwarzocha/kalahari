// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file json_fields.h
/// @brief The fields of JSON objects: the path of a field in the problems found when reading,
///        and a key set when writing, or taken out when there is nothing to keep

#ifndef KALAHARI_CORE_JSON_FIELDS_H
#define KALAHARI_CORE_JSON_FIELDS_H

#include <QJsonArray>
#include <QJsonObject>
#include <QLatin1Char>
#include <QLatin1String>
#include <QMap>
#include <QString>
#include <QStringList>

#include <functional>
#include <initializer_list>
#include <optional>

namespace kalahari::core::json_fields {

/// @brief The path of @p key in the object of field @p field, as the problems name it:
///        "kinds.chapter" with "name" is "kinds.chapter.name"; @p key alone in the top object
[[nodiscard]] inline QString pathOf(const QString& field, const char* key) {
    return field.isEmpty() ? QString::fromLatin1(key)
                           : field + QLatin1Char('.') + QLatin1String(key);
}

/// @brief Set @p key of @p json to @p value, or take it out when @p value is empty: a text, an
///        array or an object
template <typename Value>
void setOrRemove(QJsonObject& json, QLatin1String key, const Value& value) {
    if (value.isEmpty()) {
        json.remove(key);
    } else {
        json.insert(key, value);
    }
}

/// @brief Set @p key of @p json to @p number, or take it out when it is not above 0
inline void setOrRemove(QJsonObject& json, QLatin1String key, int number) {
    if (number > 0) {
        json.insert(key, number);
    } else {
        json.remove(key);
    }
}

/// @brief Set @p key of @p json to the array of @p texts, or take it out when there are none
inline void setOrRemove(QJsonObject& json, QLatin1String key, const QStringList& texts) {
    setOrRemove(json, key, QJsonArray::fromStringList(texts));
}

/// @brief Set @p key of @p json to the object of @p texts by their names, or take it out when
///        there are none
inline void setOrRemove(QJsonObject& json, QLatin1String key, const QMap<QString, QString>& texts) {
    QJsonObject object;
    for (auto it = texts.constBegin(); it != texts.constEnd(); ++it) {
        object.insert(it.key(), it.value());
    }
    setOrRemove(json, key, object);
}

/// @brief Set @p key of @p json to what @p toJson makes of @p data, or take it out when
///        @p data is empty
template <typename Data, typename ToJson>
void setOrRemove(QJsonObject& json, QLatin1String key, const Data& data, ToJson toJson) {
    if (data.isEmpty()) {
        json.remove(key);
    } else {
        json.insert(key, std::invoke(toJson, data));
    }
}

/// @brief Set @p key of @p json to what @p toJson makes of @p data, or take it out without
///        @p data
template <typename Data, typename ToJson>
void setOrRemove(QJsonObject& json, QLatin1String key, const std::optional<Data>& data,
                 ToJson toJson) {
    if (data) {
        json.insert(key, std::invoke(toJson, *data));
    } else {
        json.remove(key);
    }
}

/// @brief setOrRemove() with the key written as a literal: "color"
template <typename... Rest>
void setOrRemove(QJsonObject& json, const char* key, const Rest&... rest) {
    setOrRemove(json, QLatin1String(key), rest...);
}

/// @brief The fields of @p json that the program does not know: all but @p known, kept as they
///        are for a version of the program that knows them
[[nodiscard]] inline QJsonObject unknownOf(QJsonObject json,
                                           std::initializer_list<QLatin1String> known) {
    for (const QLatin1String key : known) {
        json.remove(key);
    }
    return json;
}

}  // namespace kalahari::core::json_fields

#endif  // KALAHARI_CORE_JSON_FIELDS_H
