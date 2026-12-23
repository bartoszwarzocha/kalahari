// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_type_registry.h
/// @brief Book type packages loaded from folders, and what a book of each type offers

#ifndef KALAHARI_CORE_BOOK_TYPE_REGISTRY_H
#define KALAHARI_CORE_BOOK_TYPE_REGISTRY_H

#include <kalahari/core/book_type_package.h>

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>
#include <vector>

class QFileInfo;

namespace kalahari::core {

/// @brief Kind together with the package that defines it
struct KindRef {
    const BookTypePackage* package = nullptr;  ///< Package that defines the kind
    const ElementKind* kind = nullptr;         ///< The kind; nullptr when there is none

    /// @brief Whether there is a kind
    explicit operator bool() const { return kind != nullptr; }

    /// @brief Whether it is the kind of @p other; the kind decides the package
    bool operator==(const KindRef& other) const { return kind == other.kind; }

    /// @brief "kalahari.base:chapter": the kind with the package that defines it; empty when
    /// there is no kind
    [[nodiscard]] QString reference() const;

    /// @brief The kind as an element names it: the ids of the package and of the kind; empty
    /// when there is no kind
    [[nodiscard]] KindReference kindReference() const;

    /// @brief Whether a new element of the kind is offered in @p place: one of its places that
    /// the package defining it lists it in, or any of its places when the package lists it
    /// nowhere; a retired kind nowhere. An element is moved to the other places of its kind,
    /// not added there (a chapter goes to the front section, but is added to the main one).
    [[nodiscard]] bool offeredIn(BookPlace place) const;
};

/// @brief Element that a new book of a type starts with
struct StartElement {
    KindRef kind;                        ///< Kind of the element
    BookPlace place = BookPlace::Main;   ///< The first place whose list has the kind
};

/// @brief Problem with a package; a package with problems is not loaded
struct BookTypeProblem {
    QString directory;  ///< Folder of the package
    QString message;    ///< "<field>: <what is wrong>"
};

/// @brief Book type packages loaded from folders
///
/// Each package is a folder with booktype.json (see book_type_package.h). The registry checks
/// what a package takes from the packages it uses and answers the questions of the New Book
/// and Add Element windows: which types there are, which kinds a type offers in each place
/// and inside each group, what a new book starts with and which styles it gets.
///
/// @code
/// BookTypeRegistry registry;
/// registry.load({resourcesDir + "/booktypes"});
/// for (const BookTypePackage* type : registry.bookTypes()) { ... }
/// const QList<KindRef> mainKinds = registry.kindsIn("kalahari.novel", BookPlace::Main);
/// @endcode
class BookTypeRegistry {
public:
    /// @brief Load the packages in @p directories, replacing the packages loaded before
    ///
    /// Not loaded, with their problems in problems() and in the log: a package with problems,
    /// a package that uses a package which is missing or has problems, a package that names a
    /// kind of such a package, and a package with the id of a package loaded before it. Two
    /// packages can name each other's kinds, but not use each other. Pointers to packages and
    /// kinds stay valid until the next load().
    void load(const QStringList& directories);

    /// @brief Problems found by the last load()
    [[nodiscard]] const QList<BookTypeProblem>& problems() const { return m_problems; }

    /// @brief Loaded packages: in the order of @p directories, in each by folder name
    [[nodiscard]] QList<const BookTypePackage*> packages() const;

    /// @brief Loaded book types (packages with role "type"), in the order of packages()
    [[nodiscard]] QList<const BookTypePackage*> bookTypes() const;

    /// @brief Package @p id, or nullptr
    [[nodiscard]] const BookTypePackage* package(const QString& id) const;

    /// @brief Kind @p kindId as package @p packageId sees it
    ///
    /// The package's own kind, else one of the packages it uses. A package comes before the
    /// packages it uses, and of two packages in "uses" the later one comes first. A kind of
    /// another package, "kalahari.nonfiction:bibliography", is the kind as that package sees it.
    [[nodiscard]] KindRef findKind(const QString& packageId, const QString& kindId) const;

    /// @brief Kinds that package @p packageId offers in @p place, in its order; a retired kind
    /// (ElementKind::retired) that its list names is left out
    [[nodiscard]] QList<KindRef> kindsIn(const QString& packageId, BookPlace place) const;

    /// @brief Kinds of package @p packageId that can be inside a group of kind @p groupKindId
    ///
    /// Kinds of the package's lists, in the order main, front, back, Workshop.
    [[nodiscard]] QList<KindRef> kindsInside(const QString& packageId,
                                             const QString& groupKindId) const;

    /// @brief Elements that a new book of type @p packageId starts with
    [[nodiscard]] QList<StartElement> startElements(const QString& packageId) const;

    /// @brief Every kind of every package: the palette a project takes kinds from
    ///
    /// Kinds of the same id from different packages are different kinds. In the order of
    /// packages(); in a package, in the order of its lists, then the kinds it does not list.
    /// Retired kinds (ElementKind::retired) are left out.
    [[nodiscard]] QList<KindRef> allKinds() const;

    /// @brief Paragraph styles of package @p packageId and of the packages it uses
    ///
    /// Styles of used packages first; a style of the package replaces a used one of its id.
    [[nodiscard]] QList<PackageParagraphStyle> paragraphStyles(const QString& packageId) const;

    /// @brief Character styles of package @p packageId and of the packages it uses
    [[nodiscard]] QList<PackageCharacterStyle> characterStyles(const QString& packageId) const;

    /// @brief Templates of the texts for publishers of package @p packageId, then of the
    /// packages it uses, in the order of their packages; the templates of a part (a sentence,
    /// a synopsis) come from the first of these packages that has templates of that part
    [[nodiscard]] QList<PublishingTemplate> publishingTemplates(const QString& packageId) const;

    /// @brief Template of a package that @p reference names ("kalahari.novel:one_page",
    /// PublishingTemplate::reference()); nullopt for none, and for the writer's own template
    [[nodiscard]] std::optional<PublishingTemplate> findPublishingTemplate(
        const QString& reference) const;

private:
    enum class CheckState { Unchecked, Checking, Valid, Invalid };

    /// A package being checked, with the packages it uses
    struct PackageCheck {
        const BookTypePackage* package = nullptr;
        qsizetype nextUse = 0;   ///< The next of its uses to look at
        QStringList problems{};  ///< Its problems so far
    };

    /// Package and the packages it uses, each before the packages it uses
    [[nodiscard]] QList<const BookTypePackage*> lineage(const BookTypePackage& package) const;
    [[nodiscard]] KindRef findKind(const BookTypePackage& package, const QString& kindName) const;
    /// Whether one of @p kindNames, as @p package sees it, is @p kind
    bool namesKind(const BookTypePackage& package, const QStringList& kindNames,
                   const ElementKind* kind) const;
    [[nodiscard]] QList<KindRef> kindsInside(const BookTypePackage& package,
                                             const QString& groupKindId) const;
    /// The own kinds of @p package: in the order of its lists, then those it does not list
    [[nodiscard]] QList<const ElementKind*> ownKindOrder(const BookTypePackage& package) const;
    /// Read the package in @p folder, if it is one, and add it or its problems
    void addPackage(const QFileInfo& folder);
    /// Check @p package and the packages it uses, first those; add their problems
    /// @return Whether @p package has none
    bool validate(const BookTypePackage& package, QHash<QString, CheckState>& states);
    /// Go through the uses of the package being checked (@p checking) up to one that is not
    /// checked yet, which it returns, and note the problems of the others; nullptr: all its
    /// uses are checked
    const BookTypePackage* nextUnchecked(PackageCheck& checking,
                                         const QHash<QString, CheckState>& states) const;
    /// Drop the packages that use or name kinds of packages which were not loaded
    void dropDependents(QHash<QString, CheckState>& states);
    [[nodiscard]] QStringList check(const BookTypePackage& package) const;
    /// Why kind @p kindName was not found: no such kind, or no such package
    [[nodiscard]] QString kindNotFound(const QString& kindName) const;
    /// The problems of the groups that the own kinds of @p package can be inside
    void checkGroups(const BookTypePackage& package, QStringList& problems) const;
    /// The problems of the lists of the places of @p package: unknown kinds, kinds listed
    /// twice and checkListedKind()
    void checkPlaceLists(const BookTypePackage& package, QStringList& problems) const;
    /// The problems of kind @p kind, named @p kindId in the list of @p place of @p package
    void checkListedKind(const BookTypePackage& package, BookPlace place, const QString& kindId,
                         const ElementKind& kind, QStringList& problems) const;
    /// The problems of the main text kind of @p package
    void checkPrimary(const BookTypePackage& package, QStringList& problems) const;
    /// The problems of the elements a new book of @p package starts with
    void checkStart(const BookTypePackage& package, QStringList& problems) const;
    /// The problems of the paragraph styles of @p package among those of the packages it uses
    void checkStyles(const BookTypePackage& package, QStringList& problems) const;

    std::vector<std::unique_ptr<BookTypePackage>> m_packages;
    QHash<QString, const BookTypePackage*> m_packagesById;
    QList<BookTypeProblem> m_problems;
};

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_BOOK_TYPE_REGISTRY_H
