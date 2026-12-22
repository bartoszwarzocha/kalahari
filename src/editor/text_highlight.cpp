// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_highlight.cpp
/// @brief The wave under a word with an issue

#include <kalahari/editor/text_highlight.h>

#include <QPainterPath>
#include <QPointF>

#include <algorithm>
#include <cmath>

namespace kalahari::editor {

QPainterPath issueWave(qreal left, qreal right, qreal baseline, qreal amplitude) {
    const qreal y = baseline + amplitude + 1.0;
    const qreal step = 2.0 * amplitude;
    QPainterPath wave(QPointF(left, y));
    const auto steps = static_cast<int>(std::ceil((right - left) / step));
    for (int i = 1; i <= steps; ++i) {
        wave.lineTo(QPointF(std::min(left + (i * step), right),
                            i % 2 == 1 ? y - amplitude : y + amplitude));
    }
    return wave;
}

}  // namespace kalahari::editor
