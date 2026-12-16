// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_images.cpp
/// @brief The Image menu of the book window: its commands enabled for the selected image,
///        saying why not, checked as the image is, and run in the text with the keys or in
///        the windows of its panel

#include "kalahari/gui/main_window.h"

#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/text_images.h"
#include "kalahari/gui/caption_coordinator.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/dialogs/image_properties_dialog.h"
#include "kalahari/gui/edit_coordinator.h"
#include "kalahari/gui/image_filter_coordinator.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/read_only_book.h"

#include <QFileInfo>

#include <array>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// The commands of the Image menu that change the selected image or open its window
constexpr std::array IMAGE_COMMANDS = {
    "image.properties",      "image.addCaption",     "image.altText",
    "image.rotateRight",     "image.rotateLeft",     "image.flipHorizontal",
    "image.flipVertical",    "image.rotateOptions",  "image.filterNone",
    "image.filterGrayscale", "image.filterSepia",    "image.filterBlackWhite",
    "image.filterWash",      "image.filterAll",      "image.colorOptions"};

/// The commands of Image > Filter and their filters
constexpr std::array IMAGE_FILTER_COMMANDS = {
    std::pair{"image.filterNone", editor::ImageFilter::None},
    std::pair{"image.filterGrayscale", editor::ImageFilter::Grayscale},
    std::pair{"image.filterSepia", editor::ImageFilter::Sepia},
    std::pair{"image.filterBlackWhite", editor::ImageFilter::BlackWhite},
    std::pair{"image.filterWash", editor::ImageFilter::Wash}};

/// The commands of Image > Wrap Text and their ways of the text flowing around the image
constexpr std::array IMAGE_WRAP_COMMANDS = {
    std::pair{"image.wrapInline", editor::ImageWrap::Inline},
    std::pair{"image.wrapSquareLeft", editor::ImageWrap::SquareLeft},
    std::pair{"image.wrapSquareRight", editor::ImageWrap::SquareRight},
    std::pair{"image.wrapTopBottom", editor::ImageWrap::TopBottom}};

/// The selected image of a text, as it is
std::optional<editor::ImageProperties> selectedImageOf(const editor::BookEditor& text) {
    const std::optional<int> position = text.selectedImage();
    return position && text.textDocument() != nullptr
               ? editor::imageAt(*text.textDocument(), *position)
               : std::nullopt;
}

/// Why a command of the Image menu is greyed out in @p text: no image is selected; over a
/// chapter of a book open read-only, that it is, for a command that @p changes the image;
/// otherwise @p why
QString imageCommandReason(const editor::BookEditor& text, const QString& why, bool changes) {
    if (!text.selectedImage()) {
        //: Why the commands of the Image menu are greyed out. In Polish: Zaznacz obraz w
        //: tekście
        return MainWindow::tr("Select an image in the text");
    }
    return changes && text.isReadOnly() ? readOnlyReason() : why;
}

} // namespace

void MainWindow::addImageCommands() {
    // Each greyed out where it does nothing: without a selected image, over a chapter of a
    // book open read-only those that change it, without its file those that need it
    using Text = const editor::BookEditor&;
    const auto changeable = [](Text text) {
        return !text.isReadOnly() && text.selectedImage().has_value();
    };
    m_editCoordinator->addTextCommands(
        std::vector<std::string>(IMAGE_COMMANDS.begin(), IMAGE_COMMANDS.end()), changeable);
    m_editCoordinator->addTextCommands({"image.crop"}, [](Text text) {
        const std::optional<int> image = text.selectedImage();
        return image && text.canCropImage(*image);
    });
    m_editCoordinator->addTextCommands({"image.originalSize"}, [changeable](Text text) {
        const std::optional<editor::ImageProperties> image = selectedImageOf(text);
        return changeable(text) && image && image->unit != editor::ImageWidthUnit::Natural;
    });
    m_editCoordinator->addTextCommands({"image.change"}, [changeable](Text text) {
        return changeable(text) && text.canInsertImage();
    });
    m_editCoordinator->addTextCommands({"image.saveAs"}, [](Text text) {
        const std::optional<int> image = text.selectedImage();
        return image && QFileInfo(text.imageFilePath(*image)).isFile();
    });
    // The text flows only around an image alone in its paragraph (one around which it flows
    // already may go back into the text)
    std::vector<std::string> wrapCommands;
    wrapCommands.reserve(IMAGE_WRAP_COMMANDS.size());
    for (const auto& [id, wrap] : IMAGE_WRAP_COMMANDS) {
        wrapCommands.emplace_back(id);
    }
    m_editCoordinator->addTextCommands(wrapCommands, [changeable](Text text) {
        const std::optional<int> image = text.selectedImage();
        return changeable(text) && image && text.canWrapImage(*image);
    });

    checkImageChoices();
    explainImageCommands();
}

QString MainWindow::noImagesFolderReason() {
    //: Why Insert > Image... and Image > Change Image... are greyed out in a new file. In
    //: Polish: Najpierw zapisz plik: jego obrazy są przechowywane w folderze obok niego
    return tr("Save the file first: its images are kept in a folder next to it");
}

void MainWindow::checkImageChoices() {
    CommandRegistry& registry = commands();
    using ImageTest = std::function<bool(const editor::ImageProperties&)>;
    const auto checkWhen = [this, &registry](const char* id, ImageTest is) {
        if (Command* command = registry.getCommand(id)) {
            command->isChecked = [this, is = std::move(is)]() {
                const editor::BookEditor* text = textWithKeys();
                const std::optional<editor::ImageProperties> image =
                    text != nullptr ? selectedImageOf(*text) : std::nullopt;
                return image && is(*image);
            };
        }
    };
    for (const auto& [id, filter] : IMAGE_FILTER_COMMANDS) {
        checkWhen(id, [wanted = filter](const editor::ImageProperties& image) {
            return image.filter == wanted;
        });
    }
    for (const auto& [id, wrap] : IMAGE_WRAP_COMMANDS) {
        checkWhen(id, [wanted = wrap](const editor::ImageProperties& image) {
            return image.wrap == wanted;
        });
    }
}

void MainWindow::explainImageCommands() {
    // In the text with the keys (Save as Image... changes nothing)
    CommandRegistry& registry = commands();
    const auto explain = [this, &registry](const std::string& id, const QString& why,
                                           bool changes) {
        if (Command* command = registry.getCommand(id)) {
            command->disabledReason = [this, why, changes]() {
                const editor::BookEditor* text = textWithKeys();
                return text != nullptr ? imageCommandReason(*text, why, changes) : QString();
            };
        }
    };
    for (const char* id : IMAGE_COMMANDS) {
        explain(id, QString(), true);
    }
    //: Why Image > Crop and Save as Image... are greyed out for an image whose file is not
    //: in the book's folder of images. In Polish: Brak pliku obrazu w folderze książki
    const QString missing = tr("The image's file is not in the book's folder");
    explain("image.crop", missing, true);
    explain("image.saveAs", missing, false);
    //: Why Image > Original Size is greyed out. In Polish: Obraz ma już rozmiar swojego pliku
    explain("image.originalSize", tr("The image already has the size of its file"), true);
    explain("image.change", noImagesFolderReason(), true);
    //: Why Image > Wrap Text is greyed out. In Polish: Tekst opływa tylko obraz, który jest sam
    //: w swoim akapicie, poza tabelą
    const QString notAlone = tr("The text flows only around an image alone in its paragraph, "
                                "outside a table");
    for (const auto& [id, wrap] : IMAGE_WRAP_COMMANDS) {
        explain(id, notAlone, true);
    }
}

void MainWindow::onImageCommand(editor::BookEditor& text, ImageCommand command) {
    const std::optional<int> image = text.selectedImage();
    if (!image) {
        return;
    }
    // The windows are those of the text's panel (the one in front, without one)
    EditorPanel* panel = panelOf(text);
    if (panel != nullptr && panel->getBookEditor() != &text) {
        panel = nullptr;
    }
    using Page = dialogs::ImagePropertiesDialog::Page;
    const auto showPage = [panel, image](Page page) {
        if (panel != nullptr) {
            panel->showImagePropertiesDialog(*image, page);
        }
    };
    const auto filter = [&text, image](editor::ImageFilter look) {
        text.setImageFilter(*image, look);
    };
    switch (command) {
    case ImageCommand::Properties:
        showPage(Page::ImagePage);
        break;
    case ImageCommand::AddCaption:
        m_captionCoordinator->editCaption(text, *image);
        break;
    case ImageCommand::AltText:
        showPage(Page::DescriptionPage);
        break;
    case ImageCommand::WrapInline:
        text.setImageWrap(*image, editor::ImageWrap::Inline);
        break;
    case ImageCommand::WrapSquareLeft:
        text.setImageWrap(*image, editor::ImageWrap::SquareLeft);
        break;
    case ImageCommand::WrapSquareRight:
        text.setImageWrap(*image, editor::ImageWrap::SquareRight);
        break;
    case ImageCommand::WrapTopBottom:
        text.setImageWrap(*image, editor::ImageWrap::TopBottom);
        break;
    case ImageCommand::RotateRight:
        text.rotateImage(*image, 1);
        break;
    case ImageCommand::RotateLeft:
        text.rotateImage(*image, -1);
        break;
    case ImageCommand::FlipHorizontal:
        text.flipImage(*image, Qt::Horizontal);
        break;
    case ImageCommand::FlipVertical:
        text.flipImage(*image, Qt::Vertical);
        break;
    case ImageCommand::RotateOptions:
        showPage(Page::SizePage);
        break;
    case ImageCommand::FilterNone:
        filter(editor::ImageFilter::None);
        break;
    case ImageCommand::FilterGrayscale:
        filter(editor::ImageFilter::Grayscale);
        break;
    case ImageCommand::FilterSepia:
        filter(editor::ImageFilter::Sepia);
        break;
    case ImageCommand::FilterBlackWhite:
        filter(editor::ImageFilter::BlackWhite);
        break;
    case ImageCommand::FilterWash:
        filter(editor::ImageFilter::Wash);
        break;
    case ImageCommand::FilterAll:
        m_imageFilterCoordinator->applyToBook(text, *image);
        break;
    case ImageCommand::ColorOptions:
        showPage(Page::ColorsPage);
        break;
    case ImageCommand::Crop:
        // The marks in the text, which takes the keys: Enter crops, Esc leaves it
        text.setFocus();
        text.startImageCrop(*image);
        break;
    case ImageCommand::OriginalSize:
        text.setImageOriginalSize(*image);
        break;
    case ImageCommand::Change:
        if (panel != nullptr) {
            panel->showChangeImageDialog(*image);
        }
        break;
    case ImageCommand::SaveAs:
        if (panel != nullptr) {
            panel->showSaveImageDialog(*image);
        }
        break;
    }
    // A check of Image > Filter and Wrap Text follows at once, as a menu shows it
    m_editCoordinator->updateStates();
}

} // namespace kalahari::gui
