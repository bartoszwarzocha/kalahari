// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file item_templates.h
/// @brief Template registry for NewItemDialog - project and file templates
///
/// TemplateRegistry provides a centralized, extensible system for managing
/// templates used in the New Item dialog. Designed for future Python plugin
/// extensibility.
///
/// OpenSpec #00033: Project File System - Phase C

#ifndef KALAHARI_GUI_DIALOGS_ITEM_TEMPLATES_H
#define KALAHARI_GUI_DIALOGS_ITEM_TEMPLATES_H

#include <QString>
#include <QStringList>

#include <map>
#include <vector>

namespace kalahari::gui::dialogs {

// ============================================================================
// TemplateInfo - Template metadata for display
// ============================================================================

/// @brief Metadata structure for template display in NewItemDialog
///
/// Contains all information needed to display and describe a template
/// to the user in the New Project/New File dialogs.
///
/// @note Future: Python plugins will be able to register custom templates
/// using this structure via the TemplateRegistry API.
struct TemplateInfo {
    QString id;              ///< Unique identifier (e.g., "template.novel", "template.chapter")
    QString name;            ///< Display name (e.g., "Novel", "Chapter")
    QString description;     ///< Multi-line description for preview area
    QString iconId;          ///< Icon command ID for ArtProvider (e.g., "template.novel")
    QStringList features;    ///< Feature bullet points for preview
    QString fileExtension;   ///< Output file extension (for file templates, e.g., ".rtf")
    QString typeId;          ///< Package of the book type a project template makes, e.g.
                             ///< "kalahari.novel"; empty: a user project, without a type
    bool isBuiltin = true;   ///< True for built-in templates, false for plugin-added

    /// @brief Check if template info is valid
    /// @return True if id and name are non-empty
    [[nodiscard]] bool isValid() const { return !id.isEmpty() && !name.isEmpty(); }
};

// ============================================================================
// TemplateRegistry - Singleton template manager
// ============================================================================

/// @brief Central registry for project and file templates
///
/// TemplateRegistry manages all available templates for creating new projects
/// and files. It follows the singleton pattern like ArtProvider and provides
/// a plugin-friendly API for future extensibility.
///
/// Usage:
/// @code
/// // Get available project templates
/// auto projectTemplates = TemplateRegistry::getInstance().getProjectTemplates();
///
/// // Get specific template
/// auto novelTemplate = TemplateRegistry::getInstance().getTemplate("template.novel");
///
/// // Plugin registration (future)
/// TemplateInfo customTemplate;
/// customTemplate.id = "plugin.custom_novel";
/// customTemplate.name = "Custom Novel";
/// // ... set other fields
/// TemplateRegistry::getInstance().registerProjectTemplate(customTemplate);
/// @endcode
///
/// @see TemplateInfo
class TemplateRegistry {
public:
    /// @brief Get singleton instance
    /// @return Reference to the singleton TemplateRegistry
    static TemplateRegistry& getInstance();

    // Prevent copy and move (singleton)
    TemplateRegistry(const TemplateRegistry&) = delete;
    TemplateRegistry& operator=(const TemplateRegistry&) = delete;
    TemplateRegistry(TemplateRegistry&&) = delete;
    TemplateRegistry& operator=(TemplateRegistry&&) = delete;

    // ========================================================================
    // Plugin-friendly registration API
    // ========================================================================

    /// @brief Register a new project template
    /// @param info Template metadata
    /// @note If template with same ID exists, it will be replaced
    /// @note Emits no signals - caller should refresh UI if needed
    void registerProjectTemplate(const TemplateInfo& info);

    /// @brief Register a new file template
    /// @param info Template metadata
    /// @note If template with same ID exists, it will be replaced
    /// @note Emits no signals - caller should refresh UI if needed
    void registerFileTemplate(const TemplateInfo& info);

    /// @brief Unregister a template by ID
    /// @param id Template ID to remove
    /// @return True if template was found and removed
    /// @note Works for both project and file templates
    bool unregisterTemplate(const QString& id);

    // ========================================================================
    // Query API
    // ========================================================================

    /// @brief Get all registered project templates
    /// @return Vector of TemplateInfo for project templates
    /// @note Templates are returned in registration order (builtin first)
    [[nodiscard]] std::vector<TemplateInfo> getProjectTemplates() const;

    /// @brief Get all registered file templates
    /// @return Vector of TemplateInfo for file templates
    /// @note Templates are returned in registration order (builtin first)
    [[nodiscard]] std::vector<TemplateInfo> getFileTemplates() const;

    /// @brief Get template by ID
    /// @param id Template ID to find
    /// @return TemplateInfo if found, invalid TemplateInfo otherwise
    /// @note Check result with TemplateInfo::isValid()
    [[nodiscard]] TemplateInfo getTemplate(const QString& id) const;

    /// @brief Check if template exists
    /// @param id Template ID to check
    /// @return True if template is registered
    [[nodiscard]] bool hasTemplate(const QString& id) const;

    // ========================================================================
    // Utility
    // ========================================================================

    /// @brief Get count of registered project templates
    /// @return Number of project templates
    [[nodiscard]] size_t projectTemplateCount() const { return m_projectTemplates.size(); }

    /// @brief Get count of registered file templates
    /// @return Number of file templates
    [[nodiscard]] size_t fileTemplateCount() const { return m_fileTemplates.size(); }

private:
    /// @brief Private constructor (singleton)
    TemplateRegistry();

    /// @brief Destructor
    ~TemplateRegistry() = default;

    /// @brief Load built-in project and file templates
    void loadBuiltinTemplates();

    /// @brief Load built-in project templates
    void loadBuiltinProjectTemplates();

    /// @brief Load built-in file templates
    void loadBuiltinFileTemplates();

    /// @brief Project templates storage (id -> info)
    std::map<QString, TemplateInfo> m_projectTemplates;

    /// @brief File templates storage (id -> info)
    std::map<QString, TemplateInfo> m_fileTemplates;

    /// @brief Order of project template IDs (for consistent iteration)
    std::vector<QString> m_projectTemplateOrder;

    /// @brief Order of file template IDs (for consistent iteration)
    std::vector<QString> m_fileTemplateOrder;
};

} // namespace kalahari::gui::dialogs

#endif  // KALAHARI_GUI_DIALOGS_ITEM_TEMPLATES_H
