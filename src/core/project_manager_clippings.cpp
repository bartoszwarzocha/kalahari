// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_clippings.cpp
/// @brief ProjectManager: clippings – the pieces of text cut to the Workshop

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/clipping.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <cerrno>
#include <functional>
#include <optional>

namespace kalahari::core {

KindRef ProjectManager::clippingKind() {
    return installedBookTypes().findKind(QString::fromLatin1(BASE_PACKAGE),
                                QString::fromLatin1(Clippings::KIND));
}

bool ProjectManager::isClipping(const ProjectElement& element) {
    return element.kind.packageId == QLatin1String(BASE_PACKAGE) &&
           element.kind.kindId == QLatin1String(Clippings::KIND);
}

QString ProjectManager::addClipping(const QString& title, const QString& kml,
                                    const ClippingData& data) {
    auto& logger = Logger::getInstance();
    if (!m_project || refusesChange("addClipping")) {
        return {};
    }
    const KindRef kind = clippingKind();
    if (!kind) {
        logger.error("addClipping: The base package has no clippings");
        return {};
    }

    // A book without the clippings among its kinds takes them
    QString clippingId = addToWorkshop(kind, title, kml);
    if (clippingId.isEmpty()) {
        return {};
    }
    // Its text is saved: without its origin it is still a clipping, which the writer finds
    if (!isEmpty(data) && !setClipping(clippingId, data)) {
        logger.warn("addClipping: '{}' was added without where it comes from",
                    title.toStdString());
    }
    return clippingId;
}

bool ProjectManager::setClipping(const QString& elementId, const ClippingData& data) {
    return changeDetails("setClipping", elementId,
                         [&data](ProjectElement& element) { element.clipping = data; });
}

}  // namespace kalahari::core
