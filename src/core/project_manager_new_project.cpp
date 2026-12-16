// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_new_project.cpp
/// @brief ProjectManager: a new project – what stands in the way, its folder, its .klh
///        file and the elements its type starts with

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_data.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/detail/project_manager_internal.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/package_card.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QUuid>

#include <algorithm>
#include <cerrno>
#include <optional>
#include <utility>

namespace kalahari::core {

using projects::cardColorsOf;
using projects::folderOf;
using projects::freeChapterFile;
using projects::now;
using projects::safeFileName;
using projects::startingText;

namespace projects {

QString safeFileName(const QString& title) {
    static const QRegularExpression invalid(QStringLiteral("[<>:\"/\\\\|?*]"));
    QString name = title.trimmed();
    name.replace(invalid, QStringLiteral("_"));
    return name;
}

}  // namespace projects

namespace {

/// Kinds of a new user project: those the writer chose in @p palette or, without the palette,
/// the kinds of the base package of @p installed
QList<KindReference> userProjectKinds(const std::optional<PaletteChoice>& palette,
                                      const BookTypeRegistry& installed) {
    QList<KindReference> kinds;
    if (palette) {
        for (const KindRef& kind : palette->kinds) {
            kinds.append(kind.kindReference());
        }
        return kinds;
    }
    for (const KindRef& kind : installed.allKinds()) {
        if (kind.package->id == QLatin1String(ProjectManager::BASE_PACKAGE)) {
            kinds.append(kind.kindReference());
        }
    }
    return kinds;
}

/// The project of new book @p request, of book type @p type (none: a user project, with
/// kinds of @p installed), with its one book and no elements yet
BookProject newBookProject(const NewProject& request, const BookTypePackage* type,
                           const BookTypeRegistry& installed) {
    BookProject project;
    project.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    project.created = now();
    project.modified = project.created;
    if (type != nullptr) {
        project.type = ProjectType{.id = type->id, .version = type->version, .extra = {}};
    } else {
        project.kinds = userProjectKinds(request.palette, installed);
    }

    ProjectBook book;
    book.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    book.title = request.title.trimmed();
    book.author = request.author;
    book.language = request.language;
    book.partsLayer = type != nullptr && type->partsLayer;
    if (request.sections) {
        book.setSections(*request.sections);
    }
    book.folder = QString::fromLatin1(BookProject::BOOK_FOLDER);
    project.books.append(book);
    return project;
}

/// Says in the log that a new book does not start with an element of @p kind: kinds that open
/// in a window of their own wait until the program has the window
void skipWindowKind(const KindRef& kind) {
    Logger::getInstance().debug("createProject: The book does not start with {}, which the "
                                "program cannot open yet",
                                kind.reference().toStdString());
}

/// @brief Makes the elements a new book starts with: groups, and text elements with the texts
/// of their kinds' templates in files of their own
class StartingElements {
public:
    /// The elements of @p project, whose folder is @p projectDir, with titles in @p language
    StartingElements(BookProject& project, QString projectDir, QString language)
        : m_project(&project), m_projectDir(std::move(projectDir)),
          m_language(std::move(language)) {}

    /// Adds the elements that a book of @p type starts with, in the order of the type; without
    /// a type, the elements that the writer chose in @p palette
    /// @return Why the file of a text element cannot be written; empty when all are written
    QString add(const BookTypeRegistry& installed, const BookTypePackage* type,
                const std::optional<PaletteChoice>& palette) {
        if (type != nullptr) {
            return addOfType(installed, type->id);
        }
        return palette ? addChosen(installed, palette->elements) : QString();
    }

private:
    /// A group that addChosen() made
    struct MadeGroup {
        BookPlace place;  ///< Its place in the book
        QString id;       ///< Its id
        QString kindId;   ///< Id of its kind
    };

    /// The elements a book of type @p typeId starts with
    QString addOfType(const BookTypeRegistry& installed, const QString& typeId) {
        for (const StartElement& start : installed.startElements(typeId)) {
            if (!start.kind || start.kind.kind->form != ElementForm::Text) {
                skipWindowKind(start.kind);
                continue;
            }
            QList<ProjectElement>& list = m_project->elementsIn(start.place);
            if (QString problem = addText(start.kind, start.place, list, list.size());
                !problem.isEmpty()) {
                return problem;
            }
        }
        return {};
    }

    /// The elements the writer chose, @p elements: the groups first, so that the text elements
    /// that can be inside them go into them
    QString addChosen(const BookTypeRegistry& installed, const QList<StartElement>& elements) {
        const QList<MadeGroup> groups = addGroups(installed, elements);
        for (const StartElement& start : elements) {
            if (start.kind.kind->form == ElementForm::Window) {
                skipWindowKind(start.kind);
                continue;
            }
            if (start.kind.kind->form != ElementForm::Text) {
                continue;  // a group, made above
            }
            QList<ProjectElement>& list = listOf(start, groups);
            if (QString problem = addText(start.kind, start.place, list,
                                          BookProject::newIndexIn(installed, list, start.kind));
                !problem.isEmpty()) {
                return problem;
            }
        }
        return {};
    }

    /// The groups of @p elements, each where its kind puts a new element in its place
    QList<MadeGroup> addGroups(const BookTypeRegistry& installed,
                               const QList<StartElement>& elements) {
        QList<MadeGroup> groups;
        for (const StartElement& start : elements) {
            if (start.kind.kind->form != ElementForm::Group) {
                continue;
            }
            QList<ProjectElement>& list = m_project->elementsIn(start.place);
            const ProjectElement group = newElement(start.kind);
            list.insert(BookProject::newIndexIn(installed, list, start.kind), group);
            groups.append(
                MadeGroup{.place = start.place, .id = group.id, .kindId = start.kind.kind->id});
        }
        return groups;
    }

    /// The list that text element @p start goes into: the first group of @p groups in its
    /// place that can have it, unless it stands at the start or at the end of the place; else
    /// the place itself
    QList<ProjectElement>& listOf(const StartElement& start, const QList<MadeGroup>& groups) {
        if (start.kind.kind->position == KindPosition::Any) {
            const auto group = std::ranges::find_if(groups, [&start](const MadeGroup& made) {
                return made.place == start.place && start.kind.kind->allowsInside(made.kindId);
            });
            if (group != groups.cend()) {
                return m_project->findElement(group->id)->elements;
            }
        }
        return m_project->elementsIn(start.place);
    }

    /// A new element of @p kind with the next default title of the kind ("Chapter 1",
    /// "Part I"); a card gets the next color
    ProjectElement newElement(const KindRef& kind) {
        const QString title = kind.kind->defaultTitle(m_language, ++m_numbers[kind.kind]);
        ProjectElement element = m_project->newElement(kind, title);
        if (kind.kind->isCard()) {
            element.card.color =
                CardColors::next(CardColors::palette(), cardColorsOf(*m_project));
        }
        return element;
    }

    /// A text element of @p kind with the text of its kind's template, put in @p list of
    /// @p place at @p index
    /// @return Why its file cannot be written; empty when it is written
    QString addText(const KindRef& kind, BookPlace place, QList<ProjectElement>& list,
                    qsizetype index) {
        const ProjectBook& first = m_project->books.first();
        ProjectElement element = newElement(kind);
        element.file = freeChapterFile(*m_project, m_projectDir, folderOf(place, &first),
                                       kind.kind->id);
        element.status = QStringLiteral("draft");

        ChapterDocument chapter;
        chapter.setKml(startingText(kind, first));
        chapter.setTitle(element.title);
        chapter.setStatus(element.status);
        const QString path = QDir(m_projectDir).filePath(element.file);
        if (!QDir().mkpath(QFileInfo(path).absolutePath()) || !chapter.save(path)) {
            return QStringLiteral("%1: the file cannot be written")
                .arg(QDir::toNativeSeparators(path));
        }
        list.insert(index, element);
        return {};
    }

    BookProject* m_project;                    ///< The new project
    QString m_projectDir;                      ///< Its folder
    QString m_language;                        ///< Language of the default titles
    QHash<const ElementKind*, int> m_numbers;  ///< Numbers of the default titles, per kind
};

/// What is wrong with book type @p typeId of a new project
QStringList typeProblems(const QString& typeId) {
    const BookTypePackage* type = ProjectManager::installedBookTypes().package(typeId);
    if (type == nullptr) {
        return {QStringLiteral("the book type %1 is not installed").arg(typeId)};
    }
    if (type->role != PackageRole::Type) {
        return {QStringLiteral("%1 is not a book type").arg(typeId)};
    }
    return {};
}

/// What is wrong with @p palette of a new user project: its kinds, and its elements, each of a
/// kind of the palette, in a place the kind allows
QStringList paletteProblems(const PaletteChoice& palette) {
    QStringList problems;
    if (palette.kinds.isEmpty()) {
        problems.append(QStringLiteral("the project has no kinds"));
    }
    for (const KindRef& kind : palette.kinds) {
        if (!kind || kind.package == nullptr) {
            problems.append(QStringLiteral("a kind of the palette is not installed"));
        }
    }
    for (const StartElement& start : palette.elements) {
        if (!start.kind || start.kind.package == nullptr) {
            problems.append(QStringLiteral("an element of the palette has no kind"));
        } else if (!palette.kinds.contains(start.kind)) {
            problems.append(
                QStringLiteral("%1 is not a kind of the project").arg(start.kind.reference()));
        } else if (!start.kind.kind->allows(start.place)) {
            problems.append(QStringLiteral("%1 cannot be in %2")
                                .arg(start.kind.reference(), bookPlaceName(start.place)));
        }
    }
    return problems;
}

}  // namespace

bool ProjectManager::createProject(const QString& parentDir,
                                   const QString& title,
                                   const QString& author,
                                   const QString& language,
                                   bool createSubfolder,
                                   const QString& typeId,
                                   QStringList* problems,
                                   const std::optional<BookSections>& sections) {
    NewProject project;
    project.parentDir = parentDir;
    project.title = title;
    project.author = author;
    project.language = language;
    project.createSubfolder = createSubfolder;
    project.typeId = typeId;
    project.sections = sections;
    return createProject(project, problems);
}

bool ProjectManager::createProject(const NewProject& project, QStringList* problems) {
    auto& logger = Logger::getInstance();
    const auto fail = [&logger, problems](const QStringList& found) {
        for (const QString& problem : found) {
            logger.error("createProject: {}", problem.toStdString());
        }
        if (problems) {
            problems->append(found);
        }
        return false;
    };

    // What is wrong comes before anything changes: the open project stays open
    const QStringList wrong = newProjectProblems(project);
    if (!wrong.isEmpty()) {
        return fail(wrong);
    }
    if (isProjectOpen() && !closeProject(true)) {
        return fail({QStringLiteral("the open project cannot be closed")});
    }

    const QString projectDir =
        newProjectFolder(project.parentDir, project.title, project.createSubfolder);
    const bool folderExisted = QFileInfo(projectDir).exists();
    const QString manifestPath = createProjectWithoutOpening(project, problems);
    if (manifestPath.isEmpty()) {
        return false;
    }

    QStringList found;
    if (!openProject(manifestPath, &found)) {
        removeNewProject(projectDir, folderExisted);
        found.append(QStringLiteral("the new project cannot be opened"));
        return fail(found);
    }

    logger.info("Project created successfully: {}", manifestPath.toStdString());
    return true;
}

QString ProjectManager::createProjectWithoutOpening(const NewProject& request,
                                                    QStringList* problems) {
    auto& logger = Logger::getInstance();
    const auto fail = [&logger, problems](const QStringList& found) {
        for (const QString& problem : found) {
            logger.error("createProject: {}", problem.toStdString());
        }
        if (problems) {
            problems->append(found);
        }
        return QString();
    };

    const QStringList wrong = newProjectProblems(request);
    if (!wrong.isEmpty()) {
        return fail(wrong);
    }
    // A new book takes its type and kinds from the installed packages, never from the copies
    // of the open book
    const BookTypeRegistry& installed = installedBookTypes();
    const BookTypePackage* type =
        request.typeId.isEmpty() ? nullptr : installed.package(request.typeId);

    const QString projectDir =
        newProjectFolder(request.parentDir, request.title, request.createSubfolder);
    const bool folderExisted = QFileInfo(projectDir).exists();
    if (!QDir().mkpath(projectDir)) {
        return fail({QStringLiteral("%1: the folder cannot be made")
                         .arg(QDir::toNativeSeparators(projectDir))});
    }

    BookProject project = newBookProject(request, type, installed);
    // The cards start with the fields that the Settings give new books
    giveDefaultCardFields(project);
    QString manifestPath = manifestPathOf(projectDir, request.title);
    logger.info("Creating project at: {}", manifestPath.toStdString());

    StartingElements starting(project, projectDir, request.language);
    if (const QString problem = starting.add(installed, type, request.palette);
        !problem.isEmpty()) {
        removeNewProject(projectDir, folderExisted);
        return fail({problem});
    }
    // The book keeps the cards of the packages it uses, so that it shows its type where the
    // program does not have it
    const PackageCardsUpdate cards = PackageCards::update(projectDir, project, installed);
    if (!cards.problems.isEmpty()) {
        removeNewProject(projectDir, folderExisted);
        return fail(cards.problems);
    }
    if (!project.save(manifestPath)) {
        removeNewProject(projectDir, folderExisted);
        return fail({QStringLiteral("%1: the file cannot be written")
                         .arg(QDir::toNativeSeparators(manifestPath))});
    }
    return manifestPath;
}

QStringList ProjectManager::newProjectProblems(const NewProject& project) {
    QStringList problems;
    if (safeFileName(project.title).isEmpty()) {
        problems.append(QStringLiteral("the book has no title"));
    }
    if (!project.typeId.isEmpty()) {
        problems.append(typeProblems(project.typeId));
        if (project.palette) {
            problems.append(QStringLiteral("a book of a type takes no palette"));
        }
    } else if (project.palette) {
        problems.append(paletteProblems(*project.palette));
    }

    // The project's folder must be new or empty
    const QString projectDir =
        newProjectFolder(project.parentDir, project.title, project.createSubfolder);
    if (!projectDir.isEmpty() && !canHoldNewProject(projectDir)) {
        problems.append(QStringLiteral("%1: the folder exists and is not empty")
                            .arg(QDir::toNativeSeparators(projectDir)));
    }
    return problems;
}

void ProjectManager::removeNewProject(const QString& projectDir, bool folderExisted) {
    QDir(projectDir).removeRecursively();
    if (folderExisted) {
        QDir().mkpath(projectDir);
    }
}

QString ProjectManager::newProjectFolder(const QString& parentDir, const QString& title,
                                         bool createSubfolder) {
    const QString fileName = safeFileName(title);
    if (fileName.isEmpty()) {
        return {};
    }
    return QDir::cleanPath(createSubfolder ? QDir(parentDir).filePath(fileName) : parentDir);
}

QString ProjectManager::manifestPathOf(const QString& projectDir, const QString& title) {
    return QDir(projectDir).filePath(safeFileName(title) +
                                     QLatin1String(BookProject::FILE_EXTENSION));
}

bool ProjectManager::canHoldNewProject(const QString& folder) {
    const QFileInfo info(folder);
    return !info.exists() || (info.isDir() && QDir(folder).isEmpty());
}

}  // namespace kalahari::core
