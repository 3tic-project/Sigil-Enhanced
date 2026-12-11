/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#include "PluginEngineering/PluginPackage.h"

#include "Misc/SafeArchiveExtractor.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QXmlStreamReader>

#include <zip.h>
#ifdef Q_OS_WIN
#include <iowin32.h>
#endif

#include <algorithm>

namespace PluginEngineering {
namespace {

constexpr int MaxFiles = 16000;
constexpr qint64 MaxFileBytes = 256LL * 1024 * 1024;
constexpr qint64 MaxTreeBytes = 512LL * 1024 * 1024;

Result failure(const QString &code, const QString &message)
{
    return {code, message, {}};
}

QString sha256(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

bool generated(const QFileInfo &info)
{
    const QString name = info.fileName().toCaseFolded();
    return name == QStringLiteral("__pycache__") || name == QStringLiteral(".ds_store")
        || name == QStringLiteral("thumbs.db") || name.endsWith(QStringLiteral(".pyc"))
        || name.endsWith(QStringLiteral(".pyo"));
}

bool excludedSource(const QFileInfo &info)
{
    const QString name = info.fileName().toCaseFolded();
    const QString suffix = info.suffix().toLower();
    return generated(info) || name.startsWith(QLatin1Char('.'))
        || name == QStringLiteral("__macosx") || name == QStringLiteral("fixtures")
        || name == QStringLiteral("tests") || name == QStringLiteral("logs")
        || name == QStringLiteral("checkpoints") || name == QStringLiteral("artifacts")
        || name == QStringLiteral("runs") || name == QStringLiteral("interactions")
        || name == QStringLiteral("secrets") || name == QStringLiteral("venv")
        || name == QStringLiteral("node_modules") || name == QStringLiteral("credentials.json")
        || name == QStringLiteral("secrets.json") || name == QStringLiteral("config.local.json")
        || QStringList{"epub", "zip", "log", "pem", "key", "tmp", "bak"}.contains(suffix);
}

bool unsafeLink(const QFileInfo &info)
{
#ifdef Q_OS_WIN
    if (info.isJunction()) return true;
#endif
    return info.isSymLink();
}

bool copyToDevice(const QString &source, QIODevice &destination, const QString &expectedDigest)
{
    QFile file(source);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly)) return false;
    char bytes[64 * 1024];
    qint64 count;
    while ((count = file.read(bytes, sizeof(bytes))) > 0) {
        if (destination.write(bytes, count) != count) return false;
        hash.addData(QByteArrayView(bytes, count));
    }
    return count == 0 && QString::fromLatin1(hash.result().toHex()) == expectedDigest;
}

bool writeJson(const QString &path, const QJsonObject &object)
{
    QSaveFile file(path);
    const QByteArray data = QJsonDocument(object).toJson(QJsonDocument::Compact);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

bool writeZip(const QString &path, const QString &name, const Tree &tree)
{
#ifdef Q_OS_WIN
    zlib_filefunc64_def functions;
    fill_win32_filefunc64W(&functions);
    const auto native = QDir::toNativeSeparators(path).toStdWString();
    zipFile out = zipOpen2_64(native.c_str(), APPEND_STATUS_CREATE, nullptr, &functions);
#else
    zipFile out = zipOpen64(QDir::toNativeSeparators(path).toUtf8().constData(), APPEND_STATUS_CREATE);
#endif
    if (!out) return false;
    bool ok = true;
    for (const FileEntry &entry : tree.files) {
        const QByteArray archiveName = (name + QLatin1Char('/') + entry.relativePath).toUtf8();
        zip_fileinfo info{};
        info.tmz_date.tm_year = 2020;
        info.tmz_date.tm_mon = 0;
        info.tmz_date.tm_mday = 1;
        info.external_fa = 0100644UL << 16;
        // Store entries verbatim so ZIP bytes are independent of a zlib version.
        if (zipOpenNewFileInZip4_64(out, archiveName.constData(), &info, nullptr, 0, nullptr, 0,
                nullptr, 0, 0, 0, -MAX_WBITS, DEF_MEM_LEVEL, Z_DEFAULT_STRATEGY,
                nullptr, 0, (3 << 8) | 20, 1 << 11, 0) != ZIP_OK) {
            ok = false;
            break;
        }
        QFile file(entry.fullPath);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        qint64 length = 0;
        ok = file.open(QIODevice::ReadOnly);
        char bytes[64 * 1024];
        while (ok) {
            const qint64 count = file.read(bytes, sizeof(bytes));
            if (count < 0) {
                ok = false;
                break;
            }
            if (count == 0) break;
            length += count;
            hash.addData(QByteArrayView(bytes, count));
            ok = length <= entry.size && zipWriteInFileInZip(out, bytes, static_cast<unsigned int>(count)) == ZIP_OK;
        }
        ok = zipCloseFileInZip(out) == ZIP_OK && ok && length == entry.size
            && QString::fromLatin1(hash.result().toHex()) == entry.digest;
        if (!ok) break;
    }
    return zipClose(out, nullptr) == ZIP_OK && ok;
}

QDir artifacts(const QString &root)
{
    return QDir(QDir(root).filePath(QStringLiteral("plugin-artifacts")));
}

} // namespace

bool validDirectoryName(const QString &name)
{
    return !name.isEmpty() && !name.startsWith(QLatin1Char('.')) && name.size() <= 128
        && !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\'))
        && !name.contains(QRegularExpression(QStringLiteral("[\\x00-\\x1f<>:\"|?*]")))
        && !name.endsWith(QLatin1Char('.')) && !name.endsWith(QLatin1Char(' '));
}

QString fileDigest(const QString &path)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) return {};
    return QString::fromLatin1(hash.result().toHex());
}

Tree readTree(const QString &root, TreeKind kind, const QStringList &selected)
{
    const QFileInfo rootInfo(root);
    if (!rootInfo.isDir() || unsafeLink(rootInfo)) {
        return {{}, {}, failure(QStringLiteral("INVALID_SOURCE"), QStringLiteral("The source directory is unavailable."))};
    }
    const QDir base(rootInfo.absoluteFilePath());
    QSet<QString> names;
    QSet<QString> wanted(selected.cbegin(), selected.cend());
    Tree tree;
    qint64 bytes = 0;
    int entries = 0;
    const auto scan = [&](const auto &walk, const QDir &directory, int depth) -> bool {
        if (depth > 32) return false;
        const auto children = directory.entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::Name);
        for (const QFileInfo &entry : children) {
            if (++entries > MaxFiles) return false;
            if ((kind == TreeKind::PackageSource && excludedSource(entry))
                || (kind == TreeKind::InstalledCode && generated(entry))) continue;
            const QString raw = base.relativeFilePath(entry.absoluteFilePath());
            const QString normalized = raw.normalized(QString::NormalizationForm_C);
            if (!SafeArchiveExtractor::safeArchivePath(base.absolutePath(), normalized)
                || normalized.contains(QRegularExpression(QStringLiteral("[\\x00-\\x1f<>:\"|?*]")))
                || names.contains(normalized.toCaseFolded()) || unsafeLink(entry)) {
                return false;
            }
            names.insert(normalized.toCaseFolded());
            if (entry.isDir()) {
                if (kind == TreeKind::Preferences) tree.directories.append(normalized);
                if (!walk(walk, QDir(entry.absoluteFilePath()), depth + 1)) return false;
            } else {
                if (!entry.isFile()) return false;
                if (!selected.isEmpty() && !wanted.remove(normalized)) continue;
                const qint64 size = entry.size();
                if (size > MaxFileBytes || size > MaxTreeBytes - bytes) return false;
                const QString digest = fileDigest(entry.absoluteFilePath());
                if (digest.isEmpty()) return false;
                bytes += size;
                tree.files.append({normalized, entry.absoluteFilePath(), digest, size});
            }
        }
        return true;
    };
    if (!scan(scan, base, 0) || !wanted.isEmpty()) {
        return {{}, {}, failure(QStringLiteral("INVALID_SOURCE"),
            QStringLiteral("A path is missing, excluded, unreadable, ambiguous, a link or over the package limits."))};
    }
    std::sort(tree.files.begin(), tree.files.end(), [](const FileEntry &a, const FileEntry &b) {
        return a.relativePath < b.relativePath;
    });
    QJsonArray inventory;
    std::sort(tree.directories.begin(), tree.directories.end());
    for (const QString &directory : std::as_const(tree.directories)) inventory.append(QJsonArray{directory});
    for (const auto &entry : std::as_const(tree.files)) {
        inventory.append(QJsonArray{entry.relativePath, entry.digest, entry.size});
    }
    tree.digest = sha256(QJsonDocument(inventory).toJson(QJsonDocument::Compact));
    return tree;
}

bool copyTree(const Tree &tree, const QString &destination)
{
    QDir dir(destination);
    if (!tree.result.ok() || QFileInfo::exists(destination) || !dir.mkpath(QStringLiteral("."))) return false;
    for (const QString &directory : tree.directories) {
        if (!dir.mkpath(directory)) return false;
    }
    for (const auto &entry : tree.files) {
        const QString path = dir.filePath(entry.relativePath);
        if (!dir.mkpath(QFileInfo(path).absolutePath()) || !QFile::copy(entry.fullPath, path)
            || fileDigest(path) != entry.digest) return false;
    }
    return true;
}

Manifest readManifest(const QString &directory)
{
    Manifest result;
    QFile file(QDir(directory).filePath(QStringLiteral("plugin.xml")));
    QXmlStreamReader xml(&file);
    QString field = QStringLiteral("plugin");
    const auto fail = [&](const QString &detail) {
        result.result = failure(QStringLiteral("INVALID_MANIFEST"), QStringLiteral("plugin.xml: %1").arg(detail));
        result.result.data = {{"field", field}, {"line", xml.lineNumber()}, {"column", xml.columnNumber()}};
        return result;
    };
    if (file.size() > 1024 * 1024 || !file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("The manifest is unreadable or exceeds 1 MiB."));
    }
    while (!xml.atEnd() && !xml.isStartElement()) {
        if (xml.readNext() == QXmlStreamReader::DTD) return fail(QStringLiteral("Do not declare a DTD."));
    }
    if (!xml.isStartElement() || xml.name() != QLatin1String("plugin")) return fail(QStringLiteral("Use <plugin> as the root element."));
    while (xml.readNextStartElement()) {
        const QString key = xml.name().toString();
        field = key;
        if (key == QLatin1String("api")) {
            const int version = xml.attributes().value(QLatin1String("version")).toInt();
            const QString interfaceName = xml.attributes().value(QLatin1String("interface")).toString();
            if ((version != 1 && version != 2) || (version == 2 && interfaceName != QLatin1String("live"))) {
                return fail(QStringLiteral("Use <api version=\"2\" interface=\"live\"/> for Live v2, or omit <api> for Legacy v1."));
            }
            result.plugin.set_api(version, interfaceName);
            xml.skipCurrentElement();
        } else if (key == QLatin1String("events") || key == QLatin1String("permissions")) {
            const bool events = key == QLatin1String("events");
            while (xml.readNextStartElement()) {
                if (xml.name() == (events ? QLatin1String("event") : QLatin1String("permission"))) {
                    const QString text = xml.readElementText();
                    if (events) result.plugin.add_event(text);
                    else result.plugin.add_permission(text);
                } else {
                    xml.skipCurrentElement();
                }
            }
        } else if (key == QLatin1String("name")) result.plugin.set_name(xml.readElementText());
        else if (key == QLatin1String("author")) result.plugin.set_author(xml.readElementText());
        else if (key == QLatin1String("description")) result.plugin.set_description(xml.readElementText(QXmlStreamReader::IncludeChildElements));
        else if (key == QLatin1String("type")) result.plugin.set_type(xml.readElementText());
        else if (key == QLatin1String("engine")) result.plugin.set_engine(xml.readElementText());
        else if (key == QLatin1String("version")) result.plugin.set_version(xml.readElementText());
        else if (key == QLatin1String("oslist")) result.plugin.set_oslist(xml.readElementText());
        else if (key == QLatin1String("autostart")) result.plugin.set_autostart(xml.readElementText());
        else if (key == QLatin1String("autoclose")) result.plugin.set_autoclose(xml.readElementText());
        else if (key == QLatin1String("lifetime")) result.plugin.set_lifetime(xml.readElementText());
        else if (key == QLatin1String("license")) result.license = xml.readElementText();
        else xml.skipCurrentElement();
    }
    while (!xml.atEnd()) xml.readNext();
    if (xml.hasError()) {
        if (field == QLatin1String("engine")) {
            return fail(QStringLiteral("<engine> contains text such as python3 for Live v2 or python3.4 for Legacy v1."));
        }
        return fail(xml.errorString().left(240));
    }
    if (result.plugin.get_name().trimmed().isEmpty() || result.plugin.get_name().size() > 256) {
        field = QStringLiteral("name");
        return fail(QStringLiteral("Provide a nonempty plugin name of up to 256 characters."));
    }
    if (!QStringList{"edit", "input", "output", "validation"}.contains(result.plugin.get_type())) {
        field = QStringLiteral("type");
        return fail(QStringLiteral("Use edit, input, output or validation as the plugin type."));
    }
    if (!Plugin::SupportedEngines().contains(result.plugin.get_engine())) {
        field = QStringLiteral("engine");
        return fail(QStringLiteral("Use python3 for Live v2 or python3.4 for Legacy v1."));
    }
    if (!result.plugin.isvalid()) {
        field = QStringLiteral("oslist");
        return fail(QStringLiteral("The manifest excludes this operating system."));
    }
    if (result.plugin.get_version().size() > 128) {
        field = QStringLiteral("version");
        return fail(QStringLiteral("The plugin version exceeds 128 characters."));
    }
    const QFileInfo entry(QDir(directory).filePath(QStringLiteral("plugin.py")));
    if (!entry.isFile() || unsafeLink(entry)) {
        field = QStringLiteral("plugin.py");
        return fail(QStringLiteral("The archive needs a regular plugin.py next to its manifest."));
    }
    return result;
}

Result extractPackage(const QString &zip, const QString &destination)
{
    SafeArchiveExtractor::Limits limits;
    limits.maxEntries = MaxFiles;
    limits.maxSingleFileBytes = MaxFileBytes;
    limits.maxTotalBytes = MaxTreeBytes;
    const auto extracted = SafeArchiveExtractor::extract(zip, destination, limits);
    if (!extracted.ok) {
        return failure(QStringLiteral("INVALID_ARCHIVE"), SafeArchiveExtractor::errorMessage(extracted));
    }
    QSet<QString> roots;
    for (const auto &entry : extracted.entries) roots.insert(entry.path.section(QLatin1Char('/'), 0, 0));
    if (roots.size() != 1 || !validDirectoryName(*roots.cbegin())) {
        return failure(QStringLiteral("INVALID_ARCHIVE"), QStringLiteral("The ZIP needs one plugin directory."));
    }
    const QString id = *roots.cbegin();
    const QString folder = QDir(destination).filePath(id);
    const Manifest manifest = readManifest(folder);
    if (!manifest.result.ok()) return manifest.result;
    const Tree tree = readTree(folder, TreeKind::InstalledCode);
    if (!tree.result.ok()) return tree.result;
    return {{}, {}, {{"plugin_id", id}, {"name", manifest.plugin.get_name()},
                     {"version", manifest.plugin.get_version()}, {"source_digest", tree.digest},
                     {"runtime", manifest.plugin.get_declared_runtime() == Plugin::LiveRuntime ? "live-v2" : "legacy-v1"},
                     {"license", manifest.license}}};
}

Result buildArtifact(const QString &prefsRoot, const QString &source, const QStringList &selected,
                     const QString &apiFingerprint, const QString &origin,
                     const QString &expectedSourceDigest)
{
    const QFileInfo sourceInfo(source);
    if (!sourceInfo.isAbsolute()) {
        return failure(QStringLiteral("INVALID_SOURCE"), QStringLiteral("Provide an absolute plugin source directory."));
    }
    const QString id = QDir(sourceInfo.absoluteFilePath()).dirName().normalized(QString::NormalizationForm_C);
    if (!validDirectoryName(id) || id.contains(QLatin1Char('_')) || id.contains(QLatin1Char('.'))) {
        return failure(QStringLiteral("INVALID_PLUGIN_ID"), QStringLiteral("The source folder name must be a portable Sigil ZIP basename."));
    }
    if (QSet<QString>(selected.cbegin(), selected.cend()).size() != selected.size()) {
        return failure(QStringLiteral("INVALID_SOURCE"), QStringLiteral("The packaging file list contains duplicates."));
    }
    const Manifest manifest = readManifest(sourceInfo.absoluteFilePath());
    if (!manifest.result.ok()) return manifest.result;
    const Tree tree = readTree(sourceInfo.absoluteFilePath(), TreeKind::PackageSource, selected);
    if (!tree.result.ok()) return tree.result;
    if (!expectedSourceDigest.isEmpty() && tree.digest != expectedSourceDigest) {
        return failure(QStringLiteral("SOURCE_HASH_MISMATCH"), QStringLiteral("The source differs from the expected digest."));
    }
    const QString lock = QDir(sourceInfo.absoluteFilePath()).filePath(QStringLiteral("dependencies.lock.json"));
    const QString dependencyDigest = fileDigest(lock);
    const QDir root = artifacts(prefsRoot);
    if (!root.mkpath(QStringLiteral("."))) {
        return failure(QStringLiteral("ARTIFACT_WRITE_FAILED"), QStringLiteral("Could not create the artifact directory."));
    }
    QTemporaryDir scratch(root.filePath(QStringLiteral(".build-XXXXXX")));
    const QString zip = QDir(scratch.path()).filePath(QStringLiteral("candidate.zip"));
    if (!scratch.isValid() || !writeZip(zip, id, tree)) {
        return failure(QStringLiteral("ARTIFACT_WRITE_FAILED"), QStringLiteral("Could not build the ZIP. The source may have changed."));
    }
    const QString verified = QDir(scratch.path()).filePath(QStringLiteral("verified"));
    if (!QDir().mkdir(verified)) return failure(QStringLiteral("ARTIFACT_WRITE_FAILED"), QStringLiteral("Could not prepare archive verification."));
    Result result = extractPackage(zip, verified);
    if (!result.ok()) return result;
    if (result.data.value("source_digest") != tree.digest || fileDigest(lock) != dependencyDigest) {
        return failure(QStringLiteral("SOURCE_HASH_MISMATCH"), QStringLiteral("The verified ZIP differs from the source inventory."));
    }
    const QString digest = fileDigest(zip);
    if (digest.isEmpty()) return failure(QStringLiteral("ARTIFACT_WRITE_FAILED"), QStringLiteral("Could not hash the built ZIP."));
    const QDir delivery(root.filePath(digest));
    if (!delivery.mkpath(QStringLiteral("."))) {
        return failure(QStringLiteral("ARTIFACT_WRITE_FAILED"), QStringLiteral("Could not create the artifact delivery directory."));
    }
    const QString publishedZip = delivery.filePath(id + QStringLiteral(".zip"));
    if (fileDigest(publishedZip) != digest && !QFile::rename(zip, publishedZip)
        && fileDigest(publishedZip) != digest) {
        return failure(QStringLiteral("ARTIFACT_WRITE_FAILED"), QStringLiteral("Could not save the verified ZIP."));
    }
    result.data.insert("artifact_digest", digest);
    result.data.insert("builder", QStringLiteral("sigil-minizip-store-v1"));
    result.data.insert("host_version", QCoreApplication::applicationVersion());
    result.data.insert("host_api_fingerprint", apiFingerprint);
    result.data.insert("origin", origin.left(512));
    result.data.insert("source_directory", sourceInfo.absoluteFilePath());
    result.data.insert("selected_files", QJsonArray::fromStringList(selected));
    result.data.insert("zip_name", QString(id + QStringLiteral(".zip")));
    result.data.insert("zip_path", publishedZip);
    result.data.insert("verification", QStringLiteral("archive_verified"));
    result.data.insert("test_report_id", QJsonValue(QJsonValue::Null));
    if (!dependencyDigest.isEmpty()) result.data.insert("dependency_lock_digest", dependencyDigest);
    if (!writeJson(root.filePath(digest + QStringLiteral(".json")), result.data)) {
        return failure(QStringLiteral("ARTIFACT_WRITE_FAILED"), QStringLiteral("Could not save the artifact manifest."));
    }
    return result;
}

Result inspectArtifact(const QString &prefsRoot, const QString &artifactDigest, bool checkSource)
{
    static const QRegularExpression digestFormat(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    if (!digestFormat.match(artifactDigest).hasMatch()) {
        return failure(QStringLiteral("ARTIFACT_NOT_FOUND"), QStringLiteral("Unknown artifact digest."));
    }
    const QDir root = artifacts(prefsRoot);
    QFile manifest(root.filePath(artifactDigest + QStringLiteral(".json")));
    if (manifest.size() > 4 * 1024 * 1024 || !manifest.open(QIODevice::ReadOnly)) {
        return failure(QStringLiteral("ARTIFACT_NOT_FOUND"), QStringLiteral("The artifact manifest is unavailable."));
    }
    QJsonObject meta = QJsonDocument::fromJson(manifest.readAll()).object();
    const QString pluginId = meta.value("plugin_id").toString();
    if (!validDirectoryName(pluginId)) {
        return failure(QStringLiteral("ARTIFACT_STALE"), QStringLiteral("The artifact manifest has an invalid plugin ID."));
    }
    QString zip = root.filePath(artifactDigest + QLatin1Char('/') + pluginId + QStringLiteral(".zip"));
    if (!QFileInfo::exists(zip)) zip = root.filePath(artifactDigest + QStringLiteral(".zip"));
    if (meta.value("artifact_digest") != artifactDigest || fileDigest(zip) != artifactDigest) {
        return failure(QStringLiteral("ARTIFACT_STALE"), QStringLiteral("The saved ZIP differs from the artifact digest."));
    }
    if (checkSource) {
        QStringList selected;
        for (const QJsonValue &file : meta.value("selected_files").toArray()) selected.append(file.toString());
        const QString source = meta.value("source_directory").toString();
        const Tree tree = readTree(source, TreeKind::PackageSource, selected);
        const QString lock = QDir(source).filePath(QStringLiteral("dependencies.lock.json"));
        if (!tree.result.ok() || meta.value("source_digest") != tree.digest
            || meta.value("dependency_lock_digest").toString() != fileDigest(lock)) {
            return failure(QStringLiteral("ARTIFACT_STALE"), QStringLiteral("The plugin source or dependency lock changed. Build it again."));
        }
    }
    meta.insert("zip_path", zip);
    QFile report(root.filePath(artifactDigest + QStringLiteral(".test.json")));
    if (report.size() <= 4096 && report.open(QIODevice::ReadOnly)) {
        const auto test = QJsonDocument::fromJson(report.readAll()).object();
        if (test.value("artifact_digest") == artifactDigest
            && test.value("source_digest") == meta.value("source_digest")) {
            meta.insert("test_report_id", test.value("run_id"));
            meta.insert("runtime_test", test);
        }
    }
    return {{}, {}, meta};
}

bool recordArtifactTest(const QString &prefsRoot, const QString &artifactDigest, const QJsonObject &report)
{
    const Result artifact = inspectArtifact(prefsRoot, artifactDigest, false);
    if (!artifact.ok() || report.value("source_digest") != artifact.data.value("source_digest")
        || report.value("artifact_digest") != artifactDigest || report.value("run_id").toString().isEmpty()) return false;
    return writeJson(artifacts(prefsRoot).filePath(artifactDigest + QStringLiteral(".test.json")), report);
}

Result exportArtifact(const QString &prefsRoot, const QString &artifactDigest, const QString &destination)
{
    Result result = inspectArtifact(prefsRoot, artifactDigest, true);
    if (!result.ok()) return result;
    const QString id = result.data.value("plugin_id").toString();
    const QString stem = QFileInfo(destination).completeBaseName().normalized(QString::NormalizationForm_C);
    if (QFileInfo(destination).suffix().compare(QStringLiteral("zip"), Qt::CaseInsensitive) != 0
        || (stem != id && !stem.startsWith(id + QLatin1Char('_')))) {
        return failure(QStringLiteral("INVALID_DESTINATION"), QStringLiteral("Name the ZIP after the plugin folder, optionally followed by _version."));
    }
    QSaveFile out(destination);
    if (!out.open(QIODevice::WriteOnly) || !copyToDevice(result.data.value("zip_path").toString(), out, artifactDigest)
        || !out.commit()) {
        return failure(QStringLiteral("ARTIFACT_WRITE_FAILED"), QStringLiteral("Could not export the ZIP."));
    }
    result.data.insert("exported_path", destination);
    return result;
}

} // namespace PluginEngineering
