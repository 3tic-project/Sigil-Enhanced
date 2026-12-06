/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#pragma once

#include "Misc/Plugin.h"

#include <QJsonObject>
#include <QStringList>

namespace PluginEngineering {

struct Result {
    QString code;
    QString message;
    QJsonObject data;
    bool ok() const { return code.isEmpty(); }
};

enum class TreeKind { PackageSource, InstalledCode, Preferences };

struct FileEntry {
    QString relativePath;
    QString fullPath;
    QString digest;
    qint64 size;
};

struct Tree {
    QList<FileEntry> files;
    QString digest;
    Result result;
    QStringList directories;
};

struct Manifest {
    Plugin plugin;
    QString license;
    Result result;
};

bool validDirectoryName(const QString &name);
QString fileDigest(const QString &path);
Tree readTree(const QString &root, TreeKind kind, const QStringList &selected = {});
bool copyTree(const Tree &tree, const QString &destination);
Manifest readManifest(const QString &directory);
Result extractPackage(const QString &zip, const QString &destination);
Result buildArtifact(const QString &prefsRoot, const QString &source, const QStringList &selected,
                     const QString &apiFingerprint = {}, const QString &origin = {},
                     const QString &expectedSourceDigest = {});
Result inspectArtifact(const QString &prefsRoot, const QString &artifactDigest, bool checkSource);
bool recordArtifactTest(const QString &prefsRoot, const QString &artifactDigest, const QJsonObject &report);
Result exportArtifact(const QString &prefsRoot, const QString &artifactDigest, const QString &destination);

} // namespace PluginEngineering
