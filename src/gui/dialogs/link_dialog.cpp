// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file link_dialog.cpp
/// @brief Link: what a material is about, the materials of an element of the book, or the
/// chapters of a card

#include "kalahari/gui/dialogs/link_dialog.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/link_roles.h"
#include "kalahari/core/material_kinds.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/link_names.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/utils/layout_utils.h"

#include <QCollator>
#include <QComboBox>
#include <QEvent>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <iterator>
#include <numeric>
#include <optional>
#include <utility>

namespace kalahari::gui::dialogs {

namespace {

/// The link of an item that can be checked; empty for the book, the Workshop and its groups
constexpr int LINK_ROLE = Qt::UserRole;

/// The excerpt of a paragraph of the list of paragraphs (Qt::UserRole is its number)
constexpr int EXCERPT_ROLE = Qt::UserRole + 1;

/// Rows of the tree it asks for, and those it keeps on a small screen
constexpr int TREE_ROWS = 14;
constexpr int MINIMUM_TREE_ROWS = 4;

/// Words of a paragraph in the list of paragraphs
constexpr int SHOWN_WORDS = 5;

/// Characters the list of paragraphs is wide enough for, and of a paragraph in its tooltip
constexpr int PARAGRAPH_CHARACTERS = 24;
constexpr int PARAGRAPH_TOOLTIP_CHARACTERS = 300;

/// Characters of a quote it finds in a text at least: fewer are in nearly every text
constexpr int MINIMUM_QUOTE = 8;

/// The words of quote @p material as a text has them: its description without the quotation
/// marks around it and with single spaces; empty for another material or a short quote
QString quoteWords(const core::ProjectElement* material) {
    const core::KindRef kind = material != nullptr ? core::ProjectManager::kindOf(*material)
                                                   : core::KindRef();
    if (!kind || kind.kind->id != QLatin1String(core::MaterialKinds::QUOTE)) {
        return {};
    }
    static const QRegularExpression marks(
        QStringLiteral("^[\\s\"'\u201E\u201C\u201D\u00AB\u00BB]+|"
                       "[\\s\"'\u201E\u201C\u201D\u00AB\u00BB]+$"));
    const QString words = material->description.simplified().remove(marks);
    return words.size() < MINIMUM_QUOTE ? QString() : words;
}

/// Whether paragraph @p paragraph has @p words, a quote (quoteWords())
bool hasQuote(const QString& paragraph, const QString& words) {
    return !words.isEmpty() && paragraph.simplified().contains(words, Qt::CaseInsensitive);
}

/// The tree of the dialog: high enough for a book, and low on a small screen, where only it
/// scrolls
class LinkTree : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;

    [[nodiscard]] QSize sizeHint() const override {
        return {QTreeWidget::sizeHint().width(), heightFor(TREE_ROWS)};
    }

    [[nodiscard]] QSize minimumSizeHint() const override {
        return {QTreeWidget::minimumSizeHint().width(), heightFor(MINIMUM_TREE_ROWS)};
    }

private:
    [[nodiscard]] int heightFor(int rows) const {
        const int row = std::max(fontMetrics().height() + 6, iconSize().height() + 4);
        return (rows * row) + (2 * frameWidth());
    }
};

/// An item that can be checked, of link @p link of @p book
QTreeWidgetItem* checkItem(const core::ProjectManager& book, QTreeWidgetItem* parent,
                           const QString& link, bool checked) {
    auto* item = new QTreeWidgetItem(parent);
    item->setText(0, linkTitle(book, link));
    item->setIcon(0, linkIcon(book, link, core::IconContext::TreeView));
    item->setData(0, LINK_ROLE, link);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
    item->setCheckState(0, checked ? Qt::Checked : Qt::Unchecked);
    return item;
}

/// An item that groups others and cannot be checked: the book, the Workshop, a group of it
QTreeWidgetItem* groupItem(QTreeWidgetItem* parent, const QString& title, const QIcon& icon) {
    auto* item = new QTreeWidgetItem(parent);
    item->setText(0, title);
    item->setIcon(0, icon);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    item->setExpanded(true);
    return item;
}

/// Whether the title of @p item has @p wanted; an empty @p wanted is in every title
bool hasText(const QTreeWidgetItem* item, const QString& wanted) {
    return wanted.isEmpty() || item->text(0).contains(wanted, Qt::CaseInsensitive);
}

/// The items of @p tree in its order, each before the items inside it
QList<QTreeWidgetItem*> allItems(const QTreeWidget* tree) {
    QList<QTreeWidgetItem*> items;
    const std::function<void(QTreeWidgetItem*)> add = [&](QTreeWidgetItem* item) {
        items << item;
        for (int i = 0; i < item->childCount(); ++i) {
            add(item->child(i));
        }
    };
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        add(tree->topLevelItem(i));
    }
    return items;
}

/// The elements of the Workshop of @p project, of the materials only when @p materials, in
/// groups of their kinds in the order of the type, each in the order of their titles
struct KindGroup {
    QString name;
    QIcon icon;
    QList<const core::ProjectElement*> elements;
};

/// @p groups of the kinds of @p keys, in the order of the kinds of the type, as the
/// Navigator has them
QList<KindGroup> inOrderOfKinds(const core::BookProject& project, const QList<KindGroup>& groups,
                                const QList<QString>& keys) {
    const QList<core::KindRef> order = project.kindsIn(core::ProjectManager::installedBookTypes(),
                                                       core::BookPlace::Workshop);
    const auto rank = [&order](const QString& key) {
        const auto found = std::ranges::find_if(
            order, [&key](const core::KindRef& kind) { return kind.reference() == key; });
        return found == order.cend() ? order.size() : std::distance(order.cbegin(), found);
    };
    QList<qsizetype> indexes(groups.size());
    std::iota(indexes.begin(), indexes.end(), 0);
    std::ranges::stable_sort(indexes, [&](qsizetype a, qsizetype b) {
        return rank(keys.at(a)) < rank(keys.at(b));
    });
    QList<KindGroup> sorted;
    for (const qsizetype index : indexes) {
        sorted << groups.at(index);
    }
    return sorted;
}

/// The elements of each of @p groups in the order of their titles, in the language of the
/// book of @p project
void sortByTitles(const core::BookProject& project, QList<KindGroup>& groups) {
    const core::ProjectBook* book = project.books.isEmpty() ? nullptr : &project.books.first();
    QCollator collator(QLocale(book != nullptr && !book->language.isEmpty() ? book->language
                                                                            : programLanguage()));
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    for (KindGroup& group : groups) {
        std::ranges::stable_sort(group.elements, [&collator](const core::ProjectElement* a,
                                                             const core::ProjectElement* b) {
            return collator.compare(a->title, b->title) < 0;
        });
    }
}

QList<KindGroup> workshopGroups(const core::ProjectManager& pm,
                                const core::BookProject& project, bool materials,
                                const QString& without) {
    QList<KindGroup> groups;
    QList<QString> keys;
    for (const core::ProjectElement& element : project.workshop.elements) {
        if (element.id == without || (materials && !core::ProjectManager::isMaterial(element))) {
            continue;
        }
        const core::KindRef kind = core::ProjectManager::kindOf(element);
        const QString key = kind ? kind.reference() : element.kind.toString();
        qsizetype index = keys.indexOf(key);
        if (index < 0) {
            keys << key;
            groups.append({.name = core::fillWords(QStringLiteral("{Kind:plural}"),
                                           {{QStringLiteral("kind"), wordsOf(pm, element)}}),
                           .icon = NavigatorPanel::iconOf(pm, element,
                                                  core::IconContext::TreeView),
                           .elements = {}});
            index = groups.size() - 1;
        }
        groups[index].elements << &element;
    }
    QList<KindGroup> sorted = inOrderOfKinds(project, groups, keys);
    sortByTitles(project, sorted);
    return sorted;
}

} // namespace

LinkDialog::LinkDialog(const core::ProjectManager& book, Mode mode, const QString& link,
                       QWidget* parent)
    : KalahariDialog(parent), m_mode(mode), m_link(link), m_book(book) {
    setObjectName(QStringLiteral("linkDialog"));
    showHeading();
    setHeadingIcon(QStringLiteral("common.link"));
    setCompactHeading(true);

    m_filter = new QLineEdit(this);
    m_filter->setObjectName(QStringLiteral("linkFilter"));
    //: In Polish: Filtruj...
    m_filter->setPlaceholderText(tr("Filter..."));
    m_filter->setClearButtonEnabled(true);
    //: In Polish: Filtr
    m_filter->setAccessibleName(tr("Filter"));

    m_tree = new LinkTree(this);
    m_tree->setObjectName(QStringLiteral("linkTree"));
    m_tree->setHeaderHidden(true);
    m_tree->setColumnCount(1);
    m_tree->setUniformRowHeights(true);
    //: In Polish: Elementy do powiązania
    m_tree->setAccessibleName(tr("Elements to link"));

    // The link of the current item: its role, the paragraph and a note, each field with its
    // label above it
    //: The role, the paragraph and the note of the link of the item chosen in the tree. In
    //: Polish: Powiązanie
    m_linkGroup = new QGroupBox(tr("Link"), this);
    m_linkGroup->setObjectName(QStringLiteral("linkDetails"));
    auto* linkLayout = new QVBoxLayout(m_linkGroup);
    linkLayout->setSpacing(4);
    const auto addLinkField = [this, linkLayout](const QString& text, QWidget* field) {
        auto* label = new QLabel(text, m_linkGroup);
        label->setBuddy(field);
        linkLayout->addWidget(label);
        linkLayout->addWidget(field);
        linkLayout->addSpacing(4);
        return label;
    };
    m_role = new QComboBox(m_linkGroup);
    m_role->setObjectName(QStringLiteral("linkRole"));
    fillRoles();
    //: How the material is linked with the element. In Polish: &Rodzaj powiązania
    addLinkField(tr("&Role"), m_role);
    m_paragraph = new QComboBox(m_linkGroup);
    m_paragraph->setObjectName(QStringLiteral("linkParagraph"));
    m_paragraph->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_paragraph->setMinimumContentsLength(PARAGRAPH_CHARACTERS);
    //: The paragraph of the text the link names. In Polish: &Miejsce w tekście
    m_paragraphLabel = addLinkField(tr("Place in the &text"), m_paragraph);
    m_note = new QLineEdit(m_linkGroup);
    m_note->setObjectName(QStringLiteral("linkNote"));
    //: In Polish: Krótka notatka...
    m_note->setPlaceholderText(tr("A short note..."));
    m_note->setClearButtonEnabled(true);
    //: In Polish: &Notatka
    addLinkField(tr("&Note"), m_note);
    m_linkHint = new QLabel(m_linkGroup);
    m_linkHint->setObjectName(QStringLiteral("linkHint"));
    m_linkHint->setWordWrap(true);
    m_linkHint->setForegroundRole(QPalette::PlaceholderText);
    linkLayout->addWidget(m_linkHint);
    linkLayout->addStretch(1);

    // The tree with its filter at the left, the link at the right
    auto* treeColumn = new QVBoxLayout();
    treeColumn->setSpacing(utils::SMALL_SPACING);
    treeColumn->addWidget(m_filter);
    treeColumn->addWidget(m_tree, 1);
    auto* columns = new QHBoxLayout();
    columns->setSpacing(utils::LARGE_SPACING);
    columns->addLayout(treeColumn, 3);
    columns->addWidget(m_linkGroup, 2);
    contentLayout()->addLayout(columns, 1);

    if (linksOut()) {
        fillTargets(link);
    } else {
        fillMaterials(link);
    }
    m_initial = checkedLinks();

    connect(m_filter, &QLineEdit::textChanged, this, &LinkDialog::filter);
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item, int column) {
        if (column == 0) {
            itemChecked(item);
        }
    });
    connect(m_tree, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem* current) { showLink(current); });
    connect(m_role, &QComboBox::currentIndexChanged, this, &LinkDialog::takeLink);
    connect(m_paragraph, &QComboBox::currentIndexChanged, this, &LinkDialog::takeLink);
    connect(m_note, &QLineEdit::textEdited, this, &LinkDialog::takeLink);
    m_tree->installEventFilter(this);
    m_filter->installEventFilter(this);

    // The first item that can be checked is the current one, and the tree has the keys
    for (QTreeWidgetItem* item : allItems(m_tree)) {
        if (item->flags().testFlag(Qt::ItemIsUserCheckable)) {
            m_tree->setCurrentItem(item);
            break;
        }
    }
    showLink(m_tree->currentItem());
    m_tree->setFocus(Qt::OtherFocusReason);
}

void LinkDialog::showHeading() {
    const QString title = linkTitle(m_book, m_link);
    switch (m_mode) {
    case Mode::Targets:
        //: The window that links a material with what it is about. In Polish: Powiąż
        //: materiał „%1”
        setHeading(tr("Link Material \"%1\"").arg(title),
                   //: In Polish: Zaznacz elementy, których dotyczy materiał, i powiedz, w jaki
                   //: sposób.
                   tr("Check the elements the material is about, and say how."));
        break;
    case Mode::Materials:
        //: The window that links materials with an element of the book or a section; %1: its
        //: title. In Polish: Materiały „%1”
        setHeading(tr("Materials of \"%1\"").arg(title),
                   //: In Polish: Zaznacz materiały, które go dotyczą, i powiedz, w jaki sposób.
                   tr("Check the materials about it, and say how."));
        break;
    case Mode::Chapters:
        //: The window that links a card of a character, a location or an item with the
        //: chapters it is in; %1: its name. In Polish: Rozdziały karty „%1”
        setHeading(tr("Chapters of \"%1\"").arg(title),
                   //: In Polish: Zaznacz rozdziały, w których jest karta, i powiedz, w jaki
                   //: sposób.
                   tr("Check the chapters the card is in, and say how."));
        break;
    }
    //: In Polish: &Powiąż
    setAcceptText(tr("&Link"));
}

void LinkDialog::fillRoles() {
    //: The link says nothing of how. In Polish: Bez rodzaju
    m_role->addItem(tr("No role"), QString());
    QStringList roles = core::LinkRoles::all();
    if (m_mode == Mode::Chapters) {
        const core::ProjectElement* card = m_book.findElement(m_link);
        const core::KindRef kind = card != nullptr ? core::ProjectManager::kindOf(*card)
                                                   : core::KindRef();
        roles = kind ? core::LinkRoles::ofCard(*kind.kind) : core::LinkRoles::ofCards();
    }
    for (const QString& role : roles) {
        m_role->addItem(linkRoleName(role), role);
    }
    m_knownRoles = m_role->count();
}

void LinkDialog::fillTargets(const QString& material) {
    const auto& pm = m_book;
    const core::BookProject* project = pm.project();
    if (project == nullptr) {
        return;
    }
    const core::ProjectElement* element = project->findElement(material);
    QStringList links;
    if (element != nullptr) {
        links = element->linkTargets();
        for (const core::ElementLink& each : element->links) {
            m_links.insert(each.to, each);
        }
    }
    auto& art = core::ArtProvider::getInstance();

    // The book: its sections and their elements, in reading order
    for (qsizetype index = 0; index < project->books.size(); ++index) {
        const core::ProjectBook& book = project->books.at(index);
        QTreeWidgetItem* bookItem = groupItem(
            m_tree->invisibleRootItem(), NavigatorPanel::bookName(book),
            art.getIcon(QStringLiteral("structure.book"), core::IconContext::TreeView));
        for (const core::BookPlace place : core::BOOK_SECTIONS) {
            const QString section = project->sectionLink(place, index);
            // A card is in the chapters, not in a section
            QTreeWidgetItem* sectionItem =
                m_mode == Mode::Targets
                    ? checkItem(m_book, bookItem, section, links.contains(section))
                    : groupItem(bookItem, linkTitle(m_book, section),
                                linkIcon(m_book, section, core::IconContext::TreeView));
            addElementTargets(sectionItem, project->elementsIn(place, index), links);
            sectionItem->setExpanded(true);
        }
        bookItem->setExpanded(true);
    }
    if (m_mode != Mode::Targets) {
        return;
    }

    // The Workshop: its elements in groups of their kinds, without the material itself
    QTreeWidgetItem* workshopItem = groupItem(
        m_tree->invisibleRootItem(), NavigatorPanel::workshopName(*project),
        art.getIcon(QStringLiteral("structure.workshop"), core::IconContext::TreeView));
    for (const KindGroup& group : workshopGroups(m_book, *project, false, material)) {
        QTreeWidgetItem* groupNode = groupItem(workshopItem, group.name, group.icon);
        for (const core::ProjectElement* each : group.elements) {
            checkItem(m_book, groupNode, each->id, links.contains(each->id));
        }
    }
    workshopItem->setExpanded(true);
}

void LinkDialog::addElementTargets(QTreeWidgetItem* parent,
                                   const QList<core::ProjectElement>& elements,
                                   const QStringList& links) {
    QList<std::pair<QTreeWidgetItem*, const QList<core::ProjectElement>*>> waiting{
        {parent, &elements}};
    QList<QTreeWidgetItem*> added;
    while (!waiting.isEmpty()) {
        const auto [at, list] = waiting.takeFirst();
        for (const core::ProjectElement& each : *list) {
            QTreeWidgetItem* item = checkItem(m_book, at, each.id, links.contains(each.id));
            waiting.append({item, &each.elements});
            added << item;
        }
    }
    for (QTreeWidgetItem* item : added) {
        item->setExpanded(true);
    }
}

void LinkDialog::fillMaterials(const QString& link) {
    const auto& pm = m_book;
    const core::BookProject* project = pm.project();
    if (project == nullptr) {
        return;
    }
    auto& art = core::ArtProvider::getInstance();
    QTreeWidgetItem* workshopItem = groupItem(
        m_tree->invisibleRootItem(), NavigatorPanel::workshopName(*project),
        art.getIcon(QStringLiteral("structure.workshop"), core::IconContext::TreeView));
    for (const KindGroup& group : workshopGroups(m_book, *project, true, QString())) {
        QTreeWidgetItem* groupNode = groupItem(workshopItem, group.name, group.icon);
        for (const core::ProjectElement* each : group.elements) {
            const core::ElementLink* linked = each->linkTo(link);
            checkItem(m_book, groupNode, each->id, linked != nullptr);
            if (linked != nullptr) {
                m_links.insert(each->id, *linked);
            }
        }
    }
    workshopItem->setExpanded(true);
}

QStringList LinkDialog::checkedLinks() const {
    QStringList links;
    for (const QTreeWidgetItem* item : allItems(m_tree)) {
        if (item->flags().testFlag(Qt::ItemIsUserCheckable) && item->checkState(0) == Qt::Checked) {
            links << item->data(0, LINK_ROLE).toString();
        }
    }
    return links;
}

core::ElementLink LinkDialog::linkOf(const QString& id) const {
    core::ElementLink link = m_links.contains(id)
                                 ? m_links.value(id)
                                 : m_book.newLink(materialOf(id), id);
    link.to = linksOut() ? id : m_link;
    return link;
}

void LinkDialog::setCurrentLink(const QString& id) {
    if (QTreeWidgetItem* item = itemOf(id)) {
        m_tree->setCurrentItem(item);
        m_tree->scrollToItem(item);
    }
}

QString LinkDialog::materialOf(const QString& id) const {
    return linksOut() ? m_link : id;
}

QString LinkDialog::textOf(const QString& id) const {
    return linksOut() ? id : m_link;
}

int LinkDialog::paragraphOfQuote(const QString& material, const QStringList& paragraphs) const {
    const QString words = quoteWords(m_book.findElement(material));
    for (qsizetype i = 0; i < paragraphs.size(); ++i) {
        if (hasQuote(paragraphs.at(i), words)) {
            return static_cast<int>(i) + 1;
        }
    }
    return 0;
}

void LinkDialog::itemChecked(QTreeWidgetItem* item) {
    if (item == nullptr || !(item->flags() & Qt::ItemIsUserCheckable)) {
        return;
    }
    const QString id = item->data(0, LINK_ROLE).toString();
    if (item->checkState(0) == Qt::Checked && !m_links.contains(id)) {
        // A new link: the role its kind suggests, and a quote the paragraph with its words
        const auto& pm = m_book;
        core::ElementLink link = pm.newLink(materialOf(id), linksOut() ? id : m_link);
        if (core::LinkRoles::paragraphsShown()) {
            const QStringList paragraphs = pm.paragraphsOf(textOf(id));
            link.paragraph = paragraphOfQuote(materialOf(id), paragraphs);
            if (link.paragraph > 0) {
                link.excerpt = core::LinkRoles::excerptOf(paragraphs.at(link.paragraph - 1));
            }
        }
        m_links.insert(id, link);
    }
    if (item == m_tree->currentItem()) {
        showLink(item);
    }
}

void LinkDialog::showLink(QTreeWidgetItem* item) {
    const QScopedValueRollback<bool> showing(m_showing, true);
    const bool checkable = item != nullptr && item->flags().testFlag(Qt::ItemIsUserCheckable);
    const bool checked = checkable && item->checkState(0) == Qt::Checked;
    const QString id = checked ? item->data(0, LINK_ROLE).toString() : QString();
    m_shown = id;
    const core::ElementLink link = checked ? linkOf(id) : core::ElementLink();

    // A role of a later version: shown as it is, and kept, while its link is shown
    while (m_role->count() > m_knownRoles) {
        m_role->removeItem(m_knownRoles);
    }
    int role = m_role->findData(link.role);
    if (role < 0) {
        m_role->addItem(linkRoleName(link.role), link.role);
        role = m_knownRoles;
    }
    m_role->setCurrentIndex(role);
    fillParagraphs(id, link);
    m_note->setText(link.note);

    // The paragraph found by its excerpt, after paragraphs before it were added or taken out
    const int paragraph = m_paragraph->currentData().toInt();
    if (checked && link.paragraph > 0 && paragraph > 0 && paragraph != link.paragraph) {
        m_links[id].paragraph = paragraph;
        m_links[id].excerpt = m_paragraph->currentData(EXCERPT_ROLE).toString();
    }

    const bool places = core::LinkRoles::paragraphsShown();
    m_paragraphLabel->setVisible(places);
    m_paragraph->setVisible(places);
    m_role->setEnabled(checked);
    m_paragraph->setEnabled(checked && m_paragraph->count() > 1);
    m_note->setEnabled(checked);

    QString hint;
    if (!checkable) {
        //: In Polish: Wybierz element w drzewie.
        hint = tr("Choose an element in the tree.");
    } else if (!checked) {
        //: In Polish: Zaznacz pole przy elemencie, żeby ustawić powiązanie.
        hint = tr("Check the box of the element to set its link.");
    } else if (places) {
        const int quote = paragraphOfQuote(materialOf(id), m_paragraphs);
        if (quote > 0) {
            //: In Polish: Ten cytat jest w akapicie %1.
            hint = tr("The quote is in paragraph %1.").arg(quote);
        }
    }
    m_linkHint->setText(hint);
    m_linkHint->setVisible(!hint.isEmpty());
}

void LinkDialog::fillParagraphs(const QString& id, const core::ElementLink& link) {
    m_paragraph->clear();
    m_paragraphs.clear();
    //: The link names no paragraph of the text. In Polish: Cały element
    m_paragraph->addItem(tr("The whole element"), 0);
    if (id.isEmpty() || !core::LinkRoles::paragraphsShown()) {
        m_paragraph->setCurrentIndex(0);
        return;
    }
    const auto& pm = m_book;
    m_paragraphs = pm.paragraphsOf(textOf(id));
    const QString words = quoteWords(pm.findElement(materialOf(id)));
    for (qsizetype i = 0; i < m_paragraphs.size(); ++i) {
        const QString text = m_paragraphs.at(i).simplified();
        if (text.isEmpty()) {
            continue;  // An empty paragraph has nothing to link
        }
        const QString excerpt = core::LinkRoles::excerptOf(text);
        //: A paragraph of a text in the Link window: %1 its number, %2 its first words. In
        //: Polish: Akapit %1: „%2…”
        QString label = tr("Paragraph %1: \"%2...\"")
                            .arg(i + 1)
                            .arg(excerpt.section(QLatin1Char(' '), 0, SHOWN_WORDS - 1));
        if (hasQuote(text, words)) {
            //: A paragraph with the words of the quote being linked. In Polish: %1 – jest w
            //: nim ten cytat
            label = tr("%1 – the quote is in it").arg(label);
        }
        m_paragraph->addItem(label, static_cast<int>(i) + 1);
        m_paragraph->setItemData(m_paragraph->count() - 1, excerpt, EXCERPT_ROLE);
        m_paragraph->setItemData(m_paragraph->count() - 1,
                                 text.left(PARAGRAPH_TOOLTIP_CHARACTERS), Qt::ToolTipRole);
    }
    const int index = m_paragraph->findData(core::LinkRoles::paragraphOf(m_paragraphs, link));
    m_paragraph->setCurrentIndex(std::max(index, 0));
}

void LinkDialog::takeLink() {
    if (m_showing || m_shown.isEmpty()) {
        return;
    }
    core::ElementLink link = linkOf(m_shown);
    link.role = m_role->currentData().toString();
    if (core::LinkRoles::paragraphsShown()) {
        link.paragraph = m_paragraph->currentData().toInt();
        link.excerpt = m_paragraph->currentData(EXCERPT_ROLE).toString();
    }
    link.note = m_note->text().trimmed();
    m_links.insert(m_shown, link);
}

QTreeWidgetItem* LinkDialog::itemOf(const QString& link) const {
    for (QTreeWidgetItem* item : allItems(m_tree)) {
        if (!link.isEmpty() && item->data(0, LINK_ROLE).toString() == link) {
            return item;
        }
    }
    return nullptr;
}

void LinkDialog::filter(const QString& text) {
    const QString wanted = text.trimmed();
    showMatching(wanted);
    // The current item is one that is shown and matches
    QTreeWidgetItem* current = m_tree->currentItem();
    if (current == nullptr || current->isHidden() || !hasText(current, wanted)) {
        for (QTreeWidgetItem* item : allItems(m_tree)) {
            if (!item->isHidden() && item->flags().testFlag(Qt::ItemIsUserCheckable) &&
                hasText(item, wanted)) {
                m_tree->setCurrentItem(item);
                break;
            }
        }
    }
}

void LinkDialog::showMatching(const QString& wanted) {
    // An item is shown when its title has the text, or an item inside it has it; the items
    // inside one that has it are shown too
    const std::function<bool(QTreeWidgetItem*, bool)> show = [&](QTreeWidgetItem* item,
                                                                 bool shownAbove) {
        const bool matches = hasText(item, wanted);
        bool inside = false;
        for (int i = 0; i < item->childCount(); ++i) {
            inside = show(item->child(i), shownAbove || matches) || inside;
        }
        const bool shown = matches || inside || shownAbove;
        item->setHidden(!shown);
        return matches || inside;
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        show(m_tree->topLevelItem(i), false);
    }
}

bool LinkDialog::eventFilter(QObject* watched, QEvent* event) {
    // In the tree, the letters go to the filter and Space checks; in the filter, the arrows
    // choose in the tree
    if (takeFilterKeys(watched, event, m_filter, m_tree)) {
        return true;
    }
    return KalahariDialog::eventFilter(watched, event);
}

std::optional<QList<core::ElementLink>> chooseLinks(const core::ProjectManager& book,
                                                    const QString& elementId,
                                                    const QString& currentLink, QWidget* parent) {
    LinkDialog dialog(book, LinkDialog::Mode::Targets, elementId, parent);
    if (!currentLink.isEmpty()) {
        dialog.setCurrentLink(currentLink);
    }
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }
    const core::ProjectElement* element = book.findElement(elementId);
    if (element == nullptr) {
        return std::nullopt;
    }
    const QStringList checked = dialog.checkedLinks();
    QStringList targets;
    for (const QString& target : element->linkTargets()) {
        if (checked.contains(target)) {
            targets << target;
        }
    }
    for (const QString& target : checked) {
        if (!targets.contains(target)) {
            targets << target;
        }
    }
    QList<core::ElementLink> links;
    for (const QString& target : targets) {
        links << dialog.linkOf(target);
    }
    return links;
}

std::optional<QList<core::ElementLink>> chooseChapters(const core::ProjectManager& book,
                                                       const QString& cardId,
                                                       const QString& currentLink,
                                                       QWidget* parent) {
    LinkDialog dialog(book, LinkDialog::Mode::Chapters, cardId, parent);
    if (!currentLink.isEmpty()) {
        dialog.setCurrentLink(currentLink);
    }
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }
    const core::ProjectElement* card = book.findElement(cardId);
    if (card == nullptr) {
        return std::nullopt;
    }
    // The links it does not show stay; those it shows follow the boxes, the new ones last
    const QStringList checked = dialog.checkedLinks();
    QList<core::ElementLink> links;
    QStringList kept;
    for (const core::ElementLink& link : card->links) {
        if (dialog.itemOf(link.to) == nullptr) {
            links << link;
        } else if (checked.contains(link.to) && !kept.contains(link.to)) {
            links << dialog.linkOf(link.to);
            kept << link.to;
        }
    }
    for (const QString& chapter : checked) {
        if (!kept.contains(chapter)) {
            links << dialog.linkOf(chapter);
        }
    }
    return links;
}

} // namespace kalahari::gui::dialogs
