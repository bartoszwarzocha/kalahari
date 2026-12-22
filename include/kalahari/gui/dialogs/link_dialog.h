// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file link_dialog.h
/// @brief Link: what a material is about, the materials of an element of the book, or the
/// chapters of a card

#ifndef KALAHARI_GUI_DIALOGS_LINK_DIALOG_H
#define KALAHARI_GUI_DIALOGS_LINK_DIALOG_H

#include "kalahari/core/book_project.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

namespace kalahari::gui::dialogs {

/// @brief Link: a tree of the open book with boxes to check
///
/// For a material, the tree has the book with its sections and their elements, and the
/// Workshop with its elements in groups of their kinds; the sections and the elements can be
/// checked, the book, the Workshop and its groups cannot, and the material itself is not
/// there. For an element of the book, or a section, the tree has the materials of the
/// Workshop. For a card of a character, a location or an item, the tree has the book with its
/// sections and their elements, and only the elements can be checked. What is linked now is
/// checked.
///
/// At the right, the link of the current item, while it is checked: its role, the paragraph
/// of the text it names (when links may name one, core::LinkRoles::paragraphsShown()) and a
/// note. A new link gets the role the kind of the material or the card suggests
/// (ProjectManager::newLink()), and a quote the first paragraph that has its words; an item
/// checked again gets back what it had. A card offers the roles of its kind in the chapters
/// (core::LinkRoles::ofCard()).
///
/// Typing filters the tree also while the tree has the keys: the letters go to the filter
/// above it. The arrows choose, Space checks, Tab goes to the role, Enter links and Esc
/// closes. On a small screen only the tree scrolls.
class LinkDialog : public KalahariDialog {
    Q_OBJECT

public:
    /// @brief What the boxes of the tree link
    enum class Mode {
        Targets,    ///< What a material is about: sections and elements
        Materials,  ///< The materials about an element or a section
        Chapters    ///< The chapters a card is in: the elements of the book
    };

    /// @brief Create the dialog for the open book
    /// @param book The book of its window
    /// @param mode What the boxes link
    /// @param link The material (Targets), the element or section (Materials,
    ///        core::BookProject::sectionLink()), or the card (Chapters)
    /// @param parent Parent widget
    LinkDialog(const core::ProjectManager& book, Mode mode, const QString& link,
               QWidget* parent = nullptr);

    /// @brief The checked links, in the order of the tree
    [[nodiscard]] QStringList checkedLinks() const;

    /// @brief The links checked when the dialog opened, in the order of the tree
    [[nodiscard]] const QStringList& initialLinks() const { return m_initial; }

    /// @brief The link of item @p id with the role, paragraph and note set for it: of the
    /// material or the card with element or section @p id (Targets, Chapters), or of material
    /// @p id with the element or section (Materials)
    [[nodiscard]] core::ElementLink linkOf(const QString& id) const;

    /// @brief Make the item of @p id the current one, whose link the right side shows
    void setCurrentLink(const QString& id);

    /// @brief The role of the current link
    [[nodiscard]] QComboBox* roleCombo() const { return m_role; }

    /// @brief The paragraph of the current link
    [[nodiscard]] QComboBox* paragraphCombo() const { return m_paragraph; }

    /// @brief The note of the current link
    [[nodiscard]] QLineEdit* noteEdit() const { return m_note; }

    /// @brief The tree
    [[nodiscard]] QTreeWidget* tree() const { return m_tree; }

    /// @brief The filter above the tree
    [[nodiscard]] QLineEdit* filterEdit() const { return m_filter; }

    /// @brief Item of link @p link, or nullptr
    [[nodiscard]] QTreeWidgetItem* itemOf(const QString& link) const;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    /// @brief The title of the window and its button, for what it links
    void showHeading();

    /// @brief The roles a link can have: those of materials, or of the kind of the card
    void fillRoles();

    /// @brief The book and the Workshop, for a material; the book, for a card
    void fillTargets(const QString& material);

    /// @brief The items of @p elements and of the elements inside them under @p parent,
    /// checked when @p links has them
    void addElementTargets(QTreeWidgetItem* parent, const QList<core::ProjectElement>& elements,
                           const QStringList& links);

    /// @brief The materials of the Workshop, for an element or a section
    void fillMaterials(const QString& link);

    /// @brief Show only the items whose titles have @p text, and those above them
    void filter(const QString& text);

    /// @brief Show only the items whose titles have @p wanted, those above them and those
    ///        inside them
    void showMatching(const QString& wanted);

    /// @brief The right side: the link of @p item, or why there is none to set
    void showLink(QTreeWidgetItem* item);

    /// @brief Item @p item was checked or unchecked: a new link gets its role and paragraph
    void itemChecked(QTreeWidgetItem* item);

    /// @brief The paragraphs of the text of the link of item @p id, with the current one of
    /// @p link
    void fillParagraphs(const QString& id, const core::ElementLink& link);

    /// @brief The writer changed the right side: the link of the current item takes it
    void takeLink();

    /// @brief The material or the card of the link of item @p id: the one of the dialog
    /// (Targets, Chapters), else @p id
    [[nodiscard]] QString materialOf(const QString& id) const;

    /// @brief The element whose text the link of item @p id names a paragraph of: @p id
    /// (Targets, Chapters), else the element of the dialog
    [[nodiscard]] QString textOf(const QString& id) const;

    /// @brief The first paragraph of @p paragraphs (from 1) with the words of quote
    /// @p material; 0 when it is no quote or no paragraph has them
    [[nodiscard]] int paragraphOfQuote(const QString& material,
                                       const QStringList& paragraphs) const;

    /// @brief Whether the links are of the material or the card of the dialog with what the
    /// items name (Targets, Chapters), not of the materials with the element of the dialog
    [[nodiscard]] bool linksOut() const { return m_mode != Mode::Materials; }

    Mode m_mode;
    QString m_link;
    int m_knownRoles = 0;     ///< The roles of the list it offers, before one of a later version
    QStringList m_initial;
    QHash<QString, core::ElementLink> m_links;  ///< Item -> its link, also when unchecked
    QStringList m_paragraphs;  ///< The paragraphs of the text of the link shown
    QString m_shown;          ///< The item whose link the right side shows; empty: none
    bool m_showing = false;   ///< The right side is being filled, not changed by the writer
    QLineEdit* m_filter = nullptr;
    QTreeWidget* m_tree = nullptr;
    QGroupBox* m_linkGroup = nullptr;
    QComboBox* m_role = nullptr;
    QLabel* m_paragraphLabel = nullptr;
    QComboBox* m_paragraph = nullptr;
    QLineEdit* m_note = nullptr;
    QLabel* m_linkHint = nullptr;
    const core::ProjectManager& m_book;  ///< The book of its window
};

/// @brief Choose in the Link window what material @p elementId of @p book is linked with
///
/// The links kept stay in their order, the new ones come after them; each as it is set in the
/// window.
/// @param book The book of the window
/// @param currentLink The link the window starts at; empty: its first item
/// @return The links of the material the writer chose; none when the writer closed the window
std::optional<QList<core::ElementLink>> chooseLinks(const core::ProjectManager& book,
                                                    const QString& elementId,
                                                    const QString& currentLink, QWidget* parent);

/// @brief Choose in the Link window the chapters card @p cardId of @p book is in
///
/// The links with what the window does not show, such as the relations with other cards,
/// stay as they are; those with the elements of the book kept stay in their order, and the
/// new ones come after them, each as it is set in the window.
/// @param currentLink The chapter the window starts at; empty: its first one
/// @return All the links of the card; none when the writer closed the window
std::optional<QList<core::ElementLink>> chooseChapters(const core::ProjectManager& book,
                                                       const QString& cardId,
                                                       const QString& currentLink,
                                                       QWidget* parent);

} // namespace kalahari::gui::dialogs

#endif  // KALAHARI_GUI_DIALOGS_LINK_DIALOG_H
