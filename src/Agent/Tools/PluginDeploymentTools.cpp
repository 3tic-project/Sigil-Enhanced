/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#include "Agent/Tools/PluginDeploymentTools.h"

#include "Agent/Tools/ToolRegistry.h"
#include "Agent/Core/AgentCancellation.h"
#include "Agent/Execution/SigilBookWorkspace.h"
#include "Misc/TempFolder.h"
#include "PluginAPI/PluginSessionManager.h"
#include "PluginEngineering/PluginProject.h"

#include <algorithm>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include "Misc/PluginDB.h"
#include "Misc/Utility.h"

namespace SigilAgent {
namespace {

const QJsonObject String{{"type", "string"}};
const QJsonObject Integer{{"type", "integer"}};
const QJsonObject Strings{{"type", "array"}, {"items", String}};

class DeploymentTool final : public IAgentTool
{
public:
    using Run = std::function<PluginEngineering::Result(const QJsonObject &)>;
    DeploymentTool(const QString &name, const QString &description, const QJsonObject &properties,
                   const QJsonArray &required, ToolRisk risk, Run run)
        : m_descriptor{name, description,
            {{"type", "object"}, {"properties", properties}, {"required", required},
             {"additionalProperties", false}}, risk, false, false},
          m_run(std::move(run)) {}

    AgentToolDescriptor descriptor() const override { return m_descriptor; }

    ToolResult execute(const QJsonObject &arguments) override
    {
        for (const QJsonValue &key : m_descriptor.inputSchema.value("required").toArray()) {
            if (!arguments.contains(key.toString())) {
                return ToolResult::failure(QStringLiteral("INVALID_ARGUMENT"), QStringLiteral("Missing %1.").arg(key.toString()));
            }
        }
        const auto properties = m_descriptor.inputSchema.value("properties").toObject();
        for (auto it = arguments.begin(); it != arguments.end(); ++it) {
            const QString type = properties.value(it.key()).toObject().value("type").toString();
            if (type == QLatin1String("string") && it.value().isString()
                && (it.key() == QLatin1String("text") || it.key() == QLatin1String("replace") || !it.value().toString().isEmpty())) continue;
            if (type == QLatin1String("integer") && it.value().toInt(-1) >= 0) continue;
            if (type == QLatin1String("array") && it.value().isArray()) continue;
            return ToolResult::failure(QStringLiteral("INVALID_ARGUMENT"), QStringLiteral("Invalid %1.").arg(it.key()));
        }
        auto result = m_run(arguments);
        return result.ok() ? ToolResult::success(result.data)
                           : ToolResult::failure(result.code, result.message, result.data);
    }

private:
    AgentToolDescriptor m_descriptor;
    Run m_run;
};

struct Reference {
    const char *id;
    const char *path;
    const char *description;
};

const Reference References[] = {
    {"live-v2", ":/agent/plugin-api/live-v2.md", "Live v2 Python SDK and plugin manifest"},
    {"legacy-v1", ":/agent/plugin-api/legacy-v1.md", "Legacy v1 containers and plugin manifest"},
    {"python", ":/agent/plugin-api/python.md", "Python libraries and report preparation"},
    {"live-rpc", ":/agent/plugin-api/live-rpc.json", "Live v2 OpenRPC wire contract"},
    {"python-lock", ":/agent/plugin-api/python-lock.txt", "Bundled core Python distribution versions"}
};

QStringList referenceLines(const Reference &reference)
{
    QFile file(QString::fromLatin1(reference.path));
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
}

PluginEngineering::Result readReference(const QJsonObject &args)
{
    for (const auto &reference : References) {
        if (args.value("document") != QLatin1String(reference.id)) continue;
        const auto lines = referenceLines(reference);
        const int first = args.value("line").toInt(1);
        if (first < 1 || first > lines.size()) break;
        const int count = qBound(1, args.value("limit").toInt(36), 60);
        QString text;
        int line = first - 1;
        int bytes = 0;
        while (line < lines.size() && line < first - 1 + count) {
            const QString &next = lines.at(line);
            const qsizetype length = next.toUtf8().size() + 1;
            if (bytes + length > 4300 && line >= first) break;
            text += next + QLatin1Char('\n');
            bytes += length;
            ++line;
        }
        QJsonObject data{{"document", QString::fromLatin1(reference.id)}, {"text", text},
                         {"start_line", first}, {"end_line", line}, {"total_lines", lines.size()}};
        if (line < lines.size()) data.insert("next_line", line + 1);
        return {{}, {}, data};
    }
    return {"REFERENCE_NOT_FOUND", "Choose a documentation ID and a line within it.", {}};
}

PluginEngineering::Result searchReferences(const QJsonObject &args)
{
    const QString query = args.value("query").toString().trimmed();
    const QString document = args.value("document").toString();
    if (query.size() > 160) return {"INVALID_ARGUMENT", "The query is too long.", {}};
    const int offset = args.value("offset").toInt();
    struct Match { int score; QJsonObject item; };
    QList<Match> matches;
    const auto words = query.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    QJsonArray items;
    bool found = false;
    for (const auto &reference : References) {
        const QString id = QString::fromLatin1(reference.id);
        if (!document.isEmpty() && document != id) continue;
        found = true;
        const auto lines = referenceLines(reference);
        if (query.isEmpty()) {
            items.append(QJsonObject{{"document", id}, {"description", QString::fromLatin1(reference.description)},
                                     {"total_lines", lines.size()}});
            continue;
        }
        QString heading;
        for (qsizetype line = 0; line < lines.size(); ++line) {
            const QString &text = lines.at(line);
            if (text.startsWith(QLatin1Char('#'))) heading = text.left(160);
            int score = text.contains(query, Qt::CaseInsensitive) ? 20 : 0;
            bool any = false, all = true;
            for (const auto &word : words) {
                if (text.contains(word, Qt::CaseInsensitive)) { score += 3; any = true; }
                else if (!heading.contains(word, Qt::CaseInsensitive)) { all = false; break; }
            }
            if (!any || !all) continue;
            if (text.startsWith('#')) score += 4;
            if (text.contains('(') || text.contains('`')) score += 2;
            matches.append({score, {{"document", id}, {"line", line + 1}, {"heading", heading}, {"excerpt", text.left(320)}}});
        }
    }
    if (!found) return {"REFERENCE_NOT_FOUND", "Choose a bundled documentation ID.", {}};
    std::stable_sort(matches.begin(), matches.end(), [](const Match &left, const Match &right) {
        return left.score > right.score;
    });
    const auto matched = matches.size();
    for (qsizetype i = offset; i < matched && items.size() < 10; ++i) items.append(matches.at(i).item);
    QJsonObject data{{"items", items}, {"query", query}};
    if (!query.isEmpty()) {
        data.insert("total_matches", matched);
        if (matched > offset + items.size()) data.insert("next_offset", offset + items.size());
    }
    return {{}, {}, data};
}

PluginEngineering::Result probeEnvironment(SigilBookWorkspace *workspace, const QJsonObject &args)
{
    QJsonArray modules = args.value("modules").toArray();
    if (modules.isEmpty()) modules = QJsonArray{"xml", "csv", "lxml", "bs4", "css_parser", "PIL", "regex",
                                               "PySide6", "PyQt5", "sigil_live"};
    static const QRegularExpression modulePattern(QStringLiteral("\\A[A-Za-z_][A-Za-z0-9_]{0,63}\\z"));
    if (modules.size() > 16) return {"INVALID_ARGUMENT", "Probe up to 16 modules.", {}};
    for (const auto &module : modules) {
        if (!modulePattern.match(module.toString()).hasMatch()) {
            return {"INVALID_ARGUMENT", "Supply top-level Python import names.", {}};
        }
    }
    const QString payload = QString::fromLatin1(QJsonDocument(modules).toJson(QJsonDocument::Compact).toBase64());
    const QString script = QStringLiteral(R"PY(
import base64
import importlib.util
import json
import sys
names = json.loads(base64.b64decode("%1"))
out = {"python": sys.version.split()[0], "platform": sys.platform, "modules": {}}
for name in names:
    try:
        out["modules"][name] = importlib.util.find_spec(name) is not None
    except (ImportError, ValueError):
        out["modules"][name] = False
print(json.dumps(out))
)PY").arg(payload);
    const BookOpResult result = workspace->runLivePython(script, 8000, QStringLiteral("read"));
    if (!result.ok) return {result.code, result.message, result.data};
    QJsonObject data = QJsonDocument::fromJson(result.data.value("stdout").toString().toUtf8()).object();
    if (data.isEmpty()) return {"RUNTIME_PROBE_FAILED", "The configured Python did not return a runtime report.", {}};
    data.insert("plugin_run_id", result.data.value("plugin_run_id"));
    data.insert("probe", QStringLiteral("discoverability"));
    return {{}, {}, data};
}

PluginEngineering::Result checkProject(SigilBookWorkspace *workspace, const QJsonObject &args)
{
    const auto project = workspace->pluginProjects().describe(args.value("project_id").toString());
    if (!project.ok()) return project;
    const QString root = project.data.value("source_directory").toString();
    const auto manifest = PluginEngineering::readManifest(root);
    if (!manifest.result.ok()) return manifest.result;
    const auto tree = PluginEngineering::readTree(root, PluginEngineering::TreeKind::InstalledCode);
    if (!tree.result.ok()) return tree.result;
    QJsonArray sources;
    qint64 total = 0;
    for (const auto &entry : tree.files) {
        if (!entry.relativePath.endsWith(".py")) continue;
        total += entry.size;
        if (total > 4 * 1024 * 1024 || sources.size() >= 256)
            return {"CHECK_LIMIT", "Static check supports 256 Python files and 4 MiB of source.", {}};
        sources.append(QJsonArray{entry.relativePath, entry.fullPath});
    }
    // Pass only the validated inventory. Never import or run project code.
    const QString payload = QString::fromLatin1(QJsonDocument(sources).toJson(QJsonDocument::Compact).toBase64());
    const auto script = QStringLiteral(R"PY(
import ast, base64, json
files = json.loads(base64.b64decode("%1"))
issues = []
migration = []
for path, absolute in files:
    try:
        with open(absolute, "rb") as f:
            source = f.read(4194305)
        if len(source) > 4194304:
            raise ValueError("file exceeds check limit")
        tree = ast.parse(source, filename=path)
        compile(tree, path, 'exec')
        if path == "plugin.py":
            entries = [n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "run"]
            if not entries:
                issues.append([path, 0, "Expected a synchronous run(plugin) or run(container)"])
            else:
                node = entries[-1]
                a = node.args
                positional = len(a.posonlyargs) + len(a.args)
                if (not positional and not a.vararg) or positional - len(a.defaults) > 1 or None in a.kw_defaults:
                    issues.append([path, node.lineno, "run must accept one positional argument"])
        for n in ast.walk(tree):
            if isinstance(n, ast.Call) and isinstance(n.func, ast.Attribute) and n.func.attr in ("readfile", "writefile", "manifest_iter"):
                if len(migration) < 8:
                    migration.append([path[:120], n.lineno, n.func.attr])
    except (SyntaxError, ValueError, OSError, RecursionError) as exc:
        issues.append([path[:120], getattr(exc, "lineno", 0), str(exc)[:160]])
    if len(issues) >= 5:
        break
print(json.dumps({"issues": issues, "legacy_calls": migration}, ensure_ascii=False))
)PY").arg(payload);
    const auto result = workspace->runLivePython(script, 10000, "read");
    if (!result.ok) return {result.code, result.message, result.data};
    auto report = QJsonDocument::fromJson(result.data.value("stdout").toString().toUtf8()).object();
    if (!report.value("issues").isArray()) return {"CHECK_FAILED", "No complete static report.", {}};
    report["revision"] = project.data.value("revision");
    report["runtime"] = project.data.value("runtime");
    report["inventory_digest"] = tree.digest;
    if (!report.value("issues").toArray().isEmpty())
        return {"PLUGIN_CHECK_FAILED", "Resolve Python syntax or entry point issues before testing.", report};
    return {{}, {}, report};
}

QString boundedPreview(const QString &text, int maximum)
{
    qsizetype size = qMin<qsizetype>(maximum, text.size());
    if (size < text.size() && text.at(size).isLowSurrogate()) --size;
    return text.left(size);
}

PluginEngineering::Result testProject(SigilBookWorkspace *workspace, AgentCancellation *cancellation,
                                     const QJsonObject &args)
{
    const QString mode = args.value("mode").toString("readonly");
    if (mode != "readonly" && mode != "sandbox_copy")
        return {"INVALID_ARGUMENT", "Choose readonly or sandbox_copy.", {}};
    const bool sandbox = mode == "sandbox_copy";
    const QString bookSession = workspace->bookSessionId();
    const quint64 bookRevision = workspace->revision();
    auto *sessions = workspace->pluginSessionManager();
    if (!sessions || !workspace->book() || workspace->hasOpenTransaction()) {
        return {"TEST_NOT_AVAILABLE", "A development test needs an open book and no Agent transaction.", {}};
    }
    const auto project = workspace->pluginProjects().describe(args.value("project_id").toString());
    if (!project.ok()) return project;
    const QString source = project.data.value("source_directory").toString();
    auto built = PluginDB::buildArtifact(source, {}, "book-temporary-project", PluginLogging::Origin::Agent,
                                         args.value("expected_source_digest").toString());
    if (!built.ok()) return built;
    const QString artifactDigest = built.data.value("artifact_digest").toString();
    const QString sourceDigest = built.data.value("source_digest").toString();
    const auto artifact = PluginEngineering::inspectArtifact(Utility::DefinePrefsDir(), artifactDigest, true);
    if (!artifact.ok()) return artifact;
    // Keep the candidate alive independently of the project while the Qt loop is processing.
    TempFolder snapshot;
    snapshot.DeferCleanup();
    if (snapshot.GetPath().isEmpty()) return {"TEST_NOT_AVAILABLE", "Could not create the candidate test directory.", {}};
    const auto extracted = PluginEngineering::extractPackage(artifact.data.value("zip_path").toString(), snapshot.GetPath());
    if (!extracted.ok()) return extracted;
    if (extracted.data.value("source_digest") != sourceDigest) {
        return {"SOURCE_HASH_MISMATCH", "The candidate differs from the built archive.", {}};
    }
    const QString pluginId = extracted.data.value("plugin_id").toString();
    const QString candidate = QDir(snapshot.GetPath()).filePath(pluginId);
    auto manifest = PluginEngineering::readManifest(candidate);
    if (!manifest.result.ok()) return manifest.result;
    if (manifest.plugin.get_declared_runtime() != Plugin::LiveRuntime
        || manifest.plugin.get_lifetime() != QLatin1String("command")
        || (manifest.plugin.get_type() != QLatin1String("edit") && manifest.plugin.get_type() != QLatin1String("validation"))) {
        return {"TEST_NOT_AVAILABLE", "The read-only smoke test supports Live v2 edit and validation command plugins.",
                {{"zip_path", artifact.data.value("zip_path")}, {"artifact_digest", artifactDigest}}};
    }
    manifest.plugin.set_dirname(pluginId);
    manifest.plugin.set_root_path(candidate);
    SnippetRunOutcome outcome;
    QString error;
    const int timeout = qBound(1000, args.value("timeout_ms").toInt(30000), 60000);
    const bool passed = sessions->RunDevelopmentTest(manifest.plugin, sourceDigest, &outcome, &error, timeout,
        [cancellation]() { return cancellation && cancellation->isCancelled(); }, sandbox) && outcome.exitCode == 0;

    const bool sameBook = workspace->bookSessionId() == bookSession && workspace->revision() == bookRevision
        && !outcome.bookChanged;
    const bool stopped = cancellation && cancellation->isCancelled();
    const bool verified = passed && sameBook && !stopped;
    QJsonObject report{{"run_id", outcome.runId}, {"artifact_digest", artifactDigest},
                       {"source_digest", sourceDigest}, {"book_session_id", bookSession},
                       {"book_revision", static_cast<qint64>(bookRevision)},
                       {"live_book_revision", static_cast<qint64>(outcome.liveBookRevision)}, {"exit_code", outcome.exitCode},
                       {"scope", sandbox ? "live_v2_text_copy" : "live_v2_read_only_smoke"}, {"ui_exercised", false},
                       {"status", verified ? "passed" : stopped ? "cancelled" : !sameBook ? "stale_target" : "failed"}};
    const bool recorded = PluginEngineering::recordArtifactTest(Utility::DefinePrefsDir(), artifactDigest, report);
    report.insert("report_persisted", recorded);
    report.insert("zip_path", artifact.data.value("zip_path"));
    if (sandbox) report.insert("sandbox", outcome.sandboxReport);
    const auto output = [](const QString &text, int head, int tail) -> QString {
        if (text.size() <= head + tail) return text;
        int start = text.size() - tail;
        if (text.at(start).isLowSurrogate()) ++start;
        return boundedPreview(text, head) + "\n…\n" + text.mid(start);
    };
    report.insert("stdout", output(outcome.stdoutText, 550, 550));
    report.insert("stderr", output(outcome.stderrText, 300, 1500));
    const QString trace = outcome.stderrText.trimmed();
    static const QRegularExpression frame(QStringLiteral(R"re(File "([^"\n]+)", line (\d+))re"));
    auto frames = frame.globalMatch(trace);
    QRegularExpressionMatch last;
    while (frames.hasNext()) last = frames.next();
    if (last.hasMatch()) {
        const QString exception = trace.section('\n', -1);
        report.insert("traceback_summary", QJsonObject{{"file", QFileInfo(last.captured(1)).fileName()},
            {"line", last.captured(2).toInt()}, {"exception", exception.section(':', 0, 0).left(120)},
            {"message", exception.section(':', 1).trimmed().left(360)}});
    }
    if (!sameBook) return {"BOOK_TARGET_CHANGED", "The development test's book changed.", report};
    if (stopped) return {"CANCELLED", "The development test was cancelled.", report};
    if (!verified) return {"PLUGIN_TEST_FAILED", error.isEmpty() ? QStringLiteral("The candidate did not exit successfully.") : error.left(300), report};
    return {{}, {}, report};
}

} // namespace

void registerPluginDeploymentTools(ToolRegistry *registry, SigilBookWorkspace *workspace,
                                   AgentCancellation *cancellation)
{
    const auto add = [registry](const QString &name, const QString &description, const QJsonObject &properties,
                               const QJsonArray &required, ToolRisk risk, DeploymentTool::Run run) {
        registry->add(std::make_unique<DeploymentTool>(name, description, properties, required, risk, std::move(run)));
    };
    add("plugin.api.search",
        "Search packaged Legacy v1, Live v2, OpenRPC and Python library references. Omit query to list document IDs. Read a result's line with plugin.api.read.",
        {{"query", String}, {"document", String}, {"offset", Integer}}, {}, ToolRisk::Read, searchReferences);
    add("plugin.api.read",
        "Read a bounded page of a bundled plugin reference. Lines are one-based. Follow next_line to continue.",
        {{"document", String}, {"line", Integer}, {"limit", Integer}}, {"document"}, ToolRisk::Read, readReference);
    if (workspace) {
        add("plugin.env.probe",
            "Probe the configured Live Python version and module discoverability. For Qt bindings probe PySide6 and PyQt5.",
            {{"modules", Strings}}, {}, ToolRisk::Read,
            [workspace](const QJsonObject &args) { return probeEnvironment(workspace, args); });
        add("plugin.project.create",
            "Create a temporary project for the current Book with a valid manifest and Python entry. Defaults to live-v2 and edit. Supply a portable plugin_id such as RubyReport. A directory selection is unnecessary.",
            {{"plugin_id", String}, {"name", String}, {"type", String}, {"runtime", String}, {"version", String}},
            {"plugin_id", "name"}, ToolRisk::ReversibleEdit,
            [workspace](const QJsonObject &args) {
                return workspace->pluginProjects().create(args.value("plugin_id").toString(), args.value("name").toString(),
                    args.value("type").toString("edit"), args.value("runtime").toString("live-v2"), args.value("version").toString("0.1.0"));
            });
        add("plugin.project.import",
            "Copy an installed plugin into this Book's temporary project by display name or installed directory ID. The installed files stay available to run.",
            {{"plugin", String}}, {"plugin"}, ToolRisk::ReversibleEdit,
            [workspace](const QJsonObject &args) {
                auto &db = PluginDB::instance();
                QString name = args.value("plugin").toString();
                if (!db.get_plugin(name)) {
                    const auto installed = db.all_plugins();
                    for (const auto *plugin : installed) {
                        if (plugin->get_dirname() == name) {
                            name = plugin->get_name();
                            break;
                        }
                    }
                }
                Plugin plugin;
                QString message;
                auto lease = db.pluginForRun(name, &plugin, &message);
                if (!lease) return PluginEngineering::Result{"PLUGIN_UNAVAILABLE", message, {}};
                return workspace->pluginProjects().importInstalled(plugin.get_dirname(), plugin.get_root_path());
            });
        add("plugin.project.list", "List the current Book's temporary plugin projects and revisions.",
            {{"offset", Integer}}, {}, ToolRisk::Read,
            [workspace](const QJsonObject &args) { return workspace->pluginProjects().list(args.value("offset").toInt()); });
        add("plugin.fs.list", "List a project's source files, SHA-256 hashes and revision.",
            {{"project_id", String}, {"offset", Integer}}, {"project_id"}, ToolRisk::Read,
            [workspace](const QJsonObject &args) {
                return workspace->pluginProjects().listFiles(args.value("project_id").toString(), args.value("offset").toInt());
            });
        add("plugin.fs.read", "Read a UTF-8 source file by relative path. Optional one-based inclusive start_line/end_line. Continue with next_offset_utf16 instead of start_line and repeat end_line.",
            {{"project_id", String}, {"path", String}, {"offset_utf16", Integer}, {"start_line", Integer}, {"end_line", Integer}}, {"project_id", "path"}, ToolRisk::Read,
            [workspace](const QJsonObject &args) {
                return workspace->pluginProjects().read(args.value("project_id").toString(), args.value("path").toString(),
                                                        args.value("offset_utf16").toInt(), args.value("start_line").toInt(),
                                                        args.value("end_line").toInt());
            });
        add("plugin.fs.write", "Create or replace a UTF-8 project file by relative path and expected revision. Returns the next project revision.",
            {{"project_id", String}, {"path", String}, {"text", String}, {"expected_revision", Integer}},
            {"project_id", "path", "text", "expected_revision"}, ToolRisk::ReversibleEdit,
            [workspace](const QJsonObject &args) {
                return workspace->pluginProjects().write(args.value("project_id").toString(), args.value("path").toString(),
                    args.value("text").toString(), args.value("expected_revision").toInteger());
            });
        add("plugin.fs.patch", "Replace one exact unique search string in a UTF-8 project file.",
            {{"project_id", String}, {"path", String}, {"search", String}, {"replace", String}, {"expected_revision", Integer}},
            {"project_id", "path", "search", "replace", "expected_revision"}, ToolRisk::ReversibleEdit,
            [workspace](const QJsonObject &args) {
                return workspace->pluginProjects().patch(args.value("project_id").toString(), args.value("path").toString(),
                    args.value("search").toString(), args.value("replace").toString(), args.value("expected_revision").toInteger());
            });
        for (bool rename : {false, true}) {
            QJsonObject properties{{"project_id", String}, {"path", String}, {"expected_revision", Integer}};
            QJsonArray required{"project_id", "path", "expected_revision"};
            if (rename) {
                properties.insert("destination", String);
                required.append("destination");
            }
            add(rename ? "plugin.fs.rename" : "plugin.fs.delete",
                rename ? "Move one project file to an unused relative destination." : "Delete one temporary project file.",
                properties, required, ToolRisk::ReversibleEdit, [workspace](const QJsonObject &args) {
                    return workspace->pluginProjects().removeOrRename(args.value("project_id").toString(),
                        args.value("path").toString(), args.value("destination").toString(), args.value("expected_revision").toInteger());
                });
        }
        add("plugin.check", "Validate manifest and Python syntax and check the run entry without importing the candidate. Reports [path, line, message] and possible legacy calls.",
            {{"project_id", String}}, {"project_id"}, ToolRisk::Read,
            [workspace](const QJsonObject &args) { return checkProject(workspace, args); });
        add("plugin.test.run",
            "Build and run the exact candidate using the Live v2 launcher against the current in-memory Book. Default readonly. mode sandbox_copy tests text transactions on isolated copies with XML checks. No structural changes, package edits or interactive presentation. Python itself is not sandboxed.",
            {{"project_id", String}, {"mode", String}, {"timeout_ms", Integer}, {"expected_source_digest", String}},
            {"project_id"}, ToolRisk::ReversibleEdit,
            [workspace, cancellation](const QJsonObject &args) { return testProject(workspace, cancellation, args); });
    }
    add("plugin.package.build",
        "Build a deterministic installable ZIP from a project_id or an explicit source_directory. Optional files are relative paths. Returns a durable ZIP path and archive digest.",
        {{"project_id", String}, {"source_directory", String}, {"files", Strings}, {"origin", String},
         {"expected_source_digest", String}},
        {}, ToolRisk::ReversibleEdit,
        [workspace](const QJsonObject &args) {
            QString source = args.value("source_directory").toString();
            const QString id = args.value("project_id").toString();
            if (source.isEmpty() == id.isEmpty()) {
                return PluginEngineering::Result{"INVALID_ARGUMENT", "Supply project_id or source_directory.", {}};
            }
            if (!id.isEmpty()) {
                if (!workspace) return PluginEngineering::Result{"NO_BOOK", "A temporary project requires an open Book.", {}};
                const auto project = workspace->pluginProjects().describe(id);
                if (!project.ok()) return project;
                source = project.data.value("source_directory").toString();
            }
            QStringList selected;
            for (const QJsonValue &entry : args.value("files").toArray()) {
                if (!entry.isString() || entry.toString().isEmpty()) {
                    return PluginEngineering::Result{"INVALID_ARGUMENT", "The files list must contain relative paths.", {}};
                }
                selected.append(entry.toString());
            }
            auto result = PluginDB::buildArtifact(source, selected,
                                                  args.value("origin").toString(), PluginLogging::Origin::Agent,
                                                  args.value("expected_source_digest").toString());
            result.data.remove("selected_files");
            return result;
        });
    add("plugin.release.inspect",
        "Read a built artifact's manifest and verify that its archive and source still match.",
        {{"artifact_digest", String}}, {"artifact_digest"}, ToolRisk::Read,
        [](const QJsonObject &args) {
            auto result = PluginEngineering::inspectArtifact(Utility::DefinePrefsDir(),
                                                              args.value("artifact_digest").toString(), true);
            result.data.remove("selected_files");
            return result;
        });
    add("plugin.install",
        "Install an archive-verified artifact as a new plugin when the user requests installation.",
        {{"artifact_digest", String}}, {"artifact_digest"}, ToolRisk::ReversibleEdit,
        [](const QJsonObject &args) {
            return PluginDB::instance().installArtifact(args.value("artifact_digest").toString(), {});
        });
    add("plugin.update",
        "Replace an installed plugin with a built artifact when requested. Use plugin.version.list for the expected installed digest. Active sessions must finish first.",
        {{"artifact_digest", String}, {"expected_installed_digest", String}},
        {"artifact_digest", "expected_installed_digest"}, ToolRisk::ReversibleEdit,
        [](const QJsonObject &args) {
            return PluginDB::instance().installArtifact(args.value("artifact_digest").toString(),
                                                        args.value("expected_installed_digest").toString());
        });
    add("plugin.version.list",
        "List prior installed versions and the current digest for the plugin folder ID. Offset pages contain up to 15 versions.",
        {{"plugin_id", String}, {"offset", Integer}}, {"plugin_id"}, ToolRisk::Read,
        [](const QJsonObject &args) {
            auto result = PluginDB::instance().pluginVersions(args.value("plugin_id").toString());
            if (!result.ok()) return result;
            const auto stored = result.data.value("versions").toArray();
            const int offset = qMin<int>(args.value("offset").toInt(), stored.size());
            const int end = qMin<int>(offset + 15, stored.size());
            QJsonArray page;
            for (int index = offset; index < end; ++index) page.append(stored.at(index));
            result.data.insert("versions", page);
            if (end < stored.size()) result.data.insert("next_offset", end);
            return result;
        });
    add("plugin.version.rollback",
        "Restore a verified historical plugin version and its preferences. Read version_id and the current digest with plugin.version.list.",
        {{"plugin_id", String}, {"version_id", String}, {"expected_installed_digest", String}},
        {"plugin_id", "version_id", "expected_installed_digest"}, ToolRisk::ReversibleEdit,
        [](const QJsonObject &args) {
            return PluginDB::instance().rollbackPlugin(args.value("plugin_id").toString(),
                args.value("version_id").toString(), args.value("expected_installed_digest").toString(),
                PluginLogging::Origin::Agent);
        });
}

} // namespace SigilAgent
