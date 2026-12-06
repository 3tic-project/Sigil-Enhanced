/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#pragma once

#include "PluginEngineering/PluginPackage.h"

#include <functional>
#include <memory>
#include <optional>

class QLockFile;

namespace PluginEngineering {

// Running plugins hold independent leases, so unrelated runs and windows can coexist.
class RunLease
{
public:
    ~RunLease();

private:
    friend class Deployment;
    explicit RunLease(std::unique_ptr<QLockFile> lock);
    std::unique_ptr<QLockFile> m_lock;
};

class Deployment
{
public:
    using BeforeCommit = std::function<bool()>;
    explicit Deployment(const QString &prefsRoot, BeforeCommit beforeCommit = {});

    std::shared_ptr<RunLease> acquireRun(const QString &pluginId, QString *error) const;
    Result installZip(const QString &zip, bool replace,
                      std::optional<QString> expectedInstalled = std::nullopt,
                      const QString &expectedArtifact = {}) const;
    Result rollback(const QString &pluginId, const QString &versionId,
                    const QString &expectedInstalled) const;
    Result versions(const QString &pluginId) const;
    Result remove(const QString &pluginId) const;
    QList<Result> recoverAll() const;

private:
    QString statePath(const QString &key) const;
    QString codePath(const QString &pluginId) const;
    QString prefsPath(const QString &pluginId) const;
    Result transact(const QString &pluginId, const QString &candidate,
                    const QJsonObject &meta, bool replace, const std::optional<QString> &expectedInstalled,
                    const QJsonObject &restoredVersion = {}) const;
    Result recover(const QString &state, const QJsonObject &journal) const;

    QString m_root;
    BeforeCommit m_beforeCommit;
};

} // namespace PluginEngineering
