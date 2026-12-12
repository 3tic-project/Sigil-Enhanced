/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#include "PluginEngineering/PluginProject.h"

#include "Misc/SafeArchiveExtractor.h"
#include "Misc/TempFolder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>
#include <QUuid>
#include <QXmlStreamWriter>

namespace PluginEngineering {
namespace {

constexpr int MaxProjects = 32;
constexpr int MaxTextBytes = 128 * 1024;
constexpr int MaxPageItems = 16;

Result error(const QString &code, const QString &message, const QJsonObject &data = {})
{
    return {code, message, data};
}

Result missing()
{
    return error(QStringLiteral("PROJECT_NOT_FOUND"), QStringLiteral("The project is unavailable in this book window."));
}

bool portableId(const QString &id)
{
    static const QRegularExpression pattern(QStringLiteral("\\A[A-Za-z][A-Za-z0-9-]{0,63}\\z"));
    return pattern.match(id).hasMatch();
}

bool safeProjectPath(const QString &root, const QString &path, QString *target)
{
    QString normalized;
    if (!SafeArchiveExtractor::safeArchivePath(root, path, target, &normalized)
        || normalized != path || path.contains(QRegularExpression(QStringLiteral("[\\x00-\\x1f<>:\"|?*]")))) return false;
    QDir parent(root);
    const QStringList pieces = path.split(QLatin1Char('/'));
    if (pieces.size() > 32) return false;
    for (const QString &part : pieces) {
        const auto siblings = parent.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QString &sibling : siblings) {
            if (sibling != part && sibling.normalized(QString::NormalizationForm_C).toCaseFolded() == part.toCaseFolded()) {
                return false;
            }
        }
        const QFileInfo info(parent.filePath(part));
        if (info.isSymLink() || info.isJunction()) return false;
        parent.setPath(info.absoluteFilePath());
    }
    return true;
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

QByteArray manifestXml(const QString &name, const QString &type, const QString &version, bool live)
{
    QByteArray data;
    QXmlStreamWriter xml(&data);
    xml.setAutoFormatting(true);
    xml.writeStartDocument();
    xml.writeStartElement(QStringLiteral("plugin"));
    xml.writeTextElement(QStringLiteral("name"), name);
    xml.writeTextElement(QStringLiteral("type"), type);
    xml.writeTextElement(QStringLiteral("version"), version);
    xml.writeTextElement(QStringLiteral("engine"), live ? QStringLiteral("python3") : QStringLiteral("python3.4"));
    if (live) {
        xml.writeEmptyElement(QStringLiteral("api"));
        xml.writeAttribute(QStringLiteral("version"), QStringLiteral("2"));
        xml.writeAttribute(QStringLiteral("interface"), QStringLiteral("live"));
        xml.writeTextElement(QStringLiteral("lifetime"), QStringLiteral("command"));
    }
    xml.writeEndElement();
    xml.writeEndDocument();
    return data;
}

} // namespace

ProjectStore::ProjectStore(const QString &bookDirectory)
    : m_workspaceParent(bookDirectory.isEmpty() ? QString() : QFileInfo(bookDirectory).absolutePath())
{
}

ProjectStore::~ProjectStore() = default;

Result ProjectStore::add(const QString &pluginId, const Tree *source)
{
    if (m_workspaceParent.isEmpty()) return error(QStringLiteral("NO_BOOK"), QStringLiteral("Open a book to create a temporary plugin project."));
    if (m_projects.size() >= MaxProjects) return error(QStringLiteral("PROJECT_LIMIT"), QStringLiteral("This window already contains 32 temporary projects."));
    if (!m_root) {
        // Keep source beside the expanded Book so EPUB exports cannot pick it up.
        auto owned = std::make_unique<TempFolder>(m_workspaceParent);
        owned->DeferCleanup();
        if (owned->GetPath().isEmpty()) return error(QStringLiteral("WORKSPACE_WRITE_FAILED"), QStringLiteral("Could not create the book's project workspace."));
        m_root = std::move(owned);
    }
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString directory = QDir(m_root->GetPath()).filePath(id + QLatin1Char('/') + pluginId);
    const bool ready = source ? copyTree(*source, directory) : QDir().mkpath(directory);
    if (!ready) return error(QStringLiteral("WORKSPACE_WRITE_FAILED"), QStringLiteral("Could not initialize the temporary plugin project."));
    const Project project{id, pluginId, directory, 1, source ? source->digest : QString()};
    m_projects.insert(id, project);
    m_order.append(id);
    return describe(project);
}

Result ProjectStore::create(const QString &pluginId, const QString &name, const QString &type,
                            const QString &runtime, const QString &version)
{
    if (!portableId(pluginId) || name.trimmed().isEmpty() || name.size() > 160
        || !QStringList{"edit", "validation", "input", "output"}.contains(type)
        || !QStringList{"live-v2", "legacy-v1"}.contains(runtime) || version.size() > 64) {
        return error(QStringLiteral("INVALID_ARGUMENT"), QStringLiteral("Provide a portable plugin ID, name, type and supported runtime."));
    }
    for (const auto &project : std::as_const(m_projects)) {
        if (project.pluginId.compare(pluginId, Qt::CaseInsensitive) == 0) {
            return error(QStringLiteral("PROJECT_EXISTS"), QStringLiteral("This book already has a project with that plugin ID."), describe(project).data);
        }
    }
    const Result created = add(pluginId);
    if (!created.ok()) return created;
    const QString id = created.data.value("project_id").toString();
    const QDir dir(m_projects.value(id).directory);
    const bool live = runtime == QLatin1String("live-v2");
    const QByteArray starter = live
        ? QByteArray("def run(plugin):\n    # Implement the plugin using the Live v2 APIs.\n    return 0\n")
        : QByteArray("def run(container):\n    # Implement the plugin using the Legacy v1 container.\n    return 0\n");
    if (!writeFile(dir.filePath(QStringLiteral("plugin.xml")), manifestXml(name.trimmed(), type, version, live))
        || !writeFile(dir.filePath(QStringLiteral("plugin.py")), starter)) {
        m_projects.remove(id);
        m_order.removeAll(id);
        return error(QStringLiteral("WORKSPACE_WRITE_FAILED"), QStringLiteral("Could not write the starter files."));
    }
    return describe(id);
}

Result ProjectStore::importInstalled(const QString &pluginId, const QString &sourceDirectory)
{
    if (!validDirectoryName(pluginId)) return error(QStringLiteral("INVALID_PLUGIN_ID"), QStringLiteral("The installed plugin ID is invalid."));
    for (const auto &project : std::as_const(m_projects)) {
        if (project.pluginId.compare(pluginId, Qt::CaseInsensitive) == 0) {
            return error(QStringLiteral("PROJECT_EXISTS"), QStringLiteral("This book already has a project for that plugin."), describe(project).data);
        }
    }
    const Tree source = readTree(sourceDirectory, TreeKind::InstalledCode);
    if (!source.result.ok()) return source.result;
    return add(pluginId, &source);
}

Result ProjectStore::describe(const Project &project) const
{
    QJsonObject data{{"project_id", project.id}, {"plugin_id", project.pluginId},
                     {"revision", project.revision}, {"source_directory", project.directory}};
    if (!project.installedDigest.isEmpty()) data.insert("base_installed_digest", project.installedDigest);
    const Manifest manifest = readManifest(project.directory);
    if (manifest.result.ok()) {
        data.insert("runtime", manifest.plugin.get_declared_runtime() == Plugin::LiveRuntime ? "live-v2" : "legacy-v1");
        data.insert("type", manifest.plugin.get_type());
        data.insert("name", manifest.plugin.get_name());
    }
    return {{}, {}, data};
}

Result ProjectStore::describe(const QString &id) const
{
    const auto project = m_projects.constFind(id);
    return project == m_projects.cend() ? missing() : describe(project.value());
}

Result ProjectStore::list(int offset) const
{
    const qsizetype end = qMin<qsizetype>(m_order.size(), static_cast<qsizetype>(offset) + MaxPageItems);
    QJsonArray projects;
    for (qsizetype i = offset; i < end; ++i) {
        QJsonObject summary = describe(m_order.at(i)).data;
        summary.remove("source_directory");
        projects.append(summary);
    }
    QJsonObject data{{"projects", projects}, {"total", m_order.size()}};
    if (end < m_order.size()) data.insert("next_offset", end);
    return {{}, {}, data};
}

Result ProjectStore::listFiles(const QString &id, int offset) const
{
    auto project = describe(id);
    if (!project.ok()) return project;
    const Tree tree = readTree(project.data.value("source_directory").toString(), TreeKind::InstalledCode);
    if (!tree.result.ok()) return tree.result;
    const qsizetype end = qMin<qsizetype>(tree.files.size(), static_cast<qsizetype>(offset) + MaxPageItems);
    QJsonArray files;
    for (qsizetype i = offset; i < end; ++i) {
        const auto &file = tree.files.at(i);
        files.append(QJsonObject{{"path", file.relativePath}, {"size", file.size}, {"sha256", file.digest}});
    }
    project.data.remove("source_directory");
    project.data.insert("files", files);
    project.data.insert("total", tree.files.size());
    if (end < tree.files.size()) project.data.insert("next_offset", end);
    return project;
}

static Result readText(const QString &root, const QString &path, QString &text)
{
    QString target;
    if (!safeProjectPath(root, path, &target)) {
        return error("WORKSPACE_PATH_INVALID", "Provide a safe, relative project path.");
    }
    QFile file(target);
    if (!QFileInfo(target).isFile() || !file.open(QIODevice::ReadOnly)) {
        return error("FILE_UNAVAILABLE", "Could not open project file.");
    }
    const QByteArray bytes = file.read(MaxTextBytes + 1);
    if (bytes.size() > MaxTextBytes || file.error() != QFile::NoError) {
        return error("FILE_UNAVAILABLE", "Could not read a complete file within 128 KiB.");
    }
    QStringDecoder decode(QStringDecoder::Utf8, QStringConverter::Flag::Stateless | QStringConverter::Flag::ConvertInitialBom);
    text = decode(bytes);
    if (decode.hasError() || text.contains(QChar::Null)) return error("NOT_TEXT", "The file is not UTF-8 text.");
    return {};
}

Result ProjectStore::read(const QString &id, const QString &path, int offset, int startLine, int endLine) const
{
    const auto project = m_projects.constFind(id);
    if (project == m_projects.cend()) return missing();
    QString text;
    const Result loaded = readText(project->directory, path, text);
    if (!loaded.ok()) return loaded;
    if (startLine && offset) return error("INVALID_ARGUMENT", "Use start_line or offset_utf16.");
    const auto lineStart = [&text](int line) {
        int position = 0;
        for (int i = 1; i < line; ++i) {
            position = text.indexOf(QLatin1Char('\n'), position) + 1;
            if (!position) return -1;
        }
        return position;
    };
    if (startLine) offset = lineStart(startLine);
    if (offset < 0 || offset > text.size() || (offset < text.size() && text.at(offset).isLowSurrogate())) {
        return error("INVALID_ARGUMENT", "Offset outside the text or splitting a Unicode character.");
    }
    const int first = 1 + QStringView(text).left(offset).count(QLatin1Char('\n'));
    if (endLine && endLine < first) return error("INVALID_ARGUMENT", "Invalid line range.");
    int limit = text.size();
    if (endLine && endLine <= limit) {
        const int after = lineStart(endLine + 1);
        if (after >= 0) limit = after;
    }
    // Leave space for the tool envelope inside HistoryAssembler's 8 KiB projection.
    QJsonObject data{{"project_id", id}, {"path", path}, {"revision", project->revision},
                     {"offset_utf16", offset}, {"start_line", first}};
    int end = qMin(offset + 8192, limit);
    for (;;) {
        if (end < limit && text.at(end).isLowSurrogate()) --end;
        data.insert("text", text.mid(offset, end - offset));
        if (QJsonDocument(data).toJson(QJsonDocument::Compact).size() <= 7600) break;
        if (end <= offset + 1) return error("INVALID_ARGUMENT", "Path exceeds page budget.");
        end = offset + (end - offset) * 7 / 8;
    }
    if (end < limit) data.insert("next_offset_utf16", end);
    return {{}, {}, data};
}

Result ProjectStore::patch(const QString &id, const QString &path, const QString &search,
                           const QString &replacement, qint64 expectedRevision)
{
    const auto project = m_projects.constFind(id);
    if (project == m_projects.cend()) return missing();
    if (project->revision != expectedRevision) return error("STALE_PROJECT_REVISION", "Read the current revision.");
    QString text;
    const Result loaded = readText(project->directory, path, text);
    if (!loaded.ok()) return loaded;
    const auto at = text.indexOf(search);
    if (search.isEmpty() || at < 0 || text.indexOf(search, at + 1) >= 0) {
        return error("PATCH_CONTEXT_MISMATCH", "Provide exactly one matching nonempty search string.");
    }
    text.replace(at, search.size(), replacement);
    return write(id, path, text, expectedRevision);
}

Result ProjectStore::removeOrRename(const QString &id, const QString &path, const QString &destination,
                                    qint64 expectedRevision)
{
    auto project = m_projects.find(id);
    if (project == m_projects.end()) return missing();
    if (project->revision != expectedRevision) return error("STALE_PROJECT_REVISION", "Read the current revision.");
    QString source, target;
    if (!safeProjectPath(project->directory, path, &source) || !QFileInfo(source).isFile()
        || (!destination.isEmpty() && (!safeProjectPath(project->directory, destination, &target)
                                       || QFileInfo::exists(target)))) {
        return error("WORKSPACE_PATH_INVALID", "Provide an existing project file and an unused relative destination.");
    }
    const bool done = destination.isEmpty() ? QFile::remove(source)
        : QDir().mkpath(QFileInfo(target).absolutePath()) && QFile::rename(source, target);
    if (!done) return error("WORKSPACE_WRITE_FAILED", "Could not delete or rename the project file.");
    return {{}, {}, {{"project_id", id}, {"path", path}, {"destination", destination}, {"revision", ++project->revision}}};
}

Result ProjectStore::write(const QString &id, const QString &path, const QString &text, qint64 expectedRevision)
{
    auto project = m_projects.find(id);
    if (project == m_projects.end()) return missing();
    if (expectedRevision != project->revision) {
        return error(QStringLiteral("STALE_PROJECT_REVISION"), QStringLiteral("The project changed. Read its current revision."),
                     {{"revision", project->revision}});
    }
    QString target;
    const QByteArray bytes = text.toUtf8();
    if (!safeProjectPath(project->directory, path, &target) || bytes.size() > MaxTextBytes
        || text.contains(QChar::Null) || QFileInfo(target).isDir()) {
        return error(QStringLiteral("WORKSPACE_PATH_INVALID"), QStringLiteral("Provide a relative file path and up to 128 KiB of UTF-8 text."));
    }
    if (!QDir().mkpath(QFileInfo(target).absolutePath()) || !writeFile(target, bytes)) {
        return error(QStringLiteral("WORKSPACE_WRITE_FAILED"), QStringLiteral("Could not write the project file."));
    }
    ++project->revision;
    return {{}, {}, {{"project_id", id}, {"path", path}, {"revision", project->revision}, {"size", bytes.size()}}};
}

} // namespace PluginEngineering
