/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#include "PluginEngineering/PluginDeployment.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>
#include <utility>

namespace PluginEngineering {
namespace {

Result failure(const QString &code, const QString &message, const QJsonObject &data = {})
{
    return {code, message, data};
}

QString keyFor(const QString &id)
{
    return QString::fromLatin1(QCryptographicHash::hash(
        id.normalized(QString::NormalizationForm_C).toCaseFolded().toUtf8(),
        QCryptographicHash::Sha256).toHex());
}

bool present(const QString &path)
{
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}

bool moveDirectory(const QString &from, const QString &to)
{
    return !present(to) && QFileInfo(from).isDir() && QDir().rename(from, to);
}

QString uid()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

bool isUuid(const QString &id)
{
    const QUuid uuid(id);
    return !uuid.isNull() && uuid.toString(QUuid::WithoutBraces) == id;
}

QString lockPath(const QString &root, const QString &name)
{
    const QDir locks(QDir(root).filePath(QStringLiteral("locks")));
    if (!locks.mkpath(QStringLiteral("."))) return {};
    return locks.filePath(name + QStringLiteral(".lock"));
}

std::unique_ptr<QLockFile> tryLock(const QString &path)
{
    if (path.isEmpty()) return {};
    auto lock = std::make_unique<QLockFile>(path);
    // Qt checks stale process ownership. An old timestamp alone is insufficient.
    lock->setStaleLockTime(0);
    if (!lock->tryLock()) return {};
    return lock;
}

QString leaseDir(const QString &root, const QString &key)
{
    return QDir(root).filePath(QStringLiteral("running/") + key);
}

bool hasActiveLease(const QString &root, const QString &key)
{
    QDir dir(leaseDir(root, key));
    for (const QString &file : dir.entryList({QStringLiteral("*.lock")}, QDir::Files)) {
        if (!tryLock(dir.filePath(file))) return true;
    }
    return false;
}

QJsonObject readJson(const QString &path)
{
    QFile file(path);
    if (file.size() > 1024 * 1024 || !file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool writeJson(const QString &path, const QJsonObject &object)
{
    QSaveFile file(path);
    const QByteArray data = QJsonDocument(object).toJson(QJsonDocument::Compact);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

Tree readOptionalTree(const QString &path, TreeKind kind)
{
    return present(path) ? readTree(path, kind) : Tree();
}

QString digestOf(const QString &path, TreeKind kind)
{
    const Tree tree = readOptionalTree(path, kind);
    return tree.result.ok() ? tree.digest : QStringLiteral("unreadable");
}

bool restoreOne(const QString &installed, const QString &backup, const QString &discard,
                const QString &previous, const QString &candidate, TreeKind kind)
{
    const QString actual = digestOf(installed, kind);
    if (actual == previous && !present(backup)) return true;
    // Verify the backup before moving away any usable candidate.
    if (digestOf(backup, kind) != previous) return false;
    if (!actual.isEmpty() && (actual != candidate || !moveDirectory(installed, discard))) return false;
    return previous.isEmpty() || moveDirectory(backup, installed);
}

QString safeNameKey(const QString &name)
{
    return name.normalized(QString::NormalizationForm_C).toCaseFolded();
}

Result busy()
{
    return failure(QStringLiteral("PLUGIN_BUSY"), QStringLiteral("A plugin run or another deployment is active. Try again after it finishes."));
}

} // namespace

RunLease::RunLease(std::unique_ptr<QLockFile> lock) : m_lock(std::move(lock)) {}
RunLease::~RunLease() = default;

Deployment::Deployment(const QString &prefsRoot, BeforeCommit beforeCommit)
    : m_root(prefsRoot), m_beforeCommit(std::move(beforeCommit))
{
}

QString Deployment::statePath(const QString &key) const
{
    return QDir(m_root).filePath(QStringLiteral("plugin-deployments/") + key);
}

QString Deployment::codePath(const QString &id) const
{
    return QDir(m_root).filePath(QStringLiteral("plugins/") + id);
}

QString Deployment::prefsPath(const QString &id) const
{
    return QDir(m_root).filePath(QStringLiteral("plugins_prefs/") + id);
}

std::shared_ptr<RunLease> Deployment::acquireRun(const QString &id, QString *error) const
{
    if (!validDirectoryName(id)) {
        if (error) *error = QStringLiteral("Invalid plugin directory identity.");
        return {};
    }
    const QString root = statePath(QString());
    const QString key = keyFor(id);
    auto guard = tryLock(lockPath(root, key));
    if (!guard || present(QDir(statePath(key)).filePath(QStringLiteral("journal.json")))) {
        if (error) *error = QStringLiteral("The plugin has a deployment or recovery in progress.");
        return {};
    }
    const QDir dir(leaseDir(root, key));
    auto marker = dir.mkpath(QStringLiteral("."))
        ? tryLock(dir.filePath(uid() + QStringLiteral(".lock"))) : nullptr;
    if (!marker) {
        if (error) *error = QStringLiteral("Could not register the plugin run.");
        return {};
    }
    return std::shared_ptr<RunLease>(new RunLease(std::move(marker)));
}

Result Deployment::installZip(const QString &zip, bool replace,
                              std::optional<QString> expectedInstalled, const QString &expectedArtifact) const
{
    const QDir root(statePath(QString()));
    if (!root.mkpath(QStringLiteral("."))) {
        return failure(QStringLiteral("DEPLOY_WRITE_FAILED"), QStringLiteral("Could not create deployment storage."));
    }
    QTemporaryDir incoming(root.filePath(QStringLiteral(".incoming-XXXXXX")));
    if (!incoming.isValid()) return failure(QStringLiteral("DEPLOY_WRITE_FAILED"), QStringLiteral("Could not prepare the candidate."));
    const QString archive = QDir(incoming.path()).filePath(QStringLiteral("candidate.zip"));
    if (QFileInfo(zip).size() > 576LL * 1024 * 1024 || !QFile::copy(zip, archive)) {
        return failure(QStringLiteral("INVALID_ARCHIVE"), QStringLiteral("Could not read the candidate ZIP or it exceeds the size limit."));
    }
    const QString artifact = fileDigest(archive);
    if (artifact.isEmpty() || (!expectedArtifact.isEmpty() && expectedArtifact != artifact)) {
        return failure(QStringLiteral("ARTIFACT_STALE"), QStringLiteral("The ZIP digest changed."));
    }
    const QString extract = QDir(incoming.path()).filePath(QStringLiteral("extracted"));
    if (!QDir().mkdir(extract)) return failure(QStringLiteral("DEPLOY_WRITE_FAILED"), QStringLiteral("Could not prepare archive verification."));
    Result candidate = extractPackage(archive, extract);
    if (!candidate.ok()) return candidate;
    const QString id = candidate.data.value("plugin_id").toString();
    if (expectedArtifact.isEmpty()) {
        const QString basename = QFileInfo(zip).baseName().normalized(QString::NormalizationForm_C);
        if (basename != id && basename.section(QLatin1Char('_'), 0, 0) != id) {
            return failure(QStringLiteral("INVALID_ARCHIVE"), QStringLiteral("The ZIP basename must match its plugin directory."));
        }
    }
    candidate.data.insert("artifact_digest", artifact);
    return transact(id, QDir(extract).filePath(id), candidate.data, replace, expectedInstalled);
}

Result Deployment::recover(const QString &state, const QJsonObject &journal) const
{
    const QString id = journal.value("plugin_id").toString();
    const QString version = journal.value("version_id").toString();
    const QString phase = journal.value("phase").toString();
    const QDir dir(state);
    const auto incomplete = [&]() {
        return failure(QStringLiteral("INSTALL_ROLLBACK_FAILED"),
                       QStringLiteral("Deployment recovery needs attention. The journal and recoverable directories were preserved."),
                       {{"plugin_id", id}, {"journal", dir.filePath(QStringLiteral("journal.json"))}});
    };
    if (!validDirectoryName(id) || !isUuid(version)
        || QDir(statePath(keyFor(id))).absolutePath() != dir.absolutePath()
        || (phase != QLatin1String("prepared") && phase != QLatin1String("committed"))) {
        return incomplete();
    }
    const QDir pending(dir.filePath(QStringLiteral("pending")));
    const QDir backup(dir.filePath(QStringLiteral("versions/") + version));
    if (phase == QLatin1String("prepared")) {
        if (!restoreOne(codePath(id), backup.filePath(QStringLiteral("code")),
                        pending.filePath(QStringLiteral("discard-code")), journal.value("old_code").toString(),
                        journal.value("new_code").toString(), TreeKind::InstalledCode)) return incomplete();
        if (journal.value("restore_prefs").toBool()
            && !restoreOne(prefsPath(id), backup.filePath(QStringLiteral("prefs")),
                           pending.filePath(QStringLiteral("discard-prefs")), journal.value("old_prefs").toString(),
                           journal.value("new_prefs").toString(), TreeKind::Preferences)) return incomplete();
        if (backup.exists() && !QDir(backup).removeRecursively()) return incomplete();
    }
    if ((pending.exists() && !QDir(pending).removeRecursively())
        || !QFile::remove(dir.filePath(QStringLiteral("journal.json")))) return incomplete();
    return {};
}

Result Deployment::transact(const QString &id, const QString &candidate, const QJsonObject &meta,
                            bool replace, const std::optional<QString> &expectedInstalled,
                            const QJsonObject &restoredVersion) const
{
    const QString key = keyFor(id);
    const QString root = statePath(QString());
    auto registry = tryLock(lockPath(root, QStringLiteral("registry")));
    auto guard = registry ? tryLock(lockPath(root, key)) : nullptr;
    if (!guard || hasActiveLease(root, key)) return busy();

    const QDir state(statePath(key));
    const QString journalPath = state.filePath(QStringLiteral("journal.json"));
    if (present(journalPath)) {
        const Result repaired = recover(state.absolutePath(), readJson(journalPath));
        if (!repaired.ok()) return repaired;
    }
    const QString target = codePath(id);
    const QString preferences = prefsPath(id);
    const Tree installed = readOptionalTree(target, TreeKind::InstalledCode);
    if (!installed.result.ok()) return installed.result;
    const QString previous = installed.digest;
    if (expectedInstalled && previous != *expectedInstalled) {
        return failure(QStringLiteral("PLUGIN_VERSION_CONFLICT"), QStringLiteral("The installed plugin changed."),
                       {{"installed_digest", previous}});
    }
    if (!replace && !previous.isEmpty()) {
        return failure(QStringLiteral("PLUGIN_EXISTS"), QStringLiteral("This plugin is already installed."),
                       {{"plugin_id", id}, {"installed_digest", previous}});
    }
    const QString name = meta.value("name").toString();
    const Manifest old = previous.isEmpty() ? Manifest() : readManifest(target);
    if (!old.result.ok() || (!previous.isEmpty() && old.plugin.get_name() != name)) {
        return failure(QStringLiteral("PLUGIN_IDENTITY_CONFLICT"), QStringLiteral("The existing directory belongs to another plugin or has an invalid manifest."));
    }
    const QDir plugins(codePath(QString()));
    if (!plugins.mkpath(QStringLiteral("."))) {
        return failure(QStringLiteral("DEPLOY_WRITE_FAILED"), QStringLiteral("Could not create the plugin directory."));
    }
    for (const QString &entry : plugins.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (entry == id) continue;
        if (safeNameKey(entry) == safeNameKey(id)) {
            return failure(QStringLiteral("PLUGIN_IDENTITY_CONFLICT"), QStringLiteral("A case-equivalent plugin directory already exists."));
        }
        const Manifest other = readManifest(plugins.filePath(entry));
        if (other.result.ok() && safeNameKey(other.plugin.get_name()) == safeNameKey(name)) {
            return failure(QStringLiteral("PLUGIN_IDENTITY_CONFLICT"), QStringLiteral("Another installed directory uses this plugin's display name."));
        }
    }

    const QString newDigest = meta.value("source_digest").toString();
    if (newDigest.isEmpty() || digestOf(candidate, TreeKind::InstalledCode) != newDigest) {
        return failure(QStringLiteral("SOURCE_HASH_MISMATCH"), QStringLiteral("The candidate differs from its recorded digest."));
    }
    const bool restorePrefs = !restoredVersion.isEmpty();
    if (!restorePrefs && previous == newDigest) {
        QJsonObject result = meta;
        result.insert("installed_digest", newDigest);
        result.insert("previous_digest", previous);
        result.insert("unchanged", true);
        return {{}, {}, result};
    }
    if (restorePrefs && readJson(state.filePath(QStringLiteral("versions/")
            + restoredVersion.value("version_id").toString() + QStringLiteral("/version.json"))) != restoredVersion) {
        return failure(QStringLiteral("VERSION_NOT_FOUND"), QStringLiteral("The historical version is no longer available."));
    }
    const Tree oldPrefs = readOptionalTree(preferences, TreeKind::Preferences);
    if (!oldPrefs.result.ok()) return oldPrefs.result;
    const QString archivedId = uid();
    const QDir archived(state.filePath(QStringLiteral("versions/") + archivedId));
    QDir pending(state.filePath(QStringLiteral("pending")));
    if ((pending.exists() && !pending.removeRecursively()) || !pending.mkpath(QStringLiteral("."))) {
        return failure(QStringLiteral("DEPLOY_WRITE_FAILED"), QStringLiteral("Could not prepare the deployment directory."));
    }
    const auto prepareFailed = [&]() {
        if (archived.exists()) QDir(archived).removeRecursively();
        pending.removeRecursively();
        return failure(QStringLiteral("DEPLOY_WRITE_FAILED"), QStringLiteral("Could not prepare the candidate or save the prior version."));
    };
    QString newPrefs;
    if (restorePrefs) {
        const QDir prior(state.filePath(QStringLiteral("versions/") + restoredVersion.value("version_id").toString()));
        const Tree snapshot = readOptionalTree(prior.filePath(QStringLiteral("prefs")), TreeKind::Preferences);
        newPrefs = restoredVersion.value("prefs_digest").toString();
        if (!snapshot.result.ok() || snapshot.digest != newPrefs
            || (!newPrefs.isEmpty() && !copyTree(snapshot, pending.filePath(QStringLiteral("new-prefs"))))) {
            return prepareFailed();
        }
    }
    if ((!previous.isEmpty() && !archived.mkpath(QStringLiteral(".")))
        || (!restorePrefs && !previous.isEmpty() && !oldPrefs.digest.isEmpty()
            && !copyTree(oldPrefs, archived.filePath(QStringLiteral("prefs"))))) return prepareFailed();

    QJsonObject journal{{"phase", "prepared"}, {"plugin_id", id}, {"version_id", archivedId},
                        {"old_code", previous}, {"new_code", newDigest}, {"restore_prefs", restorePrefs},
                        {"old_prefs", oldPrefs.digest}, {"new_prefs", newPrefs}};
    if (!writeJson(journalPath, journal)) return prepareFailed();

    const auto compensate = [&]() {
        const Result repaired = recover(state.absolutePath(), journal);
        if (!repaired.ok()) return repaired;
        return failure(QStringLiteral("DEPLOY_WRITE_FAILED"), QStringLiteral("Deployment failed. The previous installation was restored."));
    };
    if ((!previous.isEmpty() && !moveDirectory(target, archived.filePath(QStringLiteral("code"))))
        || !moveDirectory(candidate, target)) return compensate();
    if (restorePrefs) {
        if ((!oldPrefs.digest.isEmpty() && !moveDirectory(preferences, archived.filePath(QStringLiteral("prefs"))))
            || (!newPrefs.isEmpty() && (!QDir().mkpath(QFileInfo(preferences).absolutePath())
                || !moveDirectory(pending.filePath(QStringLiteral("new-prefs")), preferences)))) return compensate();
    }
    const Manifest active = readManifest(target);
    if (!active.result.ok() || active.plugin.get_name() != name || active.plugin.get_version() != meta.value("version").toString()
        || digestOf(target, TreeKind::InstalledCode) != newDigest
        || (!previous.isEmpty()
            && (digestOf(archived.filePath(QStringLiteral("code")), TreeKind::InstalledCode) != previous
                || digestOf(archived.filePath(QStringLiteral("prefs")), TreeKind::Preferences) != oldPrefs.digest))
        || (restorePrefs && digestOf(preferences, TreeKind::Preferences) != newPrefs)
        || (m_beforeCommit && !m_beforeCommit())) return compensate();

    if (!previous.isEmpty()) {
        QJsonObject version{{"version_id", archivedId}, {"plugin_id", id}, {"name", old.plugin.get_name()},
                            {"version", old.plugin.get_version()}, {"source_digest", previous},
                            {"prefs_digest", oldPrefs.digest},
                            {"saved_at", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}};
        if (!writeJson(archived.filePath(QStringLiteral("version.json")), version)) return compensate();
    }
    QJsonObject committed = journal;
    committed.insert("phase", QStringLiteral("committed"));
    if (!writeJson(journalPath, committed)) return compensate();

    Result result;
    result.data = meta;
    result.data.insert("installed_digest", newDigest);
    result.data.insert("previous_digest", previous);
    if (!previous.isEmpty()) result.data.insert("saved_version_id", archivedId);
    if (restorePrefs) result.data.insert("restored_version_id", restoredVersion.value("version_id"));
    if (!recover(state.absolutePath(), committed).ok()) result.data.insert("cleanup_pending", true);
    return result;
}

Result Deployment::rollback(const QString &id, const QString &version, const QString &expectedInstalled) const
{
    if (!validDirectoryName(id) || !isUuid(version) || expectedInstalled.isEmpty()) {
        return failure(QStringLiteral("INVALID_ARGUMENT"), QStringLiteral("A plugin, historical version ID and current installed digest are required."));
    }
    const QDir history(QDir(statePath(keyFor(id))).filePath(QStringLiteral("versions/") + version));
    const QJsonObject meta = readJson(history.filePath(QStringLiteral("version.json")));
    if (meta.value("version_id") != version || meta.value("plugin_id") != id) {
        return failure(QStringLiteral("VERSION_NOT_FOUND"), QStringLiteral("The requested historical version is unavailable."));
    }
    const Tree code = readTree(history.filePath(QStringLiteral("code")), TreeKind::InstalledCode);
    if (!code.result.ok() || meta.value("source_digest") != code.digest) {
        return failure(QStringLiteral("SOURCE_HASH_MISMATCH"), QStringLiteral("The historical backup no longer matches its recorded digest."));
    }
    QTemporaryDir temp(QDir(statePath(QString())).filePath(QStringLiteral(".rollback-XXXXXX")));
    const QString copy = QDir(temp.path()).filePath(QStringLiteral("code"));
    if (!temp.isValid() || !copyTree(code, copy)) {
        return failure(QStringLiteral("DEPLOY_WRITE_FAILED"), QStringLiteral("Could not stage the historical version."));
    }
    return transact(id, copy, meta, true, expectedInstalled, meta);
}

Result Deployment::versions(const QString &id) const
{
    if (!validDirectoryName(id)) return failure(QStringLiteral("INVALID_PLUGIN_ID"), QStringLiteral("Invalid plugin directory identity."));
    const QString key = keyFor(id);
    const QString root = statePath(QString());
    auto registry = tryLock(lockPath(root, QStringLiteral("registry")));
    auto guard = registry ? tryLock(lockPath(root, key)) : nullptr;
    if (!guard) return busy();
    const QDir state(statePath(key));
    const QString journal = state.filePath(QStringLiteral("journal.json"));
    if (present(journal)) {
        const Result repaired = recover(state.absolutePath(), readJson(journal));
        if (!repaired.ok()) return repaired;
    }
    const Tree active = readOptionalTree(codePath(id), TreeKind::InstalledCode);
    if (!active.result.ok()) return active.result;
    const QDir history(state.filePath(QStringLiteral("versions")));
    QList<QJsonObject> saved;
    for (const QString &folder : history.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!isUuid(folder)) continue;
        QJsonObject record = readJson(history.filePath(folder + QStringLiteral("/version.json")));
        if (record.value("plugin_id") == id && record.value("version_id") == folder) saved.append(std::move(record));
    }
    std::sort(saved.begin(), saved.end(), [](const QJsonObject &a, const QJsonObject &b) {
        return a.value("saved_at").toString() > b.value("saved_at").toString();
    });
    QJsonArray versions;
    for (const QJsonObject &record : std::as_const(saved)) versions.append(record);
    return {{}, {}, {{"plugin_id", id}, {"installed_digest", active.digest}, {"versions", versions}}};
}

Result Deployment::remove(const QString &id) const
{
    if (!validDirectoryName(id)) return failure(QStringLiteral("INVALID_PLUGIN_ID"), QStringLiteral("Invalid plugin directory identity."));
    const QString root = statePath(QString());
    const QString key = keyFor(id);
    auto registry = tryLock(lockPath(root, QStringLiteral("registry")));
    auto guard = registry ? tryLock(lockPath(root, key)) : nullptr;
    if (!guard || hasActiveLease(root, key)) return busy();
    const QDir state(statePath(key));
    const QString journal = state.filePath(QStringLiteral("journal.json"));
    if (present(journal)) {
        const Result repaired = recover(state.absolutePath(), readJson(journal));
        if (!repaired.ok()) return repaired;
    }
    const QString target = codePath(id);
    if (!present(target)) return {};
    QTemporaryDir trash(QDir(root).filePath(QStringLiteral(".remove-XXXXXX")));
    if (!trash.isValid() || !moveDirectory(target, QDir(trash.path()).filePath(QStringLiteral("code")))) {
        return failure(QStringLiteral("DEPLOY_WRITE_FAILED"), QStringLiteral("Could not remove the installed plugin."));
    }
    return {};
}

QList<Result> Deployment::recoverAll() const
{
    QList<Result> outcomes;
    const QDir root(statePath(QString()));
    auto registry = tryLock(lockPath(root.absolutePath(), QStringLiteral("registry")));
    if (!registry) return outcomes;
    for (const QString &key : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir state(root.filePath(key));
        const QString path = state.filePath(QStringLiteral("journal.json"));
        if (!present(path)) continue;
        auto guard = tryLock(lockPath(root.absolutePath(), key));
        if (!guard || hasActiveLease(root.absolutePath(), key)) continue;
        const QJsonObject journal = readJson(path);
        Result result = recover(state.absolutePath(), journal);
        result.data.insert("plugin_id", journal.value("plugin_id"));
        result.data.insert("previous_digest", journal.value("old_code"));
        result.data.insert("candidate_digest", journal.value("new_code"));
        if (result.ok()) {
            const bool committed = journal.value("phase") == QLatin1String("committed");
            result.data.insert("installed_digest", journal.value(committed ? "new_code" : "old_code"));
        }
        outcomes.append(std::move(result));
    }
    return outcomes;
}

} // namespace PluginEngineering
