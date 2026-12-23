// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file archive_dialogs.cpp
/// @brief ArchiveDialog, the base of the windows of the archives: the groups of rows, the notes
/// under the fields, the work with its progress, its result or what went wrong

#include "kalahari/gui/dialogs/archive_dialogs.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/package_card.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/add_to_book_dialog.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/utils/access_keys.h"
#include "kalahari/gui/utils/file_location.h"
#include "kalahari/gui/utils/program_folders.h"
#include "kalahari/gui/widgets/fitting_scroll_area.h"

#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace kalahari::gui::dialogs {

namespace {

constexpr int WIDTH_IN_CHARACTERS = 80;  ///< The window has room for a path of this length
constexpr int RESULT_SPACING = 8;        ///< Between the icon of the result and its sentence

} // anonymous namespace

// =============================================================================
// ArchiveDialog
// =============================================================================

ArchiveDialog::ArchiveDialog(QWidget* parent)
    : KalahariDialog(parent)
{
    setMinimumWidth(
        std::max(minimumWidth(), fontMetrics().averageCharWidth() * WIDTH_IN_CHARACTERS));

    // The fields, which get the room of a resized window
    m_fields = new QWidget(this);
    m_fieldsLayout = new QVBoxLayout(m_fields);
    m_fieldsLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout()->addWidget(m_fields, 1);

    // The hint, until the work starts
    m_hint.widget = newNote(this, &m_hint.icon, &m_hint.text);
    m_hint.widget->hide();
    contentLayout()->addWidget(m_hint.widget);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, PROGRESS_DONE);
    m_progressBar->setTextVisible(false);
    // The layout takes the whole bar, so the content that scrolls to it shows it whole: on
    // macOS the style puts the bar a few pixels past the room the layout gives it, past the
    // end of the content
    m_progressBar->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    //: The bar of the progress of an export or an import. In Polish: Postęp
    m_progressBar->setAccessibleName(tr("Progress"));
    m_progressBar->hide();
    contentLayout()->addWidget(m_progressBar);
    m_progressText = newValue(this);
    m_progressText->setForegroundRole(QPalette::PlaceholderText);
    m_progressText->hide();
    contentLayout()->addWidget(m_progressText);

    // The result: its icon, the sentence and Show in Folder, or why the work failed
    m_result = new QWidget(this);
    auto* resultLayout = new QHBoxLayout(m_result);
    resultLayout->setContentsMargins(0, 0, 0, 0);
    resultLayout->setSpacing(RESULT_SPACING);
    m_resultIcon = new QLabel(m_result);
    m_resultIcon->setAlignment(Qt::AlignTop);
    resultLayout->addWidget(m_resultIcon);
    auto* resultTexts = new QVBoxLayout();
    m_resultText = newValue(m_result);
    resultTexts->addWidget(m_resultText);
    m_reasonText = newValue(m_result);
    m_reasonText->hide();
    resultTexts->addWidget(m_reasonText);
    // The window's own links, Open File and Show in Folder, side by side
    auto* links = new QHBoxLayout();
    m_links = links;
    links->setContentsMargins(0, 0, 0, 0);
    links->setSpacing(fontMetrics().averageCharWidth() * 3);
    m_openLink = new QLabel(m_result);
    m_openLink->setTextFormat(Qt::RichText);
    //: A link under the result of an export: opens the file in its program. In Polish: Otwórz
    //: plik
    m_openLink->setText(
        QStringLiteral("<a href=\"open\">%1</a>").arg(tr("Open File").toHtmlEscaped()));
    m_openLink->setTextInteractionFlags(Qt::LinksAccessibleByMouse |
                                        Qt::LinksAccessibleByKeyboard);
    m_openLink->setToolTip(tr("Open the file in the program the system gives it"));
    connect(m_openLink, &QLabel::linkActivated, this, &ArchiveDialog::openResult);
    m_openLink->hide();
    links->addWidget(m_openLink);
    m_showLink = new QLabel(m_result);
    m_showLink->setTextFormat(Qt::RichText);
    //: A link under the result of an export or an import. In Polish: Pokaż w folderze
    m_showLink->setText(
        QStringLiteral("<a href=\"show\">%1</a>").arg(tr("Show in Folder").toHtmlEscaped()));
    m_showLink->setTextInteractionFlags(Qt::LinksAccessibleByMouse |
                                        Qt::LinksAccessibleByKeyboard);
    m_showLink->setToolTip(tr("Open the folder in the file manager of the system"));
    connect(m_showLink, &QLabel::linkActivated, this, &ArchiveDialog::showResult);
    links->addWidget(m_showLink);
    links->addStretch();
    resultTexts->addLayout(links);
    resultLayout->addLayout(resultTexts, 1);
    m_result->hide();
    contentLayout()->addWidget(m_result);

    m_copyButton = addSideButton(QString());
    setUpCopyButton(m_copyButton, [this]() { return clipboardText(); });
    m_copyButton->hide();
}

QString ArchiveDialog::resultText() const
{
    return m_result->isVisibleTo(this) ? m_resultText->text() : QString();
}

QString ArchiveDialog::reasonText() const
{
    return m_result->isVisibleTo(this) && m_failed ? m_reasonText->text() : QString();
}

QString ArchiveDialog::notesText() const
{
    return m_result->isVisibleTo(this) && !m_failed ? m_notes.join(QLatin1Char('\n')) : QString();
}

QString ArchiveDialog::detailsText() const
{
    return m_result->isVisibleTo(this) && m_failed ? m_details.join(QLatin1Char('\n'))
                                                   : QString();
}

QString ArchiveDialog::clipboardText() const
{
    // What the window says went wrong, each followed by how, as the log has it
    QStringList parts{windowTitle()};
    if (!m_fieldProblem.isEmpty()) {
        parts << m_fieldProblem << m_fieldDetails.join(QLatin1Char('\n'));
    }
    if (m_result->isVisibleTo(this)) {
        QStringList sentences{resultText(), reasonText(), notesText()};
        sentences.removeAll(QString());
        parts << sentences.join(QLatin1Char('\n')) << detailsText();
    }
    parts.removeAll(QString());
    return parts.join(QStringLiteral("\n\n"));
}

void ArchiveDialog::showResult()
{
    if (!showInFolder(m_resultPath)) {
        MessageDialog::warning(this, tr("Show in Folder"),
                               tr("The file manager of the system could not show:\n%1")
                                   .arg(QDir::toNativeSeparators(m_resultPath)));
    }
}

void ArchiveDialog::openResult()
{
    if (!openWithSystem(m_resultPath)) {
        MessageDialog::warning(this, tr("Open File"),
                               tr("The system could not open the file:\n%1")
                                   .arg(QDir::toNativeSeparators(m_resultPath)));
    }
}

void ArchiveDialog::accept()
{
    switch (m_state) {
        case State::Ready:
            if (acceptButton()->isEnabled()) {
                run();
            }
            return;
        case State::Working:
            return;
        case State::Done:
            KalahariDialog::accept();
            return;
    }
}

void ArchiveDialog::reject()
{
    // The work cannot be stopped halfway: Esc and the close button of the window wait for it
    if (m_state != State::Working) {
        KalahariDialog::reject();
    }
}

QGridLayout* ArchiveDialog::addGroup(const QString& title)
{
    auto* group = new QGroupBox(title, m_fields);
    auto* grid = new QGridLayout(group);
    grid->setColumnStretch(1, 1);
    m_fieldsLayout->addWidget(group);
    return grid;
}

QLabel* ArchiveDialog::addRow(QGridLayout* group, const QString& label, QWidget* field)
{
    return addRow(group, label, field, field);
}

QLabel* ArchiveDialog::addRow(QGridLayout* group, const QString& label, QWidget* line,
                              QWidget* field)
{
    auto* rowLabel = new QLabel(label, group->parentWidget());
    rowLabel->setTextFormat(Qt::PlainText);
    setLabelOf(rowLabel, field);
    // At the side the system puts the labels of forms; level with a field of one line, and
    // with the first line of a field of more lines
    const Qt::Alignment side =
        Qt::Alignment(style()->styleHint(QStyle::SH_FormLayoutLabelAlignment, nullptr, this)) &
        Qt::AlignHorizontal_Mask;
    const int row = nextRow(group);
    group->addWidget(rowLabel, row, 0,
                     side | (line->hasHeightForWidth() ? Qt::AlignTop : Qt::AlignVCenter));
    group->addWidget(line, row, 1);

    // The fields of all the groups start in one line
    m_rowLabels.append(rowLabel);
    int width = 0;
    for (const QLabel* each : std::as_const(m_rowLabels)) {
        width = std::max(width, each->sizeHint().width());
    }
    for (QLabel* each : std::as_const(m_rowLabels)) {
        each->setMinimumWidth(width);
    }
    return rowLabel;
}

ArchiveDialog::FieldNote ArchiveDialog::addNote(QGridLayout* group)
{
    FieldNote note;
    note.widget = newNote(group->parentWidget(), &note.icon, &note.text);
    note.widget->hide();
    group->addWidget(note.widget, nextRow(group), 1);
    return note;
}

void ArchiveDialog::setRowVisible(QWidget* field, bool visible)
{
    field->setVisible(visible);
    for (QLabel* label : std::as_const(m_rowLabels)) {
        if (label->buddy() == field) {
            label->setVisible(visible);
        }
    }
}

void ArchiveDialog::showNote(const FieldNote& note, const QString& text, const QString& iconId)
{
    note.text->setText(text);
    // A remark is grey and has no icon; a warning reads like the rest of the window
    note.text->setForegroundRole(iconId.isEmpty() ? QPalette::PlaceholderText
                                                  : QPalette::WindowText);
    if (iconId.isEmpty()) {
        note.icon->clear();
    } else {
        setNoteIcon(note.icon, iconId);
    }
    note.icon->setVisible(!iconId.isEmpty());
    note.widget->setVisible(!text.isEmpty());
}

QString ArchiveDialog::noteText(const FieldNote& note) const
{
    return note.widget->isVisibleTo(this) ? note.text->text() : QString();
}

QWidget* ArchiveDialog::newPathField(QLineEdit** field, QPushButton** browse)
{
    auto* row = new QWidget(m_fields);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    *field = new QLineEdit(row);
    (*field)->setReadOnly(true);
    layout->addWidget(*field, 1);
    row->setFocusProxy(*field);  // its label names the field
    //: Opens the system window that chooses a file or a folder. In Polish: Przeglądaj...
    *browse = new QPushButton(tr("Browse..."), row);
    (*browse)->setAutoDefault(false);
    layout->addWidget(*browse);
    return row;
}

void ArchiveDialog::showPath(QLineEdit* field, const QString& path)
{
    const QString shown = QDir::toNativeSeparators(path);
    field->setText(shown);
    field->setToolTip(shown);
    // The end of a long path names the folder or the file
    field->setCursorPosition(static_cast<int>(shown.size()));
}

void ArchiveDialog::setHint(const QString& text)
{
    showNote(m_hint, text, QStringLiteral("help.about"));
    m_hint.widget->setVisible(!text.isEmpty() && m_state == State::Ready && m_result->isHidden());
}

void ArchiveDialog::startWork()
{
    m_state = State::Working;
    m_failed = false;
    m_details.clear();
    m_notes.clear();
    m_fields->setEnabled(false);
    acceptButton()->setEnabled(false);
    cancelButton()->setEnabled(false);
    updateCopyButton();
    m_hint.widget->hide();
    m_result->hide();
    m_progressBar->setValue(0);
    m_progressBar->show();
    m_progressText->clear();
    m_progressText->hide();
    bringIntoView(m_progressBar);
    // The window shows that the work started
    QCoreApplication::processEvents();
}

ArchiveDialog::Progress ArchiveDialog::progress()
{
    return [this](int percent) {
        m_progressBar->setValue(percent);
        // The window shows the progress while the work lasts; reject() waits for the work
        QCoreApplication::processEvents();
    };
}

void ArchiveDialog::setProgressText(const QString& text)
{
    m_progressText->setText(text);
    m_progressText->setVisible(!text.isEmpty() && m_state == State::Working);
}

QString ArchiveDialog::progressText() const
{
    return m_progressText->isHidden() ? QString() : m_progressText->text();
}

void ArchiveDialog::finishWork(const QString& text, const QString& path, bool withOpenFile)
{
    m_state = State::Done;
    m_resultPath = path;
    m_progressBar->setValue(PROGRESS_DONE);
    m_progressText->hide();
    setNoteIcon(m_resultIcon, QStringLiteral("common.checkCircle"));
    m_resultText->setText(text);
    m_reasonText->hide();
    m_openLink->setVisible(withOpenFile && !path.isEmpty());
    m_showLink->setVisible(!path.isEmpty());
    m_result->show();

    // The fields stay as the work used them; the window has only Close
    //: The button that closes the window after an export or an import. In Polish: Zamknij
    setAcceptText(tr("Close"));
    cancelButton()->hide();
    acceptButton()->setEnabled(true);
    acceptButton()->setFocus();
    bringIntoView(m_result);
}

QLabel* ArchiveDialog::addResultLink(const QString& text, const QString& toolTip)
{
    auto* link = new QLabel(m_result);
    link->setTextFormat(Qt::RichText);
    link->setText(QStringLiteral("<a href=\"link\">%1</a>").arg(text.toHtmlEscaped()));
    link->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    link->setToolTip(toolTip);
    link->hide();
    // Before Open File and Show in Folder, after the links added before it
    m_links->insertWidget(m_links->indexOf(m_openLink), link);
    return link;
}

void ArchiveDialog::setResultNotes(const QStringList& notes)
{
    m_notes = notes;
    if (!m_failed) {
        m_reasonText->setText(notes.join(QLatin1Char('\n')));
        m_reasonText->setVisible(!notes.isEmpty());
    }
    updateCopyButton();
}

void ArchiveDialog::failWork(const QString& text, const QString& reason,
                             const QStringList& details)
{
    m_state = State::Ready;
    m_failed = true;
    m_details = details;
    m_progressBar->hide();
    m_progressText->hide();
    setNoteIcon(m_resultIcon, QStringLiteral("common.error"));
    m_resultText->setText(text);
    // A cause the window does not name is in the details
    m_reasonText->setText(reason.isEmpty() && !details.isEmpty() ? copyHint() : reason);
    m_reasonText->setVisible(!m_reasonText->text().isEmpty());
    m_openLink->hide();
    m_showLink->hide();
    m_result->show();
    updateCopyButton();

    // Another try: the fields can be changed again
    m_fields->setEnabled(true);
    acceptButton()->setEnabled(true);
    cancelButton()->setEnabled(true);
    bringIntoView(m_result);
}

void ArchiveDialog::dropFailure()
{
    if (m_state != State::Ready || !m_failed) {
        return;
    }
    m_failed = false;
    m_details.clear();
    m_result->hide();
    m_hint.widget->setVisible(!m_hint.text->text().isEmpty());
    updateCopyButton();
}

void ArchiveDialog::setFieldProblem(const QString& text, const QStringList& details)
{
    m_fieldProblem = text;
    m_fieldDetails = text.isEmpty() ? QStringList() : details;
    updateCopyButton();
}

QString ArchiveDialog::copyHint()
{
    //: Under what went wrong when the program does not know its cause. In Polish: Opis
    //: techniczny błędu skopiujesz przyciskiem „Kopiuj”.
    return tr("Copy puts the technical description of the error on the clipboard.");
}

void ArchiveDialog::updateCopyButton()
{
    m_copyButton->setVisible((m_state == State::Ready && (m_failed || !m_fieldProblem.isEmpty())) ||
                             (m_state == State::Done && !m_notes.isEmpty()));
}

bool ArchiveDialog::event(QEvent* event)
{
    const bool handled = KalahariDialog::event(event);
    // The layout makes the window as high as the fields need with each wrapped sentence in
    // one line: a sentence of more lines, as the result with a long path, would take the room
    // of the list
    if (event->type() == QEvent::LayoutRequest) {
        fitHeight();
    }
    return handled;
}

void ArchiveDialog::fitHeight()
{
    const auto* area = findChild<FittingScrollArea*>(QString(), Qt::FindDirectChildrenOnly);
    if (!isVisible() || area == nullptr) {
        return;
    }
    // The content's own height at the width it has, in place of the height the area of the
    // content asks for, as in KalahariDialog::sizeHint(). The width is the one beside the
    // scroll bar while the area shows it: the area keeps the bar as long as the content does
    // not fit at that width, where wrapped sentences take more lines, and the end of the
    // result would stay out of view. In the higher window the bar goes, and the fields take
    // the room the wider sentences leave.
    const int height = layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(width())
                                                     : layout()->totalSizeHint().height();
    const int wanted = height - area->sizeHint().height() +
                       area->contentHeightForWidth(area->viewport()->width());
    // Within the screen, where the content scrolls; a window that grew past the bottom of the
    // screen moves up. The layout has just taken in the content: asking it again would bring
    // another LayoutRequest, and a window that cannot grow would never stop asking.
    if (wanted > this->height()) {
        resizeOnScreen(QSize(width(), wanted));
    }
}

void ArchiveDialog::bringIntoView(QWidget* widget)
{
    auto* area = findChild<FittingScrollArea*>(QString(), Qt::FindDirectChildrenOnly);
    if (!isVisible() || area == nullptr) {
        return;
    }
    // The window grows for what it shows now (fitHeight()) and the content takes its place,
    // before the area scrolls to it
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    // It stays in view in a window the system or the writer makes lower later; a result
    // higher than the area shows its sentence, with the reason under it
    area->keepInView(widget, widget == m_result ? m_resultText : nullptr);
}

int ArchiveDialog::nextRow(const QGridLayout* grid)
{
    return grid->count() == 0 ? 0 : grid->rowCount();
}

QLabel* ArchiveDialog::newValue(QWidget* parent, const QString& text)
{
    auto* value = new QLabel(text, parent);
    value->setTextFormat(Qt::PlainText);
    value->setWordWrap(true);
    value->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return value;
}

} // namespace kalahari::gui::dialogs
