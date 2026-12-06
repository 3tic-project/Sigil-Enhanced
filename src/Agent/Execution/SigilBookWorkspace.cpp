/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#include "Agent/Execution/SigilBookWorkspace.h"

#include "PluginEngineering/PluginProject.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QThread>
#include <QUuid>
#include <QXmlStreamReader>

#include "Agent/Execution/ContentOps.h"
#include "Agent/Execution/PatchRange.h"
#include "Agent/Execution/ResourceMutations.h"
#include "BookManipulation/Book.h"
#include "BookManipulation/FolderKeeper.h"
#include "BookManipulation/NcxNavigation.h"
#include "ResourceObjects/NavProcessor.h"
#include "PluginAPI/PluginSessionManager.h"
#include "SourceUpdates/UniversalUpdates.h"
#include "ResourceObjects/CSSResource.h"
#include "ResourceObjects/FontResource.h"
#include "ResourceObjects/HTMLResource.h"
#include "ResourceObjects/NCXResource.h"
#include "ResourceObjects/OPFResource.h"
#include "ResourceObjects/Resource.h"
#include "ResourceObjects/TextResource.h"
#include "Misc/Utility.h"

namespace SigilAgent
{

namespace
{

const int kMaxFragment = 8192;
const int kMaxSummaryTitle = 512;
const int kMaxSummaryLanguage = 128;
const int kMaxSummaryEpubVersion = 64;

QString sha256Text(const QString &text)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex());
}

TocEditTree tocTreeFromRootEntry(const TOCModel::TOCEntry &root_entry)
{
    TocEditTree tree;
    tree.rootId = 0;
    TocEditNode root;
    root.id = 0;
    root.parentId = 0;
    tree.nodes.insert(0, root);
    struct Pending {
        TOCModel::TOCEntry entry;
        TocNodeId parentId = 0;
    };
    QList<Pending> pending;
    for (auto it = root_entry.children.crbegin(); it != root_entry.children.crend(); ++it) {
        pending.append({*it, tree.rootId});
    }
    TocNodeId next_id = 1;
    while (!pending.isEmpty()) {
        const Pending current = pending.takeLast();
        TocEditNode node;
        node.id = next_id++;
        node.parentId = current.parentId;
        node.label = current.entry.text;
        node.target = current.entry.target;
        tree.nodes.insert(node.id, node);
        tree.nodes[current.parentId].children.append(node.id);
        for (auto it = current.entry.children.crbegin();
             it != current.entry.children.crend(); ++it) {
            pending.append({*it, node.id});
        }
    }
    return tree;
}

QString tocBookTarget(const QString &href, const TextResource *resource)
{
    if (!resource || href.contains(QLatin1Char(':'))) return href;
    const QStringList pieces = href.split(QLatin1Char('#'), Qt::KeepEmptyParts);
    const QString decoded = Utility::URLDecodePath(pieces.value(0));
    const QString fragment = pieces.size() > 1 ? pieces.at(1) : QString();
    const QString path = decoded.isEmpty() || decoded == QLatin1String("./")
        ? resource->GetRelativePath()
        : Utility::buildBookPath(decoded, resource->GetFolder());
    QString target = Utility::URLEncodePath(path);
    if (!fragment.isEmpty()) target += QLatin1Char('#') + fragment;
    return target;
}

TocEditTree tocTreeFromNcx(const NcxNavigation &navigation,
                           const NCXResource *resource)
{
    TocEditTree tree;
    tree.rootId = 0;
    TocEditNode root;
    root.id = 0;
    root.parentId = 0;
    tree.nodes.insert(0, root);
    QList<TocNodeId> last_at_level;
    TocNodeId next_id = 1;
    for (const NcxNavPoint &point : navigation.toc) {
        if (point.level < 1 || point.level > last_at_level.size() + 1) {
            return TocEditTree();
        }
        const TocNodeId parent = point.level == 1 ? tree.rootId
                                                   : last_at_level.at(point.level - 2);
        TocEditNode node;
        node.id = next_id++;
        node.parentId = parent;
        node.label = point.label;
        node.target = tocBookTarget(point.src, resource);
        tree.nodes.insert(node.id, node);
        tree.nodes[parent].children.append(node.id);
        while (last_at_level.size() >= point.level) last_at_level.removeLast();
        last_at_level.append(node.id);
    }
    return tree;
}

const QStringList &editableMetadataFields()
{
    static const QStringList fields {
        QStringLiteral("title"), QStringLiteral("language"),
        QStringLiteral("creator"), QStringLiteral("contributor"),
        QStringLiteral("publisher"), QStringLiteral("description"),
        QStringLiteral("subject"), QStringLiteral("date"),
        QStringLiteral("identifier"), QStringLiteral("rights"),
        QStringLiteral("source"), QStringLiteral("coverage"),
        QStringLiteral("type"), QStringLiteral("format"),
        QStringLiteral("relation")
    };
    return fields;
}

} // namespace

SigilBookWorkspace::SigilBookWorkspace() :
    m_bookSessionId(QUuid::createUuid().toString(QUuid::WithoutBraces))
{
}

SigilBookWorkspace::~SigilBookWorkspace() = default;

PluginEngineering::ProjectStore &SigilBookWorkspace::pluginProjects()
{
    if (!m_pluginProjects) {
        m_pluginProjects = std::make_unique<PluginEngineering::ProjectStore>(
            m_book ? m_book->GetFolderKeeper()->GetFullPathToMainFolder() : QString());
    }
    return *m_pluginProjects;
}

PluginSessionManager *SigilBookWorkspace::pluginSessionManager() const
{
    return m_pluginSessions;
}

void SigilBookWorkspace::setBook(QSharedPointer<Book> book)
{
    m_pluginProjects.reset();
    if (m_transaction) {
        m_transaction->Clear();
        m_transaction.reset();
    }
    m_book = book;
    m_bookSessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_tracked.clear();
    m_checkpoints.clear();
    m_hasStagedMetadata = false;
    m_stagedMetadata = QJsonObject();
    m_stagedMetadataRemove.clear();
    m_stagedRemovals.clear();
    m_hasStagedSpine = false;
    m_stagedSpine.clear();
    m_hasStagedToc = false;
    m_stagedToc = QJsonArray();
    m_hasStagedTocHierarchy = false;
    m_stagedTocBefore = TocEditTree();
    m_stagedTocAfter = TocEditTree();
    m_transactionPackageResourceId.clear();
    m_transactionPackageSource.clear();
    m_transactionTocResourceId.clear();
    m_transactionTocSource.clear();
    m_transactionHierarchyTocResourceId.clear();
    m_transactionHierarchyTocSource.clear();
    m_revision = 1;
}

void SigilBookWorkspace::setPluginSessionManager(PluginSessionManager *manager)
{
    m_pluginSessions = manager;
}

QSharedPointer<Book> SigilBookWorkspace::book() const
{
    return m_book;
}

BookOpResult SigilBookWorkspace::invokeOp(const std::function<BookOpResult()> &fn) const
{
    if (!m_book) return BookOpResult::error(QStringLiteral("NO_BOOK"), QStringLiteral("No book is open"));
    if (QThread::currentThread() == m_book->thread()) return fn();
    BookOpResult result;
    QMetaObject::invokeMethod(m_book.data(), [&result, &fn]() { result = fn(); },
                              Qt::BlockingQueuedConnection);
    return result;
}

QJsonObject SigilBookWorkspace::invokeJson(const std::function<QJsonObject()> &fn) const
{
    if (!m_book) return QJsonObject();
    if (QThread::currentThread() == m_book->thread()) return fn();
    QJsonObject result;
    QMetaObject::invokeMethod(m_book.data(), [&result, &fn]() { result = fn(); },
                              Qt::BlockingQueuedConnection);
    return result;
}

QJsonArray SigilBookWorkspace::invokeArray(const std::function<QJsonArray()> &fn) const
{
    if (!m_book) return QJsonArray();
    if (QThread::currentThread() == m_book->thread()) return fn();
    QJsonArray result;
    QMetaObject::invokeMethod(m_book.data(), [&result, &fn]() { result = fn(); },
                              Qt::BlockingQueuedConnection);
    return result;
}

QString SigilBookWorkspace::invokeString(const std::function<QString()> &fn) const
{
    if (!m_book) return QString();
    if (QThread::currentThread() == m_book->thread()) return fn();
    QString result;
    QMetaObject::invokeMethod(m_book.data(), [&result, &fn]() { result = fn(); },
                              Qt::BlockingQueuedConnection);
    return result;
}

Resource *SigilBookWorkspace::findResource(const QString &id_or_path) const
{
    if (!m_book) return nullptr;
    FolderKeeper *keeper = m_book->GetFolderKeeper();
    Resource *by_id = keeper->GetResourceByIdentifier(id_or_path);
    if (by_id) return by_id;
    return keeper->GetResourceByBookPathNoThrow(id_or_path);
}

TextResource *SigilBookWorkspace::textResource(const QString &id_or_path) const
{
    return qobject_cast<TextResource *>(findResource(id_or_path));
}

QString SigilBookWorkspace::liveText(TextResource *resource) const
{
    if (!resource) return QString();
    // Misc text resources can remain unloaded until opened in a tab. Do not
    // reload a resource that was already loaded and intentionally edited empty.
    if (!resource->IsLoaded()) resource->InitialLoad();
    return resource->GetText();
}

QString SigilBookWorkspace::currentText(TextResource *resource) const
{
    if (!resource) return QString();
    const QString live = liveText(resource);
    if (!m_transaction) return live;
    quint64 ignored = 0;
    return m_transaction->ReadText(resource->GetIdentifier(), live, trackedRevision(resource), &ignored);
}

TextResource *SigilBookWorkspace::primaryTocResource() const
{
    if (!m_book) return nullptr;
    const OPFResource *opf = m_book->GetConstOPF();
    if (!opf) return nullptr;
    if (opf->GetEpubVersion().startsWith(QLatin1Char('3'))) {
        return m_book->GetOPF()->GetNavResource();
    }
    return m_book->GetNCX();
}

QString SigilBookWorkspace::kindOf(Resource *resource) const
{
    if (!resource) return QStringLiteral("other");
    switch (resource->Type()) {
        case Resource::HTMLResourceType: return QStringLiteral("xhtml");
        case Resource::CSSResourceType: return QStringLiteral("css");
        case Resource::FontResourceType: return QStringLiteral("font");
        case Resource::ImageResourceType:
        case Resource::SVGResourceType: return QStringLiteral("image");
        case Resource::MiscTextResourceType: return QStringLiteral("text");
        case Resource::OPFResourceType: return QStringLiteral("opf");
        case Resource::NCXResourceType: return QStringLiteral("ncx");
        default: return QStringLiteral("other");
    }
}

quint64 SigilBookWorkspace::trackedRevision(Resource *resource) const
{
    if (!resource) return 0;
    const QString id = resource->GetIdentifier();
    TextResource *text = qobject_cast<TextResource *>(resource);
    const QString live = text ? liveText(text) : QString();
    TrackedResource &tracked = m_tracked[id];
    if (tracked.initialized && text && tracked.lastText != live) {
        tracked.revision += 1;
    }
    if (text) {
        tracked.lastText = live;
        tracked.initialized = true;
    }
    if (tracked.revision == 0) tracked.revision = 1;
    return tracked.revision;
}

void SigilBookWorkspace::noteText(Resource *resource, const QString &text) const
{
    if (!resource) return;
    TrackedResource &tracked = m_tracked[resource->GetIdentifier()];
    tracked.lastText = text;
    tracked.initialized = true;
    tracked.revision += 1;
}

QJsonObject SigilBookWorkspace::resourceJson(Resource *resource) const
{
    if (!resource) return QJsonObject();
    TextResource *text = qobject_cast<TextResource *>(resource);
    QString path = resource->GetRelativePath();
    if (m_transaction) {
        for (const PluginApi::StagedResourceRelocation &reloc : m_transaction->Relocations()) {
            if (reloc.resourceId == resource->GetIdentifier()) path = reloc.targetBookPath;
        }
    }
    return QJsonObject {
        { QStringLiteral("resource_id"), resource->GetIdentifier() },
        { QStringLiteral("book_path"), path },
        { QStringLiteral("media_type"), resource->GetMediaType() },
        { QStringLiteral("kind"), kindOf(resource) },
        { QStringLiteral("is_nav"), m_book && resource == m_book->GetOPF()->GetNavResource() },
        { QStringLiteral("revision"), static_cast<qint64>(trackedRevision(resource)) },
        { QStringLiteral("text_length"), text ? liveText(text).size() : 0 }
    };
}

QStringList SigilBookWorkspace::extractFontFamilies(const QString &css) const
{
    QStringList families;
    QRegularExpression face(QStringLiteral("font-family\\s*:\\s*([^;}{]+)"));
    auto it = face.globalMatch(css);
    while (it.hasNext()) {
        const QStringList parts = it.next().captured(1).split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (QString part : parts) {
            part = part.trimmed();
            if (part.startsWith(QLatin1Char('"')) || part.startsWith(QLatin1Char('\''))) part = part.mid(1);
            if (part.endsWith(QLatin1Char('"')) || part.endsWith(QLatin1Char('\''))) part.chop(1);
            part = part.trimmed();
            if (!part.isEmpty() && !families.contains(part)) families.append(part);
        }
    }
    return families;
}

quint64 SigilBookWorkspace::revision() const
{
    return m_revision;
}

QString SigilBookWorkspace::bookSessionId() const
{
    return m_bookSessionId;
}

QJsonObject SigilBookWorkspace::summary() const
{
    return invokeJson([this]() {
        int xhtml = 0, css = 0, fonts = 0, images = 0, text = 0;
        const QList<Resource *> resources = m_book->GetFolderKeeper()
            ->GetResourceList();
        for (Resource *resource : resources) {
            const QString kind = kindOf(resource);
            if (kind == QLatin1String("xhtml")) ++xhtml;
            else if (kind == QLatin1String("css")) ++css;
            else if (kind == QLatin1String("font")) ++fonts;
            else if (kind == QLatin1String("image")) ++images;
            else if (kind == QLatin1String("text")) ++text;
        }
        QString title;
        QString language;
        OPFResource *opf = m_book->GetOPF();
        if (opf) {
            for (const MetaEntry &entry : m_book->GetMetadata()) {
                if (entry.m_name.endsWith(QLatin1String("title")) && title.isEmpty()) title = entry.m_content;
                if (entry.m_name.endsWith(QLatin1String("language")) && language.isEmpty()) language = entry.m_content;
            }
        }
        const QString epub_version = opf ? opf->GetEpubVersion() : QString();
        const int spine_count = opf ? opf->GetSpineOrderBookPaths().size() : 0;
        int toc_count = 0;
        if (opf) {
            if (HTMLResource *nav = opf->GetNavResource()) {
                toc_count = NavProcessor(nav).GetTOC().size();
            }
            if (toc_count == 0) {
                if (NCXResource *ncx = m_book->GetNCX()) {
                    toc_count = NcxNavigation::parse(ncx->GetText()).toc.size();
                }
            }
        }
        return QJsonObject {
            { QStringLiteral("book_session_id"), m_bookSessionId },
            { QStringLiteral("book_revision"), static_cast<qint64>(m_revision) },
            { QStringLiteral("epub_version"),
              epub_version.left(kMaxSummaryEpubVersion) },
            { QStringLiteral("epub_version_length"), epub_version.size() },
            { QStringLiteral("epub_version_truncated"),
              epub_version.size() > kMaxSummaryEpubVersion },
            { QStringLiteral("title"), title.left(kMaxSummaryTitle) },
            { QStringLiteral("title_length"), title.size() },
            { QStringLiteral("title_truncated"),
              title.size() > kMaxSummaryTitle },
            { QStringLiteral("language"),
              language.left(kMaxSummaryLanguage) },
            { QStringLiteral("language_length"), language.size() },
            { QStringLiteral("language_truncated"),
              language.size() > kMaxSummaryLanguage },
            { QStringLiteral("spine_count"), spine_count },
            { QStringLiteral("toc_count"), toc_count },
            { QStringLiteral("resources"), QJsonObject {
                { QStringLiteral("xhtml"), xhtml },
                { QStringLiteral("css"), css },
                { QStringLiteral("fonts"), fonts },
                { QStringLiteral("images"), images },
                { QStringLiteral("text"), text },
                { QStringLiteral("total"), resources.size() }
            } }
        };
    });
}

QJsonArray SigilBookWorkspace::resources() const
{
    return invokeArray([this]() {
        QJsonArray array;
        for (Resource *resource : m_book->GetFolderKeeper()->GetResourceList()) {
            array.append(resourceJson(resource));
        }
        return array;
    });
}

QJsonArray SigilBookWorkspace::spine() const
{
    return invokeArray([this]() {
        QJsonArray array;
        const QStringList paths = m_book->GetOPF()->GetSpineOrderBookPaths();
        int index = 0;
        for (const QString &path : paths) {
            Resource *resource = m_book->GetFolderKeeper()->GetResourceByBookPathNoThrow(path);
            QJsonObject item {
                { QStringLiteral("index"), index++ },
                { QStringLiteral("book_path"), path }
            };
            if (resource) {
                item.insert(QStringLiteral("resource_id"), resource->GetIdentifier());
                item.insert(QStringLiteral("media_type"), resource->GetMediaType());
            }
            array.append(item);
        }
        return array;
    });
}

QJsonArray SigilBookWorkspace::toc() const
{
    return invokeArray([this]() {
        QJsonArray array;
        HTMLResource *nav = m_book->GetOPF()->GetNavResource();
        if (nav) {
            const QList<NavTOCEntry> entries = NavProcessor(nav).GetTOC();
            for (const NavTOCEntry &entry : entries) {
                array.append(QJsonObject {
                    { QStringLiteral("label"), entry.title },
                    { QStringLiteral("href"), entry.href },
                    { QStringLiteral("level"), entry.lvl }
                });
            }
            if (!array.isEmpty()) return array;
        }
        NCXResource *ncx = m_book->GetNCX();
        if (ncx) {
            const NcxNavigation parsed = NcxNavigation::parse(ncx->GetText());
            for (const NcxNavPoint &point : parsed.toc) {
                array.append(QJsonObject {
                    { QStringLiteral("label"), point.label },
                    { QStringLiteral("href"), point.src },
                    { QStringLiteral("level"), point.level }
                });
            }
        }
        return array;
    });
}

TocEditTree SigilBookWorkspace::tocHierarchy() const
{
    if (!m_book) return TocEditTree();
    if (QThread::currentThread() == m_book->thread()) {
        const OPFResource *opf = m_book->GetConstOPF();
        if (!opf) return TocEditTree();
        if (opf->GetEpubVersion().startsWith(QLatin1Char('3'))) {
            if (HTMLResource *nav = m_book->GetOPF()->GetNavResource()) {
                return tocTreeFromRootEntry(NavProcessor(nav).GetRootTOCEntry());
            }
            return TocEditTree();
        }
        if (NCXResource *ncx = m_book->GetNCX()) {
            return tocTreeFromNcx(NcxNavigation::parse(ncx->GetText()), ncx);
        }
        return TocEditTree();
    }
    TocEditTree result;
    QMetaObject::invokeMethod(m_book.data(), [this, &result]() {
        const OPFResource *opf = m_book->GetConstOPF();
        if (!opf) return;
        if (opf->GetEpubVersion().startsWith(QLatin1Char('3'))) {
            if (HTMLResource *nav = m_book->GetOPF()->GetNavResource()) {
                result = tocTreeFromRootEntry(NavProcessor(nav).GetRootTOCEntry());
            }
            return;
        }
        if (NCXResource *ncx = m_book->GetNCX()) {
            result = tocTreeFromNcx(NcxNavigation::parse(ncx->GetText()), ncx);
        }
    }, Qt::BlockingQueuedConnection);
    return result;
}

QString SigilBookWorkspace::tocHierarchyIdentity() const
{
    return invokeString([this]() {
        TextResource *resource = primaryTocResource();
        if (!resource) return QString();
        return sha256Text(QStringLiteral("sigil-agent-toc-source-v1") + QChar(u'\0')
                          + resource->GetIdentifier() + QChar(u'\0')
                          + resource->GetRelativePath() + QChar(u'\0')
                          + resource->GetText());
    });
}

QJsonObject SigilBookWorkspace::metadata() const
{
    return invokeJson([this]() {
        QJsonObject object;
        QJsonArray entries;
        QStringList represented_fields;
        QStringList updated_fields;
        for (const MetaEntry &entry : m_book->GetMetadata()) {
            bool removed = false;
            for (const QString &key : m_stagedMetadataRemove) {
                if (entry.m_name.endsWith(key)) {
                    removed = true;
                    break;
                }
            }
            if (removed) continue;

            QString content = entry.m_content;
            for (const QString &field : editableMetadataFields()) {
                if (!entry.m_name.endsWith(field)) continue;
                if (!represented_fields.contains(field)) {
                    represented_fields.append(field);
                }
                if (m_hasStagedMetadata && m_stagedMetadata.contains(field)
                    && !updated_fields.contains(field)) {
                    content = m_stagedMetadata.value(field).toString();
                    updated_fields.append(field);
                }
                break;
            }
            entries.append(QJsonObject {
                { QStringLiteral("name"), entry.m_name },
                { QStringLiteral("content"), content }
            });
            if (entry.m_name.endsWith(QLatin1String("title")) && !object.contains(QStringLiteral("title"))) {
                object.insert(QStringLiteral("title"), content);
            }
            if (entry.m_name.endsWith(QLatin1String("language")) && !object.contains(QStringLiteral("language"))) {
                object.insert(QStringLiteral("language"), content);
            }
        }
        if (m_hasStagedMetadata) {
            for (const QString &field : editableMetadataFields()) {
                if (!m_stagedMetadata.contains(field)
                    || represented_fields.contains(field)
                    || m_stagedMetadataRemove.contains(field)) {
                    continue;
                }
                entries.append(QJsonObject {
                    { QStringLiteral("name"),
                      QStringLiteral("dc:%1").arg(field) },
                    { QStringLiteral("content"), m_stagedMetadata.value(field).toString() }
                });
            }
            for (auto it = m_stagedMetadata.begin(); it != m_stagedMetadata.end(); ++it) {
                object.insert(it.key(), it.value());
            }
        }
        object.insert(QStringLiteral("entries"), entries);
        object.insert(QStringLiteral("book_revision"), static_cast<qint64>(m_revision));
        return object;
    });
}

QJsonArray SigilBookWorkspace::search(const QString &query, int max_matches) const
{
    return invokeArray([this, query, max_matches]() {
        QJsonArray matches;
        if (query.isEmpty()) return matches;
        const int limit = qMin(qMax(max_matches, 1), 50);
        for (Resource *resource : m_book->GetFolderKeeper()->GetResourceList()) {
            TextResource *text = qobject_cast<TextResource *>(resource);
            if (!text) continue;
            const QString haystack = currentText(text);
            int from = 0;
            while (matches.size() < limit) {
                const int found = haystack.indexOf(query, from, Qt::CaseInsensitive);
                if (found < 0) break;
                const int start = qMax(0, found - 24);
                matches.append(QJsonObject {
                    { QStringLiteral("resource_id"), resource->GetIdentifier() },
                    { QStringLiteral("book_path"), resource->GetRelativePath() },
                    { QStringLiteral("offset"), found },
                    { QStringLiteral("snippet"), haystack.mid(start, qMin(haystack.size() - start, query.size() + 48)) }
                });
                from = found + qMax(1, query.size());
            }
            if (matches.size() >= limit) break;
        }
        return matches;
    });
}

BookOpResult SigilBookWorkspace::readFragment(const QString &resource_id, int offset, int limit) const
{
    return invokeOp([this, resource_id, offset, limit]() {
        Resource *resource = findResource(resource_id);
        QString staged_added;
        quint64 staged_rev = 0;
        QString staged_path;
        if (!resource && m_transaction
            && m_transaction->ReadAddedText(resource_id, &staged_added, &staged_rev)) {
            for (const PluginApi::StagedResourceAddition &addition : m_transaction->Additions()) {
                if (addition.stagingId == resource_id) staged_path = addition.bookPath;
            }
        } else if (!resource) {
            return BookOpResult::error(QStringLiteral("RESOURCE_NOT_FOUND"), QStringLiteral("Unknown resource"));
        }
        if (resource && (kindOf(resource) == QLatin1String("font") || kindOf(resource) == QLatin1String("image"))) {
            return BookOpResult::error(QStringLiteral("BINARY_NOT_IN_CONTEXT"),
                                       QStringLiteral("Font and image binaries are never returned to the model"));
        }
        TextResource *text = qobject_cast<TextResource *>(resource);
        if (resource && !text) {
            return BookOpResult::error(QStringLiteral("NOT_TEXT"), QStringLiteral("Resource is not text"));
        }
        const QString all = text ? currentText(text) : staged_added;
        const int start = qBound(0, offset, static_cast<int>(all.size()));
        int count = limit <= 0 ? 2048 : qMin(limit, kMaxFragment);
        const QString fragment = all.mid(start, count);
        const bool truncated = start + fragment.size() < all.size();
        QJsonObject data {
            { QStringLiteral("resource_id"), resource ? resource->GetIdentifier() : resource_id },
            { QStringLiteral("book_path"), resource ? resource->GetRelativePath() : staged_path },
            { QStringLiteral("offset"), start },
            { QStringLiteral("end"), start + fragment.size() },
            { QStringLiteral("length"), fragment.size() },
            { QStringLiteral("total"), all.size() },
            { QStringLiteral("limit"), count },
            { QStringLiteral("truncated"), truncated },
            { QStringLiteral("continuation"),
              truncated ? start + fragment.size() : QJsonValue() },
            { QStringLiteral("hash"), sha256Text(all) },
            { QStringLiteral("revision"), static_cast<qint64>(resource ? trackedRevision(resource) : staged_rev) },
            { QStringLiteral("resource_revision"), static_cast<qint64>(resource ? trackedRevision(resource) : staged_rev) },
            { QStringLiteral("book_revision"), static_cast<qint64>(m_revision) },
            { QStringLiteral("text"), fragment }
        };
        addFragmentLineMetadata(&data, all, start, fragment.size());
        return BookOpResult::success(data);
    });
}

QJsonArray SigilBookWorkspace::stylesheets() const
{
    return invokeArray([this]() {
        QJsonArray array;
        for (CSSResource *css : m_book->GetFolderKeeper()->GetResourceTypeList<CSSResource>(true)) {
            const QString text = currentText(css);
            array.append(QJsonObject {
                { QStringLiteral("resource_id"), css->GetIdentifier() },
                { QStringLiteral("book_path"), css->GetRelativePath() },
                { QStringLiteral("revision"), static_cast<qint64>(trackedRevision(css)) },
                { QStringLiteral("text"), text.left(kMaxFragment) },
                { QStringLiteral("truncated"), text.size() > kMaxFragment }
            });
        }
        return array;
    });
}

QJsonObject SigilBookWorkspace::fontInventory() const
{
    return invokeJson([this]() {
        QJsonArray fonts;
        QJsonArray css_families;
        QSet<QString> declared;
        for (FontResource *font : m_book->GetFolderKeeper()->GetResourceTypeList<FontResource>()) {
            fonts.append(QJsonObject {
                { QStringLiteral("resource_id"), font->GetIdentifier() },
                { QStringLiteral("book_path"), font->GetRelativePath() },
                { QStringLiteral("media_type"), font->GetMediaType() }
            });
        }
        for (CSSResource *css : m_book->GetFolderKeeper()->GetResourceTypeList<CSSResource>(true)) {
            for (const QString &family : extractFontFamilies(currentText(css))) {
                declared.insert(family);
                css_families.append(QJsonObject {
                    { QStringLiteral("resource_id"), css->GetIdentifier() },
                    { QStringLiteral("family"), family }
                });
            }
        }
        QStringList declared_list = declared.values();
        declared_list.sort();
        QJsonArray declared_array;
        for (const QString &family : declared_list) declared_array.append(family);
        return QJsonObject {
            { QStringLiteral("embedded_fonts"), fonts },
            { QStringLiteral("css_families"), css_families },
            { QStringLiteral("declared_families"), declared_array }
        };
    });
}

QJsonObject SigilBookWorkspace::validate() const
{
    return invokeJson([this]() {
        QJsonArray issues;
        if (m_book->GetOPF()->GetSpineOrderBookPaths().isEmpty()) {
            issues.append(QJsonObject {
                { QStringLiteral("severity"), QStringLiteral("error") },
                { QStringLiteral("code"), QStringLiteral("EMPTY_SPINE") },
                { QStringLiteral("message"), QStringLiteral("Spine has no items") }
            });
        }
        QStringList image_names;
        for (Resource *resource : m_book->GetFolderKeeper()->GetResourceList()) {
            if (kindOf(resource) == QLatin1String("image")) image_names.append(resource->GetRelativePath());
        }
        for (HTMLResource *html : m_book->GetFolderKeeper()->GetResourceTypeList<HTMLResource>(true)) {
            if (!currentText(html).contains(QLatin1String("<body"))) {
                issues.append(QJsonObject {
                    { QStringLiteral("severity"), QStringLiteral("error") },
                    { QStringLiteral("code"), QStringLiteral("MISSING_BODY") },
                    { QStringLiteral("resource_id"), html->GetIdentifier() }
                });
            }
            const QJsonArray missing = brokenImageRefs(currentText(html), image_names);
            for (const QJsonValue &value : missing) {
                QJsonObject issue = value.toObject();
                issue.insert(QStringLiteral("severity"), QStringLiteral("warning"));
                issue.insert(QStringLiteral("code"), QStringLiteral("BROKEN_IMAGE"));
                issue.insert(QStringLiteral("resource_id"), html->GetIdentifier());
                issues.append(issue);
            }
        }
        bool has_error = false;
        for (const QJsonValue &value : issues) {
            if (value.toObject().value(QStringLiteral("severity")).toString() == QLatin1String("error")) {
                has_error = true;
            }
        }
        return QJsonObject {
            { QStringLiteral("ok"), !has_error },
            { QStringLiteral("issue_count"), issues.size() },
            { QStringLiteral("issues"), issues }
        };
    });
}

bool SigilBookWorkspace::hasOpenTransaction() const
{
    return m_transaction != nullptr;
}

BookOpResult SigilBookWorkspace::ensureTransaction()
{
    if (m_transaction) {
        return BookOpResult::success(QJsonObject {
            { QStringLiteral("transaction_id"), m_transaction->Id() }
        });
    }
    return beginTransaction(QStringLiteral("auto"));
}

BookOpResult SigilBookWorkspace::beginTransaction(const QString &label)
{
    return invokeOp([this, label]() {
        if (m_transaction) {
            return BookOpResult::error(QStringLiteral("TRANSACTION_OPEN"),
                                       QStringLiteral("A transaction is already open"));
        }
        m_transaction = std::make_unique<PluginApi::TextTransaction>(
            QUuid::createUuid().toString(QUuid::WithoutBraces),
            label.isEmpty() ? QStringLiteral("agent") : label,
            QStringLiteral("auto"),
            m_revision);
        m_hasStagedMetadata = false;
        m_stagedMetadataRemove.clear();
        m_stagedRemovals.clear();
        m_hasStagedSpine = false;
        m_stagedSpine.clear();
        m_hasStagedToc = false;
        m_stagedToc = QJsonArray();
        m_hasStagedTocHierarchy = false;
        m_stagedTocBefore = TocEditTree();
        m_stagedTocAfter = TocEditTree();
        m_stagedAfterIds.clear();
        OPFResource *opf = m_book->GetOPF();
        m_transactionPackageResourceId = opf ? opf->GetIdentifier() : QString();
        m_transactionPackageSource = opf ? opf->GetSourceText() : QString();
        NCXResource *ncx = m_book->GetNCX();
        m_transactionTocResourceId = ncx ? ncx->GetIdentifier() : QString();
        m_transactionTocSource = ncx ? ncx->GetText() : QString();
        TextResource *hierarchy_toc = primaryTocResource();
        m_transactionHierarchyTocResourceId = hierarchy_toc
            ? hierarchy_toc->GetIdentifier() : QString();
        m_transactionHierarchyTocSource = hierarchy_toc
            ? hierarchy_toc->GetText() : QString();
        return BookOpResult::success(QJsonObject {
            { QStringLiteral("transaction_id"), m_transaction->Id() },
            { QStringLiteral("base_book_revision"), static_cast<qint64>(m_revision) }
        });
    });
}

BookOpResult SigilBookWorkspace::previewTransaction() const
{
    if (!m_transaction) {
        return BookOpResult::error(QStringLiteral("NO_TRANSACTION"), QStringLiteral("No open transaction"));
    }
    QJsonArray changes;
    for (const PluginApi::StagedTextChange &change : m_transaction->Changes()) {
        int diff = 0;
        const int limit = qMin(change.originalText.size(), change.stagedText.size());
        while (diff < limit && change.originalText.at(diff) == change.stagedText.at(diff)) ++diff;
        const int excerpt_from = qMax(0, diff - 24);
        changes.append(QJsonObject {
            { QStringLiteral("resource_id"), change.resourceId },
            { QStringLiteral("original_length"), change.originalText.size() },
            { QStringLiteral("staged_length"), change.stagedText.size() },
            { QStringLiteral("changed"), change.originalText != change.stagedText },
            { QStringLiteral("original_excerpt"), change.originalText.mid(excerpt_from, 80) },
            { QStringLiteral("staged_excerpt"), change.stagedText.mid(excerpt_from, 80) }
        });
    }
    for (const PluginApi::StagedResourceAddition &addition : m_transaction->Additions()) {
        changes.append(QJsonObject {
            { QStringLiteral("resource_id"), addition.stagingId },
            { QStringLiteral("book_path"), addition.bookPath },
            { QStringLiteral("added"), true },
            { QStringLiteral("staged_length"), addition.data.size() }
        });
    }
    for (const PluginApi::StagedResourceRelocation &reloc : m_transaction->Relocations()) {
        changes.append(QJsonObject {
            { QStringLiteral("resource_id"), reloc.resourceId },
            { QStringLiteral("from"), reloc.originalBookPath },
            { QStringLiteral("book_path"), reloc.targetBookPath },
            { QStringLiteral("renamed"), true }
        });
    }
    return BookOpResult::success(QJsonObject {
        { QStringLiteral("transaction_id"), m_transaction->Id() },
        { QStringLiteral("live_book_revision"), static_cast<qint64>(m_revision) },
        { QStringLiteral("changes"), changes },
        { QStringLiteral("metadata_changed"), m_hasStagedMetadata },
        { QStringLiteral("removed"), QJsonArray::fromStringList(m_stagedRemovals) },
        { QStringLiteral("spine_changed"), m_hasStagedSpine },
        { QStringLiteral("toc_changed"), m_hasStagedToc || m_hasStagedTocHierarchy }
    }, false, true);
}

BookOpResult SigilBookWorkspace::commitTransaction(quint64 expected_revision)
{
    return invokeOp([this, expected_revision]() {
        if (!m_transaction) {
            return BookOpResult::error(QStringLiteral("NO_TRANSACTION"), QStringLiteral("No open transaction"));
        }
        if (expected_revision != m_revision) {
            return BookOpResult::error(QStringLiteral("BOOK_REVISION_CONFLICT"),
                                       QStringLiteral("expected %1 actual %2")
                                           .arg(expected_revision).arg(m_revision));
        }
        OPFResource *live_opf = m_book->GetOPF();
        if (!live_opf || live_opf->GetIdentifier() != m_transactionPackageResourceId
            || live_opf->GetSourceText() != m_transactionPackageSource) {
            return BookOpResult::error(
                QStringLiteral("BOOK_REVISION_CONFLICT"),
                QStringLiteral("The package source changed after the transaction began"),
                QJsonObject {
                    { QStringLiteral("resource_id"), live_opf ? live_opf->GetIdentifier() : QString() },
                    { QStringLiteral("reason"), QStringLiteral("package_source_changed") }
                });
        }
        for (const PluginApi::StagedTextChange &change : m_transaction->Changes()) {
            TextResource *resource = textResource(change.resourceId);
            if (!resource || resource->GetText() != change.originalText) {
                return BookOpResult::error(
                    QStringLiteral("BOOK_REVISION_CONFLICT"),
                    QStringLiteral("A staged text resource changed after it was read"),
                    QJsonObject {
                        { QStringLiteral("resource_id"), change.resourceId },
                        { QStringLiteral("reason"), QStringLiteral("resource_source_changed") }
                    });
            }
        }
        for (const PluginApi::StagedResourceRemoval &removal : m_transaction->Removals()) {
            Resource *resource = findResource(removal.resourceId);
            if (!resource || trackedRevision(resource) != removal.baseRevision) {
                return BookOpResult::error(
                    QStringLiteral("BOOK_REVISION_CONFLICT"),
                    QStringLiteral("A resource staged for removal changed"),
                    QJsonObject {
                        { QStringLiteral("resource_id"), removal.resourceId },
                        { QStringLiteral("reason"), QStringLiteral("removed_resource_changed") }
                    });
            }
        }
        for (const PluginApi::StagedResourceRelocation &reloc : m_transaction->Relocations()) {
            Resource *resource = findResource(reloc.resourceId);
            if (!resource || resource->GetRelativePath() != reloc.originalBookPath
                || trackedRevision(resource) != reloc.baseRevision) {
                return BookOpResult::error(
                    QStringLiteral("BOOK_REVISION_CONFLICT"),
                    QStringLiteral("A resource staged for relocation changed"),
                    QJsonObject {
                        { QStringLiteral("resource_id"), reloc.resourceId },
                        { QStringLiteral("reason"), QStringLiteral("relocated_resource_changed") }
                    });
            }
        }
        if (m_hasStagedToc) {
            NCXResource *live_ncx = m_book->GetNCX();
            if (!live_ncx || live_ncx->GetIdentifier() != m_transactionTocResourceId
                || live_ncx->GetText() != m_transactionTocSource) {
                return BookOpResult::error(
                    QStringLiteral("BOOK_REVISION_CONFLICT"),
                    QStringLiteral("The table of contents source changed after the transaction began"),
                    QJsonObject {
                        { QStringLiteral("resource_id"), live_ncx ? live_ncx->GetIdentifier() : QString() },
                        { QStringLiteral("reason"), QStringLiteral("toc_source_changed") }
                    });
            }
        }
        if (m_hasStagedTocHierarchy) {
            TextResource *live_toc = primaryTocResource();
            if (!live_toc
                || live_toc->GetIdentifier() != m_transactionHierarchyTocResourceId
                || live_toc->GetText() != m_transactionHierarchyTocSource
                || !TocTreeTransform::Equal(tocHierarchy(), m_stagedTocBefore)) {
                return BookOpResult::error(
                    QStringLiteral("BOOK_REVISION_CONFLICT"),
                    QStringLiteral("The TOC hierarchy source changed after the transaction began"),
                    QJsonObject {
                        { QStringLiteral("resource_id"), live_toc ? live_toc->GetIdentifier() : QString() },
                        { QStringLiteral("reason"), QStringLiteral("toc_hierarchy_source_changed") }
                    });
            }
        }
        QHash<QString, QString> originals;
        int applied = 0;
        QString fail;
        for (const PluginApi::StagedResourceAddition &addition : m_transaction->Additions()) {
            const QString kind = kindFromPathOrType(addition.bookPath, QString());
            const QString text = addition.isText ? QString::fromUtf8(addition.data) : QString();
            const QString folder = Utility::startingDir(addition.bookPath);
            Resource *resource = nullptr;
            try {
                if (kind == QLatin1String("xhtml") && addition.bookPath.isEmpty()) {
                    HTMLResource *html = m_book->CreateEmptyHTMLFile(folder);
                    if (html && !text.isEmpty()) html->SetTextAsUndoableEdit(text);
                    resource = html;
                } else if (kind == QLatin1String("css") && addition.bookPath.isEmpty()) {
                    CSSResource *css = m_book->CreateEmptyCSSFile(folder);
                    if (css && !text.isEmpty()) css->SetText(text);
                    resource = css;
                } else {
                    QTemporaryFile staged_file;
                    if (!staged_file.open()
                        || staged_file.write(addition.data) != addition.data.size()
                        || !staged_file.flush()) {
                        fail = QStringLiteral("Could not materialize added resource");
                        break;
                    }
                    staged_file.close();
                    resource = m_book->GetFolderKeeper()->AddContentFileToFolder(
                        staged_file.fileName(), true, addition.mediaType, addition.bookPath);
                    if (auto *text_resource = qobject_cast<TextResource *>(resource)) {
                        text_resource->InitialLoad();
                        if (!text.isEmpty()) text_resource->SetTextAsUndoableEdit(text);
                    }
                }
            } catch (...) {
                fail = QStringLiteral("Could not add resource %1").arg(addition.bookPath);
                break;
            }
            if (!resource) {
                fail = QStringLiteral("Could not add resource %1").arg(addition.bookPath);
                break;
            }
            if (addition.addToSpine) {
                if (auto *html = qobject_cast<HTMLResource *>(resource)) {
                    const QString after_id = m_stagedAfterIds.value(addition.stagingId);
                    if (auto *after = qobject_cast<HTMLResource *>(findResource(after_id))) {
                        m_book->MoveResourceAfter(html, after);
                    }
                }
            }
            ++applied;
        }
        if (!fail.isEmpty()) {
            m_transaction.reset();
            m_hasStagedMetadata = false;
            m_stagedAfterIds.clear();
            return BookOpResult::error(QStringLiteral("TRANSACTION_ROLLED_BACK"), fail);
        }
        for (const PluginApi::StagedTextChange &change : m_transaction->Changes()) {
            TextResource *resource = textResource(change.resourceId);
            if (!resource) {
                fail = QStringLiteral("Missing resource");
                break;
            }
            originals.insert(resource->GetIdentifier(), resource->GetText());
            resource->SetTextAsUndoableEdit(change.stagedText);
            noteText(resource, change.stagedText);
            ++applied;
        }
        if (!fail.isEmpty()) {
            for (auto it = originals.constBegin(); it != originals.constEnd(); ++it) {
                if (TextResource *resource = textResource(it.key())) {
                    resource->SetText(it.value());
                }
            }
            return BookOpResult::error(QStringLiteral("TRANSACTION_ROLLED_BACK"), fail);
        }
        if (m_hasStagedMetadata) {
            QList<MetaEntry> entries = m_book->GetMetadata();
            auto upsert = [&entries](const QString &suffix, const QString &value) {
                for (MetaEntry &entry : entries) {
                    if (entry.m_name.endsWith(suffix)) {
                        entry.m_content = value;
                        return;
                    }
                }
                MetaEntry entry;
                entry.m_name = QStringLiteral("dc:") + suffix;
                entry.m_content = value;
                entries.append(entry);
            };
            if (m_stagedMetadata.contains(QStringLiteral("title"))) {
                upsert(QStringLiteral("title"), m_stagedMetadata.value(QStringLiteral("title")).toString());
            }
            if (m_stagedMetadata.contains(QStringLiteral("language"))) {
                upsert(QStringLiteral("language"), m_stagedMetadata.value(QStringLiteral("language")).toString());
            }
            for (const QString &field : editableMetadataFields()) {
                if (m_stagedMetadata.contains(field) && field != QLatin1String("_remove")) {
                    upsert(field, m_stagedMetadata.value(field).toString());
                }
            }
            for (const QString &key : m_stagedMetadataRemove) {
                for (int i = entries.size() - 1; i >= 0; --i) {
                    if (entries.at(i).m_name.endsWith(key)) entries.removeAt(i);
                }
            }
            m_book->SetMetadata(entries);
        }
        if (m_hasStagedSpine) {
            OPFResource *opf = m_book->GetOPF();
            QStringList wanted;
            QList<HTMLResource *> htmls;
            for (const QString &id : m_stagedSpine) {
                HTMLResource *html = qobject_cast<HTMLResource *>(findResource(id));
                if (!html) continue;
                wanted.append(html->GetIdentifier());
                htmls.append(html);
            }
            const QStringList current = opf->GetSpineOrderBookPaths();
            for (const QString &path : current) {
                Resource *resource = m_book->GetFolderKeeper()->GetResourceByBookPathNoThrow(path);
                if (!resource) continue;
                if (!wanted.contains(resource->GetIdentifier())) {
                    opf->RemoveResourceFromSpine(resource);
                }
            }
            for (HTMLResource *html : htmls) {
                if (opf->GetReadingOrder(html) < 0) opf->AppendResourceToSpine(html, false);
            }
            for (int i = 0; i + 1 < htmls.size(); ++i) {
                m_book->MoveResourceAfter(htmls.at(i + 1), htmls.at(i));
            }
        }
        QList<Resource *> reloc_resources;
        QStringList reloc_targets;
        QHash<QString, QString> path_updates;
        for (const PluginApi::StagedResourceRelocation &reloc : m_transaction->Relocations()) {
            Resource *resource = findResource(reloc.resourceId);
            if (!resource) {
                fail = QStringLiteral("Missing resource %1").arg(reloc.resourceId);
                break;
            }
            reloc_resources.append(resource);
            reloc_targets.append(reloc.targetBookPath);
            path_updates.insert(reloc.originalBookPath, reloc.targetBookPath);
        }
        if (fail.isEmpty() && !reloc_resources.isEmpty()) {
            m_book->GetFolderKeeper()->BulkMoveResources(reloc_resources, reloc_targets, true);
            QList<Resource *> update_resources = m_book->GetFolderKeeper()->GetResourceList();
            update_resources.removeOne(m_book->GetOPF());
            const QStringList update_errors = UniversalUpdates::PerformUniversalUpdates(
                true, update_resources, path_updates);
            if (!update_errors.isEmpty()) fail = update_errors.join(QLatin1Char('\n'));
            else applied += reloc_resources.size();
        }
        if (fail.isEmpty() && m_hasStagedToc) {
            if (NCXResource *ncx = m_book->GetNCX()) {
                const QString title = m_book->GetMetadataValues(QStringLiteral("title")).isEmpty()
                    ? QStringLiteral("Untitled")
                    : m_book->GetMetadataValues(QStringLiteral("title")).first();
                ncx->SetTextAsUndoableEdit(ncxFromEntries(m_stagedToc, title));
            }
        }
        if (fail.isEmpty() && m_hasStagedTocHierarchy) {
            TextResource *toc_resource = primaryTocResource();
            bool updated = false;
            if (HTMLResource *nav = qobject_cast<HTMLResource *>(toc_resource)) {
                updated = NavProcessor(nav).ReparentNavTOC(
                    m_stagedTocBefore, m_stagedTocAfter, true);
            } else if (NCXResource *ncx = qobject_cast<NCXResource *>(toc_resource)) {
                updated = ncx->ReparentNCX(
                    m_stagedTocBefore, m_stagedTocAfter, true);
            }
            if (!updated) {
                fail = QStringLiteral("Could not apply the staged TOC hierarchy transform");
            } else {
                noteText(toc_resource, toc_resource->GetText());
                ++applied;
            }
        }
        if (fail.isEmpty()) {
            for (const QString &id : m_stagedRemovals) {
                if (Resource *resource = findResource(id)) resource->Delete();
            }
        }
        if (!fail.isEmpty()) {
            m_transaction.reset();
            m_hasStagedMetadata = false;
            m_stagedMetadataRemove.clear();
            m_stagedRemovals.clear();
            m_hasStagedSpine = false;
            m_stagedSpine.clear();
            m_hasStagedToc = false;
            m_stagedToc = QJsonArray();
            m_hasStagedTocHierarchy = false;
            m_stagedTocBefore = TocEditTree();
            m_stagedTocAfter = TocEditTree();
            m_stagedAfterIds.clear();
            return BookOpResult::error(QStringLiteral("TRANSACTION_ROLLED_BACK"), fail);
        }
        const QString txid = m_transaction->Id();
        m_transaction.reset();
        m_hasStagedMetadata = false;
        m_stagedMetadataRemove.clear();
        m_stagedRemovals.clear();
        m_hasStagedSpine = false;
        m_stagedSpine.clear();
        m_hasStagedToc = false;
        m_stagedToc = QJsonArray();
        m_hasStagedTocHierarchy = false;
        m_stagedTocBefore = TocEditTree();
        m_stagedTocAfter = TocEditTree();
        m_stagedAfterIds.clear();
        m_transactionPackageResourceId.clear();
        m_transactionPackageSource.clear();
        m_transactionTocResourceId.clear();
        m_transactionTocSource.clear();
        m_transactionHierarchyTocResourceId.clear();
        m_transactionHierarchyTocSource.clear();
        ++m_revision;
        return BookOpResult::success(QJsonObject {
            { QStringLiteral("transaction_id"), txid },
            { QStringLiteral("book_revision"), static_cast<qint64>(m_revision) },
            { QStringLiteral("applied_changes"), applied }
        }, true);
    });
}

BookOpResult SigilBookWorkspace::rollbackTransaction()
{
    if (!m_transaction) {
        return BookOpResult::success(QJsonObject { { QStringLiteral("rolled_back"), false } });
    }
    const QString txid = m_transaction->Id();
    m_transaction->Clear();
    m_transaction.reset();
    m_hasStagedMetadata = false;
    m_stagedMetadataRemove.clear();
    m_stagedRemovals.clear();
    m_hasStagedSpine = false;
    m_stagedSpine.clear();
    m_hasStagedToc = false;
    m_stagedToc = QJsonArray();
    m_hasStagedTocHierarchy = false;
    m_stagedTocBefore = TocEditTree();
    m_stagedTocAfter = TocEditTree();
    m_stagedAfterIds.clear();
    m_transactionPackageResourceId.clear();
    m_transactionPackageSource.clear();
    m_transactionTocResourceId.clear();
    m_transactionTocSource.clear();
    m_transactionHierarchyTocResourceId.clear();
    m_transactionHierarchyTocSource.clear();
    return BookOpResult::success(QJsonObject {
        { QStringLiteral("transaction_id"), txid },
        { QStringLiteral("rolled_back"), true }
    });
}

BookOpResult SigilBookWorkspace::patchFragment(const QString &resource_id,
                                               int start,
                                               int end,
                                               const QString &text,
                                               quint64 expected_resource_revision,
                                               const QString &expected_text,
                                               int start_line)
{
    return invokeOp([this, resource_id, start, end, text, expected_resource_revision, expected_text, start_line]() {
        BookOpResult ensured = ensureTransaction();
        if (!ensured.ok) return ensured;
        TextResource *resource = textResource(resource_id);
        QString added_source;
        quint64 added_revision = 0;
        const bool staged_new = !resource && m_transaction
            && m_transaction->ReadAddedText(resource_id, &added_source, &added_revision);
        if (!resource && !staged_new) {
            return BookOpResult::error(QStringLiteral("RESOURCE_NOT_FOUND"), QStringLiteral("Unknown resource"));
        }
        const QString source = resource ? currentText(resource) : added_source;
        const PatchRangeResolution resolved = resolvePatchRange(
            source, start, end, expected_text, start_line);
        if (!resolved.ok) {
            return BookOpResult::error(resolved.code, resolved.message, resolved.data);
        }
        QString error;
        QJsonArray edits {
            QJsonObject {
                { QStringLiteral("start"), resolved.start },
                { QStringLiteral("end"), resolved.end },
                { QStringLiteral("text"), text }
            }
        };
        const bool applied_edits = staged_new
            ? m_transaction->ApplyAddedTextEdits(resource_id, expected_resource_revision, edits, &error)
            : m_transaction->ApplyEdits(resource->GetIdentifier(), resource->GetText(),
                                        trackedRevision(resource), expected_resource_revision,
                                        edits, &error);
        if (!applied_edits) {
            const QString code = error.contains(QLatin1String("Revision"))
                ? QStringLiteral("RESOURCE_REVISION_CONFLICT") : QStringLiteral("PATCH_FAILED");
            return BookOpResult::error(code, error);
        }
        QJsonObject data = resolved.data;
        data.insert(QStringLiteral("resource_id"), resource ? resource->GetIdentifier() : resource_id);
        data.insert(QStringLiteral("staged"), true);
        data.insert(QStringLiteral("live_unchanged"), true);
        data.insert(QStringLiteral("replacement_length"), text.size());
        return BookOpResult::success(data, false, true);
    });
}

BookOpResult SigilBookWorkspace::replaceText(const QString &resource_id,
                                             const QString &text,
                                             quint64 expected_resource_revision)
{
    return invokeOp([this, resource_id, text, expected_resource_revision]() {
        BookOpResult ensured = ensureTransaction();
        if (!ensured.ok) return ensured;
        TextResource *resource = textResource(resource_id);
        QString added_source;
        quint64 added_revision = 0;
        const bool staged_new = !resource && m_transaction
            && m_transaction->ReadAddedText(resource_id, &added_source, &added_revision);
        if (!resource && !staged_new) {
            return BookOpResult::error(QStringLiteral("RESOURCE_NOT_FOUND"), QStringLiteral("Unknown resource"));
        }
        if (resource && (kindOf(resource) == QLatin1String("font")
                         || kindOf(resource) == QLatin1String("image"))) {
            return BookOpResult::error(QStringLiteral("BINARY_NOT_IN_CONTEXT"),
                                       QStringLiteral("Font and image binaries cannot be replaced as text"));
        }
        QString error;
        const bool replaced = staged_new
            ? m_transaction->ReplaceAddedText(resource_id, expected_resource_revision, text, &error)
            : m_transaction->ReplaceText(resource->GetIdentifier(), resource->GetText(),
                                         trackedRevision(resource), expected_resource_revision,
                                         text, &error);
        if (!replaced) {
            const QString code = error.contains(QLatin1String("Revision"))
                ? QStringLiteral("RESOURCE_REVISION_CONFLICT") : QStringLiteral("REPLACE_FAILED");
            return BookOpResult::error(code, error);
        }
        return BookOpResult::success(QJsonObject {
            { QStringLiteral("resource_id"), resource ? resource->GetIdentifier() : resource_id },
            { QStringLiteral("staged"), true },
            { QStringLiteral("live_unchanged"), true },
            { QStringLiteral("replacement_length"), text.size() }
        }, false, true);
    });
}

BookOpResult SigilBookWorkspace::updateCss(const QString &resource_id,
                                           const QString &text,
                                           quint64 expected_resource_revision)
{
    return replaceText(resource_id, text, expected_resource_revision);
}

BookOpResult SigilBookWorkspace::updateMetadata(const QJsonObject &patch)
{
    BookOpResult ensured = ensureTransaction();
    if (!ensured.ok) return ensured;
    QJsonObject next = m_hasStagedMetadata ? m_stagedMetadata : QJsonObject();
    for (auto it = patch.begin(); it != patch.end(); ++it) {
        if (it.key() == QLatin1String("_remove")) continue;
        next.insert(it.key(), it.value());
    }
    if (patch.contains(QStringLiteral("_remove"))) {
        for (const QJsonValue &value : patch.value(QStringLiteral("_remove")).toArray()) {
            const QString key = value.toString();
            next.remove(key);
            if (!m_stagedMetadataRemove.contains(key)) m_stagedMetadataRemove.append(key);
        }
    }
    m_stagedMetadata = next;
    m_hasStagedMetadata = true;
    return BookOpResult::success(QJsonObject {
        { QStringLiteral("staged"), true },
        { QStringLiteral("metadata"), next }
    }, false, true);
}

QStringList SigilBookWorkspace::allBookPaths() const
{
    QStringList paths;
    if (!m_book) return paths;
    QHash<QString, QString> relocated;
    if (m_transaction) {
        for (const PluginApi::StagedResourceRelocation &reloc : m_transaction->Relocations()) {
            relocated.insert(reloc.resourceId, reloc.targetBookPath);
        }
    }
    for (Resource *resource : m_book->GetFolderKeeper()->GetResourceList()) {
        if (!resource) continue;
        paths.append(relocated.value(resource->GetIdentifier(), resource->GetRelativePath()));
    }
    if (m_transaction) {
        for (const PluginApi::StagedResourceAddition &addition : m_transaction->Additions()) {
            paths.append(addition.bookPath);
        }
    }
    return paths;
}

BookOpResult SigilBookWorkspace::stageAddition(const QString &book_path,
                                               const QString &kind,
                                               const QString &text,
                                               bool add_to_spine,
                                               const QString &after_resource_id)
{
    return invokeOp([this, book_path, kind, text, add_to_spine, after_resource_id]() {
        BookOpResult ensured = ensureTransaction();
        if (!ensured.ok) return ensured;
        const QString resolved_kind = kindFromPathOrType(book_path, kind);
        if (!kindIsCreatable(resolved_kind)) {
            return BookOpResult::error(QStringLiteral("UNSUPPORTED_KIND"),
                                       QStringLiteral("Only xhtml, css, svg, js, and text resources can be created"));
        }
        QString path = book_path.trimmed();
        if (path.isEmpty()) {
            return BookOpResult::error(QStringLiteral("BOOK_PATH_REQUIRED"),
                                       QStringLiteral("book_path is required"));
        }
        if (bookPathTaken(path, allBookPaths())) {
            return BookOpResult::error(QStringLiteral("BOOK_PATH_EXISTS"),
                                       QStringLiteral("A resource already uses %1").arg(path));
        }
        PluginApi::StagedResourceAddition addition;
        addition.stagingId = QStringLiteral("new:") + QUuid::createUuid().toString(QUuid::WithoutBraces);
        addition.bookPath = path;
        addition.mediaType = mediaTypeForKind(resolved_kind, path);
        addition.manifestId = QFileInfo(path).completeBaseName();
        addition.data = text.toUtf8();
        addition.stagedRevision = 1;
        addition.manifested = true;
        addition.addToSpine = add_to_spine && resolved_kind == QLatin1String("xhtml");
        addition.isText = true;
        QString error;
        if (!m_transaction->AddResource(addition, &error)) {
            return BookOpResult::error(QStringLiteral("ADD_RESOURCE_FAILED"), error);
        }
        if (!after_resource_id.isEmpty()) m_stagedAfterIds.insert(addition.stagingId, after_resource_id);
        return BookOpResult::success(QJsonObject {
            { QStringLiteral("staging_id"), addition.stagingId },
            { QStringLiteral("resource_id"), addition.stagingId },
            { QStringLiteral("book_path"), addition.bookPath },
            { QStringLiteral("kind"), resolved_kind },
            { QStringLiteral("add_to_spine"), addition.addToSpine },
            { QStringLiteral("revision"), static_cast<qint64>(addition.stagedRevision) },
            { QStringLiteral("staged"), true },
            { QStringLiteral("live_unchanged"), true }
        }, false, true);
    });
}

BookOpResult SigilBookWorkspace::createResource(const QString &book_path,
                                                const QString &kind,
                                                const QString &text,
                                                bool add_to_spine,
                                                const QString &after_resource_id)
{
    const QString resolved_kind = kindFromPathOrType(book_path, kind);
    QString body = text;
    if (body.isEmpty() && resolved_kind == QLatin1String("xhtml")) body = defaultXhtmlTemplate();
    if (body.isEmpty() && resolved_kind == QLatin1String("svg")) body = defaultSvgTemplate();
    return stageAddition(book_path, resolved_kind, body, add_to_spine, after_resource_id);
}

BookOpResult SigilBookWorkspace::copyResource(const QString &source_id,
                                              const QString &book_path,
                                              bool add_to_spine)
{
    return invokeOp([this, source_id, book_path, add_to_spine]() {
        TextResource *source = textResource(source_id);
        QString staged_text;
        quint64 staged_rev = 0;
        QString source_path;
        QString source_kind;
        QString after_id = source_id;
        if (source) {
            source_path = source->GetRelativePath();
            source_kind = kindOf(source);
            staged_text = currentText(source);
            after_id = source->GetIdentifier();
        } else if (m_transaction && m_transaction->ReadAddedText(source_id, &staged_text, &staged_rev)) {
            for (const PluginApi::StagedResourceAddition &addition : m_transaction->Additions()) {
                if (addition.stagingId == source_id) {
                    source_path = addition.bookPath;
                    source_kind = kindFromPathOrType(addition.bookPath, QString());
                }
            }
        } else {
            return BookOpResult::error(QStringLiteral("RESOURCE_NOT_FOUND"),
                                       QStringLiteral("Unknown source resource"));
        }
        if (source_kind == QLatin1String("font") || source_kind == QLatin1String("image")) {
            return BookOpResult::error(QStringLiteral("BINARY_NOT_IN_CONTEXT"),
                                       QStringLiteral("Copying font/image binaries is not supported"));
        }
        QString target = book_path.trimmed();
        if (target.isEmpty()) target = suggestCopyBookPath(source_path, allBookPaths());
        return stageAddition(target, source_kind, staged_text, add_to_spine, after_id);
    });
}

BookOpResult SigilBookWorkspace::deleteResource(const QString &resource_id)
{
    return invokeOp([this, resource_id]() {
        BookOpResult ensured = ensureTransaction();
        if (!ensured.ok) return ensured;
        Resource *resource = findResource(resource_id);
        if (!resource) {
            return BookOpResult::error(QStringLiteral("RESOURCE_NOT_FOUND"), QStringLiteral("Unknown resource"));
        }
        const QString kind = kindOf(resource);
        if (kind == QLatin1String("opf") || kind == QLatin1String("ncx")) {
            return BookOpResult::error(QStringLiteral("PROTECTED_RESOURCE"),
                                       QStringLiteral("OPF and NCX cannot be deleted"));
        }
        if (resource == m_book->GetOPF()->GetNavResource()) {
            return BookOpResult::error(QStringLiteral("PROTECTED_RESOURCE"),
                                       QStringLiteral("The Nav document cannot be deleted"));
        }
        if (kind == QLatin1String("xhtml")) {
            int xhtml = 0;
            for (HTMLResource *html : m_book->GetFolderKeeper()->GetResourceTypeList<HTMLResource>(true)) {
                if (!m_stagedRemovals.contains(html->GetIdentifier())) ++xhtml;
            }
            if (xhtml <= 1) {
                return BookOpResult::error(QStringLiteral("LAST_XHTML"),
                                           QStringLiteral("Cannot delete the last XHTML resource"));
            }
        }
        const QString id = resource->GetIdentifier();
        QString error;
        if (!m_transaction->RemoveResource(id, trackedRevision(resource), &error)) {
            return BookOpResult::error(QStringLiteral("REMOVE_RESOURCE_FAILED"), error);
        }
        if (!m_stagedRemovals.contains(id)) m_stagedRemovals.append(id);
        if (m_hasStagedSpine) m_stagedSpine.removeAll(id);
        QJsonObject data {
            { QStringLiteral("resource_id"), id },
            { QStringLiteral("book_path"), resource->GetRelativePath() },
            { QStringLiteral("staged"), true },
            { QStringLiteral("removed"), true }
        };
        annotateTocReferences(&data, m_hasStagedToc ? m_stagedToc : toc(), resource->GetRelativePath());
        return BookOpResult::success(data, false, true);
    });
}

BookOpResult SigilBookWorkspace::renameResource(const QString &resource_id, const QString &book_path)
{
    return invokeOp([this, resource_id, book_path]() {
        BookOpResult ensured = ensureTransaction();
        if (!ensured.ok) return ensured;
        Resource *resource = findResource(resource_id);
        if (!resource) {
            return BookOpResult::error(QStringLiteral("RESOURCE_NOT_FOUND"), QStringLiteral("Unknown resource"));
        }
        const QString kind = kindOf(resource);
        if (kind == QLatin1String("opf") || kind == QLatin1String("ncx")) {
            return BookOpResult::error(QStringLiteral("PROTECTED_RESOURCE"),
                                       QStringLiteral("OPF and NCX cannot be renamed"));
        }
        if (resource == m_book->GetOPF()->GetNavResource()) {
            return BookOpResult::error(QStringLiteral("PROTECTED_RESOURCE"),
                                       QStringLiteral("The Nav document cannot be renamed"));
        }
        const QString old_path = resource->GetRelativePath();
        QString target = resolveRenameTarget(old_path, book_path);
        if (target.isEmpty()) {
            return BookOpResult::error(QStringLiteral("BOOK_PATH_REQUIRED"),
                                       QStringLiteral("book_path is required"));
        }
        if (bookPathTaken(target, allBookPaths()) && target != old_path) {
            return BookOpResult::error(QStringLiteral("BOOK_PATH_EXISTS"),
                                       QStringLiteral("A resource already uses %1").arg(target));
        }
        if (old_path == target) {
            return BookOpResult::success(QJsonObject {
                { QStringLiteral("resource_id"), resource->GetIdentifier() },
                { QStringLiteral("book_path"), target },
                { QStringLiteral("unchanged"), true }
            }, false, true);
        }
        QString error;
        if (!m_transaction->RelocateResource(resource->GetIdentifier(), old_path, target,
                                             trackedRevision(resource), &error)) {
            return BookOpResult::error(QStringLiteral("RENAME_FAILED"), error);
        }
        return BookOpResult::success(QJsonObject {
            { QStringLiteral("resource_id"), resource->GetIdentifier() },
            { QStringLiteral("from"), old_path },
            { QStringLiteral("book_path"), target },
            { QStringLiteral("staged"), true }
        }, false, true);
    });
}

BookOpResult SigilBookWorkspace::runLivePython(const QString &script, int timeout_ms,
                                               const QString &mode)
{
    return invokeOp([this, script, timeout_ms, mode]() {
        if (!m_pluginSessions) {
            return BookOpResult::error(QStringLiteral("LIVE_PYTHON_UNAVAILABLE"),
                                       QStringLiteral("Live Python v2 is only available in the Sigil GUI."));
        }
        if (hasOpenTransaction()) {
            return BookOpResult::error(QStringLiteral("TRANSACTION_OPEN"),
                                       QStringLiteral("Commit or rollback the Agent transaction first. Live Python talks to the in-memory Book, not staged Agent edits."));
        }
        if (script.trimmed().isEmpty()) {
            return BookOpResult::error(QStringLiteral("SCRIPT_REQUIRED"),
                                       QStringLiteral("script is required"));
        }
        if (script.size() > 65536) {
            return BookOpResult::error(QStringLiteral("SCRIPT_TOO_LARGE"),
                                       QStringLiteral("Live Python scripts are capped at 65536 characters"));
        }
        if (mode != QLatin1String("read") && mode != QLatin1String("edit")) {
            return BookOpResult::error(QStringLiteral("INVALID_ARGUMENT"),
                                       QStringLiteral("python.run mode must be read or edit"));
        }
        SnippetRunOutcome outcome;
        QString error;
        const bool ok = m_pluginSessions->RunSnippetDetailed(
            script, &outcome, &error, qMax(1000, timeout_ms),
            mode == QLatin1String("read"));
        if (outcome.bookChanged) {
            m_tracked.clear();
            ++m_revision;
        }
        const int output_budget = 8000;
        const int stdout_budget = outcome.stderrLength > 0 ? 6000 : output_budget;
        const QString stdout_preview = outcome.stdoutText.left(stdout_budget);
        const QString stderr_preview = outcome.stderrText.left(
            qMax(0, output_budget - stdout_preview.size()));
        const QJsonObject details {
            { QStringLiteral("status"), outcome.status },
            { QStringLiteral("plugin_run_id"), outcome.runId },
            { QStringLiteral("message"), outcome.message.left(1024) },
            { QStringLiteral("exit_code"), outcome.exitCode },
            { QStringLiteral("exit_status"), outcome.exitCode },
            { QStringLiteral("stdout"), stdout_preview },
            { QStringLiteral("stderr"), stderr_preview },
            { QStringLiteral("stdout_length"), outcome.stdoutLength },
            { QStringLiteral("stderr_length"), outcome.stderrLength },
            { QStringLiteral("stdout_truncated"),
              stdout_preview.size() < outcome.stdoutLength },
            { QStringLiteral("stderr_truncated"),
              stderr_preview.size() < outcome.stderrLength },
            { QStringLiteral("output"), outcome.output.left(output_budget) },
            { QStringLiteral("book_changed"), outcome.bookChanged },
            { QStringLiteral("book_revision"), static_cast<qint64>(m_revision) }
        };
        if (!ok) {
            return BookOpResult::error(QStringLiteral("LIVE_PYTHON_FAILED"),
                                       error.isEmpty() ? outcome.status : error, details);
        }
        QJsonObject success_details = details;
        success_details.insert(QStringLiteral("applied"), outcome.bookChanged);
        return BookOpResult::success(success_details, outcome.bookChanged);
    });
}

BookOpResult SigilBookWorkspace::updateSpine(const QStringList &resource_ids)
{
    return invokeOp([this, resource_ids]() {
        BookOpResult ensured = ensureTransaction();
        if (!ensured.ok) return ensured;
        QStringList next;
        for (const QString &id : resource_ids) {
            HTMLResource *html = qobject_cast<HTMLResource *>(findResource(id));
            if (!html) {
                return BookOpResult::error(QStringLiteral("NOT_XHTML"),
                                           QStringLiteral("Spine entries must be XHTML: %1").arg(id));
            }
            next.append(html->GetIdentifier());
        }
        m_stagedSpine = next;
        m_hasStagedSpine = true;
        return BookOpResult::success(QJsonObject {
            { QStringLiteral("staged"), true },
            { QStringLiteral("spine"), QJsonArray::fromStringList(next) }
        }, false, true);
    });
}

BookOpResult SigilBookWorkspace::updateToc(const QJsonArray &entries)
{
    return invokeOp([this, entries]() {
        BookOpResult ensured = ensureTransaction();
        if (!ensured.ok) return ensured;
        if (m_hasStagedTocHierarchy) {
            return BookOpResult::error(
                QStringLiteral("TOC_STAGE_CONFLICT"),
                QStringLiteral("A native TOC hierarchy transform is already staged"));
        }
        m_stagedToc = entries;
        m_hasStagedToc = true;
        return BookOpResult::success(QJsonObject {
            { QStringLiteral("staged"), true },
            { QStringLiteral("toc"), entries },
            { QStringLiteral("entry_count"), entries.size() }
        }, false, true);
    });
}

BookOpResult SigilBookWorkspace::updateTocHierarchy(
    const TocEditTree &before, const TocEditTree &after)
{
    return invokeOp([this, before, after]() {
        BookOpResult ensured = ensureTransaction();
        if (!ensured.ok) return ensured;
        if (m_hasStagedToc) {
            return BookOpResult::error(
                QStringLiteral("TOC_STAGE_CONFLICT"),
                QStringLiteral("A generated TOC replacement is already staged"));
        }
        if (!TocTreeTransform::Validate(before)
            || !TocTreeTransform::Validate(after)
            || before.rootId != after.rootId
            || before.nodes.size() != after.nodes.size()
            || TocTreeTransform::PreorderIds(before)
                != TocTreeTransform::PreorderIds(after)) {
            return BookOpResult::error(
                QStringLiteral("TOC_TRANSFORM_INVALID"),
                QStringLiteral("The TOC hierarchy transform is invalid or changes preorder"));
        }
        for (auto it = before.nodes.cbegin(); it != before.nodes.cend(); ++it) {
            if (!after.nodes.contains(it.key())
                || it.value().label != after.nodes.value(it.key()).label
                || it.value().target != after.nodes.value(it.key()).target) {
                return BookOpResult::error(
                    QStringLiteral("TOC_TRANSFORM_INVALID"),
                    QStringLiteral("A hierarchy-only transform cannot change TOC labels or targets"));
            }
        }
        if (!TocTreeTransform::Equal(tocHierarchy(), before)) {
            return BookOpResult::error(
                QStringLiteral("TOC_REVISION_CONFLICT"),
                QStringLiteral("The TOC hierarchy changed after planning"));
        }
        TextResource *toc_resource = primaryTocResource();
        if (!toc_resource
            || toc_resource->GetIdentifier() != m_transactionHierarchyTocResourceId
            || toc_resource->GetText() != m_transactionHierarchyTocSource) {
            return BookOpResult::error(
                QStringLiteral("TOC_REVISION_CONFLICT"),
                QStringLiteral("The TOC source changed after the transaction began"));
        }
        m_stagedTocBefore = before;
        m_stagedTocAfter = after;
        m_hasStagedTocHierarchy = true;
        return BookOpResult::success(QJsonObject {
            { QStringLiteral("staged"), true },
            { QStringLiteral("entry_count"), after.nodes.size() - 1 },
            { QStringLiteral("preorder_preserved"), true },
            { QStringLiteral("resource_id"), toc_resource->GetIdentifier() }
        }, false, true);
    });
}

BookOpResult SigilBookWorkspace::createCheckpoint(const QString &label)
{
    return invokeOp([this, label]() {
        Checkpoint checkpoint;
        checkpoint.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        checkpoint.label = label.isEmpty() ? QStringLiteral("agent") : label;
        checkpoint.bookRevision = m_revision;
        for (Resource *resource : m_book->GetFolderKeeper()->GetResourceList()) {
            if (TextResource *text = qobject_cast<TextResource *>(resource)) {
                checkpoint.texts.insert(resource->GetIdentifier(), text->GetText());
            }
        }
        m_checkpoints.append(checkpoint);
        return BookOpResult::success(QJsonObject {
            { QStringLiteral("checkpoint_id"), checkpoint.id },
            { QStringLiteral("label"), checkpoint.label },
            { QStringLiteral("book_revision"), static_cast<qint64>(m_revision) }
        });
    });
}

QJsonArray SigilBookWorkspace::listCheckpoints() const
{
    QJsonArray array;
    for (const Checkpoint &checkpoint : m_checkpoints) {
        QJsonObject item {
            { QStringLiteral("checkpoint_id"), checkpoint.id },
            { QStringLiteral("label"), checkpoint.label },
            { QStringLiteral("book_revision"), static_cast<qint64>(checkpoint.bookRevision) }
        };
        if (checkpoint.guardedTaskRestore) {
            item.insert(QStringLiteral("task_restore_point"), true);
            item.insert(QStringLiteral("sealed"), checkpoint.sealed);
            item.insert(QStringLiteral("restored"), checkpoint.restored);
            item.insert(QStringLiteral("affected_resources"),
                        QJsonArray::fromStringList(checkpoint.affectedResourceIds));
        }
        array.append(item);
    }
    return array;
}

BookOpResult SigilBookWorkspace::restoreCheckpoint(const QString &checkpoint_id)
{
    return invokeOp([this, checkpoint_id]() {
        for (const Checkpoint &checkpoint : m_checkpoints) {
            if (checkpoint.id != checkpoint_id) continue;
            if (checkpoint.guardedTaskRestore) {
                return BookOpResult::error(
                    QStringLiteral("CHECKPOINT_REQUIRES_TASK_RESTORE"),
                    QStringLiteral("Task restore points require conflict-checked restoration"));
            }
            for (auto it = checkpoint.texts.constBegin(); it != checkpoint.texts.constEnd(); ++it) {
                if (TextResource *resource = textResource(it.key())) {
                    resource->SetTextAsUndoableEdit(it.value());
                    noteText(resource, it.value());
                }
            }
            ++m_revision;
            return BookOpResult::success(QJsonObject {
                { QStringLiteral("checkpoint_id"), checkpoint.id },
                { QStringLiteral("book_revision"), static_cast<qint64>(m_revision) }
            }, true);
        }
        return BookOpResult::error(QStringLiteral("CHECKPOINT_NOT_FOUND"),
                                   QStringLiteral("Unknown checkpoint"));
    });
}

BookOpResult SigilBookWorkspace::createTaskRestorePoint(
    const QString &label, const QStringList &resource_ids)
{
    return invokeOp([this, label, resource_ids]() {
        if (!m_book || !m_book->GetFolderKeeper()) {
            return BookOpResult::error(QStringLiteral("NO_BOOK"),
                                       QStringLiteral("No book is open"));
        }
        if (resource_ids.isEmpty()) {
            return BookOpResult::error(QStringLiteral("TASK_RESTORE_EMPTY"),
                                       QStringLiteral("No text resources were selected for recovery"));
        }
        Checkpoint checkpoint;
        checkpoint.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        checkpoint.label = label.isEmpty() ? QStringLiteral("agent task") : label;
        checkpoint.bookRevision = m_revision;
        checkpoint.guardedTaskRestore = true;
        checkpoint.bookSessionId = m_bookSessionId;
        QSet<QString> seen;
        for (const QString &id_or_path : resource_ids) {
            TextResource *resource = textResource(id_or_path);
            if (!resource) {
                return BookOpResult::error(
                    QStringLiteral("TASK_RESTORE_TEXT_ONLY"),
                    QStringLiteral("Cannot snapshot non-text resource %1").arg(id_or_path));
            }
            const QString id = resource->GetIdentifier();
            if (seen.contains(id)) continue;
            seen.insert(id);
            checkpoint.affectedResourceIds.append(id);
            checkpoint.texts.insert(id, resource->GetText());
            checkpoint.expectedBookPaths.insert(id, resource->GetRelativePath());
        }
        m_checkpoints.append(checkpoint);
        return BookOpResult::success(QJsonObject {
            { QStringLiteral("checkpoint_id"), checkpoint.id },
            { QStringLiteral("label"), checkpoint.label },
            { QStringLiteral("book_session_id"), checkpoint.bookSessionId },
            { QStringLiteral("book_revision"), static_cast<qint64>(m_revision) },
            { QStringLiteral("affected_resources"),
              QJsonArray::fromStringList(checkpoint.affectedResourceIds) },
            { QStringLiteral("status"), QStringLiteral("pending") }
        });
    });
}

BookOpResult SigilBookWorkspace::sealTaskRestorePoint(const QString &checkpoint_id)
{
    return invokeOp([this, checkpoint_id]() {
        for (Checkpoint &checkpoint : m_checkpoints) {
            if (checkpoint.id != checkpoint_id) continue;
            if (!checkpoint.guardedTaskRestore) {
                return BookOpResult::error(QStringLiteral("NOT_TASK_RESTORE_POINT"),
                                           QStringLiteral("Checkpoint is not a task restore point"));
            }
            if (checkpoint.bookSessionId != m_bookSessionId) {
                return BookOpResult::error(QStringLiteral("BOOK_TARGET_CHANGED"),
                                           QStringLiteral("The task belongs to another book session"));
            }
            QJsonArray conflicts;
            for (const QString &id : checkpoint.affectedResourceIds) {
                TextResource *resource = textResource(id);
                if (!resource
                    || resource->GetRelativePath() != checkpoint.expectedBookPaths.value(id)) {
                    conflicts.append(id);
                    continue;
                }
                checkpoint.expectedPostTexts.insert(id, resource->GetText());
            }
            if (!conflicts.isEmpty()) {
                return BookOpResult::error(
                    QStringLiteral("TASK_RESTORE_SEAL_CONFLICT"),
                    QStringLiteral("A task resource changed identity while the commit was applied"),
                    QJsonObject { { QStringLiteral("conflicting_resources"), conflicts } });
            }
            checkpoint.sealed = true;
            return BookOpResult::success(QJsonObject {
                { QStringLiteral("checkpoint_id"), checkpoint.id },
                { QStringLiteral("book_session_id"), checkpoint.bookSessionId },
                { QStringLiteral("affected_resources"),
                  QJsonArray::fromStringList(checkpoint.affectedResourceIds) },
                { QStringLiteral("status"), QStringLiteral("available") }
            });
        }
        return BookOpResult::error(QStringLiteral("CHECKPOINT_NOT_FOUND"),
                                   QStringLiteral("Unknown checkpoint"));
    });
}

BookOpResult SigilBookWorkspace::restoreTaskRestorePoint(const QString &checkpoint_id)
{
    return invokeOp([this, checkpoint_id]() {
        if (m_transaction) {
            return BookOpResult::error(QStringLiteral("TRANSACTION_OPEN"),
                                       QStringLiteral("Finish or discard staged work before restoring"));
        }
        for (Checkpoint &checkpoint : m_checkpoints) {
            if (checkpoint.id != checkpoint_id) continue;
            if (!checkpoint.guardedTaskRestore) {
                return BookOpResult::error(QStringLiteral("NOT_TASK_RESTORE_POINT"),
                                           QStringLiteral("Checkpoint is not a task restore point"));
            }
            if (checkpoint.bookSessionId != m_bookSessionId) {
                return BookOpResult::error(QStringLiteral("BOOK_TARGET_CHANGED"),
                                           QStringLiteral("The task belongs to another book session"));
            }
            if (!checkpoint.sealed) {
                return BookOpResult::error(QStringLiteral("TASK_RESTORE_NOT_SEALED"),
                                           QStringLiteral("The task restore point was not completed"));
            }
            if (checkpoint.restored) {
                return BookOpResult::error(QStringLiteral("TASK_ALREADY_RESTORED"),
                                           QStringLiteral("This task was already restored"));
            }
            QJsonArray conflicts;
            for (const QString &id : checkpoint.affectedResourceIds) {
                TextResource *resource = textResource(id);
                QString reason;
                if (!resource) reason = QStringLiteral("missing");
                else if (resource->GetRelativePath() != checkpoint.expectedBookPaths.value(id)) {
                    reason = QStringLiteral("path_changed");
                } else if (resource->GetText() != checkpoint.expectedPostTexts.value(id)) {
                    reason = QStringLiteral("content_changed");
                }
                if (!reason.isEmpty()) {
                    conflicts.append(QJsonObject {
                        { QStringLiteral("resource_id"), id },
                        { QStringLiteral("reason"), reason }
                    });
                }
            }
            if (!conflicts.isEmpty()) {
                return BookOpResult::error(
                    QStringLiteral("TASK_RESTORE_CONFLICT"),
                    QStringLiteral("A resource changed after this task; nothing was restored"),
                    QJsonObject {
                        { QStringLiteral("checkpoint_id"), checkpoint.id },
                        { QStringLiteral("conflicts"), conflicts },
                        { QStringLiteral("live_book_unchanged"), true }
                    });
            }
            for (const QString &id : checkpoint.affectedResourceIds) {
                TextResource *resource = textResource(id);
                const QString before = checkpoint.texts.value(id);
                resource->SetTextAsUndoableEdit(before);
                noteText(resource, before);
            }
            checkpoint.restored = true;
            ++m_revision;
            return BookOpResult::success(QJsonObject {
                { QStringLiteral("checkpoint_id"), checkpoint.id },
                { QStringLiteral("book_session_id"), checkpoint.bookSessionId },
                { QStringLiteral("book_revision"), static_cast<qint64>(m_revision) },
                { QStringLiteral("affected_resources"),
                  QJsonArray::fromStringList(checkpoint.affectedResourceIds) },
                { QStringLiteral("restored"), true }
            }, true);
        }
        return BookOpResult::error(QStringLiteral("CHECKPOINT_NOT_FOUND"),
                                   QStringLiteral("Unknown checkpoint"));
    });
}

BookOpResult SigilBookWorkspace::discardTaskRestorePoint(const QString &checkpoint_id)
{
    return invokeOp([this, checkpoint_id]() {
        for (int i = 0; i < m_checkpoints.size(); ++i) {
            if (m_checkpoints.at(i).id != checkpoint_id) continue;
            if (!m_checkpoints.at(i).guardedTaskRestore) {
                return BookOpResult::error(QStringLiteral("NOT_TASK_RESTORE_POINT"),
                                           QStringLiteral("Checkpoint is not a task restore point"));
            }
            m_checkpoints.removeAt(i);
            return BookOpResult::success(QJsonObject {
                { QStringLiteral("checkpoint_id"), checkpoint_id },
                { QStringLiteral("discarded"), true }
            });
        }
        return BookOpResult::error(QStringLiteral("CHECKPOINT_NOT_FOUND"),
                                   QStringLiteral("Unknown checkpoint"));
    });
}

QString SigilBookWorkspace::resourceText(const QString &resource_id) const
{
    return invokeString([this, resource_id]() {
        TextResource *resource = textResource(resource_id);
        return liveText(resource);
    });
}

QString SigilBookWorkspace::workingText(const QString &resource_id) const
{
    return invokeString([this, resource_id]() {
        QString added;
        quint64 revision = 0;
        if (m_transaction && m_transaction->ReadAddedText(resource_id, &added, &revision)) return added;
        TextResource *resource = textResource(resource_id);
        return resource ? currentText(resource) : QString();
    });
}

quint64 SigilBookWorkspace::resourceRevision(const QString &resource_id) const
{
    quint64 staged_revision = 0;
    if (m_transaction
        && m_transaction->ReadAddedText(resource_id, nullptr, &staged_revision)) {
        return staged_revision;
    }
    Resource *resource = findResource(resource_id);
    return trackedRevision(resource);
}

} // namespace SigilAgent
