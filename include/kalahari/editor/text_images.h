// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_images.h
/// @brief Images in the text: a picture that is a character of its line
///
/// An image is the object replacement character (U+FFFC) of the document with a character
/// format of the object type IMAGE_OBJECT. The format keeps the image's file (a path
/// relative to the book's main folder, "images/map.png"), its alternative text and its
/// width; the picture itself stays in the file. The image is a part of its line, as a large
/// character: it stands on the baseline, the paragraph's alignment places it, and the
/// document's undo, the clipboard and drag and drop take it with the text around it. An
/// image is not a word.
///
/// The width is the file's own (its pixels at 96 per inch), a percentage of the width of
/// the text, or a length in centimeters; the height follows in proportion. An image wider
/// than its line is shown as wide as the line, one higher than a page as high as a page.
///
/// An image alone in its paragraph (outside a table) may have the text flow around it
/// (ImageWrap): beside it on the left or the right of the text column, or above and below it
/// (an image too high for the rest of its page then goes on to the next one, the text after
/// it filling that rest). Its caption stays with it.
///
/// Such an image keeps some room from the text around it (imageBlockSpace()): above it and
/// below it (above and below its caption, when it has one there), and from the text beside it.
/// The room is the image's own (Image Properties, Spacing); a new image has the one of the
/// settings (Settings > Editor > Images).
///
/// KML writes an image as <img src="images/map.png" alt="Map" width="60%"/> in its
/// paragraph (docs/kml_format.md).

#ifndef KALAHARI_EDITOR_TEXT_IMAGES_H
#define KALAHARI_EDITOR_TEXT_IMAGES_H

#include <kalahari/editor/block_space.h>
#include <kalahari/editor/text_captions.h>

#include <QColor>
#include <QSize>
#include <QString>
#include <QTextFormat>

#include <optional>
#include <utility>
#include <vector>

class QBrush;
class QImage;
class QPainter;
class QRectF;
class QTextBlock;
class QTextCharFormat;
class QTextDocument;
class QXmlStreamAttributes;

namespace kalahari::editor {

/// @brief The object type of an image's character
inline constexpr int IMAGE_OBJECT = QTextFormat::UserObject + 4;

/// @brief The image's file, relative to the book's main folder (QString)
inline constexpr int IMAGE_SOURCE_PROPERTY = QTextFormat::UserProperty + 170;

/// @brief The text a screen reader reads instead of the image (QString)
inline constexpr int IMAGE_ALT_PROPERTY = QTextFormat::UserProperty + 171;

/// @brief The unit of the image's width (int, ImageWidthUnit); without it: the file's own
inline constexpr int IMAGE_WIDTH_UNIT_PROPERTY = QTextFormat::UserProperty + 172;

/// @brief The image's width in its unit (double)
inline constexpr int IMAGE_WIDTH_PROPERTY = QTextFormat::UserProperty + 173;

/// @brief The image's own height in centimeters (double); without it: in proportion
inline constexpr int IMAGE_HEIGHT_PROPERTY = QTextFormat::UserProperty + 174;

/// @brief The image's name (QString): in the Navigator, the cross-references and search
inline constexpr int IMAGE_NAME_PROPERTY = QTextFormat::UserProperty + 175;

/// @brief The image's long description for screen readers (QString)
inline constexpr int IMAGE_DESCRIPTION_PROPERTY = QTextFormat::UserProperty + 176;

/// @brief Whether the image is only decorative: screen readers skip it (bool)
inline constexpr int IMAGE_DECORATIVE_PROPERTY = QTextFormat::UserProperty + 177;

/// @brief The image's rotation clockwise, in quarter turns 0 to 3 (int)
inline constexpr int IMAGE_ROTATION_PROPERTY = QTextFormat::UserProperty + 178;

/// @brief Whether the image is mirrored left to right (bool)
inline constexpr int IMAGE_FLIP_HORIZONTAL_PROPERTY = QTextFormat::UserProperty + 179;
/// @brief Whether the image is mirrored top to bottom (bool)
inline constexpr int IMAGE_FLIP_VERTICAL_PROPERTY = QTextFormat::UserProperty + 180;

/// @brief The cut off part of the file's picture on the left, in percent of its width (double)
inline constexpr int IMAGE_CROP_LEFT_PROPERTY = QTextFormat::UserProperty + 181;
/// @brief The cut off part of the file's picture at the top, in percent of its height (double)
inline constexpr int IMAGE_CROP_TOP_PROPERTY = QTextFormat::UserProperty + 182;
/// @brief The cut off part of the file's picture on the right, in percent of its width (double)
inline constexpr int IMAGE_CROP_RIGHT_PROPERTY = QTextFormat::UserProperty + 183;
/// @brief The cut off part of the file's picture at the bottom, in percent of its height (double)
inline constexpr int IMAGE_CROP_BOTTOM_PROPERTY = QTextFormat::UserProperty + 184;

/// @brief The image's filter (int, ImageFilter)
inline constexpr int IMAGE_FILTER_PROPERTY = QTextFormat::UserProperty + 185;
/// @brief The correction of the image's brightness (int, in percent)
inline constexpr int IMAGE_BRIGHTNESS_PROPERTY = QTextFormat::UserProperty + 186;
/// @brief The correction of the image's contrast (int, in percent)
inline constexpr int IMAGE_CONTRAST_PROPERTY = QTextFormat::UserProperty + 187;
/// @brief The share of gray that becomes black in the filter BlackWhite (int, in percent)
inline constexpr int IMAGE_THRESHOLD_PROPERTY = QTextFormat::UserProperty + 188;
/// @brief The image's transparency (int, in percent)
inline constexpr int IMAGE_TRANSPARENCY_PROPERTY = QTextFormat::UserProperty + 189;

/// @brief The line of the image's border (int, ImageBorderLine)
inline constexpr int IMAGE_BORDER_LINE_PROPERTY = QTextFormat::UserProperty + 190;
/// @brief The width of the image's border in points (double)
inline constexpr int IMAGE_BORDER_WIDTH_PROPERTY = QTextFormat::UserProperty + 191;
/// @brief The color of the image's border (QColor; without it: the color of the text)
inline constexpr int IMAGE_BORDER_COLOR_PROPERTY = QTextFormat::UserProperty + 192;
/// @brief The room between the image's border and its picture in points (double)
inline constexpr int IMAGE_BORDER_PADDING_PROPERTY = QTextFormat::UserProperty + 193;
/// @brief Whether the image has a shadow (bool)
inline constexpr int IMAGE_SHADOW_PROPERTY = QTextFormat::UserProperty + 194;

/// @brief How the text flows around the image (int, ImageWrap); without it: the image is a
///        part of its line
inline constexpr int IMAGE_WRAP_PROPERTY = QTextFormat::UserProperty + 195;

/// @brief The room an image alone in its paragraph keeps from the text above it, in points (double;
///        without it: the default below)
inline constexpr int IMAGE_SPACE_ABOVE_PROPERTY = QTextFormat::UserProperty + 196;
/// @brief The room an image keeps from the text below it, in points
inline constexpr int IMAGE_SPACE_BELOW_PROPERTY = QTextFormat::UserProperty + 197;
/// @brief The room an image keeps from the text beside it, in points
inline constexpr int IMAGE_SPACE_BESIDE_PROPERTY = QTextFormat::UserProperty + 198;

/// @brief The folder of a book's images, in its main folder
inline constexpr const char* IMAGES_FOLDER = "images";

/// @brief The style of the caption a paragraph after an image is
inline constexpr const char* CAPTION_STYLE_ID = "caption";

/// @brief The narrowest width of an image in percent of the text
inline constexpr double MIN_IMAGE_PERCENT = 1.0;
/// @brief The widest width of an image in percent of the text: all of it
inline constexpr double MAX_IMAGE_PERCENT = 100.0;
/// @brief The narrowest width of an image in centimeters
inline constexpr double MIN_IMAGE_CENTIMETERS = 0.1;
/// @brief The widest width of an image in centimeters
inline constexpr double MAX_IMAGE_CENTIMETERS = 100.0;

/// @brief The pixels of an image's file in an inch of the text: its own size
inline constexpr double IMAGE_PIXELS_PER_INCH = 96.0;

/// @brief The points (1/72 inch) of a pixel of an image's file at its own size
inline constexpr double IMAGE_POINTS_PER_PIXEL = 72.0 / IMAGE_PIXELS_PER_INCH;

/// @brief How far an image's shadow falls to the right and down, in points
inline constexpr double IMAGE_SHADOW_POINTS = 3.0;

/// @brief How opaque an image's shadow is, in the color of its border
inline constexpr float IMAGE_SHADOW_OPACITY = 0.35F;

/// @brief A double border line of an image: two lines and the gap between them, each of the
///        border's width
inline constexpr double DOUBLE_BORDER_LINES = 3.0;

/// @brief The least correction of an image's colors (percent; 0: none)
inline constexpr int MIN_IMAGE_CORRECTION = -50;
/// @brief The greatest correction of an image's colors (percent)
inline constexpr int MAX_IMAGE_CORRECTION = 50;

/// @brief The least share of gray that becomes black in the filter BlackWhite (percent)
inline constexpr int MIN_IMAGE_THRESHOLD = 20;
/// @brief The greatest share of gray that becomes black in the filter BlackWhite (percent)
inline constexpr int MAX_IMAGE_THRESHOLD = 80;
/// @brief The share of gray that becomes black in the filter BlackWhite when none is set (percent)
inline constexpr int DEFAULT_IMAGE_THRESHOLD = 50;

/// @brief The most transparent an image is (percent)
inline constexpr int MAX_IMAGE_TRANSPARENCY = 90;

/// @brief The most of the file's picture that is cut off, from both sides of a direction
///        together (percent): something of the picture always stays
inline constexpr double MAX_IMAGE_CROP = 95.0;

/// @brief The narrowest border line of an image (points)
inline constexpr double MIN_IMAGE_BORDER_WIDTH = 0.25;
/// @brief The widest border line of an image (points)
inline constexpr double MAX_IMAGE_BORDER_WIDTH = 12.0;
/// @brief The width of an image's border line when none is set (points)
inline constexpr double DEFAULT_IMAGE_BORDER_WIDTH = 0.5;

/// @brief The most room between an image's border and its picture (points)
inline constexpr double MAX_IMAGE_BORDER_PADDING = 72.0;

/// @brief The room an image keeps from the text around it (points): by default, and at most
inline constexpr double DEFAULT_IMAGE_SPACE_ABOVE = 6.0;
inline constexpr double DEFAULT_IMAGE_SPACE_BELOW = 6.0;   ///< Below it, by default
inline constexpr double DEFAULT_IMAGE_SPACE_BESIDE = 8.5;  ///< About 3 mm
inline constexpr double MAX_IMAGE_SPACE = 72.0;            ///< One inch, at most

/// @brief How much Ctrl+] and Ctrl+[ make an image larger or smaller: a part of its width
inline constexpr double IMAGE_KEY_RESIZE = 0.05;

/// @brief How the width of an image is given
enum class ImageWidthUnit {
    Natural,      ///< The file's own width (its pixels at IMAGE_PIXELS_PER_INCH)
    Percent,      ///< A percentage of the width of the text (of the cell, in a table)
    Centimeters,  ///< A length
};

/// @brief The look an image's colors are given; the file stays as it is
enum class ImageFilter {
    None,        ///< Its own colors
    Grayscale,   ///< Shades of gray, as in black and white print
    Sepia,       ///< The brown tones of an old photograph
    BlackWhite,  ///< Black and white only, as a photocopy or a woodcut (at a threshold)
    Wash,        ///< Pale, to stand behind the text
};

/// @brief The line of an image's border
enum class ImageBorderLine {
    None,    ///< No border
    Solid,   ///< A solid line
    Dashed,  ///< A dashed line
    Dotted,  ///< A dotted line
    Double,  ///< Two lines (DOUBLE_BORDER_LINES)
};

/// @brief How the text flows around an image alone in its paragraph (floatingImage())
enum class ImageWrap {
    Inline,       ///< None: the image is a part of its line, its paragraph takes the width
    SquareLeft,   ///< On the left of the text column, the next paragraphs' lines beside it
    SquareRight,  ///< On the right of the text column, the next paragraphs' lines beside it
    TopBottom,    ///< Above and below the text: with page flow, an image that does not fit
                  ///< in the rest of its page goes on to the next one, the text after it
                  ///< filling that rest
};

/// @brief The parts of the file's picture an image does not show, in percent of the
///        picture's width (left, right) or height (top, bottom)
struct ImageCrop {
    double left = 0.0;    ///< Of the left edge
    double top = 0.0;     ///< Of the top edge
    double right = 0.0;   ///< Of the right edge
    double bottom = 0.0;  ///< Of the bottom edge

    /// @brief Whether nothing is cut off
    [[nodiscard]] bool isEmpty() const {
        return left <= 0.0 && top <= 0.0 && right <= 0.0 && bottom <= 0.0;
    }
    bool operator==(const ImageCrop&) const = default;
};

/// @brief What the format of an image's character keeps
struct ImageProperties {
    QString source;  ///< Its file, relative to the book's main folder ("images/map.png")
    QString alt;     ///< Its alternative text
    ImageWidthUnit unit = ImageWidthUnit::Natural;  ///< The unit of its width
    double width = 0.0;   ///< In its unit (Natural: none)
    double height = 0.0;  ///< Its own height in centimeters; 0: in proportion to the width

    QString name;             ///< Its name (in the Navigator, the cross-references, search)
    QString description;      ///< A long description for screen readers
    bool decorative = false;  ///< Only an ornament: screen readers skip it

    int rotation = 0;             ///< Clockwise, in quarter turns (0 to 3)
    bool flipHorizontal = false;  ///< Mirrored left to right
    bool flipVertical = false;    ///< Mirrored top to bottom
    ImageCrop crop;               ///< The parts of the file's picture it does not show

    ImageFilter filter = ImageFilter::None;  ///< The look given to its colors
    int brightness = 0;    ///< Percent, MIN_IMAGE_CORRECTION to MAX_IMAGE_CORRECTION
    int contrast = 0;      ///< Percent, MIN_IMAGE_CORRECTION to MAX_IMAGE_CORRECTION
    int threshold = DEFAULT_IMAGE_THRESHOLD;  ///< Of the filter BlackWhite
    int transparency = 0;  ///< Percent, 0 to MAX_IMAGE_TRANSPARENCY

    ImageBorderLine borderLine = ImageBorderLine::None;  ///< The line of its border
    double borderWidth = DEFAULT_IMAGE_BORDER_WIDTH;  ///< Points
    QColor borderColor;          ///< Invalid: the color of the text
    double borderPadding = 0.0;  ///< Points between the border and the picture
    bool shadow = false;         ///< It has a shadow

    ImageWrap wrap = ImageWrap::Inline;  ///< How the text flows around it

    /// The room it keeps from the text above it, below it and beside it, in points: alone in
    /// its paragraph (imageBlockSpace()); beside only when the text flows beside it
    double spaceAbove = DEFAULT_IMAGE_SPACE_ABOVE;
    double spaceBelow = DEFAULT_IMAGE_SPACE_BELOW;    ///< Below it
    double spaceBeside = DEFAULT_IMAGE_SPACE_BESIDE;  ///< Beside it

    /// @brief Whether the picture is drawn as the file has it: not cropped, turned, mirrored
    ///        or recolored
    [[nodiscard]] bool hasPlainPicture() const;

    /// @brief Whether the image has a border or a shadow around its picture
    [[nodiscard]] bool hasFrame() const { return borderLine != ImageBorderLine::None || shadow; }

    /// @brief The width of the border line, in points: a double one is two lines and the gap
    ///        between them; none without a line
    [[nodiscard]] double borderLineWidth() const;

    /// @brief The frame on each side of the picture, in points: the border line and the room
    ///        inside it; none without a frame (the shadow is beyond it)
    [[nodiscard]] double frameSide() const;

    bool operator==(const ImageProperties&) const = default;
};

/// @brief What the window Image Properties shows of an image and gives back
struct ImagePropertiesData {
    int position = -1;      ///< The image's character in the document
    ImageProperties image;  ///< Its properties
    QString filePath;       ///< Its file on the disk; empty: none
    QSize filePixels;       ///< The pixels of its file; empty: missing, or not an image
    qint64 fileBytes = 0;   ///< The size of its file
    double lineWidth = 0.0;   ///< Points: the width of its lines, of which a percent is
    double shownWidth = 0.0;  ///< Points: the width of its picture as it is shown now
    QString newFile;          ///< A file chosen in the window for the image to show; empty: none
    bool keepSizeAndCrop = true;  ///< With a new file: its width, height and crop stay
    ImageCaption caption;     ///< Its caption (ImageCaption::shown false: none)
    QString captionNumber;    ///< The number its caption has, or would get, in its label
    bool canWrap = false;     ///< The text can flow around it: it is alone in its paragraph,
                              ///< outside a table (holdsImageAlone())
};

/// @brief Whether the format is of an image's character
bool isImageFormat(const QTextFormat& format);

/// @brief The image of a character with this format; std::nullopt: not an image
std::optional<ImageProperties> imageOf(const QTextFormat& format);

/// @brief Make the format one of an image's character with these properties (the other
///        properties of the format, its link or annotations, stay)
void setImage(QTextCharFormat& format, const ImageProperties& image);

/// @brief Take the image off the format: its object type and properties (the format of
///        text typed after an image)
void clearImage(QTextCharFormat& format);

/// @brief The format of a new image's character
QTextCharFormat imageCharFormat(const ImageProperties& image);

/// @brief The image at a position of the document: its character there is one
std::optional<ImageProperties> imageAt(const QTextDocument& document, int position);

/// @brief The positions of the images in [from, to) of the document, in text order
std::vector<int> imagePositions(const QTextDocument& document, int from, int to);

/// @brief Whether a block holds an image
bool hasImages(const QTextBlock& block);

/// @brief Whether the text can flow around the image of a block: the block holds an image
///        alone (its only character), outside a table
bool holdsImageAlone(const QTextBlock& block);

/// @brief The image of a block the text flows around: the block holds the image alone
///        (holdsImageAlone()) and the image's wrap is not ImageWrap::Inline; std::nullopt:
///        none (any other image is a part of its line)
std::optional<ImageProperties> floatingImage(const QTextBlock& block);

/// @brief The properties clamped to what they allow (a width of 0 or less: the file's own,
///        a rotation to a quarter turn 0 to 3, the crops leaving some of the picture)
ImageProperties normalizedImage(const ImageProperties& image);

/// @brief The pixels of the file's picture an image shows: the crop taken off
QRect croppedRect(const QSize& filePixels, const ImageCrop& crop);

/// @brief The crop of an image as it is shown: its sides turned and mirrored with the
///        picture (a quarter turn makes the file's left side the top one)
ImageCrop shownCrop(const ImageProperties& image);

/// @brief The crop of the file's sides that shows an image cropped as @p shown says
///        (the opposite of shownCrop())
ImageCrop fileCrop(const ImageCrop& shown, const ImageProperties& image);

/// @brief The image with another crop of its sides as they are shown (shownCrop())
/// @param keepScale true: the rest of the picture keeps its size, the image gets smaller;
///        false: the image keeps its width (an own height its stretch), the rest of the
///        picture gets larger
/// @param widthCentimeters The image's width now, what a width of the file's own becomes
///        when the image keeps its width; 0: it stays the file's own
ImageProperties withShownCrop(const ImageProperties& image, const ImageCrop& crop, bool keepScale,
                              double widthCentimeters = 0.0);

/// @brief The pixels an image has as the file's picture, cropped and turned: its own size
QSize shownPixels(const QSize& filePixels, const ImageProperties& image);

/// @brief Draw the file's picture as the image shows it: cropped, turned, mirrored, with
///        its filter, corrections and transparency, in @p pixels
/// @param picture The file's picture (all of it), at any size
QImage shownPicture(const QImage& picture, const ImageProperties& image, const QSize& pixels);

/// @brief Draw the frame of an image in @p box, the room of its picture with its frame and
///        shadow: the shadow, the paper under the picture and the border lines
/// @param pixels The pixels of a point
/// @param textColor The color of a border without its own: of the text
/// @param paper The paper under the picture, so the shadow shows only beside it
/// @return The frame's outer edge: @p box less the room of the shadow
QRectF drawImageFrame(QPainter& painter, const QRectF& box, const ImageProperties& image,
                      double pixels, const QColor& textColor, const QBrush& paper);

/// @brief A key of what shownPicture() makes of a file's picture (its crop, turn, mirror,
///        filter, corrections and transparency): pictures with the same key are the same
QString pictureLookKey(const ImageProperties& image);

/// @brief The name of a filter in KML ("grayscale"); empty for None
QString imageFilterKml(ImageFilter filter);

/// @brief The name of a wrap in KML ("left", "right", "top-bottom"); empty for Inline
QString imageWrapKml(ImageWrap wrap);

// =============================================================================
// Files
// =============================================================================

/// @brief Whether the source names a file in the book's main folder: a relative path
///        without "..", a drive or a scheme ("images/map.png"); anything else is shown as a
///        missing file and is never read or copied
bool isSafeImageSource(const QString& source);

/// @brief Whether the file's name is of a kind the editor shows: PNG, JPEG, GIF, BMP or
///        SVG
bool isImageFileName(const QString& fileName);

/// @brief The file name filter of the system's window that opens an image ("Images
///        (*.png *.jpg ...)")
QString imageFileFilter(const QString& imagesTitle);

// =============================================================================
// The properties in KML
// =============================================================================

/// @brief The attributes of <img>: src, alt (when it has one), width ("60%", "4.5cm";
///        none: the file's own) and those of the look the image has (docs/kml_format.md)
std::vector<std::pair<QString, QString>> imageKmlAttributes(const ImageProperties& image);

/// @brief The whole element of an image: <img src="..." alt="..." width="..."/>
QString imageKml(const ImageProperties& image);

/// @brief The properties of an image from the attributes of its <img>: a width in percent,
///        or a length of KML (cm, mm, in, pt, px, pc) in centimeters; one that is not known
///        gives the file's own
ImageProperties imagePropertiesOfKml(const QXmlStreamAttributes& attributes);

// =============================================================================
// One filter for every image
// =============================================================================

/// @brief The image in a filter: its filter, and with Black and White its threshold
ImageProperties withImageFilter(const ImageProperties& image, ImageFilter filter, int threshold);

/// @brief The images of the document that another filter changes, in text order
std::vector<int> imagesWithOtherFilter(const QTextDocument& document, ImageFilter filter,
                                       int threshold);

/// @brief The KML of a text with every image in a filter (withImageFilter()); an image the
///        filter does not change keeps its element as it is
/// @param count Gets how many images changed; may be nullptr
QString withImageFilterKml(const QString& kml, ImageFilter filter, int threshold,
                           int* count = nullptr);

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_TEXT_IMAGES_H
