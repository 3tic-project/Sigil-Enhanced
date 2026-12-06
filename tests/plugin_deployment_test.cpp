#include "PluginEngineering/PluginDeployment.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QJsonArray>
#include <QProcess>
#include <QTemporaryDir>

#include <cstdlib>
#include <stdexcept>

using namespace PluginEngineering;

namespace {

const QString Id = QStringLiteral("DeploymentFixture");

void require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

QJsonObject checked(const Result &result)
{
    if (!result.ok()) throw std::runtime_error((result.code + QStringLiteral(" ") + result.message).toStdString());
    return result.data;
}

void write(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    require(QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QIODevice::WriteOnly)
            && file.write(bytes) == bytes.size(), "Could not write the fixture");
}

QByteArray read(const QString &path)
{
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "Could not read the installed file");
    return file.readAll();
}

QString createSource(const QDir &parent, const QByteArray &version, const QString &id = Id)
{
    const QString source = parent.filePath(id);
    const QDir code(source);
    write(code.filePath("plugin.xml"), "<plugin><name>Deployment Fixture</name><type>edit</type>"
           "<engine>python3</engine><author>Test</author><version>" + version + "</version>"
           "<api version=\"2\" interface=\"live\"/><license>MIT</license></plugin>");
    write(code.filePath("plugin.py"), "def run(plugin):\n    return 0\n");
    write(code.filePath("data/資料.txt"), version);
    write(code.filePath("fixtures/draft.epub"), "private book");
    write(code.filePath("tests/test_plugin.py"), "ignore me");
    write(code.filePath(".env"), "do not package");
    write(code.filePath("dependencies.lock.json"), "{\"locked\":true}");
    return source;
}

QString sourceDigest(const QJsonObject &data)
{
    return data.value("source_digest").toString();
}

QString runChild(const QStringList &args, int expected)
{
    QProcess child;
    child.start(QCoreApplication::applicationFilePath(), args);
    if (!child.waitForFinished(20000) || child.exitStatus() != QProcess::NormalExit || child.exitCode() != expected) {
        throw std::runtime_error("Unexpected transaction child result: " + child.readAllStandardError().toStdString());
    }
    return QString::fromLocal8Bit(child.readAllStandardOutput());
}

void testDeployment()
{
    QTemporaryDir scratch;
    require(scratch.isValid(), "Temporary directory unavailable");
    const QDir root(scratch.path());
    const QString prefs = root.filePath("profile");
    const QString one = createSource(QDir(root.filePath("v1")), "1");
    const QString two = createSource(QDir(root.filePath("v2")), "2");
    write(QDir(one).filePath("data/removed.txt"), "only in v1");
    const auto first = checked(buildArtifact(prefs, one, {}, "host-api", "fixture"));
    const QString digest1 = first.value("artifact_digest").toString();
    const QString zip1 = root.filePath("DeploymentFixture_1.zip");
    checked(exportArtifact(prefs, digest1, zip1));
    const auto firstFiles = readTree(one, TreeKind::PackageSource);
    require(firstFiles.result.ok() && firstFiles.files.size() == 5, "Development files leaked into the package inventory");
    QFile file(QDir(one).filePath("plugin.py"));
    require(file.open(QIODevice::ReadOnly) && file.setFileTime(QDateTime::currentDateTimeUtc().addDays(-5),
            QFileDevice::FileModificationTime), "Could not change the source mtime");
    file.close();
    require(checked(buildArtifact(prefs, one, {}, "host-api")).value("artifact_digest") == digest1,
            "Identical source did not produce identical ZIP bytes");
    require(buildArtifact(prefs, one, {}, "host-api", {}, "obsolete").code == "SOURCE_HASH_MISMATCH",
            "The build ignored the caller's expected source digest");
    const auto second = checked(buildArtifact(prefs, two, {}));
    const QString digest2 = second.value("artifact_digest").toString();
    const QString zip2 = root.filePath("DeploymentFixture_2.zip");
    checked(exportArtifact(prefs, digest2, zip2));
    require(digest1 != digest2 && sourceDigest(first) != sourceDigest(second), "Distinct source versions shared hashes");
    write(QDir(two).filePath("plugin.py"), "changed after build");
    require(inspectArtifact(prefs, digest2, true).code == "ARTIFACT_STALE", "Changed source retained install eligibility");
    require(inspectArtifact(prefs, digest2, false).ok(), "Source changes altered immutable ZIP bytes");

    Deployment store(prefs);
    const QDir installed(QDir(prefs).filePath("plugins/" + Id));
    const QString config = QDir(prefs).filePath("plugins_prefs/" + Id + "/config.json");
    const QString installedFile = installed.filePath("data/資料.txt");
    const auto deployed = checked(store.installZip(zip1, false));
    const QString oneDigest = sourceDigest(deployed);
    require(read(installedFile) == "1"
                && !QFileInfo::exists(installed.filePath("fixtures/draft.epub"))
                && !QFileInfo::exists(installed.filePath(".env")),
            "The published package contained development or user data");
    require(store.installZip(zip2, false).code == "PLUGIN_EXISTS" && read(installedFile) == "1",
            "A duplicate install changed the installed files");
    require(store.installZip(zip2, true, QStringLiteral("obsolete")).code == "PLUGIN_VERSION_CONFLICT",
            "Update ignored the expected installed digest");
    require(store.installZip(zip2, true, oneDigest, digest1).code == "ARTIFACT_STALE",
            "Install accepted the wrong ZIP digest");
    write(config, "schema-one");
    const QString prefsEmpty = QFileInfo(config).absolutePath() + QStringLiteral("/empty");
    require(QDir().mkpath(prefsEmpty), "Could not create an empty preferences directory");

    auto use = store.acquireRun(Id, nullptr);
    auto secondUse = store.acquireRun(Id, nullptr);
    require(use && secondUse, "Concurrent plugin runs could not acquire leases");
    require(store.installZip(zip2, true, oneDigest).code == "PLUGIN_BUSY", "Update replaced a running plugin");
    runChild({"--busy", prefs, zip2, oneDigest}, 0);
    use.reset();
    require(store.remove(Id).code == "PLUGIN_BUSY", "Removing one lease released a different active run");
    secondUse.reset();

    const auto injected = Deployment(prefs, []() { return false; }).installZip(zip2, true, oneDigest);
    require(injected.code == "DEPLOY_WRITE_FAILED" && read(installedFile) == "1" && read(config) == "schema-one",
            "Compensation after the candidate replaced the old code did not restore it");
    runChild({"--crash-update", prefs, zip2, oneDigest}, 87);
    require(read(installedFile) == "2", "The process exited before the intended crash point");
    store.recoverAll();
    require(read(installedFile) == "1" && read(config) == "schema-one"
                && checked(store.versions(Id)).value("versions").toArray().isEmpty(),
            "Startup recovery left uncommitted code or a phantom history entry");

    auto update = checked(store.installZip(zip2, true, oneDigest));
    const QString twoDigest = update.value("installed_digest").toString();
    const QString v1Backup = update.value("saved_version_id").toString();
    require(read(installedFile) == "2" && read(config) == "schema-one"
                && !QFileInfo::exists(installed.filePath("data/removed.txt")), "Update left stale files or replaced preferences");
    write(config, "schema-two");
    require(QDir().rmdir(prefsEmpty), "Could not remove the empty preferences directory");
    runChild({"--crash-rollback", prefs, Id, v1Backup, twoDigest}, 87);
    require(read(installedFile) == "1" && read(config) == "schema-one", "Rollback crash did not occur after both switches");
    store.recoverAll();
    require(read(installedFile) == "2" && read(config) == "schema-two", "Interrupted rollback did not restore code and preferences together");
    const auto restored = checked(store.rollback(Id, v1Backup, twoDigest));
    require(read(installedFile) == "1" && read(config) == "schema-one"
                && read(installed.filePath("data/removed.txt")) == "only in v1"
                && QDir(prefsEmpty).exists()
                && restored.value("installed_digest") == oneDigest,
            "Rollback did not restore the exact historical code and preferences");
    const auto forward = checked(store.rollback(Id, restored.value("saved_version_id").toString(), oneDigest));
    require(forward.value("installed_digest") == twoDigest && read(config) == "schema-two" && !QDir(prefsEmpty).exists(),
            "Rollback did not retain the outgoing version for later recovery");

    const auto other = checked(buildArtifact(prefs, createSource(root, "3", "OtherFolder"), {}));
    const QString foreign = root.filePath("OtherFolder.zip");
    checked(exportArtifact(prefs, other.value("artifact_digest").toString(), foreign));
    require(store.installZip(foreign, false).code == "PLUGIN_IDENTITY_CONFLICT" && read(installedFile) == "2",
            "A second directory took over an existing plugin display name");

    const QDir histories(QDir(prefs).filePath("plugin-deployments"));
    const auto owners = histories.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    bool corrupted = false;
    for (const QString &owner : owners) {
        const QDir holder(histories.filePath(owner + "/versions/" + v1Backup + "/code"));
        if (!holder.exists()) continue;
        write(holder.filePath("plugin.py"), "corrupted backup");
        corrupted = true;
        break;
    }
    require(corrupted && store.rollback(Id, v1Backup, twoDigest).code == "SOURCE_HASH_MISMATCH"
                && read(installedFile) == "2" && read(config) == "schema-two",
            "A tampered historical backup replaced installed code or preferences");

    write(root.filePath("DeploymentFixture_bad.zip"), "invalid archive");
    require(!store.installZip(root.filePath("DeploymentFixture_bad.zip"), true).ok()
                && read(installedFile) == "2", "A malformed override damaged the installed version");
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    try {
        const QStringList args = app.arguments();
        if (args.size() >= 5 && args.at(1) == QLatin1String("--busy")) {
            return Deployment(args.at(2)).installZip(args.at(3), true, args.at(4)).code == "PLUGIN_BUSY" ? 0 : 1;
        }
        if (args.size() >= 5 && args.at(1).startsWith("--crash-")) {
            const Deployment interrupted(args.at(2), []() -> bool { std::_Exit(87); });
            const auto result = args.at(1) == QLatin1String("--crash-update")
                ? interrupted.installZip(args.at(3), true, args.at(4))
                : interrupted.rollback(args.at(3), args.at(4), args.at(5));
            qCritical("%s", qPrintable(result.message));
            return 1;
        }
        testDeployment();
    } catch (const std::exception &error) {
        qCritical("%s", error.what());
        return 1;
    }
    return 0;
}
