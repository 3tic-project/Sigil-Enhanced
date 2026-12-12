#include "EmbedPython/EmbeddedPython.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QResource>
#include <QThread>
#include <QTimer>
#include <QWebEngineSettings>
#include <QWebEngineUrlScheme>

#include "Agent/Core/AgentCancellation.h"
#include "Agent/Core/AgentSkills.h"
#include "Agent/Execution/SigilBookWorkspace.h"
#include "Agent/Security/PermissionPolicy.h"
#include "Agent/Tools/PluginDeploymentTools.h"
#include "Agent/Tools/ToolRegistry.h"
#include "BookManipulation/FolderKeeper.h"
#include "MainUI/MainApplication.h"
#include "MainUI/MainWindow.h"
#include "Misc/PluginDB.h"
#include "Misc/SettingsStore.h"
#include "Misc/TempCleanup.h"
#include "Misc/WebProfileMgr.h"
#include "PluginAPI/PluginSessionManager.h"
#include "ResourceObjects/TextResource.h"
#include "Tabs/TabManager.h"

#include <iostream>
#include <stdexcept>

using namespace SigilAgent;

namespace {

void require(bool ok, const char *message)
{
    if (!ok) throw std::runtime_error(message);
}

QJsonObject checked(const ToolResult &result)
{
    if (!result.ok) {
        throw std::runtime_error(QString(result.code + ": " + result.message + " "
            + QJsonDocument(result.data).toJson(QJsonDocument::Compact)).toStdString());
    }
    return result.data;
}

QString rubyPlugin()
{
    return QStringLiteral(R"PY(
from xml.etree import ElementTree as ET
def run(plugin):
    count = 0
    for resource in plugin.book.text_resources():
        if resource.media_type != "application/xhtml+xml":
            continue
        assert resource.id and resource.book_path
        tree = ET.fromstring(plugin.book.read_text(resource)["text"])
        count += len(tree.findall(".//{http://www.w3.org/1999/xhtml}ruby"))
    assert count == 2, count
    plugin.ui.show_message("The test must not open an interactive dialog", title="Native smoke")
    assert not plugin.ui.confirm("Export?", title="Native smoke")
    print("REAL_RUBY_COUNT", count)
)PY");
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);
    QWebEngineUrlScheme scheme("sigil");
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Path);
    scheme.setFlags(QWebEngineUrlScheme::SecureScheme | QWebEngineUrlScheme::LocalScheme
                    | QWebEngineUrlScheme::LocalAccessAllowed
                    | QWebEngineUrlScheme::ContentSecurityPolicyIgnored | QWebEngineUrlScheme::FetchApiAllowed);
    QWebEngineUrlScheme::registerScheme(scheme);
    MainApplication app(argc, argv);
    QResource::registerResource(QCoreApplication::applicationDirPath() + "/../Resources/main.rcc");
    try {
        require(argc == 3, "Expected source root and an EPUB fixture");
        const QString root = QString::fromLocal8Bit(argv[1]);
        auto &python = EmbeddedPython::instance();
        python.addToPythonSysPath(qEnvironmentVariable("SIGIL_TEST_PYTHON_ROOT"));
        python.addToPythonSysPath(root + "/src/Resource_Files/plugin_launchers/python");
        python.addToPythonSysPath(root + "/src/Resource_Files/python3lib");
        SettingsStore settings;
        settings.setUseBundledInterp(false);
        PluginDB::instance().set_engine_path("python3.4", qEnvironmentVariable("SIGIL_TEST_EXTERNAL_PYTHON"));
        WebProfileMgr::instance();

        MainWindow window(QString::fromLocal8Bit(argv[2]));
        auto book = window.GetCurrentBook();
        auto *keeper = book->GetFolderKeeper();
        auto *chapter = qobject_cast<TextResource *>(keeper->GetResourceByBookPathNoThrow("OEBPS/a.xhtml"));
        require(chapter, "Missing EPUB chapter");
        window.OpenResourceAndWaitUntilLoaded(chapter);
        QString live = chapter->GetText();
        live.replace(QStringLiteral("Original paragraph"),
                     QStringLiteral("𠮷<ruby>漢<rt>かん</rt></ruby><ruby>字<rt>じ</rt></ruby>"));
        chapter->SetTextAsUndoableEdit(live);
        book->SetModified(true);

        auto *tabs = window.findChild<TabManager *>();
        require(tabs, "Missing TabManager");
        PluginSessionManager sessions(&window, tabs);
        AgentCancellation cancellation;
        SigilBookWorkspace workspace;
        workspace.setBook(book);
        workspace.setPluginSessionManager(&sessions);
        ToolRegistry tools;
        registerPluginDeploymentTools(&tools, &workspace, &cancellation);
        const auto execute = [&](const QString &name, const QJsonObject &args = QJsonObject()) {
            auto *tool = tools.find(name);
            require(tool, "The development tool is not registered");
            return tool->execute(args);
        };
        const auto reference = checked(execute("plugin.api.search", {{"query", "read_many"}, {"document", "live-v2"}}));
        require(reference.value("total_matches").toInt() > 0, "Could not find SDK methods in bundled docs");
        require(checked(execute("plugin.api.search", {{"query", "resource read_many"}, {"document", "live-v2"}}))
                    .value("total_matches").toInt() > 0, "Multi-word API lookup failed");
        const auto legacy = checked(execute("plugin.api.read", {{"document", "legacy-v1"}, {"line", 34}, {"limit", 20}}));
        require(!legacy.value("text").toString().isEmpty(), "Legacy reference is not bundled");
        const auto library = checked(execute("plugin.api.search", {{"query", "PySide6"}, {"document", "python"}}));
        require(library.value("total_matches").toInt() > 0, "Python bindings reference is not bundled");
        const auto helpers = checked(execute("plugin.api.search", {{"query", "hrefutils"}, {"document", "python"}}));
        require(helpers.value("total_matches").toInt() > 0, "Sigil's launcher modules are missing from the Python reference");
        const auto environment = checked(execute("plugin.env.probe",
            {{"modules", QJsonArray{"xml", "sigil_live", "hrefutils", "not_a_sigil_module"}}}));
        const auto found = environment.value("modules").toObject();
        require(found.value("xml").toBool() && found.value("sigil_live").toBool() && found.value("hrefutils").toBool()
                    && found.contains("not_a_sigil_module") && !found.value("not_a_sigil_module").toBool(),
                "Environment probe did not use the real plugin interpreter");

        QStringList available;
        for (const auto &descriptor : tools.descriptors()) available.append(descriptor.name);
        const auto skills = selectAgentSkills(loadAgentSkills(), QStringLiteral("编写一个插件，可以统计汇总本 EPUB 所有的 ruby"),
                                              &workspace, available);
        if (!skills.bodies.contains("New plugins target Live v2")) {
            throw std::runtime_error("Authoring prompt did not load the task skill: "
                + QJsonDocument(skills.decisions).toJson(QJsonDocument::Compact).toStdString());
        }
        const auto created = checked(execute("plugin.project.create", {{"plugin_id", "RubyTrace"}, {"name", "Ruby Trace"}}));
        const QString id = created.value("project_id").toString();
        const QString source = created.value("source_directory").toString();
        const QString bookDir = keeper->GetFullPathToMainFolder();
        require(created.value("runtime") == "live-v2" && !source.startsWith(bookDir + '/')
                    && source.startsWith(QFileInfo(bookDir).absolutePath() + '/'),
                "The default development target was not v2 or source was placed inside the expanded EPUB");
        const auto manifest = checked(execute("plugin.fs.read", {{"project_id", id}, {"path", "plugin.xml"}}));
        require(manifest.value("text").toString().contains("<api version=\"2\" interface=\"live\"/>")
                    && manifest.value("text").toString().contains("<engine>python3</engine>"),
                "The host generated an invalid v2 starter manifest");

        const auto legacyProject = checked(execute("plugin.project.create", {
            {"plugin_id", "LegacyTrace"}, {"name", "Legacy Trace"}, {"runtime", "legacy-v1"}}));
        const auto legacyBuild = checked(execute("plugin.package.build", {{"project_id", legacyProject.value("project_id")}}));
        require(legacyProject.value("runtime") == "legacy-v1" && QFileInfo::exists(legacyBuild.value("zip_path").toString())
                    && execute("plugin.test.run", {{"project_id", legacyProject.value("project_id")}}).code == "TEST_NOT_AVAILABLE",
                "Explicit Legacy v1 authoring failed or reported a Live v2 smoke result");
        QJsonObject args{{"project_id", legacyProject.value("project_id")}, {"path", "test.py"}};
        auto mutation = args;
        mutation["expected_revision"] = 1;
        mutation["text"] = QString(6100, 'x').append("\naaa\n𠮷");
        checked(execute("plugin.fs.write", mutation));
        require(checked(execute("plugin.fs.read", args)).value("text") == mutation.value("text"), "Small source was truncated");
        args["start_line"] = 2;
        args["end_line"] = 2;
        require(checked(execute("plugin.fs.read", args)).value("text") == "aaa\n", "Bad line range");
        mutation.remove("text");
        mutation["expected_revision"] = 2;
        mutation["search"] = "aa";
        mutation["replace"] = "";
        require(execute("plugin.fs.patch", mutation).code == "PATCH_CONTEXT_MISMATCH", "Overlapping matches accepted");
        mutation["search"] = "aaa";
        checked(execute("plugin.fs.patch", mutation));
        require(checked(execute("plugin.fs.read", args)).value("text") == "\n", "Wrong patch");
        mutation.remove("search");
        mutation.remove("replace");
        mutation["expected_revision"] = 3;
        mutation["destination"] = "../unsafe";
        require(!execute("plugin.fs.rename", mutation).ok, "Unsafe destination accepted");
        mutation["destination"] = "tests/test.py";
        checked(execute("plugin.fs.rename", mutation));
        mutation["path"] = mutation.take("destination");
        require(execute("plugin.fs.delete", mutation).code == "STALE_PROJECT_REVISION", "Stale delete");
        mutation["expected_revision"] = 4;
        checked(execute("plugin.fs.delete", mutation));
        require(PermissionPolicy().evaluate(AgentMode::Ask, tools.find("plugin.fs.delete")->descriptor()) == PermissionAction::Deny, "Ask may not delete files");
        const auto projects = checked(execute("plugin.project.list"));
        const auto files = checked(execute("plugin.fs.list", {{"project_id", id}}));
        require(projects.value("total") == 2 && files.value("total") == 2,
                "The current Book's projects and sources could not be enumerated");
        const auto *projectTool = tools.find("plugin.project.create");
        const auto *readTool = tools.find("plugin.api.search");
        PermissionPolicy policy;
        require(policy.evaluate(AgentMode::Edit, projectTool->descriptor()) == PermissionAction::Allow
                    && policy.evaluate(AgentMode::Auto, projectTool->descriptor()) == PermissionAction::Allow
                    && policy.evaluate(AgentMode::Ask, readTool->descriptor()) == PermissionAction::Allow,
                "The Agent could not author a temporary project or look up the API in the expected modes");

        const auto write = [&](const QString &path, const QString &text, qint64 revision) {
            return execute("plugin.fs.write", {{"project_id", id}, {"path", path}, {"text", text}, {"expected_revision", revision}});
        };
        require(write("../escape.py", "invalid", 1).code == "WORKSPACE_PATH_INVALID",
                "Project file update escaped the temporary source directory");
        checked(write("plugin.py", rubyPlugin(), 1));
        require(write("plugin.py", "obsolete", 1).code == "STALE_PROJECT_REVISION",
                "A stale source edit overwrote the current revision");
        const auto run = checked(execute("plugin.test.run", {{"project_id", id}}));
        const QString zip = run.value("zip_path").toString();
        const QString digest = run.value("artifact_digest").toString();
        require(run.value("report_persisted").toBool() && run.value("stdout").toString().contains("REAL_RUBY_COUNT 2")
                    && run.value("status") == "passed" && run.value("exit_code").toInt(-1) == 0,
                "The candidate did not run on unsaved Book content through the real SDK");
        const auto inspected = checked(execute("plugin.release.inspect", {{"artifact_digest", digest}}));
        require(inspected.value("test_report_id") == run.value("run_id") && QFileInfo(zip).fileName() == "RubyTrace.zip"
                    && QFileInfo::exists(zip) && !PluginDB::instance().get_plugin("Ruby Trace"),
                "The candidate was not traceable, was not exportable, or was automatically installed");

        checked(write("plugin.py", "def run(plugin):\n    plugin.book.transaction()\n", 2));
        require(execute("plugin.release.inspect", {{"artifact_digest", digest}}).code == "ARTIFACT_STALE",
                "The old artifact still claimed fresh source after an edit");
        const auto denied = execute("plugin.test.run", {{"project_id", id}});
        require(!denied.ok && denied.code == "PLUGIN_TEST_FAILED" && !sessions.HasWriter()
                    && chapter->GetText() == live, "The smoke test did not enforce read-only Book behavior");
        const QString sandboxId = checked(execute("plugin.project.create",
            {{"plugin_id", "CopyTest"}, {"name", "Copy Test"}})).value("project_id").toString();
        const QString editPlugin = QStringLiteral(R"PY(
def run(plugin):
    resource = next(r for r in plugin.book.text_resources() if r.book_path == "OEBPS/a.xhtml")
    with plugin.book.transaction("Test replacement") as tx:
        record = tx.read_text(resource)
        updated = record["text"].replace("𠮷", "sandbox-value")
        assert updated != record["text"]
        tx.replace_text(resource, updated, expected_revision=record["revision"])
        tx.commit()
    assert plugin.book.read_text(resource)["text"] == updated
    return 0
)PY");
        const QJsonObject sandboxArgs{{"project_id", sandboxId}, {"mode", "sandbox_copy"}};
        const auto replaceCandidate = [&](const QString &script, int revision) {
            checked(execute("plugin.fs.write", {{"project_id", sandboxId}, {"path", "plugin.py"},
                {"text", script}, {"expected_revision", revision}}));
        };
        replaceCandidate(editPlugin, 1);
        const auto report = checked(execute("plugin.test.run", sandboxArgs));
        const auto diff = report.value("sandbox").toObject();
        require(diff.value("modified_files") == 1 && diff.value("xml_validated") == 1
                && report.value("scope") == "live_v2_text_copy" && chapter->GetText() == live
                && !sessions.HasWriter(), "Candidate text commit leaked or was not validated");
        replaceCandidate(QString(editPlugin).replace("sandbox-value", "<unclosed>"), 2);
        require(execute("plugin.test.run", sandboxArgs).code == "PLUGIN_TEST_FAILED"
                && chapter->GetText() == live && !sessions.HasWriter(), "Invalid XHTML escaped the sandbox");
        replaceCandidate("import sys\ndef run(plugin):\n    print('x' * 40000, file=sys.stderr)\n    raise ValueError('tail-marker')\n", 3);
        const auto crash = execute("plugin.test.run", sandboxArgs);
        require(!crash.ok && crash.data.value("stderr").toString().contains("tail-marker")
                && crash.data.value("traceback_summary").toObject().value("line") == 4,
                "Long stderr lost its final traceback");
        const QJsonObject checkArgs{{"project_id", sandboxId}};
        replaceCandidate("raise AssertionError('must never import')\ndef run(bk):\n    bk.readfile('id')\n", 4);
        const auto precheck = checked(execute("plugin.check", checkArgs));
        require(precheck.value("legacy_calls").toArray().size() == 1, "Missing legacy call");
        replaceCandidate("def run(a, b):\n    pass\n", 5);
        require(execute("plugin.check", checkArgs).code == "PLUGIN_CHECK_FAILED", "Bad signature passed");
        replaceCandidate("def run(:\n", 6);
        require(execute("plugin.check", checkArgs).code == "PLUGIN_CHECK_FAILED", "Syntax error passed");
        checked(write("plugin.py", "import time\ndef run(plugin):\n    time.sleep(15)\n", 3));
        const auto timedOut = execute("plugin.test.run", {{"project_id", id}, {"timeout_ms", 1000}});
        require(timedOut.code == "PLUGIN_TEST_FAILED" && timedOut.message.contains("timed out")
                    && sessions.SessionCount() == 0, "The development timeout left a candidate running");
        QTimer::singleShot(200, &window, [&]() { cancellation.request(); });
        const auto stopped = execute("plugin.test.run", {{"project_id", id}});
        require(stopped.code == "CANCELLED" && sessions.SessionCount() == 0,
                "Stop did not cancel the target development process");
        cancellation.reset();

        const auto invalid = checked(execute("plugin.project.create", {{"plugin_id", "BadManifest"}, {"name", "Bad Manifest"}}));
        checked(execute("plugin.fs.write", {{"project_id", invalid.value("project_id")}, {"path", "plugin.xml"},
             {"text", "<plugin><engine><minimum_version>1.0</minimum_version></engine></plugin>"}, {"expected_revision", 1}}));
        const auto badBuild = execute("plugin.package.build", {{"project_id", invalid.value("project_id")}});
        require(badBuild.code == "INVALID_MANIFEST" && badBuild.data.value("field") == "engine"
                    && badBuild.message.contains("python3"), "The manifest error did not identify the invalid field");

        QTimer::singleShot(200, &window, [&]() { sessions.StopAll(); workspace.setBook({}); });
        const auto closed = execute("plugin.test.run", {{"project_id", id}});
        require(closed.code == "BOOK_TARGET_CHANGED" && sessions.SessionCount() == 0,
                "Switching books left the development runner waiting on a deleted session");
        const QDeadlineTimer cleanup(5000);
        while (QFileInfo::exists(source) && !cleanup.hasExpired()) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            QThread::msleep(5);
        }
        require(!QFileInfo::exists(source) && QFileInfo::exists(zip),
                "Book replacement did not clean the temporary project or preserve the ZIP");
        QString installedName;
        require(PluginDB::instance().add_plugin(zip, false, &installedName) == PluginDB::AR_SUCCESS
                    && installedName == "Ruby Trace", "The durable ZIP could not be installed after releasing the project");
        workspace.setBook(book);
        const auto installed = checked(execute("plugin.version.list", {{"plugin_id", "RubyTrace"}}));
        const auto imported = checked(execute("plugin.project.import", {{"plugin", installedName}}));
        const auto importedSource = checked(execute("plugin.fs.read",
            {{"project_id", imported.value("project_id")}, {"path", "plugin.py"}}));
        require(imported.value("base_installed_digest") == installed.value("installed_digest")
                    && importedSource.value("text") == rubyPlugin(), "The imported project did not match the installed version");
        book->SetModified(false);
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
