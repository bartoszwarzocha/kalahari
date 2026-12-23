// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list.cpp
/// @brief The lists of the materials of the Workshop on their tabs

#include "kalahari/gui/material_list.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/clipping.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/material_kinds.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/source_description.h"
#include "kalahari/core/volume_materials.h"
#include "kalahari/gui/card_list.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/detail/material_list_internal.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/volume_names.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <optional>
#include <utility>

namespace kalahari::gui {

namespace {

using json = nlohmann::json;

/// The column @p id with @p title, shown at first or not
MaterialColumn column(const char* id, const QString& title, bool shown = true) {
    return {.id = QString::fromLatin1(id), .title = title, .shown = shown, .sortable = true};
}

/// Whether the Materials list elements of @p kind: a kind of the resources of the Workshop, but
/// not @p publishing, the kind of the texts for publishers (on the card For Publishers)
bool inMaterials(const core::KindRef& kind, const core::KindRef& publishing) {
    if (!kind || kind.kind->workshopGroup != core::WorkshopGroup::Resources) {
        return false;
    }
    return !publishing || kind.kind != publishing.kind;
}

/// The kinds of the Materials, in the order of the Navigator: those of the book's type, then
/// those of the elements of the Workshop of other types and of earlier versions
QList<core::KindRef> materialKinds(const core::ProjectManager& book) {
    QList<core::KindRef> kinds;
    const auto& pm = book;
    const core::BookProject* project = pm.project();
    if (project == nullptr) {
        return kinds;
    }
    // The texts for publishers are on the card For Publishers, not in a list of the Materials
    const core::KindRef publishing = core::ProjectManager::publishingKind();
    const auto add = [&kinds, &publishing](const core::KindRef& kind) {
        if (inMaterials(kind, publishing) &&
            std::none_of(kinds.cbegin(), kinds.cend(),
                         [&kind](const core::KindRef& known) { return known.kind == kind.kind; })) {
            kinds.append(kind);
        }
    };
    for (const core::KindRef& kind :
         project->kindsIn(core::ProjectManager::installedBookTypes(), core::BookPlace::Workshop)) {
        // As the Navigator: a kind with no elements only while the program makes them
        if (core::ProjectManager::canAdd(kind)) {
            add(kind);
        }
    }
    for (const core::ProjectElement& element : project->workshop.elements) {
        add(core::ProjectManager::kindOf(element));
    }
    return kinds;
}

/// The settings of @p list (LISTS_SETTING): an object, empty while the writer has not chosen
json listSettings(const QString& list) {
    const json lists = core::SettingsManager::getInstance().get<json>(
        MaterialList::LISTS_SETTING, json::object());
    const std::string key = list.toStdString();
    if (!lists.is_object() || !lists.contains(key) || !lists.at(key).is_object()) {
        return json::object();
    }
    return lists.at(key);
}

/// Keep @p value as @p name of the settings of @p list (LISTS_SETTING)
void setListSetting(const QString& list, const char* name, const json& value) {
    auto& settings = core::SettingsManager::getInstance();
    json lists = settings.get<json>(MaterialList::LISTS_SETTING, json::object());
    if (!lists.is_object()) {
        lists = json::object();
    }
    json& kept = lists[list.toStdString()];
    if (!kept.is_object()) {
        kept = json::object();
    }
    kept[name] = value;
    settings.set<json>(MaterialList::LISTS_SETTING, lists);
}

/// The columns that the settings @p kept of a list name, in their order, each once and only
/// those of @p columns; none when they name none
QStringList keptColumns(const json& kept, const QList<MaterialColumn>& columns) {
    QStringList shown;
    if (!kept.contains("columns") || !kept.at("columns").is_array()) {
        return shown;
    }
    for (const json& id : kept.at("columns")) {
        const QString name = id.is_string() ? QString::fromStdString(id.get<std::string>())
                                            : QString();
        const bool known =
            std::ranges::any_of(columns, [&name](const MaterialColumn& c) { return c.id == name; });
        if (known && !shown.contains(name)) {
            shown << name;
        }
    }
    return shown;
}

} // namespace

namespace material_list {

QString baseKindOf(const core::KindRef& kind) {
    return kind && kind.package != nullptr &&
                   kind.package->id == QLatin1String(core::ProjectManager::BASE_PACKAGE)
               ? kind.kind->id
               : QString();
}

QList<const core::ProjectElement*> elementsOf(const core::ProjectManager& book,
                                              const QString& list) {
    QList<const core::ProjectElement*> elements;
    const auto& pm = book;
    const core::BookProject* project = pm.project();
    if (project == nullptr) {
        return elements;
    }
    const bool sources = list == QLatin1String(MaterialList::SOURCES);
    // The texts for publishers are on the card For Publishers (materialKinds())
    const core::KindRef publishing = core::ProjectManager::publishingKind();
    for (const core::ProjectElement& element : project->workshop.elements) {
        const core::KindRef kind = core::ProjectManager::kindOf(element);
        if (inMaterials(kind, publishing) &&
            (sources ? kind.kind->isMaterial() && !element.source.isEmpty()
                     : list.isEmpty() || kind.reference() == list)) {
            elements << &element;
        }
    }
    return elements;
}

}  // namespace material_list

using material_list::baseKindOf;
using material_list::elementsOf;

QStringList MaterialList::kinds(const core::ProjectManager& book) {
    QStringList lists;
    const QStringList hidden = hiddenKinds();
    for (const core::KindRef& kind : materialKinds(book)) {
        if (!hidden.contains(kind.reference())) {
            lists << kind.reference();
        }
    }
    return lists;
}

QStringList MaterialList::allKinds(const core::ProjectManager& book) {
    QStringList lists;
    for (const core::KindRef& kind : materialKinds(book)) {
        lists << kind.reference();
    }
    return lists;
}

QStringList MaterialList::settingsKinds(const core::ProjectManager& book) {
    QStringList lists = allKinds(book);
    const auto& pm = book;
    if (pm.project() == nullptr) {
        for (const core::KindRef& kind : core::ProjectManager::installedBookTypes().kindsIn(
                 QString::fromLatin1(core::ProjectManager::BASE_PACKAGE),
                 core::BookPlace::Workshop)) {
            if (kind.kind->workshopGroup == core::WorkshopGroup::Resources &&
                core::ProjectManager::canAdd(kind)) {
                lists << kind.reference();
            }
        }
    }
    for (const QString& hidden : hiddenKinds()) {
        if (!lists.contains(hidden)) {
            lists << hidden;
        }
    }
    return lists;
}

int MaterialList::countOf(const core::ProjectManager& book, const QString& list) {
    if (book.project() == nullptr) {
        return -1;
    }
    return static_cast<int>(elementsOf(book, list).size());
}

QStringList MaterialList::hiddenKinds() {
    const json hidden = core::SettingsManager::getInstance().get<json>(HIDDEN_SETTING,
                                                                       json::array());
    QStringList kinds;
    if (!hidden.is_array()) {
        return kinds;
    }
    for (const json& kind : hidden) {
        if (kind.is_string() && !kind.get<std::string>().empty()) {
            kinds << QString::fromStdString(kind.get<std::string>());
        }
    }
    return kinds;
}

bool MaterialList::isHidden(const QString& list) {
    return !list.isEmpty() && hiddenKinds().contains(list);
}

void MaterialList::setHidden(const QString& list, bool hidden) {
    if (list.isEmpty()) {
        return;
    }
    QStringList kinds = hiddenKinds();
    if (kinds.contains(list) == hidden) {
        return;
    }
    if (hidden) {
        kinds << list;
    } else {
        kinds.removeAll(list);
    }
    json value = json::array();
    for (const QString& kind : kinds) {
        value.push_back(kind.toStdString());
    }
    core::SettingsManager::getInstance().set<json>(HIDDEN_SETTING, value);
}

core::KindRef MaterialList::kindOf(const QString& list) {
    const std::optional<core::KindReference> reference = core::KindReference::parse(list);
    return reference ? core::ProjectManager::installedBookTypes().findKind(
                           reference->packageId, reference->kindId)
                     : core::KindRef{};
}

bool MaterialList::isCover(const QString& list) {
    return CoverNames::isCoverKind(MaterialList::kindOf(list));
}

bool MaterialList::isClippings(const QString& list) {
    return baseKindOf(MaterialList::kindOf(list)) == QLatin1String(core::Clippings::KIND);
}

bool MaterialList::hasGroups(const QString& list) {
    return isCover(list);
}

QString MaterialList::partColumnOf(const QString& list) {
    if (isCover(list)) {
        return QString::fromLatin1(COVER_PART);
    }
    return {};
}

QStringList MaterialList::addKindsOf(const core::ProjectManager& book, const QString& list) {
    if (list.isEmpty()) {
        return kinds(book);
    }
    if (list != QLatin1String(SOURCES)) {
        return {list};
    }
    QStringList describable;
    for (const QString& each : allKinds(book)) {
        const QString kindId = baseKindOf(MaterialList::kindOf(each));
        if (core::SourceDescription::canDescribe(kindId)) {
            // A publication first: what a source is most often
            if (kindId == QLatin1String(core::MaterialKinds::PUBLICATION)) {
                describable.prepend(each);
            } else {
                describable << each;
            }
        }
    }
    return describable;
}

QString MaterialList::nameOf(const QString& list) {
    if (list.isEmpty()) {
        //: The list of all the materials of the Workshop, the working notes too, on a tab. In
        //: Polish: Wszystkie materiały
        return tr("All Materials");
    }
    if (list == QLatin1String(SOURCES)) {
        //: The list of the materials with a bibliographic description, on a tab and in the
        //: Navigator. In Polish: Źródła
        return tr("Sources");
    }
    const core::KindRef kind = MaterialList::kindOf(list);
    return kind ? kind.kind->plural.text(programLanguage()) : list;
}

QString MaterialList::iconIdOf(const QString& list) {
    if (list.isEmpty()) {
        return QStringLiteral("structure.materials");
    }
    if (list == QLatin1String(SOURCES)) {
        return QStringLiteral("common.filePresent");
    }
    return NavigatorPanel::iconIdOf(MaterialList::kindOf(list));
}

bool MaterialList::hasTiles(const QString& list) {
    const QString kindId = baseKindOf(MaterialList::kindOf(list));
    return CardList::isCardList(list) || kindId == QLatin1String(core::MaterialKinds::PICTURE) ||
           kindId == QLatin1String(core::MaterialKinds::COVER) ||
           kindId == QLatin1String(core::MaterialKinds::DOCUMENT) ||
           kindId == QLatin1String(core::MaterialKinds::PUBLICATION);
}

QList<MaterialColumn> MaterialList::columnsOf(const core::ProjectManager& book,
                                              const QString& list) {
    if (CardList::isCardList(list)) {
        return CardList::columnsOf(book, list);
    }
    //: A column of the list of materials. In Polish: Tytuł
    const QString title = tr("Title");
    //: In Polish: Powiązania
    const QString links = tr("Links");
    //: In Polish: Opis
    const QString description = tr("Description");
    //: In Polish: Plik
    const QString file = tr("File");
    //: In Polish: Format
    const QString format = tr("Format");
    //: The size of a file. In Polish: Rozmiar
    const QString size = tr("Size");
    //: The time the file was changed. In Polish: Data zmiany
    const QString modified = tr("Modified");
    //: The web address. In Polish: Adres
    const QString address = tr("Address");

    QList<MaterialColumn> columns;
    const core::KindRef kind = MaterialList::kindOf(list);
    const QString kindId = baseKindOf(kind);
    if (list.isEmpty()) {
        //: The kind of a material in All Materials. In Polish: Typ
        columns << column(TYPE, tr("Type")) << column(TITLE, title)
                //: A summary of a material in All Materials. In Polish: Szczegóły
                << column(DETAILS, tr("Details")) << column(LINKS, links)
                << column(DESCRIPTION, description, false) << column(MODIFIED, modified, false);
    } else if (const QList<MaterialColumn> own = ownColumnsOf(kindId); !own.isEmpty()) {
        columns << own;
    } else if (list == QLatin1String(SOURCES)) {
        //: The kind of the material of a source: publication, web page. In Polish: Typ
        //: materiału
        columns << column(TYPE, tr("Material"))
                //: A book, an article, a web page... In Polish: Rodzaj źródła
                << column(SOURCE_KIND, tr("Kind of source"))
                //: The authors of a source. In Polish: Autor
                << column(SOURCE_AUTHORS, tr("Author")) << column(TITLE, title)
                //: The year of a source. In Polish: Rok
                << column(SOURCE_YEAR, tr("Year"))
                //: Whether the bibliography of the book has a source. In Polish: W bibliografii
                << column(SOURCE_INCLUSION, tr("In the bibliography"))
                //: How many places of the text a source is linked with, its quotes too. In
                //: Polish: W tekście
                << column(SOURCE_PLACES, tr("In the text")) << column(LINKS, links, false)
                << column(FILE, file, false) << column(DESCRIPTION, description, false);
    } else if (kind && !kind.kind->isMaterial()) {
        //: The words of a working note. In Polish: Słowa
        columns << column(TITLE, title) << column(WORDS, tr("Words"))
                //: The status of a working note: draft, revision, final. In Polish: Stan
                << column(STATUS, tr("Status")) << column(MODIFIED, modified)
                << column(LINKS, links);
    } else if (kindId == QLatin1String(core::MaterialKinds::COVER)) {
        columns << MaterialColumn{.id = QString::fromLatin1(THUMBNAIL),
                                  .title = QString(),
                                  .shown = true,
                                  .sortable = false}
                //: What a material of the cover is: a description, a tagline... In Polish:
                //: Rodzaj
                << column(COVER_PART, tr("Kind"))
                //: A column of the list of the cover: the text of a material, else its title.
                //: In Polish: Treść albo tytuł
                << column(COVER_TEXT, tr("Text or title"))
                //: Who wrote an opinion, made a design or a picture. In Polish: Autor
                << column(COVER_AUTHOR, tr("Author"))
                //: Where a material goes on the cover. In Polish: Miejsce
                << column(COVER_PLACE, tr("Place"))
                //: Chosen for the cover, a draft, rejected. In Polish: Stan
                << column(COVER_STATE, tr("State"))
                //: The length of a text, the size of a picture. In Polish: Długość
                << column(COVER_LENGTH, tr("Length"))
                << column(TITLE, title, false)
                //: Where an opinion comes from. In Polish: Źródło
                << column(COVER_SOURCE, tr("Source"), false)
                //: The date of an opinion or a design. In Polish: Data
                << column(COVER_DATE, tr("Date"), false)
                //: The license of a reference picture. In Polish: Licencja
                << column(COVER_LICENSE, tr("License"), false) << column(LINKS, links, false)
                << column(FILE, file, false);
    } else if (kindId == QLatin1String(core::MaterialKinds::QUOTE)) {
        //: The words of a quote. In Polish: Cytat
        columns << column(QUOTE, tr("Quote"))
                //: Where a quote comes from: a source and its page. In Polish: Źródło
                << column(QUOTE_SOURCE, tr("Source")) << column(LINKS, links)
                << column(TITLE, title, false);
    } else if (kindId == QLatin1String(core::MaterialKinds::WEB_PAGE)) {
        //: The host of the address of a page. In Polish: Witryna
        columns << column(TITLE, title) << column(SITE, tr("Site")) << column(LINKS, links)
                << column(ADDRESS, address, false) << column(DESCRIPTION, description, false);
    } else if (kindId == QLatin1String(core::MaterialKinds::PICTURE)) {
        columns << MaterialColumn{.id = QString::fromLatin1(THUMBNAIL),
                                  .title = QString(),
                                  .shown = true,
                                  .sortable = false}
                << column(TITLE, title)
                << column(FORMAT, format)
                //: The size of a picture in pixels. In Polish: Wymiary
                << column(DIMENSIONS, tr("Dimensions"))
                //: Where a picture comes from: the disk, the web. In Polish: Pochodzenie
                << column(ORIGIN, tr("Origin")) << column(LINKS, links) << column(SIZE, size, false)
                << column(FILE, file, false) << column(ADDRESS, address, false)
                << column(DESCRIPTION, description, false);
    } else if (kindId == QLatin1String(core::MaterialKinds::DOCUMENT)) {
        //: The kind of a document: PDF, text, spreadsheet... In Polish: Rodzaj
        columns << column(TITLE, title) << column(DOCUMENT_KIND, tr("Kind"))
                << column(FORMAT, format) << column(SIZE, size) << column(MODIFIED, modified)
                << column(LINKS, links) << column(FILE, file, false)
                << column(DESCRIPTION, description, false);
    } else if (kindId == QLatin1String(core::MaterialKinds::PUBLICATION)) {
        columns << column(TITLE, title) << column(FORMAT, format) << column(SIZE, size)
                << column(LINKS, links) << column(FILE, file, false)
                << column(DESCRIPTION, description, false);
    } else if (kindId == QLatin1String(core::MaterialKinds::RECORDING) ||
               kindId == QLatin1String(core::MaterialKinds::OTHER_FILE)) {
        columns << column(TITLE, title) << column(FILE, file) << column(FORMAT, format)
                << column(SIZE, size) << column(LINKS, links)
                << column(DESCRIPTION, description, false) << column(MODIFIED, modified, false);
    } else {
        columns << column(TITLE, title) << column(DESCRIPTION, description)
                << column(LINKS, links) << column(FILE, file, false)
                << column(FORMAT, format, false) << column(SIZE, size, false)
                << column(ADDRESS, address, false);
    }

    addVolumeColumn(book, list, columns);
    appendFieldColumns(columns, elementsOf(book, list));
    return columns;
}

QList<MaterialColumn> MaterialList::ownColumnsOf(const QString& kindId) {
    if (kindId == QLatin1String(core::Clippings::KIND)) {
        return clippingColumns();
    }
    return {};
}

void MaterialList::appendFieldColumns(QList<MaterialColumn>& columns,
                                      const QList<const core::ProjectElement*>& elements) {
    QStringList fields;
    for (const core::ProjectElement* element : elements) {
        for (const core::ElementField& field : element->fields) {
            const QString name = field.name.trimmed();
            if (!name.isEmpty() && !fields.contains(name)) {
                fields << name;
            }
        }
    }
    std::sort(fields.begin(), fields.end(), [](const QString& a, const QString& b) {
        return QString::localeAwareCompare(a, b) < 0;
    });
    for (const QString& field : fields) {
        columns << MaterialColumn{.id = QString::fromLatin1(FIELD_PREFIX) + field,
                                  .title = field,
                                  .shown = false,
                                  .sortable = true};
    }
}

QString MaterialList::firstSortOf(const QString& list) {
    if (list.isEmpty()) {
        return QString::fromLatin1(TYPE);
    }
    if (list == QLatin1String(SOURCES)) {
        return QString::fromLatin1(SOURCE_AUTHORS);
    }
    const QString kindId = baseKindOf(MaterialList::kindOf(list));
    if (kindId == QLatin1String(core::MaterialKinds::COVER)) {
        return QString::fromLatin1(COVER_TEXT);
    }
    if (kindId == QLatin1String(core::Clippings::KIND)) {
        return QString::fromLatin1(CLIPPING_CUT);
    }
    return kindId == QLatin1String(core::MaterialKinds::QUOTE) ? QString::fromLatin1(QUOTE)
                                                                : QString::fromLatin1(TITLE);
}

Qt::SortOrder MaterialList::firstSortOrderOf(const QString& list) {
    return isClippings(list) ? Qt::DescendingOrder : Qt::AscendingOrder;
}

QStringList MaterialList::shownColumns(const core::ProjectManager& book, const QString& list) {
    const QList<MaterialColumn> columns = columnsOf(book, list);
    QStringList shown = keptColumns(listSettings(list), columns);
    if (!shown.isEmpty()) {
        return shown;
    }
    for (const MaterialColumn& column : columns) {
        if (column.shown) {
            shown << column.id;
        }
    }
    return shown;
}

void MaterialList::setShownColumns(const QString& list, const QStringList& columns) {
    json ids = json::array();
    for (const QString& id : columns) {
        ids.push_back(id.toStdString());
    }
    setListSetting(list, "columns", ids);
}

bool MaterialList::tilesShown(const QString& list) {
    if (!hasTiles(list)) {
        return false;
    }
    const json kept = listSettings(list);
    return kept.contains("tiles") && kept.at("tiles").is_boolean() && kept.at("tiles").get<bool>();
}

void MaterialList::setTilesShown(const QString& list, bool tiles) {
    setListSetting(list, "tiles", tiles);
}

bool MaterialList::planShown(const QString& list) {
    if (!isCover(list)) {
        return false;
    }
    const json kept = listSettings(list);
    return kept.contains("plan") && kept.at("plan").is_boolean() && kept.at("plan").get<bool>();
}

void MaterialList::setPlanShown(const QString& list, bool plan) {
    setListSetting(list, "plan", plan);
}

bool MaterialList::groupsShown(const QString& list) {
    if (!hasGroups(list)) {
        return false;
    }
    const json kept = listSettings(list);
    return !kept.contains("groups") || !kept.at("groups").is_boolean() ||
           kept.at("groups").get<bool>();
}

void MaterialList::setGroupsShown(const QString& list, bool groups) {
    setListSetting(list, "groups", groups);
}

void MaterialList::addVolumeColumn(const core::ProjectManager& book, const QString& list,
                                   QList<MaterialColumn>& columns) {
    if (!hasGroups(list) || !book.isSeries()) {
        return;
    }
    const QString part = partColumnOf(list);
    const auto before = std::ranges::find_if(
        std::as_const(columns), [&part](const MaterialColumn& each) { return each.id == part; });
    //: The volume of a series a material of the cover is for, or the whole series. In Polish:
    //: Tom
    columns.insert(before - columns.cbegin(), MaterialColumn{.id = QString::fromLatin1(VOLUME),
                                                             .title = tr("Volume"),
                                                             .shown = true,
                                                             .sortable = true});
}

void MaterialList::setVolumeTexts(MaterialRow& row, const core::ProjectManager& book,
                                  const core::ProjectElement& element) {
    if (!book.isSeries() || !core::VolumeMaterials::isVolumeMaterial(element)) {
        return;
    }
    row.volume = VolumeNames::nameOf(book, element);
    row.volumeOrder = VolumeNames::orderOf(book, element);
    if (!row.volume.isEmpty()) {
        row.texts.insert(QString::fromLatin1(VOLUME), row.volume);
    }
    row.order.insert(QString::fromLatin1(VOLUME), row.volumeOrder);
}

bool MaterialList::ownTabs() {
    return core::SettingsManager::getInstance().get<std::string>(TABS_SETTING, "own") != "one";
}

QString MaterialList::documentKindOf(const QString& format) {
    const QString upper = format.toUpper();
    if (upper == QLatin1String("PDF")) {
        return QStringLiteral("PDF");
    }
    static const QStringList texts{QStringLiteral("DOC"), QStringLiteral("DOCX"),
                                   QStringLiteral("ODT"), QStringLiteral("RTF"),
                                   QStringLiteral("TXT"), QStringLiteral("MD")};
    static const QStringList sheets{QStringLiteral("XLS"), QStringLiteral("XLSX"),
                                    QStringLiteral("ODS"), QStringLiteral("CSV")};
    static const QStringList slides{QStringLiteral("PPT"), QStringLiteral("PPTX"),
                                    QStringLiteral("ODP")};
    if (texts.contains(upper)) {
        //: The kind of a document: Word, OpenDocument, RTF, plain text. In Polish: tekst
        return tr("text");
    }
    if (sheets.contains(upper)) {
        //: The kind of a document. In Polish: arkusz
        return tr("spreadsheet");
    }
    if (slides.contains(upper)) {
        //: The kind of a document. In Polish: prezentacja
        return tr("presentation");
    }
    if (upper == QLatin1String("EPUB")) {
        //: The kind of a document. In Polish: e-book
        return tr("e-book");
    }
    //: The kind of a document of any other format. In Polish: inny
    return tr("other");
}

QString MaterialList::copyTextOf(const core::ProjectManager& book, const QString& elementId) {
    const auto& pm = book;
    const core::ProjectElement* element = pm.findElement(elementId);
    if (element == nullptr) {
        return {};
    }
    const core::KindRef kind = core::ProjectManager::kindOf(*element);
    if (baseKindOf(kind) == QLatin1String(core::MaterialKinds::QUOTE) &&
        !element->description.trimmed().isEmpty()) {
        return element->description.trimmed();
    }
    // The text of a material of the cover; an opinion as the cover prints it
    if (baseKindOf(kind) == QLatin1String(core::MaterialKinds::COVER) &&
        !core::CoverMaterial::isPicture(element->cover.part) &&
        !element->description.trimmed().isEmpty()) {
        return element->cover.part == QLatin1String(core::CoverMaterial::OPINION)
                   ? CoverNames::printedOpinion(element->description, element->cover)
                   : element->description.trimmed();
    }
    if (kind && kind.kind->isMaterial()) {
        if (!element->file.isEmpty()) {
            return pm.filePathOf(*element);
        }
        if (!element->url.isEmpty()) {
            return element->url;
        }
    }
    return element->title;
}

} // namespace kalahari::gui
