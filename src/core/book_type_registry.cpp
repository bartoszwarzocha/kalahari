// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_type_registry.cpp
/// @brief Book type packages loaded from folders, and what a book of each type offers

#include <kalahari/core/book_type_registry.h>

#include <kalahari/core/book_type_package.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/package_json.h>
#include <kalahari/core/publishing_texts.h>

#include <QDir>
#include <QFileInfo>
#include <QSet>

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::core {

namespace {

using package_json::addProblem;

/// Groups are in the main part, so the kinds inside them come mostly from its list
constexpr std::array<BookPlace, 4> INSIDE_GROUP_ORDER{BookPlace::Main, BookPlace::Front,
                                                      BookPlace::Back, BookPlace::Workshop};

/// Kinds of the lists of @p package, each once, in the order of the places in @p order
QStringList listedKinds(const BookTypePackage& package,
                        const std::array<BookPlace, 4>& order) {
    QStringList kinds;
    for (const BookPlace place : order) {
        for (const QString& kindId : package.kindsIn(place)) {
            if (!kinds.contains(kindId)) {
                kinds << kindId;
            }
        }
    }
    return kinds;
}

/// Packages whose kinds @p package names in its lists, "primary" and "start", each with the
/// first field that names one of its kinds
QList<std::pair<QString, QString>> namedPackages(const BookTypePackage& package) {
    QList<std::pair<QString, QString>> named;
    const auto add = [&named, &package](const QString& field, const QString& kindName) {
        const std::optional<KindReference> reference = KindReference::parse(kindName);
        if (!reference || reference->packageId.isEmpty() || reference->packageId == package.id) {
            return;
        }
        const bool known =
            std::any_of(named.cbegin(), named.cend(), [&reference](const auto& entry) {
                return entry.second == reference->packageId;
            });
        if (!known) {
            named.append({field, reference->packageId});
        }
    };
    for (const BookPlace place : BOOK_PLACES) {
        for (const QString& kindName : package.kindsIn(place)) {
            add(bookPlaceName(place), kindName);
        }
    }
    add(QStringLiteral("primary"), package.primaryKind);
    for (const QString& kindName : package.startKinds) {
        add(QStringLiteral("start"), kindName);
    }
    return named;
}

/// Styles of @p lineage (most specific package first): the most general first, a style of a
/// more specific package replacing one of its id where it stands
template <typename Style>
QList<Style> mergeStyles(const QList<const BookTypePackage*>& lineage,
                         QList<Style> BookTypePackage::*styles) {
    QList<Style> merged;
    for (auto it = lineage.crbegin(); it != lineage.crend(); ++it) {
        for (const Style& style : (*it)->*styles) {
            const auto same = std::find_if(merged.begin(), merged.end(),
                                           [&style](const Style& other) {
                                               return other.id == style.id;
                                           });
            if (same == merged.end()) {
                merged.append(style);
            } else {
                *same = style;
            }
        }
    }
    return merged;
}


/// The problems of @p package when packages it uses or names kinds of are not @p isValid
template <typename IsValid>
QStringList dependencyProblems(const BookTypePackage& package, const IsValid& isValid) {
    QStringList problems;
    for (const QString& usedId : package.uses) {
        if (!isValid(usedId)) {
            problems << QStringLiteral("uses: package '%1' has problems").arg(usedId);
        }
    }
    for (const auto& [field, packageId] : namedPackages(package)) {
        if (!isValid(packageId)) {
            problems << QStringLiteral("%1: package '%2' has problems").arg(field, packageId);
        }
    }
    return problems;
}

/// Paragraph style @p id of @p styles, or nullptr
const PackageParagraphStyle* findStyle(const QList<PackageParagraphStyle>& styles,
                                       const QString& id) {
    const auto it = std::ranges::find_if(
        styles, [&id](const PackageParagraphStyle& style) { return style.id == id; });
    return it == styles.cend() ? nullptr : &*it;
}

/// The problem of paragraph style @p style (field @p field) whose inheritance among @p styles
/// goes round in a circle: inheritance has to end, and a replaced style of a used package can
/// close a circle
void checkInheritance(const QList<PackageParagraphStyle>& styles,
                      const PackageParagraphStyle& style, const QString& field,
                      QStringList& problems) {
    QStringList chain{style.id};
    for (const PackageParagraphStyle* current = findStyle(styles, style.id);
         current != nullptr && !current->baseStyle.isEmpty();
         current = findStyle(styles, current->baseStyle)) {
        const bool circle = chain.contains(current->baseStyle);
        chain << current->baseStyle;
        if (circle) {
            addProblem(problems, field + QStringLiteral(".base_style"),
                       QStringLiteral("inheritance goes round in a circle: %1")
                           .arg(chain.join(QStringLiteral(" > "))));
            return;
        }
    }
}
}  // namespace

QString KindRef::reference() const {
    return kindReference().toString();
}

KindReference KindRef::kindReference() const {
    return package != nullptr && kind != nullptr
               ? KindReference{.packageId = package->id, .kindId = kind->id}
               : KindReference();
}

bool KindRef::offeredIn(BookPlace place) const {
    if (package == nullptr || kind == nullptr || kind->retired || !kind->allows(place)) {
        return false;
    }
    const QString own = reference();
    const auto lists = [this, &own](BookPlace listed) {
        const QStringList& kinds = package->kindsIn(listed);
        return kinds.contains(kind->id) || kinds.contains(own);
    };
    const bool listedAnywhere = std::ranges::any_of(BOOK_PLACES, lists);
    return !listedAnywhere || lists(place);
}

// =============================================================================
// Loading
// =============================================================================

void BookTypeRegistry::load(const QStringList& directories) {
    m_packages.clear();
    m_packagesById.clear();
    m_problems.clear();
    auto& logger = Logger::getInstance();

    for (const QString& directory : directories) {
        const QDir root(directory);
        if (!root.exists()) {
            logger.debug("Book types: no folder {}", directory.toStdString());
            continue;
        }
        const QFileInfoList folders =
            root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo& folder : folders) {
            addPackage(folder);
        }
    }

    // A package is checked after the packages it uses, and only when they are valid
    QHash<QString, CheckState> states;
    for (const auto& package : m_packages) {
        validate(*package, states);
    }
    dropDependents(states);
    m_packages.erase(std::remove_if(m_packages.begin(), m_packages.end(),
                                    [&states](const std::unique_ptr<BookTypePackage>& package) {
                                        return states.value(package->id) != CheckState::Valid;
                                    }),
                     m_packages.end());
    m_packagesById.clear();
    for (const auto& package : m_packages) {
        m_packagesById.insert(package->id, package.get());
    }

    for (const BookTypeProblem& problem : m_problems) {
        logger.warn("Book type package {}: {}", problem.directory.toStdString(),
                    problem.message.toStdString());
    }
    logger.info("Book types: {} packages loaded, {} problems", m_packages.size(),
                m_problems.size());
}

void BookTypeRegistry::addPackage(const QFileInfo& folder) {
    const QString manifest =
        QDir(folder.filePath()).filePath(QString::fromLatin1(BookTypePackage::MANIFEST_FILE));
    if (!QFileInfo(manifest).isFile()) {
        return;  // not a package
    }
    QStringList problems;
    std::optional<BookTypePackage> package =
        BookTypePackage::read(folder.absoluteFilePath(), problems);
    if (!package) {
        for (const QString& message : problems) {
            m_problems.append({.directory = folder.absoluteFilePath(), .message = message});
        }
        return;
    }
    if (const BookTypePackage* first = m_packagesById.value(package->id)) {
        m_problems.append({.directory = package->directory,
                           .message = QStringLiteral("id: package '%1' is already loaded from %2")
                                          .arg(package->id, first->directory)});
        return;
    }
    m_packages.push_back(std::make_unique<BookTypePackage>(std::move(*package)));
    m_packagesById.insert(m_packages.back()->id, m_packages.back().get());
}

bool BookTypeRegistry::validate(const BookTypePackage& package,
                                QHash<QString, CheckState>& states) {
    const CheckState state = states.value(package.id, CheckState::Unchecked);
    if (state != CheckState::Unchecked) {
        return state == CheckState::Valid;
    }
    // The packages being checked, each after the package that uses it
    std::vector<PackageCheck> checking{{.package = &package}};
    states.insert(package.id, CheckState::Checking);
    while (!checking.empty()) {
        PackageCheck& top = checking.back();
        if (const BookTypePackage* used = nextUnchecked(top, states)) {
            states.insert(used->id, CheckState::Checking);
            checking.push_back({.package = used});
            continue;
        }
        if (top.problems.isEmpty()) {
            top.problems = check(*top.package);
        }
        for (const QString& message : std::as_const(top.problems)) {
            m_problems.append({.directory = top.package->directory, .message = message});
        }
        states.insert(top.package->id,
                      top.problems.isEmpty() ? CheckState::Valid : CheckState::Invalid);
        checking.pop_back();
    }
    return states.value(package.id) == CheckState::Valid;
}

const BookTypePackage* BookTypeRegistry::nextUnchecked(
    PackageCheck& checking, const QHash<QString, CheckState>& states) const {
    const QStringList& uses = checking.package->uses;
    for (; checking.nextUse < uses.size(); ++checking.nextUse) {
        const QString& usedId = uses.at(checking.nextUse);
        const BookTypePackage* used = m_packagesById.value(usedId);
        const CheckState state = states.value(usedId, CheckState::Unchecked);
        if (used == nullptr) {
            checking.problems << QStringLiteral("uses: package '%1' is not installed or could "
                                                "not be loaded")
                                     .arg(usedId);
        } else if (state == CheckState::Checking) {
            checking.problems << QStringLiteral("uses: package '%1' uses this package, "
                                                "directly or through others")
                                     .arg(usedId);
        } else if (state == CheckState::Unchecked) {
            return used;
        } else if (state == CheckState::Invalid) {
            checking.problems << QStringLiteral("uses: package '%1' has problems").arg(usedId);
        }
    }
    return nullptr;
}

void BookTypeRegistry::dropDependents(QHash<QString, CheckState>& states) {
    const auto valid = [&states](const QString& id) {
        return states.value(id) == CheckState::Valid;
    };
    // A package that names kinds of another one is checked without waiting for it, so that
    // two packages can name each other's kinds. Dropping a package can take down others, so
    // this goes on until nothing changes.
    for (bool dropped = true; dropped;) {
        dropped = false;
        for (const auto& package : m_packages) {
            if (!valid(package->id)) {
                continue;
            }
            const QStringList problems = dependencyProblems(*package, valid);
            for (const QString& message : problems) {
                m_problems.append({.directory = package->directory, .message = message});
            }
            if (!problems.isEmpty()) {
                states.insert(package->id, CheckState::Invalid);
                dropped = true;
            }
        }
    }
}

QStringList BookTypeRegistry::check(const BookTypePackage& package) const {
    QStringList problems;
    checkGroups(package, problems);
    checkPlaceLists(package, problems);
    checkPrimary(package, problems);
    checkStart(package, problems);
    checkStyles(package, problems);
    return problems;
}

QString BookTypeRegistry::kindNotFound(const QString& kindName) const {
    const std::optional<KindReference> reference = KindReference::parse(kindName);
    if (reference && !reference->packageId.isEmpty() &&
        !m_packagesById.contains(reference->packageId)) {
        return QStringLiteral("kind '%1' is in package '%2', which is not installed or could "
                              "not be loaded")
            .arg(kindName, reference->packageId);
    }
    return QStringLiteral("unknown kind '%1'").arg(kindName);
}

void BookTypeRegistry::checkGroups(const BookTypePackage& package, QStringList& problems) const {
    for (const ElementKind& kind : package.kinds) {
        const QString field = QStringLiteral("kinds.%1.places").arg(kind.id);
        for (const QString& place : kind.places) {
            if (bookPlaceFromName(place)) {
                continue;
            }
            const KindRef group = findKind(package, place);
            if (!group) {
                addProblem(problems, field,
                           QStringLiteral("'%1' is neither a place (front, main, back, "
                                          "workshop) nor a kind")
                               .arg(place));
            } else if (group.kind->form != ElementForm::Group) {
                addProblem(problems, field,
                           QStringLiteral("'%1' is not a group kind, so nothing can be inside it")
                               .arg(place));
            }
        }
    }
}

void BookTypeRegistry::checkPlaceLists(const BookTypePackage& package,
                                       QStringList& problems) const {
    for (const BookPlace place : BOOK_PLACES) {
        const QString field = bookPlaceName(place);
        QList<const ElementKind*> listed;
        for (const QString& kindId : package.kindsIn(place)) {
            const KindRef entry = findKind(package, kindId);
            if (!entry) {
                addProblem(problems, field, kindNotFound(kindId));
            } else if (listed.contains(entry.kind)) {
                // "chapter" and "kalahari.base:chapter" can name one kind
                addProblem(problems, field,
                           QStringLiteral("'%1' is a kind that is already in the list").arg(kindId));
            } else {
                listed << entry.kind;
                checkListedKind(package, place, kindId, *entry.kind, problems);
            }
        }
    }
}

void BookTypeRegistry::checkListedKind(const BookTypePackage& package, BookPlace place,
                                       const QString& kindId, const ElementKind& kind,
                                       QStringList& problems) const {
    const QString field = bookPlaceName(place);
    if (!kind.allows(place)) {
        addProblem(problems, field,
                   QStringLiteral("kind '%1' cannot be here; its places are: %2")
                       .arg(kindId, kind.places.join(QStringLiteral(", "))));
    }
    // A kind of a used package may be inside groups which this package replaced
    for (const QString& groupId : kind.places) {
        const KindRef group = bookPlaceFromName(groupId) ? KindRef{} : findKind(package, groupId);
        if (group && group.kind->form != ElementForm::Group) {
            addProblem(problems, field,
                       QStringLiteral("kind '%1' can be inside '%2', which is not a group kind "
                                      "in this package")
                           .arg(kindId, groupId));
        }
    }
    if (kind.form == ElementForm::Group && kindsInside(package, kind.id).isEmpty()) {
        addProblem(problems, field,
                   QStringLiteral("no kind of this package can be inside group '%1'").arg(kindId));
    }
}

void BookTypeRegistry::checkPrimary(const BookTypePackage& package, QStringList& problems) const {
    if (package.primaryKind.isEmpty()) {
        return;
    }
    const QString field = QStringLiteral("primary");
    const KindRef primary = findKind(package, package.primaryKind);
    if (!primary) {
        addProblem(problems, field, kindNotFound(package.primaryKind));
    } else if (primary.kind->form != ElementForm::Text) {
        addProblem(problems, field,
                   QStringLiteral("'%1' is not a text kind").arg(package.primaryKind));
    } else if (!namesKind(package, package.mainKinds, primary.kind)) {
        addProblem(problems, field,
                   QStringLiteral("'%1' is not in the list of the main part")
                       .arg(package.primaryKind));
    }
}

void BookTypeRegistry::checkStart(const BookTypePackage& package, QStringList& problems) const {
    const QString field = QStringLiteral("start");
    const QStringList listed = listedKinds(package, BOOK_PLACES);
    QHash<const ElementKind*, int> counts;
    for (const QString& kindId : package.startKinds) {
        const KindRef start = findKind(package, kindId);
        if (!start) {
            addProblem(problems, field, kindNotFound(kindId));
        } else if (!namesKind(package, listed, start.kind)) {
            addProblem(problems, field,
                       QStringLiteral("kind '%1' is in none of the lists front, main, back, "
                                      "workshop")
                           .arg(kindId));
        } else if (start.kind->form == ElementForm::Group) {
            addProblem(problems, field,
                       QStringLiteral("'%1' is a group; a group appears with its first element")
                           .arg(kindId));
        } else if (start.kind->limit > 0 && ++counts[start.kind] == start.kind->limit + 1) {
            addProblem(problems, field,
                       QStringLiteral("more elements of kind '%1' than its limit of %2")
                           .arg(kindId)
                           .arg(start.kind->limit));
        }
    }
}

void BookTypeRegistry::checkStyles(const BookTypePackage& package, QStringList& problems) const {
    // The styles of the package and of the packages it uses
    const QList<PackageParagraphStyle> paragraphs =
        mergeStyles(lineage(package), &BookTypePackage::paragraphStyles);
    for (const PackageParagraphStyle& style : package.paragraphStyles) {
        const QString field = QStringLiteral("paragraph_styles.") + style.id;
        if (!style.baseStyle.isEmpty() && findStyle(paragraphs, style.baseStyle) == nullptr) {
            addProblem(problems, field + QStringLiteral(".base_style"),
                       QStringLiteral("unknown paragraph style '%1'").arg(style.baseStyle));
        }
        if (!style.nextStyle.isEmpty() && findStyle(paragraphs, style.nextStyle) == nullptr) {
            addProblem(problems, field + QStringLiteral(".next_style"),
                       QStringLiteral("unknown paragraph style '%1'").arg(style.nextStyle));
        }
        checkInheritance(paragraphs, style, field, problems);
    }
}

// =============================================================================
// Resolution
// =============================================================================

QList<const BookTypePackage*> BookTypeRegistry::lineage(const BookTypePackage& package) const {
    QList<const BookTypePackage*> order;
    QSet<QString> visited;
    // After the packages it uses: reversed, a package comes before them
    const std::function<void(const BookTypePackage&)> visit =
        [&](const BookTypePackage& current) {
            if (visited.contains(current.id)) {
                return;
            }
            visited.insert(current.id);
            for (const QString& usedId : current.uses) {
                if (const BookTypePackage* used = m_packagesById.value(usedId)) {
                    visit(*used);
                }
            }
            order.append(&current);
        };
    visit(package);
    std::reverse(order.begin(), order.end());
    return order;
}

KindRef BookTypeRegistry::findKind(const BookTypePackage& package,
                                   const QString& kindName) const {
    const std::optional<KindReference> reference = KindReference::parse(kindName);
    if (!reference) {
        return {};
    }
    const BookTypePackage* owner = &package;
    if (!reference->packageId.isEmpty() && reference->packageId != package.id) {
        owner = m_packagesById.value(reference->packageId);
        if (owner == nullptr) {
            return {};
        }
    }
    for (const BookTypePackage* candidate : lineage(*owner)) {
        if (const ElementKind* kind = candidate->ownKind(reference->kindId)) {
            return {.package = candidate, .kind = kind};
        }
    }
    return {};
}

bool BookTypeRegistry::namesKind(const BookTypePackage& package, const QStringList& kindNames,
                                 const ElementKind* kind) const {
    return std::any_of(kindNames.cbegin(), kindNames.cend(), [&](const QString& kindName) {
        return findKind(package, kindName).kind == kind;
    });
}

QList<KindRef> BookTypeRegistry::kindsInside(const BookTypePackage& package,
                                             const QString& groupKindId) const {
    QList<KindRef> kinds;
    for (const QString& kindId : listedKinds(package, INSIDE_GROUP_ORDER)) {
        const KindRef ref = findKind(package, kindId);
        if (ref && ref.kind->allowsInside(groupKindId)) {
            kinds.append(ref);
        }
    }
    return kinds;
}

// =============================================================================
// Queries
// =============================================================================

QList<const BookTypePackage*> BookTypeRegistry::packages() const {
    QList<const BookTypePackage*> list;
    for (const auto& package : m_packages) {
        list.append(package.get());
    }
    return list;
}

QList<const BookTypePackage*> BookTypeRegistry::bookTypes() const {
    QList<const BookTypePackage*> list;
    for (const auto& package : m_packages) {
        if (package->role == PackageRole::Type) {
            list.append(package.get());
        }
    }
    return list;
}

const BookTypePackage* BookTypeRegistry::package(const QString& id) const {
    return m_packagesById.value(id);
}

KindRef BookTypeRegistry::findKind(const QString& packageId, const QString& kindId) const {
    const BookTypePackage* found = package(packageId);
    return found != nullptr ? findKind(*found, kindId) : KindRef{};
}

QList<KindRef> BookTypeRegistry::kindsIn(const QString& packageId, BookPlace place) const {
    QList<KindRef> kinds;
    if (const BookTypePackage* found = package(packageId)) {
        for (const QString& kindId : found->kindsIn(place)) {
            const KindRef ref = findKind(*found, kindId);
            if (!ref || !ref.kind->retired) {
                kinds.append(ref);
            }
        }
    }
    return kinds;
}

QList<KindRef> BookTypeRegistry::kindsInside(const QString& packageId,
                                             const QString& groupKindId) const {
    const BookTypePackage* found = package(packageId);
    return found != nullptr ? kindsInside(*found, groupKindId) : QList<KindRef>{};
}

QList<StartElement> BookTypeRegistry::startElements(const QString& packageId) const {
    QList<StartElement> elements;
    const BookTypePackage* found = package(packageId);
    if (found == nullptr) {
        return elements;
    }
    for (const QString& kindId : found->startKinds) {
        StartElement element;
        element.kind = findKind(*found, kindId);
        for (const BookPlace place : BOOK_PLACES) {
            if (namesKind(*found, found->kindsIn(place), element.kind.kind)) {
                element.place = place;
                break;
            }
        }
        elements.append(element);
    }
    return elements;
}

QList<KindRef> BookTypeRegistry::allKinds() const {
    QList<KindRef> kinds;
    for (const auto& package : m_packages) {
        for (const ElementKind* kind : ownKindOrder(*package)) {
            if (!kind->retired) {
                kinds.append({.package = package.get(), .kind = kind});
            }
        }
    }
    return kinds;
}

QList<const ElementKind*> BookTypeRegistry::ownKindOrder(const BookTypePackage& package) const {
    QList<const ElementKind*> order;
    for (const QString& kindName : listedKinds(package, BOOK_PLACES)) {
        const KindRef listed = findKind(package, kindName);
        if (listed.package == &package && !order.contains(listed.kind)) {
            order << listed.kind;
        }
    }
    for (const ElementKind& kind : package.kinds) {
        if (!order.contains(&kind)) {
            order << &kind;
        }
    }
    return order;
}

QList<PackageParagraphStyle> BookTypeRegistry::paragraphStyles(const QString& packageId) const {
    const BookTypePackage* found = package(packageId);
    return found != nullptr ? mergeStyles(lineage(*found), &BookTypePackage::paragraphStyles)
                            : QList<PackageParagraphStyle>{};
}

QList<PackageCharacterStyle> BookTypeRegistry::characterStyles(const QString& packageId) const {
    const BookTypePackage* found = package(packageId);
    return found != nullptr ? mergeStyles(lineage(*found), &BookTypePackage::characterStyles)
                            : QList<PackageCharacterStyle>{};
}

QList<PublishingTemplate> BookTypeRegistry::publishingTemplates(const QString& packageId) const {
    QList<PublishingTemplate> templates;
    const BookTypePackage* found = package(packageId);
    if (found == nullptr) {
        return templates;
    }
    // A part with templates of a more specific package does not get those of the packages it
    // uses: the short stories have their own synopses, not the novel's chapter by chapter
    QStringList claimed;
    for (const BookTypePackage* each : lineage(*found)) {
        QStringList parts;
        for (const PublishingTemplate& templ : each->publishingTemplates) {
            if (!claimed.contains(templ.part)) {
                templates << templ;
                parts << templ.part;
            }
        }
        claimed << parts;
    }
    return templates;
}

std::optional<PublishingTemplate> BookTypeRegistry::findPublishingTemplate(
    const QString& reference) const {
    const qsizetype separator = reference.indexOf(QLatin1Char(':'));
    const BookTypePackage* found = separator > 0 ? package(reference.left(separator)) : nullptr;
    if (found == nullptr) {
        return std::nullopt;
    }
    const QString id = reference.mid(separator + 1);
    const auto templ = std::find_if(
        found->publishingTemplates.cbegin(), found->publishingTemplates.cend(),
        [&id](const PublishingTemplate& each) { return each.id == id; });
    if (templ == found->publishingTemplates.cend()) {
        return std::nullopt;
    }
    return *templ;
}

}  // namespace kalahari::core
