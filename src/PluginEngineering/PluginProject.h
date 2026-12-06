/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#pragma once

#include <memory>

#include <QHash>

#include "PluginEngineering/PluginPackage.h"

class TempFolder;

namespace PluginEngineering {

class ProjectStore
{
public:
    explicit ProjectStore(const QString &bookDirectory);
    ~ProjectStore();

    Result create(const QString &pluginId, const QString &name, const QString &type,
                  const QString &runtime, const QString &version);
    Result importInstalled(const QString &pluginId, const QString &sourceDirectory);
    Result describe(const QString &id) const;
    Result list(int offset) const;
    Result listFiles(const QString &id, int offset) const;
    Result read(const QString &id, const QString &path, int offset) const;
    Result write(const QString &id, const QString &path, const QString &text, qint64 expectedRevision);

private:
    struct Project {
        QString id;
        QString pluginId;
        QString directory;
        qint64 revision = 1;
        QString installedDigest;
    };

    Result add(const QString &pluginId, const Tree *source = nullptr);
    Result describe(const Project &project) const;
    QString m_workspaceParent;
    std::unique_ptr<TempFolder> m_root;
    QHash<QString, Project> m_projects;
    QStringList m_order;
};

} // namespace PluginEngineering
