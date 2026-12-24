// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_file_dialog.cpp
/// @brief New File: a new element of the open book, of the kind, with the title and at the
/// place the writer chooses, or an empty text file, outside the book or with it; and Add
/// Element, the same window for the place of the Navigator or of the editor it was opened on

#include "kalahari/gui/dialogs/new_file_dialog.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/gui/add_target.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/dialogs/publishing_choice.h"
#include "kalahari/gui/utils/layout_utils.h"
#include "kalahari/gui/widgets/element_place_picker.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFocusEvent>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>

#include <utility>

namespace kalahari::gui::dialogs {

namespace {

constexpr int MINIMUM_WIDTH = 700;         ///< The description and three tiles in a row
constexpr int BY_NAME_WIDTH = 520;         ///< Of the small window of a kind chosen by its name
constexpr QSize DEFAULT_SIZE{880, 740};    ///< The tiles of the main part and the place, under
                                           ///< the heading
constexpr int TITLE_ROW_SPACING = 8;       ///< Between the title and its label, and the status

/// The letter that Alt with it chooses @p text: "&Title:" gives "t"; none: a null character
QChar mnemonicOf(const QString& text)
{
    for (qsizetype i = 0; i + 1 < text.size(); ++i) {
        if (text.at(i) != QLatin1Char('&')) {
            continue;
        }
        if (text.at(i + 1) != QLatin1Char('&')) {
            return text.at(i + 1).toLower();
        }
        ++i;  // "&&" is an ampersand
    }
    return {};
}

/// The letters that Alt with them chooses @p texts (mnemonicOf())
QString mnemonicsOf(const QStringList& texts)
{
    QString letters;
    for (const QString& text : texts) {
        if (const QChar letter = mnemonicOf(text); !letter.isNull()) {
            letters.append(letter);
        }
    }
    return letters;
}

/// @p name as the text of a button, with the letter that Alt with it chooses the button: the
/// first letter of its last word that @p taken does not have, else of the words before it,
/// else any other letter of it; @p taken gets the letter
QString withMnemonic(const QString& name, QString& taken)
{
    QList<qsizetype> letters;
    for (qsizetype i = 0; i < name.size(); ++i) {
        if (name.at(i).isLetter() && (i == 0 || !name.at(i - 1).isLetterOrNumber())) {
            letters.prepend(i);
        }
    }
    for (qsizetype i = 0; i < name.size(); ++i) {
        if (name.at(i).isLetter() && !letters.contains(i)) {
            letters.append(i);
        }
    }
    const auto escaped = [](QString text) {
        return text.replace(QLatin1Char('&'), QStringLiteral("&&"));
    };
    for (const qsizetype at : std::as_const(letters)) {
        const QChar letter = name.at(at).toLower();
        if (!taken.contains(letter)) {
            taken.append(letter);
            return escaped(name.left(at)) + QLatin1Char('&') + escaped(name.mid(at));
        }
    }
    return escaped(name);
}

} // anonymous namespace

NewFileDialog::NewFileDialog(Book book, const core::BookTypeRegistry& registry,
                             QWidget* parent)
    : KalahariDialog(parent)
    , m_book(std::move(book))
    , m_registry(&registry)
{
    if (m_book.adding) {
        // The heading says what the writer chooses for the chosen tile (updateHeading())
        setHeadingIcon(QStringLiteral("book.addElement"));
    } else {
        //: The window of a new element of the open book. In Polish: Nowy plik
        setHeading(tr("New File"),
                   //: The heading of the New File window. In Polish: Wybierz rodzaj pliku, jego
                   //: tytuł i miejsce, w którym ma się znaleźć.
                   tr("Choose the kind of the file, its title and where it goes."));
        setHeadingIcon(QStringLiteral("file.new"));
    }
    // A low heading leaves the room to the tiles
    setCompactHeading(true);

    // As wide as the description and three tiles in a row; the height of the content can be
    // lower: on a small screen (1366x768 at 150%) the content scrolls above the buttons. A kind
    // chosen by its name has no tiles: its window is as wide as its title and source need.
    setMinimumWidth(m_book.byName ? BY_NAME_WIDTH : MINIMUM_WIDTH);

    // Add Element with a choice at its top: the buttons over the whole width, first of the
    // keys; they are named once the window's other words with underlined letters are there
    QWidget* chooser = m_book.adding && m_book.chooser != AddChooser::None
                           ? createChooser(this)
                           : nullptr;
    QWidget* content = createContent();
    nameButtons();
    if (chooser != nullptr) {
        contentLayout()->addWidget(chooser);
    }
    contentLayout()->addWidget(content, 1);

    setAcceptText(m_book.adding
                      //: The button that adds the new element. In Polish: Dodaj
                      ? tr("Add")
                      //: The button that makes the new element. In Polish: Utwórz
                      : tr("Create"));

    fillKinds();
    connectChoices();
    showStart();
}

QWidget* NewFileDialog::createContent()
{
    // The description of the chosen kind at the left, along the whole height, and at the
    // right the choices in their order: the kind, the title, the place. So the title is close
    // under the tiles and stays in view also when the content scrolls on a small screen.
    auto* content = new QWidget(this);
    auto* columns = new QHBoxLayout(content);
    columns->setSpacing(utils::LARGE_SPACING);
    columns->setContentsMargins(0, 0, 0, 0);
    QWidget* description = createDescriptionPanel(content);
    columns->addWidget(description);
    auto* choices = new QVBoxLayout();
    choices->setSpacing(utils::LARGE_SPACING);
    // The tiles and the place share the room the window has above their minimum, 3 to 2; the
    // source of a new material is chosen before its title, which follows it
    QWidget* kinds = createKindsGroup(content);
    choices->addWidget(kinds, 3);
    choices->addWidget(createCoverGroup(content));
    choices->addWidget(createPublishingGroup(content));
    choices->addWidget(createSourceGroup(content));
    choices->addLayout(createTitleRow(content));
    QWidget* place = createPlaceGroup(content);
    choices->addWidget(place, 2);
    columns->addLayout(choices, 1);
    // A kind chosen by its name: the window asks only for what the kind needs; the place is
    // the one proposed, where its tile would have it
    if (m_book.byName) {
        for (QWidget* part : {description, kinds, place}) {
            part->hide();
        }
        choices->addStretch(1);
    }
    return content;
}

QString NewFileDialog::keysTakenBesides(const QList<QAbstractButton*>& named) const
{
    QStringList texts{downloadText(false), downloadText(true)};
    for (const QLabel* label : findChildren<QLabel*>()) {
        if (label->buddy() != nullptr) {
            texts << label->text();
        }
    }
    // The places of an empty text file show only with its tile: not in a window without one
    const bool emptyFile = !m_book.untitled.isEmpty();
    for (const QAbstractButton* button : findChildren<QAbstractButton*>()) {
        const bool emptyFilePlace = button == m_outsideButton || button == m_insideButton;
        if (!named.contains(button) && (emptyFile || !emptyFilePlace)) {
            texts << button->text();
        }
    }
    for (const QGroupBox* group : findChildren<QGroupBox*>()) {
        texts << group->title();
    }
    return mnemonicsOf(texts);
}

void NewFileDialog::nameButtons()
{
    // The buttons of the choice at the top, and then of the source of a material: Alt with a
    // letter that no other text of the window underlines
    QList<QAbstractButton*> named = m_sourceButtons->buttons();
    if (m_chooser != nullptr) {
        named += m_chooser->buttons();
    }
    QString taken = keysTakenBesides(named);
    if (m_chooser != nullptr) {
        for (QAbstractButton* button : m_chooser->buttons()) {
            button->setText(withMnemonic(button->property("choiceName").toString(), taken));
        }
    }
    for (QAbstractButton* button : m_sourceButtons->buttons()) {
        button->setText(withMnemonic(button->property("sourceName").toString(), taken));
    }
}

void NewFileDialog::connectChoices()
{
    connect(m_kindList, &QListWidget::currentItemChanged, this, &NewFileDialog::onKindChanged);
    connect(m_kindList, &QListWidget::itemDoubleClicked, this, [this]() {
        if (acceptButton()->isEnabled()) {
            accept();
        }
    });
    connect(m_titleEdit, &QLineEdit::textEdited, this, [this](const QString& text) {
        // An emptied title follows the kind again
        m_titleChanged = !text.trimmed().isEmpty();
    });
    connect(m_titleEdit, &QLineEdit::textChanged, this, [this]() {
        m_picker->setTitle(title());
        updateCreateButton();
    });
    connect(m_picker, &ElementPlacePicker::placeChanged, this,
            &NewFileDialog::updateCreateButton);
    // An empty text file goes outside the book or with it
    connect(m_insideButton, &QRadioButton::toggled, this, [this]() {
        if (emptyFileChosen()) {
            showEmptyFile();
        }
    });
    // A new group takes inside it the elements that close the main section, or leaves them
    connect(m_takeBox, &QCheckBox::toggled, this, [this]() {
        if (const NewFileKind* entry = chosen();
            entry && entry->kind.kind->form == core::ElementForm::Group) {
            showGroup(*entry);
        }
    });
    // The source of a new material: its page, what the window tells of it and the title. The
    // source the writer chooses stays when the kind changes.
    connect(m_sourceButtons, &QButtonGroup::idToggled, this, [this](int, bool checked) {
        if (checked) {
            showSource();
        }
    });
    connect(m_sourceButtons, &QButtonGroup::idClicked, this, [this]() { m_sourceChosen = true; });
    connect(m_fileEdit, &QLineEdit::textChanged, this, &NewFileDialog::showSource);
    connect(m_addressEdit, &QLineEdit::textChanged, this, &NewFileDialog::showSource);
    connect(m_downloadBox, &QCheckBox::toggled, this, &NewFileDialog::showSource);
    connect(m_chooseButton, &QPushButton::clicked, this, &NewFileDialog::chooseMaterialFile);
    m_titleEdit->installEventFilter(this);
    m_fileEdit->installEventFilter(this);

    // New icon colors or sizes (a change of theme or icon settings) redraw the icons
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, this,
            [this]() {
                sizeTiles();
                updateKindIcon();
                showSource();
            });
}

void NewFileDialog::showStart()
{
    // The kind chosen at the start
    chooseTile(m_book.current);

    // The size of a big screen, higher by the heading, or less on a smaller one; the small
    // window of a kind chosen by its name as big as what it asks for
    if (m_book.byName) {
        adjustSize();
    } else {
        utils::resizeWithinScreen(this, withHeading(DEFAULT_SIZE));
    }

    // Typing replaces the title; of a material, the path or the address, which give the
    // title
    m_titleEdit->selectAll();
    m_titleEdit->setFocus();
    if (isMaterial(chosen())) {
        if (materialOrigin() == MaterialOrigin::File) {
            m_fileEdit->setFocus();
        } else if (materialOrigin() == MaterialOrigin::Address) {
            m_addressEdit->selectAll();
            m_addressEdit->setFocus();
        }
    }
}

QString NewFileDialog::title() const
{
    return m_titleEdit->text().trimmed();
}

QString NewFileDialog::status() const
{
    return hasStatus(chosen()) ? m_statusBox->currentData().toString() : QString();
}

void NewFileDialog::setTitle(const QString& title)
{
    m_titleEdit->setText(title.simplified());
    m_titleChanged = !m_titleEdit->text().isEmpty();
}

void NewFileDialog::changeEvent(QEvent* event)
{
    KalahariDialog::changeEvent(event);
    if (event->type() == QEvent::FontChange && m_kindList != nullptr) {
        sizeTiles();
    }
}

bool NewFileDialog::eventFilter(QObject* watched, QEvent* event)
{
    // A file dropped on the path of a material is its file
    if (watched == m_fileEdit && takeDroppedFile(event)) {
        return true;
    }

    // A click in the proposed title selects it, as the window selects it at the start, so
    // that typing replaces it; in the writer's own title the click puts the cursor. The
    // selection comes after the click, which puts the cursor first.
    if (watched == m_titleEdit && event->type() == QEvent::FocusIn && !m_titleChanged &&
        static_cast<QFocusEvent*>(event)->reason() == Qt::MouseFocusReason) {
        QTimer::singleShot(0, m_titleEdit, &QLineEdit::selectAll);
    }
    return KalahariDialog::eventFilter(watched, event);
}

void NewFileDialog::done(int result)
{
    // Add remembers the source of a material, and the part of a material of the cover or of a
    // text for publishers
    if (result == QDialog::Accepted) {
        rememberSource();
        rememberParts();
    }
    KalahariDialog::done(result);
}

QLayout* NewFileDialog::createTitleRow(QWidget* parent)
{
    auto* row = new QHBoxLayout();
    row->setSpacing(TITLE_ROW_SPACING);
    //: In Polish: &Tytuł:
    m_titleLabel = new QLabel(tr("&Title:"), parent);
    m_titleEdit = new QLineEdit(parent);
    m_titleLabel->setBuddy(m_titleEdit);
    row->addWidget(m_titleLabel);
    row->addWidget(m_titleEdit, 1);

    // A new text element of the book gets its status (Add Element), Draft at first
    //: The status of a new text element of the book. In Polish: &Stan:
    m_statusLabel = new QLabel(tr("&Status:"), parent);
    m_statusBox = new QComboBox(parent);
    //: A status of a text element. In Polish: Szkic
    m_statusBox->addItem(tr("Draft"), QStringLiteral("draft"));
    //: A status of a text element. In Polish: Poprawki
    m_statusBox->addItem(tr("Revision"), QStringLiteral("revision"));
    //: A status of a text element. In Polish: Gotowy
    m_statusBox->addItem(tr("Final"), QStringLiteral("final"));
    m_statusLabel->setBuddy(m_statusBox);
    m_statusLabel->hide();
    m_statusBox->hide();
    row->addSpacing(TITLE_ROW_SPACING);
    row->addWidget(m_statusLabel);
    row->addWidget(m_statusBox);
    return row;
}

} // namespace kalahari::gui::dialogs
