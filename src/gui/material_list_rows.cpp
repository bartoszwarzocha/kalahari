// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_rows.cpp
/// @brief The rows of the lists of materials: what a material shows in their columns

#include "kalahari/gui/material_list.h"

#include "kalahari/core/bibliography.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/material_kinds.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/source_description.h"
#include "kalahari/gui/card_list.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/detail/material_list_internal.h"
#include "kalahari/gui/dialogs/add_to_book_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/link_names.h"
#include "kalahari/gui/material_file.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/source_names.h"

#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QLatin1Char>
#include <QLatin1String>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariant>

namespace kalahari::gui {

using material_list::baseKindOf;
using material_list::elementsOf;

namespace {

/// @p text in column @p id of @p row; nothing for an empty text
void setText(MaterialRow& row, const char* id, const QString& text) {
    if (!text.isEmpty()) {
        row.texts.insert(QString::fromLatin1(id), text);
    }
}

/// Column @p id of @p row sorts it by @p value, not by its text
void setOrder(MaterialRow& row, const char* id, const QVariant& value) {
    row.order.insert(QString::fromLatin1(id), value);
}

/// Bytes in a megabyte, from which a size has one decimal place, as MaterialFile shows it
constexpr qint64 MEGABYTE = qint64{1024} * 1024;

/// What a list shows of a file: what MaterialFile reads of it, kept while the file is the same
/// (its time and size), so that a list read again does not read its pictures again
MaterialFile fileOf(const QString& path) {
    struct Kept {
        QDateTime modified;
        qint64 bytes = 0;
        MaterialFile file;
    };
    static QHash<QString, Kept> kept;
    const QFileInfo info(path);
    const auto found = kept.constFind(path);
    if (found != kept.constEnd() && found->modified == info.lastModified() &&
        found->bytes == info.size() && found->file.exists == info.isFile()) {
        return found->file;
    }
    MaterialFile file = MaterialFile::of(path);
    kept.insert(path, Kept{.modified = info.lastModified(), .bytes = info.size(), .file = file});
    return file;
}

/// The text of the links of @p element of @p book: what each names and how, one after another
QString linksText(const core::ProjectManager& book, const core::ProjectElement& element) {
    QStringList links;
    for (const core::ElementLink& link : element.links) {
        const QString title = linkTitle(book, link.to);
        if (title.isEmpty()) {
            continue;
        }
        const QString role = linkRoleName(link.role);
        //: A link in the list of materials: %1 what it names, %2 its role. In Polish: %1 – %2
        links << (role.isEmpty() ? title : MaterialList::tr("%1 – %2").arg(title, role));
    }
    return links.join(QStringLiteral("; "));
}

/// The host of @p url without "www."
QString siteOf(const QString& url) {
    QString host = QUrl(url).host();
    if (host.startsWith(QLatin1String("www."))) {
        host.remove(0, 4);
    }
    return host;
}

/// The size @p bytes of a file in a few characters: "245 KB", "1.2 MB"
QString sizeText(qint64 bytes) {
    return QLocale().formattedDataSize(bytes, bytes < MEGABYTE ? 0 : 1,
                                       QLocale::DataSizeTraditionalFormat);
}

/// The details of a material of All Materials in a few words, by its kind: the words of a
/// quote, the site of a page, the format and the size of a file...
QString detailsOf(const MaterialRow& row, const QString& kindId) {
    const auto text = [&row](const char* id) { return row.texts.value(QString::fromLatin1(id)); };
    const auto joined = [](const QStringList& parts) {
        QStringList shown;
        for (const QString& part : parts) {
            if (!part.isEmpty()) {
                shown << part;
            }
        }
        return shown.join(QStringLiteral(" · "));
    };
    if (row.text) {
        //: The details of a working note in All Materials: %1 its number of words. In Polish:
        //: Słowa: %1
        return MaterialList::tr("Words: %1").arg(text(MaterialList::WORDS));
    }
    if (kindId == QLatin1String(core::MaterialKinds::QUOTE)) {
        return text(MaterialList::QUOTE);
    }
    if (kindId == QLatin1String(core::MaterialKinds::COVER)) {
        return joined({text(MaterialList::COVER_PART), row.body.isEmpty()
                                                          ? text(MaterialList::DIMENSIONS)
                                                          : row.body});
    }
    if (kindId == QLatin1String(core::MaterialKinds::WEB_PAGE)) {
        return text(MaterialList::SITE);
    }
    if (kindId == QLatin1String(core::MaterialKinds::PICTURE)) {
        return joined({text(MaterialList::FORMAT), text(MaterialList::DIMENSIONS),
                       text(MaterialList::ORIGIN)});
    }
    if (!text(MaterialList::FORMAT).isEmpty() || !text(MaterialList::SIZE).isEmpty()) {
        return joined({text(MaterialList::FORMAT), text(MaterialList::SIZE)});
    }
    return text(MaterialList::DESCRIPTION);
}

/// The place of @p name in @p names for a column to sort by: its index, after all of them when
/// it is not there
qsizetype orderIn(const QStringList& names, const QString& name) {
    const qsizetype index = names.indexOf(name);
    return index >= 0 ? index : names.size();
}

/// The order of a state of a material of the cover in its column: a draft first, then those
/// chosen, then those rejected
int coverStateOrder(const QString& state) {
    if (state == QLatin1String(core::CoverMaterial::CHOSEN)) {
        return 1;
    }
    if (state == QLatin1String(core::CoverMaterial::REJECTED)) {
        return 2;
    }
    return 0;
}

/// The place of a material of the cover as the column of its list shows it: a place on a part
/// of the cover turned off says so, the material waits for it
QString coverPlaceText(const QString& place, const core::CoverParts& parts) {
    const QString off = CoverNames::partOffText(place, parts);
    if (off.isEmpty()) {
        return CoverNames::placeName(place);
    }
    //: The place of a material of the cover on a part turned off, in its list: %1 the place, %2
    //: the part turned off. In Polish: %1 (%2)
    return MaterialList::tr("%1 (%2)").arg(CoverNames::placeName(place), off);
}

/// The state of a material of the cover as the column of its list shows it: of an opinion, with
/// its consent to print
QString coverStateText(const core::CoverData& cover) {
    if (cover.part != QLatin1String(core::CoverMaterial::OPINION) || cover.consent.isEmpty()) {
        return CoverNames::shortStateName(cover.state);
    }
    //: The state of an opinion with its consent to print in the list of the cover: %1 the
    //: state, %2 the consent. In Polish: %1 · zgoda: %2
    return MaterialList::tr("%1 · consent: %2")
        .arg(CoverNames::shortStateName(cover.state), CoverNames::shortConsentName(cover.consent));
}

/// What a material of the cover shows in the columns of its list: its text or title, its part,
/// author, place and state, and the length of its text; the size of a picture is set with the
/// file
void setCoverTexts(MaterialRow& row, const core::ProjectElement& element,
                   const core::CoverParts& parts) {
    using core::CoverMaterial;
    const core::CoverData& cover = element.cover;
    row.group = cover.part;
    row.state = cover.state;
    row.place = cover.place;
    const bool text = CoverMaterial::isText(cover.part) ||
                      (!CoverMaterial::isPicture(cover.part) && !element.description.isEmpty());
    if (text) {
        row.body = element.description.simplified();
    }
    setText(row, MaterialList::COVER_TEXT, row.body.isEmpty() ? element.title : row.body);
    setOrder(row, MaterialList::COVER_PART, orderIn(CoverMaterial::parts(), cover.part));
    setText(row, MaterialList::COVER_PART, CoverNames::partName(cover.part));
    setText(row, MaterialList::COVER_AUTHOR, cover.author);
    if (CoverMaterial::goesOnCover(cover.part) || !cover.place.isEmpty()) {
        setText(row, MaterialList::COVER_PLACE, coverPlaceText(cover.place, parts));
        setOrder(row, MaterialList::COVER_PLACE, orderIn(CoverMaterial::places(), cover.place));
    }
    setText(row, MaterialList::COVER_STATE, coverStateText(cover));
    setOrder(row, MaterialList::COVER_STATE, coverStateOrder(cover.state));
    if (text) {
        const bool words = CoverMaterial::countsWords();
        const int length = CoverMaterial::lengthOf(element.description, words);
        setText(row, MaterialList::COVER_LENGTH, CoverNames::lengthText(length, words));
        setOrder(row, MaterialList::COVER_LENGTH, length);
    }
    setText(row, MaterialList::COVER_SOURCE, cover.source);
    setText(row, MaterialList::COVER_DATE, cover.date);
    setText(row, MaterialList::COVER_LICENSE, cover.license);
}

/// Where @p quote comes from, as the column of the source of the quotes shows it: the short
/// name of its source card (or its author and work) and its page
QString quoteSourceText(const core::ProjectManager& book, const core::QuoteSource& quote) {
    QString from;
    if (const core::ProjectElement* material =
            quote.source.isEmpty() ? nullptr : book.findElement(quote.source)) {
        from = SourceNames::shortName(material->source, material->title);
    } else {
        QStringList parts;
        for (const QString& part : {quote.author, quote.work}) {
            if (!part.isEmpty()) {
                parts << part;
            }
        }
        from = parts.join(QStringLiteral(", "));
    }
    if (from.isEmpty() || quote.page.isEmpty()) {
        return from;
    }
    //: The source of a quote in the list of the quotes: %1 the source, %2 the page. In
    //: Polish: %1, s. %2
    return MaterialList::tr("%1, p. %2").arg(from, quote.page);
}

/// What a source shows in the columns of the sources, and a quote in that of its source
void setSourceTexts(const core::ProjectManager& book, MaterialRow& row,
                    const core::ProjectElement& element) {
    const core::SourceDescription& source = element.source;
    if (!source.isEmpty()) {
        setText(row, MaterialList::SOURCE_KIND, SourceNames::kindName(source.kind()));
        setText(row, MaterialList::SOURCE_AUTHORS, SourceNames::authorsOf(source));
        setText(row, MaterialList::SOURCE_YEAR, source.value(core::SourceDescription::YEAR));
        const int places = book.placesInText(element.id);
        setText(row, MaterialList::SOURCE_INCLUSION,
                SourceNames::inclusionName(source.bibliography));
        setText(row, MaterialList::SOURCE_PLACES, places > 0 ? QLocale().toString(places)
                                                    : QStringLiteral("–"));
        setOrder(row, MaterialList::SOURCE_PLACES, places);
    }
    setText(row, MaterialList::QUOTE_SOURCE, quoteSourceText(book, element.quote));
}

/// The fields of the writer's of @p element, each in its column (FIELD_PREFIX)
void setFieldTexts(MaterialRow& row, const core::ProjectElement& element) {
    for (const core::ElementField& field : element.fields) {
        const QString name = field.name.trimmed();
        if (!name.isEmpty()) {
            row.texts.insert(QString::fromLatin1(MaterialList::FIELD_PREFIX) + name,
                             field.value.simplified());
        }
    }
}

/// The time of the file at @p path, when there is one
void setModified(MaterialRow& row, const QString& path) {
    const QFileInfo info(path);
    if (path.isEmpty() || !info.isFile()) {
        return;
    }
    const QDateTime modified = info.lastModified();
    setText(row, MaterialList::MODIFIED, QLocale().toString(modified, QLocale::ShortFormat));
    setOrder(row, MaterialList::MODIFIED, modified);
}

/// The file at @p path of a material of base kind @p kindId: its name, format and size, a
/// picture's size, a document's kind; the length of a picture of the cover is its size
void setFileTexts(MaterialRow& row, const QString& path, const QString& kindId) {
    const MaterialFile file = fileOf(path);
    setText(row, MaterialList::FILE, file.name);
    setText(row, MaterialList::FORMAT, file.format);
    if (file.exists) {
        setText(row, MaterialList::SIZE, sizeText(file.bytes));
        setOrder(row, MaterialList::SIZE, file.bytes);
    }
    if (file.readable) {
        row.picture = path;
    }
    if (kindId == QLatin1String(core::MaterialKinds::DOCUMENT)) {
        setText(row, MaterialList::DOCUMENT_KIND, MaterialList::documentKindOf(file.format));
    }
    if (!file.size.isValid()) {
        return;
    }
    //: The size of a picture in the list of materials: %1 the width, %2 the height. In
    //: Polish: %1 × %2
    const QString dimensions =
        MaterialList::tr("%1 × %2").arg(file.size.width()).arg(file.size.height());
    const qint64 pixels = static_cast<qint64>(file.size.width()) * file.size.height();
    setText(row, MaterialList::DIMENSIONS, dimensions);
    setOrder(row, MaterialList::DIMENSIONS, pixels);
    if (kindId == QLatin1String(core::MaterialKinds::COVER) && row.body.isEmpty()) {
        setText(row, MaterialList::COVER_LENGTH, dimensions);
        setOrder(row, MaterialList::COVER_LENGTH, pixels);
    }
}

/// Where picture @p element comes from: the disk, or the web with or without a copy
QString originOf(const core::ProjectElement& element) {
    if (element.url.isEmpty()) {
        //: Where a picture comes from: a file from the disk. In Polish: dysk
        return MaterialList::tr("disk");
    }
    if (!element.file.isEmpty()) {
        //: Where a picture comes from: the web, and the book has a copy of it. In Polish: sieć,
        //: z kopią
        return MaterialList::tr("web, with a copy");
    }
    //: Where a picture comes from: the web, without a copy in the book. In Polish: sieć, bez
    //: kopii
    return MaterialList::tr("web, without a copy");
}

/// What material @p element of base kind @p kindId (empty: of another package) of @p book,
/// with its file at @p path, shows besides what every row shows
void setMaterialTexts(MaterialRow& row, const core::ProjectManager& book,
                      const core::ProjectElement& element, const QString& kindId,
                      const QString& path) {
    if (kindId == QLatin1String(core::MaterialKinds::QUOTE)) {
        setText(row, MaterialList::QUOTE, element.description.simplified());
    }
    setText(row, MaterialList::ADDRESS, element.url);
    setText(row, MaterialList::SITE, siteOf(element.url));
    if (!path.isEmpty()) {
        setFileTexts(row, path, kindId);
    }
    if (kindId == QLatin1String(core::MaterialKinds::COVER)) {
        setCoverTexts(row, element, book.coverParts());
    }
    if (kindId == QLatin1String(core::MaterialKinds::PICTURE)) {
        setText(row, MaterialList::ORIGIN, originOf(element));
    }
}

/// All the texts of @p row and of @p element in small letters, for the search
QString searchTextOf(const MaterialRow& row, const core::ProjectElement& element) {
    QStringList all = row.texts.values();
    for (const core::ElementField& field : element.fields) {
        all << field.name;
    }
    for (const QString* cover : {&element.cover.role, &element.cover.source,
                                 &element.cover.license, &element.cover.about,
                                 &element.description}) {
        if (!cover->isEmpty()) {
            all << *cover;
        }
    }
    return all.join(QLatin1Char('\n')).toLower();
}

/// The row of @p element of @p book, of kind @p kind
MaterialRow rowOf(const core::ProjectManager& book, const core::ProjectElement& element,
                  const core::KindRef& kind) {
    MaterialRow row;
    row.id = element.id;
    row.kind = kind.reference();
    row.iconId = NavigatorPanel::iconIdOf(core::ProjectManager::installedBookTypes(), element);
    row.text = !kind.kind->isMaterial();
    row.rotation = element.rotation;
    row.links = element.linkTargets();

    setText(row, MaterialList::TITLE, element.title);
    setText(row, MaterialList::TYPE, kind.kind->plural.text(programLanguage()));
    setText(row, MaterialList::DESCRIPTION, element.description.simplified());
    setText(row, MaterialList::LINKS, linksText(book, element));
    setFieldTexts(row, element);
    const QString path = book.filePathOf(element);
    setModified(row, path);
    const QString kindId = row.text ? QString() : baseKindOf(kind);
    if (row.text) {
        const int words = book.wordCount(element.id);
        setText(row, MaterialList::WORDS, QLocale().toString(words));
        setOrder(row, MaterialList::WORDS, words);
        setText(row, MaterialList::STATUS, dialogs::AddToBookDialog::statusName(element.status));
    } else {
        setMaterialTexts(row, book, element, kindId, path);
    }
    MaterialList::setClippingTexts(row, book, element);
    MaterialList::setVolumeTexts(row, book, element);
    if (!row.text) {
        setSourceTexts(book, row, element);
    }
    setText(row, MaterialList::DETAILS, detailsOf(row, kindId));
    row.copy = MaterialList::copyTextOf(book, element.id);
    row.search = searchTextOf(row, element);
    return row;
}

} // namespace

QList<MaterialRow> MaterialList::rowsOf(const core::ProjectManager& book, const QString& list) {
    if (CardList::isCardList(list)) {
        return CardList::rowsOf(book, list);
    }
    QList<MaterialRow> rows;
    // Copy of a source copies its entry in the bibliography of the book
    const bool sources = list == QLatin1String(SOURCES);
    const QString style = sources ? book.bibliographyStyle() : QString();
    for (const core::ProjectElement* element : elementsOf(book, list)) {
        MaterialRow row = rowOf(book, *element, core::ProjectManager::kindOf(*element));
        if (sources) {
            row.copy = core::Bibliography::entry(element->source, element->title, style,
                                                 book.bookLanguage(), false);
        }
        rows << row;
    }
    return rows;
}

} // namespace kalahari::gui
