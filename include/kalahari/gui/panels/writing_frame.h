// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_frame.h
/// @brief A frame over the editor a text is written in: an annotation's, a note's

#ifndef KALAHARI_GUI_PANELS_WRITING_FRAME_H
#define KALAHARI_GUI_PANELS_WRITING_FRAME_H

#include <kalahari/gui/panels/annotation_colors.h>

#include <QFont>
#include <QFrame>
#include <QList>
#include <QMargins>
#include <QRectF>

#include <functional>

class QHBoxLayout;
class QLabel;
class QTextEdit;
class QToolButton;

namespace kalahari::gui {

class CommandRegistry;

/// @brief A frame over the editor a text is written in, at its place
///
/// It lies over the editor, under the place it is for (above it when there is no room below),
/// within the text column; or over a card of the text, as wide as it: the card makes room for
/// the frame as high as it is (cardHeightNeeded()), or the frame lies over it within the
/// editor. Its header says what is written and has an X in the corner; its footer says what
/// the keys do. Over the text of a card (Placement::cardText) it is that text alone, written
/// in place: no header, no footer, no border, the card's font and lines; the card is as high
/// as the text written, and the keys are in the tooltip. Ctrl+Enter keeps the text; Esc or
/// the X drops it. Going anywhere else in the program closes it, the text kept: a click
/// outside it, or the keys going to another place of the program. It stays open while another
/// application is in front, for a menu or a list over it (its own context menu) and for the
/// editor's scroll bars (it goes along with its place; the keys stay in it). While it has the
/// keys, the window's shortcuts do nothing (bold, the commands of the text... would change the
/// text under it), except saving, closing and quitting; no key and no click goes through it to
/// the editor.
///
/// The frames of the annotations (AnnotationFrame) and of the notes (NoteFrame) are made of it.
class WritingFrame : public QFrame {
    Q_OBJECT

public:
    /// @brief Where the frame goes: its place in the text and the room it has, in the
    /// coordinates of the editor it lies over
    struct Placement {
        QRectF place;   ///< The place it is for: a caret's rectangle
        QRectF column;  ///< The text column (empty: the whole editor)
        QRectF card;    ///< The card it goes over (empty: none; the frame goes to its place)
        /// The card makes room for the frame (cardHeightNeeded()); false: the frame lies over
        /// it, within the editor
        bool cardMakesRoom = true;
        /// The text of the card it is written on (empty: none): the frame is that text, in
        /// its place, and the card is as high as the text written (cardHeightNeeded())
        QRectF cardText{};
        QFont cardFont{};          ///< The font of the card's text, as the editor shows it
        qreal cardLineHeight = 0;  ///< The height of a line of it (pixels of the editor)
    };

    /// @brief Gives the placement as it is now (the view scrolls and changes)
    using PlacementProvider = std::function<Placement()>;

    /// @brief Destructor: the program is not watched any more
    ~WritingFrame() override;

    WritingFrame(const WritingFrame&) = delete;
    WritingFrame& operator=(const WritingFrame&) = delete;
    WritingFrame(WritingFrame&&) = delete;
    WritingFrame& operator=(WritingFrame&&) = delete;

    /// @brief The keys that keep the text, as the frame shows them ("Ctrl+Enter")
    static QString saveKeysText();

    /// @brief Whether the key is the command's shortcut, as the program has it now (also one
    ///        changed in Settings > Keyboard Shortcuts)
    [[nodiscard]] bool hasCommandKeys(const QKeyEvent* event, const char* commandId) const;

    /// @brief What is written: the frame's header, and the name of its text for the readers
    ///        of the screen
    void setTitle(const QString& title);

    /// @brief Whether the text can be kept (Ctrl+Enter does nothing otherwise)
    [[nodiscard]] virtual bool canSave() const { return true; }

    /// @brief The frame's colors
    void setColors(const AnnotationCardColors& colors);

    /// @brief The colors it is shown in
    [[nodiscard]] const AnnotationCardColors& colors() const { return m_colors; }

    /// @brief Follow a place of the text: the frame goes to it again whenever the editor is
    /// painted (scrolled, zoomed, edited) or resized
    void setPlacement(PlacementProvider provider);

    /// @brief Put the frame where its placement says now
    void place();

    /// @brief Give the keys to the text, with the cursor at its end
    void startTyping();

    /// @brief Give the keys to the text of a card, with the cursor where it was clicked
    /// @param inText From the top left corner of the card's text (Placement::cardText), in
    ///        pixels of the editor; without a card's text, the cursor goes to the end
    void startTypingAt(const QPointF& inText);

    /// @brief Whether the frame is the text of a card (Placement::cardText)
    bool isCardText() const { return m_cardText; }

signals:
    /// @brief Ctrl+Enter: keep the text
    void saveRequested();

    /// @brief Esc or its X: drop the text
    void cancelRequested();

    /// @brief Going anywhere else in the program: close it, the text kept. Asked once, and
    /// never after Esc or its X
    void closeRequested();

    /// @brief Lying over a card that makes room for it (Placement::card), the frame is of
    /// another height than the card
    /// @param height The frame's height, in pixels of the editor
    void cardHeightNeeded(int height);

protected:
    /// @brief Constructor
    /// @param commands The commands of its window
    /// @param editor The editor it lies over (its parent)
    /// @param textEdit Where the text is written (the frame takes it)
    /// @param name The start of the names of the frame and its parts: "annotationFrame" names
    ///        "annotationFrameKind" (the header), "annotationFrameHint", "annotationFrameClose"
    WritingFrame(CommandRegistry& commands, QWidget* editor, QTextEdit* textEdit,
                 const QString& name);

    /// @brief Where the text is written
    [[nodiscard]] QTextEdit* textEdit() const { return m_textEdit; }

    /// @brief The header: the title, then the X; a frame puts its own parts between them
    [[nodiscard]] QHBoxLayout* headerLayout() const { return m_header; }

    /// @brief The footer: what the keys do, then the frame's own parts
    [[nodiscard]] QHBoxLayout* footerLayout() const { return m_footer; }

    /// @brief What the keys do, in the footer
    [[nodiscard]] QLabel* hintLabel() const { return m_hintLabel; }

    /// @brief The start of the names of the frame's parts
    [[nodiscard]] const QString& partName() const { return m_name; }

    /// @brief A part of the frame Tab goes to after the text, in the order they are added (a
    ///        button: Enter presses it)
    void addKeyWidget(QWidget* widget);

    /// @brief Ctrl+Enter: keep the text, when it can be kept
    void requestSave();

    /// @brief Esc or its X: drop the text
    void requestCancel();

    /// @brief Show a window of the frame's own (a dialog over it): while it is open the
    ///        frame stays, and the keys come back to the text after it
    void showOwnWindow(const std::function<void()>& show);

    /// @brief A key pressed in the text, before the text has it
    /// @return true: the frame did what it does
    virtual bool textKeyPressed(QKeyEvent* event);


    /// @brief The style sheet of the frame's parts in these colors
    [[nodiscard]] virtual QString styleSheetFor(const AnnotationCardColors& colors) const;

    /// @brief The text box as high as its text, between a few lines and a limit (the text of
    ///        a card: as high as its text)
    void updateTextHeight();

    /// @brief The frame became the text of a card, or stopped being it: its own parts the
    ///        header and the footer do not hide are shown or hidden
    virtual void cardTextChanged() {}

    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    bool focusNextPrevChild(bool next) override;

private:
    /// @brief Close the frame, the text kept (once)
    void requestClose();

    /// @brief The frame as the text of its card, in its place (Placement::cardText)
    void placeAsCardText(const Placement& placement);

    /// @brief The frame over its card, as wide as it (Placement::card), within @p area
    void placeOverCard(const Placement& placement, const QRectF& area);

    /// @brief A key pressed in the text or a button of the frame
    /// @return true: the frame did what it does
    bool keyPressedIn(QWidget* widget, QKeyEvent* key, bool inText);

    /// @brief Watch the whole program for the writer going elsewhere (while it is shown)
    void startWatching();

    /// @brief Stop watching the program
    void stopWatching();

    /// @brief A mouse press anywhere in the program, before it goes on
    void onPress(QObject* receiver);

    /// @brief The keys went from one widget of the program to another (or to none)
    void onFocusChanged(QWidget* old, QWidget* now);

    /// @brief After the click or the wheel that took the keys from the frame: unless the
    /// click gave them back, they went elsewhere
    void checkKeys();

    /// @brief Whether the widget is the frame or in it
    bool isFrameWidget(const QWidget* widget) const;

    /// @brief Whether a click on this widget, or the keys going to it, leave the frame
    bool leavesFrame(const QWidget* widget) const;

    /// @brief The colors of the texts and the buttons
    void updateStyle();

    /// @brief Ask for a place() once the editor's event is over
    void schedulePlacement();

    /// @brief Be the text of a card, or the frame with its header and footer
    void setCardText(bool cardText);

    /// @brief The font and the height of the lines of the card's text
    void setCardFont(const QFont& font, qreal lineHeight);

    /// @brief Give every paragraph of the text this height of lines (QTextBlockFormat), not as
    ///        a step of Undo
    void setLineHeight(qreal height, int type);

    /// @brief The height of the text of a card (pixels)
    int cardTextHeight() const;

    /// @brief How far down the text of a card goes from the card's text, so that its lines lie
    ///        as the card draws them: in the middle of their line boxes
    qreal cardTextOffset() const;

    QString m_name;
    AnnotationCardColors m_colors;
    PlacementProvider m_placement;
    bool m_placementPending = false;
    QHBoxLayout* m_header{nullptr};
    QHBoxLayout* m_footer{nullptr};
    QLabel* m_titleLabel{nullptr};
    QTextEdit* m_textEdit{nullptr};
    QLabel* m_hintLabel{nullptr};
    QToolButton* m_closeButton{nullptr};
    QList<QWidget*> m_keyWidgets;      ///< Tab goes to them after the text
    QObject* m_pressWatcher{nullptr};  ///< Tells of the presses of the whole program
    bool m_watching = false;           ///< The program is watched (the frame is shown)
    bool m_closing = false;            ///< It asked to be closed or dropped: it asks no more
    bool m_keysAway = false;           ///< The keys went from it to another application
    bool m_keysLeftByMouse = false;    ///< The keys are leaving it with a click or the wheel
    bool m_cardText = false;           ///< It is the text of a card
    qreal m_cardLineHeight = 0;        ///< The height of the lines of the card's text
    qreal m_cardOffset = 0;            ///< cardTextOffset() where it was placed last
    QMargins m_margins;                ///< Of the frame with its header and footer
    int m_spacing = 0;                 ///< Between the header, the text and the footer
    qreal m_documentMargin = 0;        ///< Of its text in the frame with its header
    CommandRegistry& m_commands;  ///< The commands of its window
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_WRITING_FRAME_H
