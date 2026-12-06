/************************************************************************
**
**  Copyright (C) 2015-2026 Kevin B. Hendricks, Stratford, Ontario, Canada
**  Copyright (C) 2014      John Schember <john@nachtimwald.com>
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

#pragma once
#ifndef PLUGINDB_H
#define PLUGINDB_H

#include <QHash>
#include <QObject>

#include "PluginEngineering/PluginDeployment.h"
#include "PluginLogging/PluginRunLog.h"

class QString;
class Plugin;

/**
 * Singleton.
 */
class PluginDB : public QObject
{
    Q_OBJECT

public:
    static PluginDB& instance() {
        static PluginDB the_instance;
        return the_instance;
    }

    PluginDB(const PluginDB&) = delete;
    PluginDB& operator=(const PluginDB&) = delete;

    enum AddResult {
        AR_SUCCESS = 0,
        AR_EXISTS,
        AR_UNZIP,
        AR_INVALID,
        AR_XML,
        AR_BUSY,
        AR_DEPLOYMENT
    };

    void load_plugins_from_disk(bool force=false);
    PluginDB::AddResult add_plugin(const QString &path, bool force=false, QString *installedName=nullptr,
                                  QString *error=nullptr,
                                  std::optional<QString> expectedInstalled=std::nullopt,
                                  QString *installedDigest=nullptr);
    static PluginEngineering::Result buildArtifact(const QString &source, const QStringList &selected,
                                                   const QString &origin,
                                                   PluginLogging::Origin launchOrigin,
                                                   const QString &expectedSourceDigest = {});
    PluginEngineering::Result installArtifact(const QString &artifactDigest, const QString &expectedInstalled);
    PluginEngineering::Result rollbackPlugin(const QString &pluginId, const QString &versionId,
                                             const QString &expectedInstalled,
                                             PluginLogging::Origin origin = PluginLogging::Origin::Host);
    PluginEngineering::Result pluginVersions(const QString &pluginId) const;
    static QString apiFingerprint();
    std::shared_ptr<PluginEngineering::RunLease> pluginForRun(const QString &name, Plugin *metadata,
                                                             QString *error);
    bool remove_plugin(const QString &name, QString *error = nullptr);
    QStringList remove_all_plugins();

    Plugin *get_plugin(const QString &name);
    QHash<QString, Plugin *> all_plugins();

    QStringList engines();
    QString get_engine_path(const QString &engine);
    void set_engine_path(const QString &engine, const QString &path);

    static QString pluginsPath();
    static QString launcherRoot();
    static QString buildBundledInterpPath();

signals:
    void plugins_changed();

private:
    PluginDB();
    ~PluginDB();


    PluginDB::AddResult add_plugin_int(const QString &path, bool force=false);
    void refreshInstalled(const QString &id);
    Plugin *load_plugin(const QString &name);

    QHash<QString, Plugin *> m_plugins;
    QHash<QString, QString> m_engine_paths;

};

#endif // PLUGINDB_H
