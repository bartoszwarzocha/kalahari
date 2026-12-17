// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file linked_materials_box.h
/// @brief The materials linked with an element of the book or a section, in its page of the
/// Properties panel

#ifndef KALAHARI_GUI_PANELS_LINKED_MATERIALS_BOX_H
#define KALAHARI_GUI_PANELS_LINKED_MATERIALS_BOX_H

#include <QGroupBox>
#include <QString>

class QLabel;
class QListWidget;
class QMenu;
class QToolButton;

namespace kalahari::core {
class ProjectManager;
struct ElementLink;
}  // namespace kalahari::core

namespace kalahari::gui {

/// @brief The materials linked with an element of the book or a section, in its page of the
/// Properties panel: each with its picture, its title and its first field
///
/// A click chooses a material, a double-click or Enter opens it, "+" or Insert opens Link with
/// the materials of the Workshop, and "-" or Delete takes the link out of the material; the
/// menu of a row has it all too (menuOpening()). The link is saved once, with the material.
class LinkedMaterialsBox : public QGroupBox {
    Q_OBJECT

public:
    /// @brief An empty box of the materials of @p book
    explicit LinkedMaterialsBox(core::ProjectManager& book, QWidget* parent = nullptr);
    /// @note What the list does while the box is destroyed does not reach the box
    ~LinkedMaterialsBox() override;
    Q_DISABLE_COPY_MOVE(LinkedMaterialsBox)

    /// @brief Show the materials linked with @p link, an element or a section
    /// (core::BookProject::sectionLink()); @p emptyText says that it has none
    void showLinked(const QString& link, const QString& emptyText);

    /// @brief Show again the materials linked with the same element or section
    void refresh();

    /// @brief The element or section it shows the materials of
    [[nodiscard]] QString link() const { return m_link; }

    /// @brief The list of the linked materials
    [[nodiscard]] QListWidget* list() const { return m_list; }
    /// @brief "+": link materials of the Workshop
    [[nodiscard]] QToolButton* addButton() const { return m_addButton; }
    /// @brief "-": take the link out of the chosen material
    [[nodiscard]] QToolButton* removeButton() const { return m_removeButton; }
    /// @brief The text instead of the list when nothing is linked
    [[nodiscard]] QLabel* emptyLabel() const { return m_emptyLabel; }
    /// @brief The menu of a row, filled when it opens
    [[nodiscard]] QMenu* rowMenu() const { return m_menu; }

public slots:
    /// @brief Open Link with the materials of the Workshop and link what is checked there
    void editMaterials();

    /// @brief Take the link out of the current material
    void removeMaterial();

signals:
    /// @brief Open material @p elementId
    void requestOpenMaterial(const QString& elementId);

    /// @brief The menu of the row of material @p materialId (empty: of no row) was filled and
    /// opens: what has it adds its actions to @p menu
    void menuOpening(QMenu* menu, const QString& materialId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    /// @brief The list of the materials, under the buttons
    void createList();

    /// @brief Enter, Insert and Delete of the list: @p event, a key of the list
    /// @return Whether the list took the key
    bool handleListKey(QEvent* event);

    /// @brief The buttons follow the rows and a book open read-only
    void updateButtons();

    /// @brief Fill the menu of the current row as it opens
    void fillMenu();

    /// @brief Give material @p material the link to the element or section shown, as @p link
    /// sets it
    /// @return Whether it was saved; true when the material has the link so already
    bool linkMaterial(const QString& material, const core::ElementLink& link);

    /// @brief Take the link to the element or section shown out of material @p material
    /// @return Whether it was saved; true when the material is not found
    bool unlinkMaterial(const QString& material);

    QString m_link;
    QString m_emptyText;
    QListWidget* m_list = nullptr;
    QLabel* m_emptyLabel = nullptr;
    QToolButton* m_addButton = nullptr;
    QToolButton* m_removeButton = nullptr;
    QMenu* m_menu = nullptr;
    int m_settingsListener = 0;  ///< core::SettingsManager::subscribe() id
    core::ProjectManager& m_book;  ///< The book of its window
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_LINKED_MATERIALS_BOX_H
