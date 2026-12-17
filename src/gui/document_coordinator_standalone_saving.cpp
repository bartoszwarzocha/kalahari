// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator_standalone_saving.cpp
/// @brief DocumentCoordinator: a file outside the book saved in its own format, or under another
///        name

#include "kalahari/gui/document_coordinator.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/standalone_file.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/detail/document_coordinator_internal.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/utils/program_folders.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QMainWindow>
#include <QStatusBar>
#include <QString>
#include <QVariant>

namespace kalahari::gui {

using documents::SHORT_MESSAGE_MS;
using documents::setStandaloneFile;
using documents::standaloneFileOf;
using documents::standaloneIconId;

namespace {

/// Shows in the tab of @p editor the text of the plain text file @p path it was saved in,
/// without the formatting and the annotations the file does not keep. One edit, which brings
/// them back when undone. The cursor stays at its place in the text, also when a line break
/// became the end of a paragraph, and the view at the text it showed.
void showTextOfFile(EditorPanel* editor, const QString& path) {
    QString kml;
    QString error;
    if (!core::StandaloneFile::open(path, kml, &error)) {
        core::Logger::getInstance().warn("Saved plain text file not read again, its tab keeps "
                                         "the formatting: {} ({})",
                                         path.toStdString(), error.toStdString());
        return;
    }
    // The same text: the cursor and the view stay at it
    editor->getBookEditor()->replaceMarkupWithKml(kml);
}

}  // namespace

bool DocumentCoordinator::writeStandaloneFile(EditorPanel* editor, const QString& path) {
    auto& logger = core::Logger::getInstance();

    const QString kml = editor->getContent();
    const core::StandaloneFile::TextLoss lost =
        core::StandaloneFile::typeOf(path) == core::StandaloneFile::Type::PlainText
            ? core::StandaloneFile::lostAsText(kml)
            : core::StandaloneFile::TextLoss{};
    const bool loses = lost.formatting || lost.annotations;
    if (loses && !agreeToSaveAsText(lost, path)) {
        logger.info("Not saved as plain text, which would lose formatting or annotations: {}",
                    path.toStdString());
        return false;
    }

    core::StandaloneFile file = standaloneFileOf(editor);
    const QString oldPath = file.path();
    QString error;
    if (!file.saveAs(path, kml, editor->getText(), &error)) {
        dialogs::MessageDialog::error(
            m_mainWindow, tr("Save Error"),
            tr("Failed to save file: %1").arg(QDir::toNativeSeparators(path)), error);
        logger.error("Failed to save standalone file: {}", path.toStdString());
        return false;
    }
    setStandaloneFile(editor, file);
    if (loses) {
        showTextOfFile(editor, path);  // the text the file keeps, as the question said
    }
    editor->setUnmodified();  // its text is the saved text now

    // The tab is in the book window or in a window of its own
    const bool inTabs = DocumentWindows::tabsOf(editor) != nullptr;
    if (path != oldPath) {
        // The tab, the "Other Files" list and the info bar follow the file to its new name; a
        // new file leaves its key in the list for its file
        if (oldPath.isEmpty()) {
            m_navigatorPanel->removeStandaloneFile(editor->property("newFileKey").toString());
            editor->setProperty("newFileKey", QVariant());
        }
        editor->setProperty("standaloneFilePath", path);
        // Its images go with it: their files copied into the new folder's folder of images
        editor->moveImagesFolder(QFileInfo(path).absolutePath());
        const QString iconId = standaloneIconId(path);
        editor->setProperty("tabIconId", iconId);
        if (inTabs) {
            DocumentWindows::setTabIcon(editor, core::ArtProvider::getInstance().getIcon(iconId));
        }
        m_standaloneFilePaths.removeAll(oldPath);
        m_standaloneFilePaths.append(path);
        m_navigatorPanel->removeStandaloneFile(oldPath);
        m_navigatorPanel->addStandaloneFile(path);
        updateStandaloneInfoBar();
    }
    if (inTabs) {
        DocumentWindows::setTabText(editor, QFileInfo(path).fileName());  // without the "*"
    }

    logger.info("Standalone file saved: {}", path.toStdString());
    m_statusBar->showMessage(tr("Saved: %1").arg(QFileInfo(path).fileName()), SHORT_MESSAGE_MS);
    return true;
}

bool DocumentCoordinator::agreeToSaveAsText(const core::StandaloneFile::TextLoss& lost,
                                            const QString& path) {
    QString text;
    if (lost.formatting && lost.annotations) {
        //: %1: the name of the file. In Polish: Plik tekstowy (.txt) przechowuje tylko tekst,
        //: więc formatowanie (np. pogrubienie) i uwagi nie zostaną zapisane w pliku „%1”.
        text = tr("A plain text file (.txt) keeps only the text, so the formatting (such as "
                  "bold) and the annotations will not be saved in \"%1\".");
    } else if (lost.formatting) {
        //: %1: the name of the file. In Polish: Plik tekstowy (.txt) przechowuje tylko tekst,
        //: więc formatowanie (np. pogrubienie) nie zostanie zapisane w pliku „%1”.
        text = tr("A plain text file (.txt) keeps only the text, so the formatting (such as "
                  "bold) will not be saved in \"%1\".");
    } else {
        //: %1: the name of the file. In Polish: Plik tekstowy (.txt) przechowuje tylko tekst,
        //: więc uwagi nie zostaną zapisane w pliku „%1”.
        text = tr("A plain text file (.txt) keeps only the text, so the annotations will not be "
                  "saved in \"%1\".");
    }
    //: %1: the type of the files of Save As that keeps them. In Polish: Aby zachować wszystko,
    //: wybierz „Anuluj”, a potem Plik > Zapisz jako... i typ „%1”.
    text = text.arg(QFileInfo(path).fileName()) + QStringLiteral("\n\n") +
           tr("To keep everything, choose Cancel, then File > Save As... and the type \"%1\".")
               .arg(tr("Kalahari Documents (*.kchapter)"));
    //: In Polish: Zapisać jako plik tekstowy?
    return dialogs::MessageDialog::confirm(m_mainWindow, tr("Save as Plain Text?"), text,
                                           tr("Save as &Text"),
                                           dialogs::MessageDialog::Kind::Warning,
                                           dialogs::MessageDialog::DefaultButton::Cancel);
}

bool DocumentCoordinator::saveStandaloneFileAs(EditorPanel* editor) {
    const QString oldPath = standaloneFileOf(editor).path();
    const QString chapters = tr("Kalahari Documents (*.kchapter)");
    const QString textFiles = tr("Text Files (*.txt)");
    QString selectedFilter =
        core::StandaloneFile::typeOf(oldPath) == core::StandaloneFile::Type::PlainText
            ? textFiles : chapters;

    // A new file starts in the folder of Open File, as a Kalahari document named after its tab
    QString start = oldPath;
    if (oldPath.isEmpty()) {
        start = QDir(ProgramFolders::windowFolder(ProgramFolders::Operation::OpenFile))
                    .filePath(DocumentWindows::tabName(editor) + QStringLiteral(".kchapter"));
    }
    QString path = QFileDialog::getSaveFileName(
        m_mainWindow,
        tr("Save File As"),
        start,
        chapters + QStringLiteral(";;") + textFiles,
        &selectedFilter
    );
    if (path.isEmpty()) {
        return false;
    }
    if (oldPath.isEmpty()) {
        ProgramFolders::remember(ProgramFolders::Operation::OpenFile,
                                 QFileInfo(path).absolutePath());
    }

    // A name without one of the two extensions gets the one of the chosen type
    if (core::StandaloneFile::typeOf(path) == core::StandaloneFile::Type::Unsupported) {
        path += selectedFilter == textFiles ? QStringLiteral(".txt") : QStringLiteral(".kchapter");
    }

    // One file is edited in one tab: a file of the open book in the tab of its element
    if (const core::ProjectElement* element =
            m_book.elementWithFile(path)) {
        const QHash<QString, core::KindWords> nouns{
            {QStringLiteral("kind"), wordsOf(m_book, *element)}};
        dialogs::MessageDialog::warning(
            m_mainWindow, tr("Save Error"),
            element->hasKind()
                //: %1: the name of the file, %2: the title of the element. In Polish: „%1” to
                //: plik {kind:genitive} „%2” z otwartej książki. Wybierz inną nazwę.
                ? core::fillWords(tr("'%1' is the file of the {kind} \"%2\" in the open book. "
                                     "Choose another name."),
                                  nouns)
                      .arg(QFileInfo(path).fileName(), element->title)
                //: A file kept with the book, outside its text; %1: the name of the file, %2:
                //: its title. In Polish: „%1” to plik „%2” z otwartej książki. Wybierz inną
                //: nazwę.
                : tr("'%1' is the file \"%2\" of the open book. Choose another name.")
                      .arg(QFileInfo(path).fileName(), element->title));
        return false;
    }
    EditorPanel* other = findStandaloneEditor(path);
    if (other != nullptr && other != editor) {
        dialogs::MessageDialog::warning(
            m_mainWindow, tr("Save Error"),
            tr("'%1' is open in another tab.").arg(QFileInfo(path).fileName()));
        return false;
    }
    return writeStandaloneFile(editor, path);
}

} // namespace kalahari::gui
