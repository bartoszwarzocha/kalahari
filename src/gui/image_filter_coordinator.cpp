// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file image_filter_coordinator.cpp
/// @brief Image > Filter > Same Filter for All Images...: the filter of one image for every
///        image of the book, with Undo

#include "kalahari/gui/image_filter_coordinator.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/text_images.h"
#include "kalahari/editor/text_lists.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/panels/editor_panel.h"

#include <QHash>
#include <QSet>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextDocument>

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// How long a short message stays in the status bar, in milliseconds
constexpr int MESSAGE_MS = 8000;

}  // namespace

ImageFilterCoordinator::ImageFilterCoordinator(core::ProjectManager& book, QTabWidget* centralTabs,
                                               NoticeShower showNotice, QStatusBar* statusBar,
                                               QWidget* window, QObject* parent)
    : QObject(parent),
      m_centralTabs(centralTabs),
      m_showNotice(std::move(showNotice)),
      m_statusBar(statusBar),
      m_window(window),
      m_book(book) {
    // Another book: the change is final
    auto& projects = m_book;
    connect(&projects, &core::ProjectManager::projectOpened, this, &ImageFilterCoordinator::forgetUndo);
    connect(&projects, &core::ProjectManager::projectClosed, this, &ImageFilterCoordinator::forgetUndo);
}

QString ImageFilterCoordinator::filterName(editor::ImageFilter filter)
{
    switch (filter) {
    case editor::ImageFilter::Grayscale:
        //: The names of the filters in the messages of Same Filter for All Images. In Polish:
        //: Odcienie szarości
        return tr("Grayscale");
    case editor::ImageFilter::Sepia:
        //: In Polish: Sepia
        return tr("Sepia");
    case editor::ImageFilter::BlackWhite:
        //: In Polish: Czarno-biały
        return tr("Black and White");
    case editor::ImageFilter::Wash:
        //: In Polish: Znak wodny
        return tr("Washout");
    case editor::ImageFilter::None:
        break;
    }
    //: The filter of an image as its file has it. In Polish: Oryginał
    return tr("Original");
}

QList<std::pair<QString, editor::BookEditor*>> ImageFilterCoordinator::openEditors() const
{
    QList<std::pair<QString, editor::BookEditor*>> editors;
    if (m_centralTabs == nullptr) {
        return editors;
    }
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        auto* panel = qobject_cast<EditorPanel*>(page);
        if (panel != nullptr && panel->getBookEditor() != nullptr) {
            editors.append({panel->property("elementId").toString(), panel->getBookEditor()});
        }
    }
    return editors;
}

EditorPanel* ImageFilterCoordinator::panelOf(const editor::BookEditor& text) const
{
    if (m_centralTabs == nullptr) {
        return nullptr;
    }
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        auto* panel = qobject_cast<EditorPanel*>(page);
        if (panel != nullptr && panel->getBookEditor() == &text) {
            return panel;
        }
    }
    return nullptr;
}

bool ImageFilterCoordinator::confirm(int count, const QString& filterName) const
{
    if (m_confirm) {
        return m_confirm(count, filterName);
    }
    //: In Polish: Ten sam filtr dla wszystkich obrazów / Filtr „%1” dostanie %n obraz /
    //: dostaną %n obrazy / dostanie %n obrazów książki. Jasność, kontrast i przezroczystość
    //: każdego obrazu pozostaną bez zmian. / &Zmień
    return dialogs::MessageDialog::confirm(
        m_window, tr("Same Filter for All Images"),
        tr("The filter \"%1\" goes to %n images of the book. The brightness, the contrast and "
           "the transparency of each image stay its own.",
           nullptr, count)
            .arg(filterName),
        tr("&Change"), dialogs::MessageDialog::Kind::Question);
}

/// @brief The texts a change of the filter changes, and their images that change
struct ImageFilterCoordinator::Targets {
    /// @brief A text not open that changes: its text before and after
    struct Closed {
        QString id;
        QString kml;       ///< Its text before
        QString filtered;  ///< Its text with the filter
        int images = 0;    ///< Its images that change
    };

    editor::ImageFilter filter = editor::ImageFilter::None;  ///< The filter they get
    int threshold = 0;                                       ///< Its threshold
    QList<editor::BookEditor*> editors;                      ///< The open texts that change
    QList<Closed> closed;                                    ///< The texts not open that change
    int count = 0;                                           ///< All the images that change

    /// @brief The open text in @p editor, when it can change and has images to change
    void addOpen(editor::BookEditor* editor)
    {
        if (editor->textDocument() == nullptr || editor->isReadOnly()) {
            return;
        }
        const auto images = static_cast<int>(
            editor::imagesWithOtherFilter(*editor->textDocument(), filter, threshold).size());
        if (images > 0) {
            editors.append(editor);
            count += images;
        }
    }

    /// @brief The text @p id not open, @p kml as kept, when it has images to change
    void addClosed(const QString& id, const QString& kml)
    {
        Closed text{.id = id, .kml = kml, .filtered = QString(), .images = 0};
        text.filtered = editor::withImageFilterKml(text.kml, filter, threshold, &text.images);
        if (text.images > 0) {
            count += text.images;
            closed.append(std::move(text));
        }
    }
};

int ImageFilterCoordinator::applyToBook(editor::BookEditor& text, int position)
{
    const std::optional<editor::ImageProperties> image =
        text.textDocument() != nullptr ? editor::imageAt(*text.textDocument(), position)
                                       : std::nullopt;
    if (!image || text.isReadOnly()) {
        return -1;
    }
    const QString name = filterName(image->filter);
    const Targets targets = targetsOf(text, image->filter, image->threshold);
    if (targets.count == 0) {
        //: In Polish: Wszystkie obrazy mają już filtr „%1”.
        say(tr("Every image already has the filter \"%1\".").arg(name));
        return 0;
    }
    if (!confirm(targets.count, name)) {
        return 0;
    }
    const int changed = change(targets, name);

    //: In Polish: Filtr „%1” ma teraz %n obraz / mają teraz %n obrazy / ma teraz %n obrazów.
    const QString message = tr("%n images have the filter \"%1\" now.", nullptr, changed).arg(name);
    EditorPanel* panel = panelOf(text);
    if (m_showNotice && panel != nullptr) {
        //: In Polish: Cofn&ij / Cofnij filtr obrazów
        m_showNotice(panel, message, tr("&Undo"), tr("Undo the filter of the images"),
                     [this]() { undo(); });
    } else {
        say(message);
    }
    return changed;
}

ImageFilterCoordinator::Targets ImageFilterCoordinator::targetsOf(editor::BookEditor& text,
                                                                  editor::ImageFilter filter,
                                                                  int threshold) const
{
    // The texts: the open ones as their editors have them, the others as kept; a file outside
    // the book alone
    QHash<QString, editor::BookEditor*> open;
    for (const auto& [elementId, editor] : openEditors()) {
        if (!elementId.isEmpty()) {
            open.insert(elementId, editor);
        }
    }
    Targets targets{
        .filter = filter, .threshold = threshold, .editors = {}, .closed = {}, .count = 0};
    if (!m_book.canChange() || open.key(&text).isEmpty()) {
        targets.addOpen(&text);
        return targets;
    }
    for (const QString& id : m_book.textElementIds()) {
        if (editor::BookEditor* editor = open.value(id, nullptr)) {
            targets.addOpen(editor);
        } else {
            targets.addClosed(id, m_book.chapterText(id));
        }
    }
    return targets;
}

int ImageFilterCoordinator::change(const Targets& targets, const QString& name)
{
    // The change, kept so that it can be undone
    forgetUndo();
    Step step;
    step.filterName = name;
    int changed = 0;
    for (editor::BookEditor* editor : targets.editors) {
        const int images = editor->setAllImagesFilter(targets.filter, targets.threshold);
        if (images > 0) {
            step.editors.append(editor);
            changed += images;
        }
    }
    const std::vector<QString> dirty = m_book.getDirtyElements();
    for (const Targets::Closed& chapter : targets.closed) {
        // Saved at once, unless the text has other changes not saved yet
        const bool clean = std::ranges::find(dirty, chapter.id) == dirty.cend();
        m_book.setChapterContent(chapter.id, chapter.filtered);
        const bool saved = clean && m_book.saveChapterContent(chapter.id);
        if (clean && !saved) {
            core::Logger::getInstance().warn(
                "ImageFilterCoordinator: the text of {} with its images filtered could not be "
                "saved",
                chapter.id.toStdString());
        }
        step.savedTexts.append({.elementId = chapter.id, .kml = chapter.kml, .saved = saved});
        changed += chapter.images;
    }
    m_undo = step;
    // Changed again or closed, a text cannot go back to the filters before
    for (editor::BookEditor* editor : std::as_const(step.editors)) {
        m_undoWatch.append(connect(editor, &editor::BookEditor::contentChanged, this,
                                   &ImageFilterCoordinator::forgetUndo));
        m_undoWatch.append(
            connect(editor, &QObject::destroyed, this, &ImageFilterCoordinator::forgetUndo));
    }
    return changed;
}

bool ImageFilterCoordinator::canUndo() const
{
    if (!m_undo) {
        return false;
    }
    // Every open text it changed is still open, and no text it changed in its file is open now
    QList<editor::BookEditor*> openNow;
    QSet<QString> openIds;
    for (const auto& [elementId, editor] : openEditors()) {
        openNow.append(editor);
        openIds.insert(elementId);
    }
    const auto& editors = m_undo->editors;
    if (std::any_of(editors.cbegin(), editors.cend(), [&openNow](editor::BookEditor* editor) {
            return !openNow.contains(editor);
        })) {
        return false;
    }
    const auto& saved = m_undo->savedTexts;
    return std::none_of(saved.cbegin(), saved.cend(), [&openIds](const SavedText& text) {
        return openIds.contains(text.elementId);
    });
}

bool ImageFilterCoordinator::undo()
{
    if (!m_undo || !canUndo()) {
        forgetUndo();
        //: In Polish: Tego nie da się już cofnąć: teksty zmieniły się od tamtej pory.
        say(tr("This can no longer be undone: the texts changed since."));
        return false;
    }
    const Step step = *m_undo;
    forgetUndo();
    // Every one still open (canUndo())
    for (editor::BookEditor* editor : step.editors) {
        editor->undo();
    }
    auto& projects = m_book;
    for (const SavedText& chapter : step.savedTexts) {
        projects.setChapterContent(chapter.elementId, chapter.kml);
        if (chapter.saved) {
            projects.saveChapterContent(chapter.elementId);
        }
    }
    //: In Polish: Przywrócono poprzednie filtry obrazów.
    say(tr("The images have their filters back."));
    return true;
}

void ImageFilterCoordinator::forgetUndo()
{
    for (const QMetaObject::Connection& connection : std::as_const(m_undoWatch)) {
        disconnect(connection);
    }
    m_undoWatch.clear();
    m_undo.reset();
}

void ImageFilterCoordinator::say(const QString& message) const
{
    if (m_statusBar != nullptr && !message.isEmpty()) {
        m_statusBar->showMessage(message, MESSAGE_MS);
    }
}

}  // namespace kalahari::gui
