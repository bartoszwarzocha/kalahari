// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_type_package.cpp
/// @brief Book type packages: reading booktype.json and the styles file

#include <kalahari/core/book_type_package.h>

#include <kalahari/core/card_package.h>
#include <kalahari/core/kind_package.h>
#include <kalahari/core/kind_words.h>
#include <kalahari/core/package_json.h>
#include <kalahari/core/publishing_texts.h>
#include <kalahari/core/style_package.h>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>

#include <algorithm>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <utility>

namespace kalahari::core {

namespace {

using package_json::addProblem;
using package_json::checkKeys;
using package_json::checkPackageFile;
using package_json::isIdentifier;
using package_json::isWholeNumber;
using package_json::matches;
using package_json::readIcon;
using package_json::readIdList;
using package_json::readJsonObject;
using package_json::readText;

const char* const PLACE_NAMES[] = {"front", "main", "back", "workshop"};

/// Names of the groups of the Workshop, from WorkshopGroup::Libraries on
const char* const WORKSHOP_GROUP_NAMES[] = {"libraries", "resources"};

/// Package ids: "kalahari.novel"
bool isPackageId(const QString& text) {
    return matches(text, "^[a-z][a-z0-9_]*(\\.[a-z][a-z0-9_]*)+$");
}

/// Kinds in the lists of a package: "chapter", or "kalahari.nonfiction:bibliography"
bool isKindName(const QString& text) {
    return KindReference::parse(text).has_value();
}

bool isVersion(const QString& text) {
    return matches(text, "^[0-9]+\\.[0-9]+(\\.[0-9]+)?$");
}

QString toRoman(int number) {
    static const std::pair<int, const char*> NUMERALS[] = {
        {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"}, {50, "L"},
        {40, "XL"},  {10, "X"},   {9, "IX"},  {5, "V"},    {4, "IV"},  {1, "I"}};
    QString roman;
    for (const auto& [value, letters] : NUMERALS) {
        while (number >= value) {
            roman += QLatin1String(letters);
            number -= value;
        }
    }
    return roman;
}


/// What a package is: "id", "version", "role" (a book type or shared kinds and styles), its
/// "name", "description" and "icon", and the packages it "uses"
void readIdentity(const QJsonObject& manifest, BookTypePackage& package, QStringList& problems) {
    package.id = manifest.value(QStringLiteral("id")).toString();
    if (!isPackageId(package.id)) {
        addProblem(problems, QStringLiteral("id"),
                   QStringLiteral("must be lowercase words joined by dots, e.g. "
                                  "\"kalahari.novel\""));
    }

    package.version = manifest.value(QStringLiteral("version")).toString();
    if (!isVersion(package.version)) {
        addProblem(problems, QStringLiteral("version"),
                   QStringLiteral("must be a version such as \"1.0\" or \"1.2.3\""));
    }

    const QString roleName = manifest.value(QStringLiteral("role")).toString();
    if (roleName == QLatin1String("type")) {
        package.role = PackageRole::Type;
    } else if (roleName == QLatin1String("shared")) {
        package.role = PackageRole::Shared;
    } else {
        addProblem(problems, QStringLiteral("role"),
                   QStringLiteral("must be \"type\" (a book type) or \"shared\" (kinds and "
                                  "styles for types)"));
    }

    package.name = readText(manifest.value(QStringLiteral("name")), QStringLiteral("name"), true,
                            problems);
    package.description = readText(manifest.value(QStringLiteral("description")),
                                   QStringLiteral("description"), false, problems);
    package.icon = readIcon(manifest.value(QStringLiteral("icon")), QStringLiteral("icon"),
                            problems);

    package.uses = readIdList(manifest.value(QStringLiteral("uses")), QStringLiteral("uses"),
                              isPackageId, QStringLiteral("package id"), true, problems);
    if (package.uses.contains(package.id)) {
        addProblem(problems, QStringLiteral("uses"), QStringLiteral("a package cannot use itself"));
    }
}

/// The kinds of a package, "kinds" (kind_package::readKind()), and the relations between its
/// kinds of cards, with those that its fields of cards make
void readKinds(const QJsonObject& manifest, BookTypePackage& package, QStringList& problems) {
    const QJsonValue kindsValue = manifest.value(QStringLiteral("kinds"));
    if (!kindsValue.isUndefined() && !kindsValue.isObject()) {
        addProblem(problems, QStringLiteral("kinds"),
                   QStringLiteral("must be an object of kinds by their ids"));
    }
    const QJsonObject kindObject = kindsValue.toObject();
    for (auto it = kindObject.constBegin(); it != kindObject.constEnd(); ++it) {
        if (auto kind = kind_package::readKind(it.key(), it.value(), package.directory, problems)) {
            package.kinds.append(std::move(*kind));
        }
    }
    package.relations = card_package::readRelations(manifest.value(QStringLiteral("relations")),
                                                    QStringLiteral("relations"), problems);
    card_package::checkRelations(package, problems);
}

/// The kinds offered in each part of a book: "front", "main", "back" and "workshop"
void readPartKinds(const QJsonObject& manifest, BookTypePackage& package,
                   QStringList& problems) {
    for (const BookPlace place : BOOK_PLACES) {
        const QString placeName = bookPlaceName(place);
        const QStringList list = readIdList(manifest.value(placeName), placeName, isKindName,
                                            QStringLiteral("kind id"), true, problems);
        switch (place) {
            case BookPlace::Front:
                package.frontKinds = list;
                break;
            case BookPlace::Main:
                package.mainKinds = list;
                break;
            case BookPlace::Back:
                package.backKinds = list;
                break;
            case BookPlace::Workshop:
                package.workshopKinds = list;
                break;
        }
    }
}

/// The main text kind of a book type: "primary"
void readPrimary(const QJsonObject& manifest, BookTypePackage& package, QStringList& problems) {
    const QJsonValue primary = manifest.value(QStringLiteral("primary"));
    if (primary.isUndefined()) {
        if (package.role == PackageRole::Type) {
            addProblem(problems, QStringLiteral("primary"),
                       QStringLiteral("a book type needs its main text kind, e.g. \"chapter\""));
        }
    } else if (!primary.isString() || !isKindName(primary.toString())) {
        addProblem(problems, QStringLiteral("primary"), QStringLiteral("must be a kind id"));
    } else {
        package.primaryKind = primary.toString();
    }
}

/// What a new book of a type starts with: the kinds of its first elements, "start", and
/// whether it shows its parts, "partsLayer"
void readNewBook(const QJsonObject& manifest, BookTypePackage& package, QStringList& problems) {
    package.startKinds = readIdList(manifest.value(QStringLiteral("start")),
                                    QStringLiteral("start"), isKindName,
                                    QStringLiteral("kind id"), false, problems);
    if (package.role == PackageRole::Shared && !package.startKinds.isEmpty()) {
        addProblem(problems, QStringLiteral("start"),
                   QStringLiteral("only a book type has elements to start with"));
    }

    const QJsonValue partsLayer = manifest.value(QStringLiteral("partsLayer"));
    if (partsLayer.isUndefined()) {
        return;
    }
    if (!partsLayer.isBool()) {
        addProblem(problems, QStringLiteral("partsLayer"), QStringLiteral("must be true or false"));
    } else if (package.role == PackageRole::Shared) {
        addProblem(problems, QStringLiteral("partsLayer"),
                   QStringLiteral("only a book type says whether a new book shows its parts"));
    } else {
        package.partsLayer = partsLayer.toBool();
    }
}

}  // namespace

// =============================================================================
// LocalizedText, places, ElementKind
// =============================================================================

QString LocalizedText::text(const QString& language) const {
    QString exact = values.value(language);
    if (!exact.isEmpty()) {
        return exact;
    }
    const qsizetype separator = language.indexOf(QRegularExpression(QStringLiteral("[_-]")));
    if (separator > 0) {
        QString general = values.value(language.left(separator));
        if (!general.isEmpty()) {
            return general;
        }
    }
    return values.value(QStringLiteral("en"));
}

LocalizedText LocalizedText::plain(const QString& text) {
    LocalizedText plain;
    plain.values.insert(QStringLiteral("en"), text);
    return plain;
}

QString bookPlaceName(BookPlace place) {
    return QLatin1String(PLACE_NAMES[static_cast<int>(place)]);
}

std::optional<BookPlace> bookPlaceFromName(const QString& name) {
    for (int i = 0; i < static_cast<int>(std::size(PLACE_NAMES)); ++i) {
        if (name == QLatin1String(PLACE_NAMES[i])) {
            return static_cast<BookPlace>(i);
        }
    }
    return std::nullopt;
}

QString workshopGroupName(WorkshopGroup group) {
    return group == WorkshopGroup::None
               ? QString()
               : QLatin1String(WORKSHOP_GROUP_NAMES[static_cast<int>(group) - 1]);
}

std::optional<WorkshopGroup> workshopGroupFromName(const QString& name) {
    for (int i = 0; i < static_cast<int>(std::size(WORKSHOP_GROUP_NAMES)); ++i) {
        if (name == QLatin1String(WORKSHOP_GROUP_NAMES[i])) {
            return static_cast<WorkshopGroup>(i + 1);
        }
    }
    return std::nullopt;
}

std::optional<KindReference> KindReference::parse(const QString& text) {
    const qsizetype separator = text.indexOf(QLatin1Char(':'));
    KindReference reference;
    if (separator >= 0) {
        reference.packageId = text.left(separator);
        if (!isPackageId(reference.packageId)) {
            return std::nullopt;
        }
    }
    reference.kindId = text.mid(separator + 1);
    if (!isIdentifier(reference.kindId)) {
        return std::nullopt;
    }
    return reference;
}

QString KindReference::toString() const {
    return packageId.isEmpty() ? kindId : packageId + QLatin1Char(':') + kindId;
}

const CardFieldChoice* CardField::choice(const QString& choiceId) const {
    const auto found =
        std::find_if(choices.cbegin(), choices.cend(),
                     [&choiceId](const CardFieldChoice& each) { return each.id == choiceId; });
    return found == choices.cend() ? nullptr : &*found;
}

QString CardField::typeName(CardFieldType type) {
    switch (type) {
    case CardFieldType::LongText:
        return QStringLiteral("longText");
    case CardFieldType::Choice:
        return QStringLiteral("choice");
    case CardFieldType::Card:
        return QStringLiteral("card");
    case CardFieldType::Text:
        break;
    }
    return QStringLiteral("text");
}

std::optional<CardFieldType> CardField::typeFromName(const QString& name) {
    for (const CardFieldType type : {CardFieldType::Text, CardFieldType::LongText,
                                     CardFieldType::Choice, CardFieldType::Card}) {
        if (name == typeName(type)) {
            return type;
        }
    }
    return std::nullopt;
}

const CardField* ElementKind::field(const QString& fieldId) const {
    const auto found = std::find_if(fields.cbegin(), fields.cend(),
                                    [&fieldId](const CardField& each) { return each.id == fieldId; });
    return found == fields.cend() ? nullptr : &*found;
}

const CardField* ElementKind::subtitleField() const {
    const auto found = std::find_if(fields.cbegin(), fields.cend(),
                                    [](const CardField& each) { return each.subtitle; });
    return found == fields.cend() ? nullptr : &*found;
}

bool ElementKind::allows(BookPlace place) const {
    return places.contains(bookPlaceName(place));
}

bool ElementKind::allowsInside(const QString& groupKindId) const {
    return !bookPlaceFromName(groupKindId) && places.contains(groupKindId);
}

QString ElementKind::defaultTitle(const QString& language, int number) const {
    QString text = title.isEmpty() ? name.text(language) : title.text(language);
    if (text.contains(QStringLiteral("%n"))) {
        const bool roman = numbering == TitleNumbering::Roman && number >= 1 && number <= 3999;
        text.replace(QStringLiteral("%n"), roman ? toRoman(number) : QString::number(number));
    }
    return text;
}

KindWords ElementKind::wordsIn(const QString& language) const {
    KindWords result;
    const qsizetype separator = language.indexOf(QRegularExpression(QStringLiteral("[_-]")));
    if (const auto exact = words.constFind(language); exact != words.constEnd()) {
        result = exact.value();
    } else if (const auto general = words.constFind(language.left(separator));
               separator > 0 && general != words.constEnd()) {
        result = general.value();
    }

    // A name in the middle of a sentence starts with a small letter, unless it starts with
    // capitals ("TV episode")
    const auto inSentence = [](const QString& noun) {
        if (noun.size() > 1 && noun.at(1).isUpper()) {
            return noun;
        }
        return noun.left(1).toLower() + noun.mid(1);
    };
    const QString singular = QStringLiteral("singular");
    const QString pluralForm = QStringLiteral("plural");
    if (!result.forms.contains(singular)) {
        result.forms.insert(singular, inSentence(name.text(language)));
    }
    if (!result.forms.contains(pluralForm)) {
        result.forms.insert(pluralForm, inSentence(plural.text(language)));
    }
    return result;
}

// =============================================================================
// BookTypePackage
// =============================================================================

const ElementKind* BookTypePackage::ownKind(const QString& kindId) const {
    const auto it = std::find_if(kinds.cbegin(), kinds.cend(),
                                 [&kindId](const ElementKind& kind) { return kind.id == kindId; });
    return it == kinds.cend() ? nullptr : &*it;
}

const QStringList& BookTypePackage::kindsIn(BookPlace place) const {
    switch (place) {
        case BookPlace::Front:
            return frontKinds;
        case BookPlace::Main:
            return mainKinds;
        case BookPlace::Back:
            return backKinds;
        case BookPlace::Workshop:
            return workshopKinds;
    }
    return mainKinds;
}

QStringList BookTypePackage::requiredPackages() const {
    QStringList ids;
    const auto add = [this, &ids](const QString& packageId) {
        if (!packageId.isEmpty() && packageId != id && !ids.contains(packageId)) {
            ids.append(packageId);
        }
    };
    const auto addNamed = [&add](const QString& kindName) {
        if (const std::optional<KindReference> reference = KindReference::parse(kindName)) {
            add(reference->packageId);
        }
    };
    for (const QString& usedId : uses) {
        add(usedId);
    }
    for (const BookPlace place : BOOK_PLACES) {
        for (const QString& kindName : kindsIn(place)) {
            addNamed(kindName);
        }
    }
    addNamed(primaryKind);
    for (const QString& kindName : startKinds) {
        addNamed(kindName);
    }
    return ids;
}

std::optional<BookTypePackage> BookTypePackage::read(const QString& directory,
                                                     QStringList& problems) {
    const qsizetype problemsBefore = problems.size();
    const QDir folder(directory);
    const QString manifestFile = QString::fromLatin1(MANIFEST_FILE);
    const auto manifest = readJsonObject(folder.filePath(manifestFile), manifestFile, problems);
    if (!manifest) {
        return std::nullopt;
    }

    // The format first: another format may have other keys
    const QJsonValue format = manifest->value(QStringLiteral("format"));
    if (!isWholeNumber(format) || format.toInt() != FORMAT) {
        addProblem(problems, QStringLiteral("format"),
                   QStringLiteral("must be %1, the format this version of Kalahari reads")
                       .arg(FORMAT));
        return std::nullopt;
    }
    checkKeys(*manifest, manifestFile,
              {"format", "id", "version", "role", "name", "description", "icon", "uses", "kinds",
               "relations", "front", "main", "back", "workshop", "primary", "start", "partsLayer",
               "styles", "publishingTemplates"},
              problems);

    BookTypePackage package;
    package.directory = folder.absolutePath();
    readIdentity(*manifest, package, problems);
    readKinds(*manifest, package, problems);
    readPartKinds(*manifest, package, problems);
    readPrimary(*manifest, package, problems);
    readNewBook(*manifest, package, problems);

    const QJsonValue styles = manifest->value(QStringLiteral("styles"));
    if (!styles.isUndefined() && checkPackageFile(package.directory, styles,
                                                  QStringLiteral(".json"),
                                                  QStringLiteral("styles"), problems)) {
        package.stylesFile = styles.toString();
        style_package::readStyles(package, problems);
    }

    package.publishingTemplates = PublishingTemplate::listFromPackageJson(
        manifest->value(QStringLiteral("publishingTemplates")), package.id, problems);

    if (problems.size() > problemsBefore) {
        return std::nullopt;
    }
    return package;
}

bool BookTypePackage::isId(const QString& text) {
    return isPackageId(text);
}

}  // namespace kalahari::core
