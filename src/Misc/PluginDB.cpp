/************************************************************************
**
**  Copyright (C) 2018-2026  Kevin Hendricks, Stratford, Ontario, Canada
**  Copyright (C) 2018-2025  Doug Massay
**  Copyright (C) 2014  John Schember <john@nachtimwald.com>
**
**  This file is part of Sigil.
**
**  Sigil is free software: you can redistribute it and/or modify
**  it under the terms of the GNU General Public License as published by
**  the Free Software Foundation, either version 3 of the License, or
**  (at your option) any later version.
**
**  Sigil is distributed in the hope that it will be useful,
**  but WITHOUT ANY WARRANTY; without even the implied warranty of
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**  GNU General Public License for more details.
**
**  You should have received a copy of the GNU General Public License
**  along with Sigil.  If not, see <http://www.gnu.org/licenses/>.
**
*************************************************************************/

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

#include "PluginEngineering/PluginPackage.h"
#include "Misc/Plugin.h"
#include "Misc/PluginDB.h"
#include "Misc/SettingsStore.h"
#include "Misc/Utility.h"
#include "sigil_constants.h"


PluginDB::PluginDB()
{
    SettingsStore ss;

    m_engine_paths = ss.pluginEnginePaths();

    QDir pluginDir(pluginsPath());
    if (!pluginDir.exists()) {
        pluginDir.mkpath(pluginsPath());
    }
}

PluginDB::~PluginDB()
{
    foreach(Plugin *p, m_plugins) {
        delete p;
    }
    m_plugins.clear();
}

QString PluginDB::pluginsPath()
{
    return Utility::DefinePrefsDir() + "/plugins";
}


QString PluginDB::buildBundledInterpPath()
{
  QString bundled_python3_path; 

#ifdef Q_OS_MAC
  // On Mac OS X QCoreApplication::applicationDirPath() points to Sigil.app/Contents/MacOS/ 
  // is located, but the Python.framework dir is in Contents/Frameworks
  QDir execdir(QCoreApplication::applicationDirPath());
  execdir.cdUp();
  bundled_python3_path = execdir.absolutePath() + PYTHON_MAIN_BIN_PATH;
#elif defined(Q_OS_WIN32)
  bundled_python3_path = QCoreApplication::applicationDirPath() + "/python3.exe";
#else
  if (APPIMAGE_BUILD) {
      bundled_python3_path = QCoreApplication::applicationDirPath() + "/python3";
  } else {
      bundled_python3_path = "";
  }
 
#endif
  
  QFileInfo checkPython3(bundled_python3_path);
  if (checkPython3.exists() && checkPython3.isFile() && checkPython3.isReadable() && checkPython3.isExecutable() ) {
    return bundled_python3_path;
  }
  return "";
}


QString PluginDB::launcherRoot()
{
    QString     launcher_root;
    QStringList launcher_roots;
    QDir        d;

#ifdef Q_OS_MAC
    launcher_roots.append(QCoreApplication::applicationDirPath() + "/../plugin_launchers/");
#elif defined(Q_OS_WIN32)
    launcher_roots.append(QCoreApplication::applicationDirPath() + "/plugin_launchers/");
#elif !defined(Q_OS_WIN32) && !defined(Q_OS_MAC)
    // user supplied environment variable to 'share/sigil' directory will overrides everything
    if (!sigil_extra_root.isEmpty()) {
        launcher_root = sigil_extra_root + "/plugin_launchers/";
    } else {
        launcher_roots.append(sigil_share_root + "/plugin_launchers/");
    }
#endif

    Q_FOREACH (QString s, launcher_roots) {
        if (d.exists(s)) {
            launcher_root = s;
            break;
        }
    }

    QDir base(launcher_root);
    return base.absolutePath();
}

namespace {

PluginEngineering::Result recordDeployment(const QString &operation, const QString &target,
                                          PluginLogging::Origin origin,
                                          const std::function<PluginEngineering::Result()> &action)
{
    PluginLogging::RunLog log(PluginLogging::Store::application(Utility::DefinePrefsDir()),
                              target, {}, QStringLiteral("deployment"), origin, {{"operation", operation}});
    auto result = action();
    QJsonObject fields;
    for (const QString &key : QStringList{"artifact_digest", "source_digest", "installed_digest", "previous_digest",
                                            "plugin_id", "version", "saved_version_id", "restored_version_id",
                                            "candidate_digest", "cleanup_pending", "unchanged"}) {
        if (result.data.contains(key)) fields.insert(key, result.data.value(key));
    }
    if (!result.ok()) fields.insert("code", result.code);
    log.finish(result.ok() ? QStringLiteral("succeeded") : QStringLiteral("failed"), fields, result.message);
    result.data.insert("run_id", log.id());
    return result;
}

} // namespace

void PluginDB::load_plugins_from_disk(bool force)
{
    const auto recovered = PluginEngineering::Deployment(Utility::DefinePrefsDir()).recoverAll();
    for (const auto &outcome : recovered) {
        recordDeployment(QStringLiteral("recover"), outcome.data.value("plugin_id").toString(),
                         PluginLogging::Origin::Host, [&]() { return outcome; });
        if (!outcome.ok()) qWarning("%s", qPrintable(outcome.message));
    }
    const QDir dir(pluginsPath());
    if (!dir.exists()) return;
    if (force) {
        qDeleteAll(m_plugins);
        m_plugins.clear();
    }
    for (const QString &entry : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        add_plugin_int(entry);
    }
    emit plugins_changed();
}

PluginDB::AddResult PluginDB::add_plugin(const QString &path, bool force, QString *installedName, QString *error,
                                        std::optional<QString> expectedInstalled, QString *installedDigest)
{
    auto result = recordDeployment(force ? QStringLiteral("update") : QStringLiteral("install"),
        QFileInfo(path).fileName(), PluginLogging::Origin::Menu, [&]() {
            return PluginEngineering::Deployment(Utility::DefinePrefsDir()).installZip(path, force, expectedInstalled);
        });
    if (installedDigest) *installedDigest = result.data.value("installed_digest").toString();
    if (result.ok()) {
        if (installedName) *installedName = result.data.value("name").toString();
        refreshInstalled(result.data.value("plugin_id").toString());
        return AR_SUCCESS;
    }
    if (error) *error = result.message;
    if (result.code == QLatin1String("PLUGIN_EXISTS")) return AR_EXISTS;
    if (result.code == QLatin1String("PLUGIN_BUSY")) return AR_BUSY;
    if (result.code == QLatin1String("INVALID_MANIFEST")) return AR_XML;
    if (result.code == QLatin1String("INVALID_ARCHIVE")) return AR_INVALID;
    return AR_DEPLOYMENT;
}

PluginEngineering::Result PluginDB::buildArtifact(const QString &source, const QStringList &selected,
                                                   const QString &origin, PluginLogging::Origin launchOrigin,
                                                   const QString &expectedSourceDigest)
{
    return recordDeployment(QStringLiteral("build"), QDir(source).dirName(), launchOrigin, [&]() {
        return PluginEngineering::buildArtifact(Utility::DefinePrefsDir(), source, selected, apiFingerprint(), origin, expectedSourceDigest);
    });
}

PluginEngineering::Result PluginDB::installArtifact(const QString &digest, const QString &expectedInstalled)
{
    const QString prefs = Utility::DefinePrefsDir();
    auto result = recordDeployment(expectedInstalled.isEmpty() ? QStringLiteral("install") : QStringLiteral("update"),
        digest, PluginLogging::Origin::Agent, [&]() {
            const auto candidate = PluginEngineering::inspectArtifact(prefs, digest, true);
            if (!candidate.ok()) return candidate;
            return PluginEngineering::Deployment(prefs).installZip(candidate.data.value("zip_path").toString(),
                !expectedInstalled.isEmpty(), expectedInstalled, digest);
        });
    if (result.ok()) refreshInstalled(result.data.value("plugin_id").toString());
    return result;
}

PluginEngineering::Result PluginDB::rollbackPlugin(const QString &id, const QString &version,
                                                    const QString &expected, PluginLogging::Origin origin)
{
    auto result = recordDeployment(QStringLiteral("rollback"), id, origin, [&]() {
        return PluginEngineering::Deployment(Utility::DefinePrefsDir()).rollback(id, version, expected);
    });
    if (result.ok()) refreshInstalled(id);
    return result;
}

PluginEngineering::Result PluginDB::pluginVersions(const QString &id) const
{
    return PluginEngineering::Deployment(Utility::DefinePrefsDir()).versions(id);
}

QString PluginDB::apiFingerprint()
{
    const QDir launchers(launcherRoot() + QStringLiteral("/python"));
    const auto sdk = PluginEngineering::readTree(launchers.filePath(QStringLiteral("sigil_live")),
                                                  PluginEngineering::TreeKind::InstalledCode);
    if (!sdk.result.ok()) return {};
    QByteArray parts = sdk.digest.toLatin1();
    for (const QString &file : QStringList{"launcher.py", "live_launcher.py", "bookcontainer.py", "wrapper.py",
                                            "inputcontainer.py", "outputcontainer.py", "validationcontainer.py"}) {
        parts += PluginEngineering::fileDigest(launchers.filePath(file)).toLatin1();
    }
    return QString::fromLatin1(QCryptographicHash::hash(parts, QCryptographicHash::Sha256).toHex());
}

PluginDB::AddResult PluginDB::add_plugin_int(const QString &id, bool force)
{
    std::unique_ptr<Plugin> plugin(load_plugin(id));
    if (!plugin) return AR_XML;
    const QString name = plugin->get_name();
    auto *current = m_plugins.value(name);
    if (current && (!force || current->get_dirname() != id)) return AR_EXISTS;
    delete m_plugins.take(name);
    m_plugins.insert(name, plugin.release());
    return AR_SUCCESS;
}

void PluginDB::refreshInstalled(const QString &id)
{
    add_plugin_int(id, true);
    emit plugins_changed();
}

std::shared_ptr<PluginEngineering::RunLease> PluginDB::pluginForRun(const QString &name, Plugin *metadata, QString *error)
{
    const Plugin *cached = get_plugin(name);
    if (!cached) {
        if (error) *error = tr("Plugin not found: %1").arg(name);
        return {};
    }
    const QString id = cached->get_dirname();
    auto lease = PluginEngineering::Deployment(Utility::DefinePrefsDir()).acquireRun(id, error);
    if (!lease) return {};
    const std::unique_ptr<Plugin> current(load_plugin(id));
    if (!current || current->get_name() != name) {
        if (error) *error = tr("The installed plugin changed: %1").arg(name);
        return {};
    }
    *metadata = *current;
    return lease;
}

bool PluginDB::remove_plugin(const QString &name, QString *error)
{
    const Plugin *plugin = m_plugins.value(name);
    if (!plugin) return true;
    const auto result = PluginEngineering::Deployment(Utility::DefinePrefsDir()).remove(plugin->get_dirname());
    if (!result.ok()) {
        if (error) *error = result.message;
        return false;
    }
    delete m_plugins.take(name);
    emit plugins_changed();
    return true;
}

QStringList PluginDB::remove_all_plugins()
{
    QStringList failures;
    for (const QString &name : m_plugins.keys()) {
        if (!remove_plugin(name)) failures.append(name);
    }
    return failures;
}

Plugin *PluginDB::get_plugin(const QString &name)
{
    return m_plugins.value(name);
}

QHash<QString, Plugin *> PluginDB::all_plugins()
{
    return m_plugins;
}

QStringList PluginDB::engines()
{
    return m_engine_paths.keys();
}

QString PluginDB::get_engine_path(const QString &engine)
{
    return m_engine_paths.value(engine);
}

void PluginDB::set_engine_path(const QString &engine, const QString &path)
{
    SettingsStore ss;

    if (path.isEmpty()) {
        m_engine_paths.remove(engine);
    } else {
        m_engine_paths.insert(engine, path);
    }

    ss.setPluginEnginePaths(m_engine_paths);
}

Plugin *PluginDB::load_plugin(const QString &id)
{
    if (!PluginEngineering::validDirectoryName(id)) return nullptr;
    const QString directory = QDir(pluginsPath()).filePath(id);
    auto manifest = PluginEngineering::readManifest(directory);
    if (!manifest.result.ok()) return nullptr;
    auto plugin = std::make_unique<Plugin>(std::move(manifest.plugin));
    plugin->set_dirname(id);
    plugin->set_root_path(directory);
    const QDir prefs(QDir(Utility::DefinePrefsDir()).filePath(QStringLiteral("plugins_prefs/") + id));
    const QDir code(directory);
    for (const QString &path : {prefs.filePath("plugin.svg"), prefs.filePath("plugin.png"),
                                code.filePath("plugin.svg"), code.filePath("plugin.png")}) {
        const QFileInfo info(path);
        if (info.isFile() && info.isReadable()) {
            plugin->set_iconpath(info.absoluteFilePath());
            break;
        }
    }
    return plugin.release();
}
