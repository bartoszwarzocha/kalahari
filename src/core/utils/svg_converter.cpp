// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file svg_converter.cpp
/// @brief Implementation of SvgConverter

#include "kalahari/core/utils/svg_converter.h"

#include "kalahari/core/logger.h"

#include <QCoreApplication>
#include <QDomDocument>
#include <QRegularExpression>
#include <QXmlStreamReader>

namespace kalahari::core {

namespace {

/// Whether an element gets fill="none" from the nearest ancestor that sets a fill, as the
/// invisible square of the Material icons does from its <g fill="none">
bool inheritsNoFill(const QDomElement& element) {
    for (QDomNode node = element.parentNode(); node.isElement(); node = node.parentNode()) {
        const QDomElement ancestor = node.toElement();
        if (ancestor.hasAttribute("fill")) {
            return ancestor.attribute("fill") == "none";
        }
    }
    return false;
}

/// @brief A message for the writer, translated (lupdate finds it in gui/utils/core_texts.cpp)
QString message(const char* source) {
    return QCoreApplication::translate("kalahari::core::SvgConverter", source);
}

/// @brief The opacity of drawable element @p element (1.0 without one, or with one that is not
///        a number), which loses it
double takeOpacity(QDomElement& element) {
    if (!element.hasAttribute("opacity")) {
        return 1.0;
    }
    bool ok = false;
    const double opacity = element.attribute("opacity").toDouble(&ok);
    element.removeAttribute("opacity");
    return ok ? opacity : 1.0;
}

/// @brief Whether drawable element @p element, a @p tagName, is filled with a color of the
///        icon: one with a fill of its own that is not "none", and one without a fill of its
///        own nor an inherited "none" that is a path with data or another shape
bool takesColor(const QDomElement& element, const QString& tagName) {
    if (element.hasAttribute("fill")) {
        return element.attribute("fill") != "none";
    }
    return !inheritsNoFill(element) && (element.hasAttribute("d") || tagName != "path");
}

} // anonymous namespace

// ============================================================================
// SvgConverter Implementation
// ============================================================================

SvgConversionResult SvgConverter::convertToTemplate(const QString& svgData) {
    Logger::getInstance().debug("SvgConverter: Converting SVG ({} bytes)", svgData.length());

    // Step 1: Validate input SVG
    SvgConversionResult validationResult = validate(svgData);
    if (!validationResult.success) {
        Logger::getInstance().error("SvgConverter: Validation failed: {}",
                                    validationResult.errorMessage.toStdString());
        return validationResult;
    }

    // Step 2: Replace color attributes with placeholders
    QString convertedSvg = replaceColorPlaceholders(svgData);

    // Step 3: Minify SVG
    convertedSvg = minifySvg(convertedSvg);

    // Step 4: Final validation
    const SvgConversionResult finalValidation = validate(convertedSvg);
    if (!finalValidation.success) {
        Logger::getInstance().error("SvgConverter: Converted SVG is invalid: {}",
                                    finalValidation.errorMessage.toStdString());
        return {.success = false,
                .svg = QString(),
                .errorMessage = message("Conversion produced invalid SVG: %1")
                                    .arg(finalValidation.errorMessage)};
    }

    Logger::getInstance().info("SvgConverter: ✓ Conversion successful ({} → {} bytes)",
                               svgData.length(), convertedSvg.length());

    return {.success = true, .svg = convertedSvg, .errorMessage = QString()};
}

SvgConversionResult SvgConverter::validate(const QString& svgData) {
    if (svgData.isEmpty()) {
        return {.success = false,
                .svg = QString(),
                .errorMessage = message("The SVG file is empty")};
    }

    // Check 1: Valid XML syntax
    QDomDocument doc;

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    // Qt 6.5+: Use ParseResult struct
    auto parseResult = doc.setContent(svgData);
    if (!parseResult) {
        const QString error = message("Invalid XML in line %1, column %2: %3")
                             .arg(parseResult.errorLine)
                             .arg(parseResult.errorColumn)
                             .arg(parseResult.errorMessage);
        return {.success = false, .svg = QString(), .errorMessage = error};
    }
#else
    // Qt 6.4 and earlier: Use old setContent signature with output parameters
    QString errorMsg;
    int errorLine = 0;
    int errorColumn = 0;
    if (!doc.setContent(svgData, &errorMsg, &errorLine, &errorColumn)) {
        QString error = message("Invalid XML in line %1, column %2: %3")
                       .arg(errorLine)
                       .arg(errorColumn)
                       .arg(errorMsg);
        return {false, QString(), error};
    }
#endif

    // Check 2: Root element is <svg>
    const QDomElement root = doc.documentElement();
    if (root.tagName() != "svg") {
        return {.success = false,
                .svg = QString(),
                .errorMessage = message("The file is not an SVG image (its root element is <%1>)")
                                    .arg(root.tagName())};
    }

    // Check 3: Has viewBox attribute
    if (!root.hasAttribute("viewBox") && !root.hasAttribute("viewbox")) {
        return {.success = false,
                .svg = QString(),
                .errorMessage = message("The <svg> element has no viewBox attribute")};
    }

    // Note: SVG with no drawable elements is valid - just nothing to convert
    // All checks passed
    return {.success = true, .svg = QString(), .errorMessage = QString()};
}

QString SvgConverter::replaceColorPlaceholders(const QString& svgXml) {
    // Use QDomDocument for safe XML manipulation
    QDomDocument doc;
    auto parseResult = doc.setContent(svgXml);
    if (!parseResult) {
        Logger::getInstance().warn("SvgConverter: Failed to parse SVG for color replacement");
        return svgXml; // Return original on parse failure
    }

    // Process all drawable elements (path, circle, rect, polygon, etc.)
    const QStringList drawableElements = {"path",     "circle",  "rect", "polygon",
                                          "polyline", "ellipse", "line"};

    for (const QString& tagName : drawableElements) {
        const QDomNodeList elements = doc.elementsByTagName(tagName);

        for (int i = 0; i < elements.count(); ++i) {
            QDomElement element = elements.at(i).toElement();
            if (element.isNull()) {
                continue;
            }

            // The opacity is encoded in the choice of the color
            const QString colorPlaceholder =
                takeOpacity(element) <= 0.5 ? "{COLOR_SECONDARY}" : "{COLOR_PRIMARY}";
            if (takesColor(element, tagName)) {
                element.setAttribute("fill", colorPlaceholder);
            }
        }
    }

    return doc.toString(-1); // -1 = no indentation (compact)
}

QString SvgConverter::minifySvg(const QString& svgXml) {
    QString result = svgXml;

    // Remove XML comments <!-- ... -->
    const QRegularExpression commentRegex("<!--.*?-->",
                                          QRegularExpression::DotMatchesEverythingOption);
    result.remove(commentRegex);

    // Remove <metadata>...</metadata>
    const QRegularExpression metadataRegex("<metadata[^>]*>.*?</metadata>",
                                           QRegularExpression::DotMatchesEverythingOption);
    result.remove(metadataRegex);

    // Remove <title>...</title>
    const QRegularExpression titleRegex("<title[^>]*>.*?</title>",
                                        QRegularExpression::DotMatchesEverythingOption);
    result.remove(titleRegex);

    // Remove <desc>...</desc>
    const QRegularExpression descRegex("<desc[^>]*>.*?</desc>",
                                       QRegularExpression::DotMatchesEverythingOption);
    result.remove(descRegex);

    // Remove unnecessary xmlns:* (preserve xmlns and xmlns:xlink)
    // Example: xmlns:sketch="http://..." → remove
    const QString xmlnsPattern = R"(\s+xmlns:(?!xlink)[^\s=]+="[^"]*")";
    const QRegularExpression unnecessaryXmlnsRegex(xmlnsPattern);
    result.remove(unnecessaryXmlnsRegex);

    // Normalize whitespace (collapse multiple spaces/newlines)
    result = result.trimmed();
    result.replace(QRegularExpression(R"(\s+)"), " ");

    // Remove spaces around element boundaries (compact output)
    result.replace(QRegularExpression("> <"), "><");

    return result;
}

double SvgConverter::getOpacityFromAttributes(const QString& elementAttributes) {
    // Search for opacity="value" attribute
    const QString opacityPattern = R"re(opacity\s*=\s*"([0-9.]+)")re";
    const QRegularExpression opacityRegex(opacityPattern);
    const QRegularExpressionMatch match = opacityRegex.match(elementAttributes);

    if (match.hasMatch()) {
        const QString opacityStr = match.captured(1);
        bool ok = false;
        const double opacity = opacityStr.toDouble(&ok);
        if (ok) {
            return opacity;
        }
    }

    // No opacity attribute found = fully opaque
    return 1.0;
}

}  // namespace kalahari::core
