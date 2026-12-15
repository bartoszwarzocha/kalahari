// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader_package.cpp
/// @brief Import of a Word document (DOCX): its package, the elements of its parts, their
///        relationships and the document's properties

#include <kalahari/core/unicode_paths.h>
#include <kalahari/editor/book_import.h>
#include <kalahari/editor/detail/docx_reader_internal.h>

#include <zip.h>

#include <QByteArray>
#include <QChar>
#include <QLatin1Char>
#include <QLatin1String>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QXmlStreamAttribute>
#include <QXmlStreamReader>

#include <algorithm>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::editor::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

constexpr auto W_MAIN = "http://schemas.openxmlformats.org/wordprocessingml/2006/main"_L1;
constexpr auto W_STRICT = "http://purl.oclc.org/ooxml/wordprocessingml/main"_L1;
constexpr auto R_MAIN = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"_L1;
constexpr auto R_STRICT = "http://purl.oclc.org/ooxml/officeDocument/relationships"_L1;

/// The largest part of the package the reader takes, in bytes
constexpr zip_uint64_t MAX_PART_BYTES = 1024ULL * 1024ULL * 1024ULL;

/// The children of @p node on top of @p pending, the first on top
void pushChildren(const Node& node, std::vector<const Node*>& pending) {
    for (const Node& child : std::views::reverse(node.children)) {
        pending.push_back(&child);
    }
}

/// The folder of a part ("word" for "word/document.xml")
QString folderOf(const QString& part) {
    const qsizetype slash = part.lastIndexOf(QLatin1Char('/'));
    return slash < 0 ? QString() : part.left(slash);
}

/// The part of the relationships of a part ("word/_rels/document.xml.rels")
QString relationshipsPartOf(const QString& part) {
    const QString folder = folderOf(part);
    const QString name = part.mid(folder.isEmpty() ? 0 : folder.size() + 1);
    const QString prefix = folder.isEmpty() ? QString() : folder + QLatin1Char('/');
    return prefix + QStringLiteral("_rels/") + name + QStringLiteral(".rels");
}

/// A target of a relationship in @p folder as a part of the package: its "." and ".." gone
QString partOfTarget(const QString& folder, const QString& target) {
    QStringList parts;
    if (!target.startsWith(QLatin1Char('/'))) {
        parts = folder.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    }
    for (const QString& segment : target.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (segment == QLatin1String("..") && !parts.isEmpty()) {
            parts.removeLast();
        } else if (segment != QLatin1String(".") && segment != QLatin1String("..")) {
            parts << segment;
        }
    }
    return parts.join(QLatin1Char('/'));
}

/// A part read into its elements; std::nullopt when it is not XML
std::optional<Node> parseXml(const QByteArray& data) {
    QXmlStreamReader reader(data);
    Node root;
    std::vector<Node*> path{&root};
    while (!reader.atEnd()) {
        switch (reader.readNext()) {
            case QXmlStreamReader::StartElement: {
                Node& node = path.back()->children.emplace_back();
                node.name = reader.name().toString();
                node.ns = reader.namespaceUri().toString();
                node.attributes = reader.attributes();
                path.push_back(&node);
                break;
            }
            case QXmlStreamReader::EndElement:
                path.pop_back();
                break;
            case QXmlStreamReader::Characters:
                path.back()->text += reader.text();
                break;
            default:
                break;
        }
    }
    if (reader.hasError() || root.children.empty()) {
        return std::nullopt;
    }
    return std::move(root.children.front());
}

}  // namespace

// =============================================================================
// The elements of a part
// =============================================================================

bool Node::is(QLatin1StringView local) const {
    return name == local;
}

QString Node::attr(QLatin1StringView local) const {
    for (const QXmlStreamAttribute& attribute : attributes) {
        if (attribute.name() == local) {
            const QStringView uri = attribute.namespaceUri();
            if (uri.isEmpty() || uri == W_MAIN || uri == W_STRICT) {
                return attribute.value().toString();
            }
        }
    }
    return {};
}

bool Node::hasAttr(QLatin1StringView local) const {
    return std::ranges::any_of(attributes, [local](const QXmlStreamAttribute& attribute) {
        return attribute.name() == local;
    });
}

QString Node::relationship(QLatin1StringView local) const {
    for (const QXmlStreamAttribute& attribute : attributes) {
        if (attribute.name() == local &&
            (attribute.namespaceUri() == R_MAIN || attribute.namespaceUri() == R_STRICT)) {
            return attribute.value().toString();
        }
    }
    return {};
}

QString Node::attrIn(QLatin1StringView uri, QLatin1StringView local) const {
    return attributes.value(uri, local).toString();
}

const Node* Node::child(QLatin1StringView local) const {
    const auto found =
        std::ranges::find_if(children, [local](const Node& node) { return node.name == local; });
    return found == children.end() ? nullptr : &*found;
}

const Node* Node::find(QLatin1StringView local) const {
    std::vector<const Node*> pending;
    pushChildren(*this, pending);
    while (!pending.empty()) {
        const Node* node = pending.back();
        pending.pop_back();
        if (node->name == local) {
            return node;
        }
        pushChildren(*node, pending);
    }
    return nullptr;
}

QString Node::value(QLatin1StringView local) const {
    const Node* node = child(local);
    return node != nullptr ? node->attr("val"_L1) : QString();
}

std::vector<const Node*> descendantsOf(const Node& node, NodeTest into) {
    std::vector<const Node*> result;
    std::vector<const Node*> pending;
    pushChildren(node, pending);
    while (!pending.empty()) {
        const Node* next = pending.back();
        pending.pop_back();
        result.push_back(next);
        if (into(*next)) {
            pushChildren(*next, pending);
        }
    }
    return result;
}

std::vector<const Node*> elementsOf(const Node& node, QLatin1StringView name, NodeTest into) {
    std::vector<const Node*> elements = descendantsOf(node, into);
    std::erase_if(elements, [name](const Node* element) { return !element->is(name); });
    return elements;
}

std::vector<const Node*> runContentOf(const Node& run) {
    std::vector<const Node*> content;
    std::vector<const Node*> pending;
    pushChildren(run, pending);
    while (!pending.empty()) {
        const Node* node = pending.back();
        pending.pop_back();
        if (!node->is("AlternateContent"_L1)) {
            content.push_back(node);
        } else if (const Node* choice = node->child("Choice"_L1)) {
            pushChildren(*choice, pending);
        }
    }
    return content;
}

bool isOn(const Node* node) {
    if (node == nullptr) {
        return false;
    }
    const QString value = node->attr("val"_L1).toLower();
    return value.isEmpty() || (value != QLatin1String("0") && value != QLatin1String("false") &&
                               value != QLatin1String("off") && value != QLatin1String("none"));
}

std::optional<bool> switchOf(const Node* node) {
    return node != nullptr ? std::optional<bool>(isOn(node)) : std::nullopt;
}

std::optional<double> numberOf(const QString& text) {
    bool ok = false;
    const double value = text.toDouble(&ok);
    return ok ? std::optional<double>(value) : std::nullopt;
}

// =============================================================================
// The package
// =============================================================================

Package::~Package() {
    if (m_zip != nullptr) {
        zip_discard(m_zip);
    }
}

bool Package::open(const QString& path) {
    int error = 0;
    m_zip = core::openZipFile(core::pathOfText(path.toStdString()), ZIP_RDONLY, &error);
    return m_zip != nullptr;
}

std::optional<QByteArray> Package::read(const QString& name) const {
    const QByteArray utf8 = name.toUtf8();
    const zip_int64_t index =
        name.isEmpty() ? -1 : zip_name_locate(m_zip, utf8.constData(), ZIP_FL_NOCASE);
    if (index < 0) {
        return std::nullopt;
    }
    zip_stat_t stat;
    zip_stat_init(&stat);
    if (zip_stat_index(m_zip, static_cast<zip_uint64_t>(index), 0, &stat) != 0 ||
        (stat.valid & ZIP_STAT_SIZE) == 0 || stat.size > MAX_PART_BYTES) {
        return std::nullopt;
    }
    zip_file_t* file = zip_fopen_index(m_zip, static_cast<zip_uint64_t>(index), 0);
    if (file == nullptr) {
        return std::nullopt;
    }
    QByteArray data(static_cast<qsizetype>(stat.size), Qt::Uninitialized);
    const zip_int64_t read = zip_fread(file, data.data(), stat.size);
    zip_fclose(file);
    if (read < 0 || std::cmp_not_equal(read, stat.size)) {
        return std::nullopt;
    }
    return data;
}

std::optional<Node> Package::readXml(const QString& name) const {
    const std::optional<QByteArray> data = read(name);
    return data ? parseXml(*data) : std::nullopt;
}

// =============================================================================
// Relationships and properties
// =============================================================================

Relationships relationshipsOf(const Package& package, const QString& part) {
    Relationships result;
    const std::optional<Node> rels = package.readXml(relationshipsPartOf(part));
    if (!rels) {
        return result;
    }
    const QString folder = folderOf(part);
    for (const Node& node : rels->children) {
        if (!node.is("Relationship"_L1)) {
            continue;
        }
        Relationship relationship;
        relationship.type = node.attr("Type"_L1);
        relationship.external =
            node.attr("TargetMode"_L1).compare(QLatin1String("External"), Qt::CaseInsensitive) == 0;
        relationship.target = relationship.external ? node.attr("Target"_L1)
                                                    : partOfTarget(folder, node.attr("Target"_L1));
        result.insert(node.attr("Id"_L1), relationship);
    }
    return result;
}

QString targetOfType(const Relationships& rels, QLatin1StringView typeEnd) {
    for (const Relationship& relationship : rels) {
        if (!relationship.external && relationship.type.endsWith(typeEnd)) {
            return relationship.target;
        }
    }
    return {};
}

QString partOfType(const Relationships& rels, QLatin1StringView typeEnd, const QString& fallback) {
    const QString part = targetOfType(rels, typeEnd);
    return part.isEmpty() ? fallback : part;
}

void readProperties(const Package& package, const Relationships& packageRels,
                    ImportDocument& document) {
    const QString corePart =
        partOfType(packageRels, "/core-properties"_L1, QStringLiteral("docProps/core.xml"));
    if (const std::optional<Node> core = package.readXml(corePart)) {
        for (const Node& node : core->children) {
            if (node.is("title"_L1)) {
                document.title = node.text.trimmed();
            } else if (node.is("creator"_L1)) {
                document.author = node.text.trimmed();
            } else if (node.is("language"_L1)) {
                document.language = node.text.trimmed().section(QLatin1Char('-'), 0, 0).toLower();
            }
        }
    }
    const QString appPart =
        partOfType(packageRels, "/extended-properties"_L1, QStringLiteral("docProps/app.xml"));
    const std::optional<Node> app = package.readXml(appPart);
    if (const Node* application = app ? app->child("Application"_L1) : nullptr) {
        document.fromKalahari = application->text.trimmed() == QLatin1String("Kalahari");
    }
}

}  // namespace kalahari::editor::docx
