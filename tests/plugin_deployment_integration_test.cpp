#include "EmbedPython/EmbeddedPython.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QListWidget>
#include <QPushButton>
#include <QResource>
#include <QWebEngineSettings>
#include <QWebEngineUrlScheme>

#include "Agent/Security/PermissionPolicy.h"
#include "Agent/Tools/PluginDeploymentTools.h"
#include "Agent/Tools/ToolRegistry.h"
#include "Dialogs/PluginDeploymentDialog.h"
#include "MainUI/MainApplication.h"
#include "MainUI/MainWindow.h"
#include "Misc/PluginDB.h"
#include "Misc/SettingsStore.h"
#include "Misc/WebProfileMgr.h"
#include "PluginAPI/PluginSessionManager.h"
#include "Tabs/TabManager.h"

#include <iostream>
#include <stdexcept>

namespace {

void require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

QJsonObject checked(const SigilAgent::ToolResult &result)
{
    if (!result.ok) {
        throw std::runtime_error(QString(result.code + QStringLiteral(" ") + result.message).toStdString());
    }
    return result.data;
}

void write(const QString &path, const QByteArray &content)
{
    QFile file(path);
    require(QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QIODevice::WriteOnly)
                && file.write(content) == content.size(), "Could not write fixture preferences");
}

QByteArray read(const QString &path)
{
    QFile f(path);
    require(f.open(QIODevice::ReadOnly), "Could not read fixture preferences");
    return f.readAll();
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);
    QWebEngineUrlScheme scheme("sigil");
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Path);
    scheme.setFlags(QWebEngineUrlScheme::SecureScheme | QWebEngineUrlScheme::LocalScheme
                    | QWebEngineUrlScheme::LocalAccessAllowed
                    | QWebEngineUrlScheme::ContentSecurityPolicyIgnored
                    | QWebEngineUrlScheme::FetchApiAllowed);
    QWebEngineUrlScheme::registerScheme(scheme);
    MainApplication app(argc, argv);
    QResource::registerResource(QCoreApplication::applicationDirPath() + "/../Resources/main.rcc");
    try {
        require(argc == 3, "Expected source root and disposable EPUB");
        const QString root = QString::fromLocal8Bit(argv[1]);
        const QDir profile(qEnvironmentVariable("SIGIL_PREFS_DIR"));
        auto &python = EmbeddedPython::instance();
        python.addToPythonSysPath(qEnvironmentVariable("SIGIL_TEST_PYTHON_ROOT"));
        python.addToPythonSysPath(root + "/src/Resource_Files/plugin_launchers/python");
        python.addToPythonSysPath(root + "/src/Resource_Files/python3lib");
        SettingsStore settings;
        settings.setUseBundledInterp(false);
        auto &db = PluginDB::instance();
        db.set_engine_path("python3.4", qEnvironmentVariable("SIGIL_TEST_EXTERNAL_PYTHON"));
        db.load_plugins_from_disk();
        WebProfileMgr::instance();

        MainWindow window(QString::fromLocal8Bit(argv[2]));
        const QString display = QStringLiteral("Deployment Test");
        const QString id = QStringLiteral("DeployFixture");
        SigilAgent::ToolRegistry tools;
        SigilAgent::registerPluginDeploymentTools(&tools);
        SigilAgent::PermissionPolicy policy;
        auto *install = tools.find(QStringLiteral("plugin.install"));
        require(policy.evaluate(SigilAgent::AgentMode::Edit, install->descriptor()) == SigilAgent::PermissionAction::Allow
                    && policy.evaluate(SigilAgent::AgentMode::Auto, install->descriptor()) == SigilAgent::PermissionAction::Allow
                    && policy.evaluate(SigilAgent::AgentMode::Plan, install->descriptor()) == SigilAgent::PermissionAction::Deny
                    && policy.evaluate(SigilAgent::AgentMode::Ask, install->descriptor()) == SigilAgent::PermissionAction::Deny,
                "Deployment must use the existing Agent mode semantics");
        auto *build = tools.find(QStringLiteral("plugin.package.build"));
        const auto v1 = checked(build->execute({{"source_directory", profile.filePath("authors/one/DeployFixture")}}));
        const auto v2 = checked(build->execute({{"source_directory", profile.filePath("authors/two/DeployFixture")}}));
        require(!v1.value("host_api_fingerprint").toString().isEmpty()
                && v2.value("runtime") == "live-v2", "Build manifest lacks the actual SDK fingerprint or runtime");
        const auto installed = checked(install->execute({{"artifact_digest", v1.value("artifact_digest")}}));
        const auto menu = [&]() -> QAction * {
            for (auto *action : window.findChildren<QAction *>()) {
                if (action->text() == display) return action;
            }
            return nullptr;
        };
        require(menu(), "Installing did not refresh the actual plugin menu");
        menu()->trigger();
        const QString config = profile.filePath("plugins_prefs/DeployFixture/DeployFixture.json");
        write(config, "{\"schema\":1}");

        auto *update = tools.find(QStringLiteral("plugin.update"));
        QString error;
        const auto invalid = db.add_plugin(profile.filePath("DeployFixture_invalid.zip"), true, nullptr, &error);
        require(invalid == PluginDB::AR_XML && db.get_plugin(display) && db.get_plugin(display)->get_version() == "1.0",
                "Invalid ordinary overwrite damaged the active installation");
        const auto updated = checked(update->execute({
            {"artifact_digest", v2.value("artifact_digest")},
            {"expected_installed_digest", installed.value("installed_digest")}
        }));
        auto *live = db.get_plugin(display);
        require(live && live->get_version() == "2.0" && live->get_dirname() == id
                && live->get_declared_runtime() == Plugin::LiveRuntime
                && menu(), "Updated manifest identity, runtime or menu is incorrect");
        require(read(config) == "{\"schema\":1}", "Updating overwrote user preferences");

        auto *tabs = window.findChild<TabManager *>();
        require(tabs, "Missing TabManager");
        PluginSessionManager sessions(&window, tabs);
        QString status, output;
        require(sessions.RunPluginAndWait(*live, &status, nullptr, nullptr, &error, 5000, &output, true)
                    && output.contains("LIVE_DEPLOYMENT_VERSION_2"), "The deployed v2 did not run in the real launcher");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        qputenv("SIGIL_DEPLOYMENT_TEST_WAIT", "1");
        require(sessions.StartPlugin(*live, &error), "Could not launch the active-run fixture");
        auto *rollback = tools.find(QStringLiteral("plugin.version.rollback"));
        const auto busy = rollback->execute({
            {"plugin_id", id}, {"version_id", updated.value("saved_version_id")},
            {"expected_installed_digest", updated.value("installed_digest")}
        });
        require(busy.code == "PLUGIN_BUSY" && sessions.SessionCount() == 1,
                "Rollback replaced or stopped a running plugin");
        sessions.StopAll();
        qunsetenv("SIGIL_DEPLOYMENT_TEST_WAIT");
        write(config, "{\"schema\":2}");

        auto *open = window.findChild<QAction *>(QStringLiteral("actionPluginVersionHistory"));
        require(open, "Plugin Version History is missing");
        open->trigger();
        auto *dialog = window.findChild<PluginDeploymentDialog *>();
        require(dialog, "Could not open the version history dialog");
        auto *versions = dialog->findChild<QListWidget *>(QStringLiteral("deploymentVersions"));
        auto *restore = dialog->findChild<QPushButton *>(QStringLiteral("deploymentRestore"));
        require(versions && restore && versions->count() == 1, "The previous version is missing from the dialog");
        versions->setCurrentRow(0);
        require(restore->isEnabled(), "A verified previous version cannot be restored");
        restore->click();
        require(db.get_plugin(display)->get_version() == "1.0"
                && db.get_plugin(display)->get_declared_runtime() == Plugin::LegacyRuntime
                && read(config) == "{\"schema\":1}" && menu(),
                "Rollback did not restore the previous code, runtime, menu and preferences");
        menu()->trigger();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        require(!window.GetCurrentBook()->IsModified(), "Deployment or fixture execution changed the EPUB");
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
