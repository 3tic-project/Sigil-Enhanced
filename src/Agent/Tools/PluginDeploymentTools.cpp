/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#include "Agent/Tools/PluginDeploymentTools.h"

#include "Agent/Tools/ToolRegistry.h"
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
            if (type == QLatin1String("string") && it.value().isString() && !it.value().toString().isEmpty()) continue;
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

} // namespace

void registerPluginDeploymentTools(ToolRegistry *registry)
{
    const auto add = [registry](const QString &name, const QString &description, const QJsonObject &properties,
                               const QJsonArray &required, ToolRisk risk, DeploymentTool::Run run) {
        registry->add(std::make_unique<DeploymentTool>(name, description, properties, required, risk, std::move(run)));
    };
    add("plugin.package.build",
        "Build a deterministic installable ZIP from an existing user-selected plugin source directory. Optional files are exact relative paths. Returns a verified archive digest; plugin behavior has separate runtime tests.",
        {{"source_directory", String}, {"files", Strings}, {"origin", String}, {"expected_source_digest", String}},
        {"source_directory"}, ToolRisk::ReversibleEdit,
        [](const QJsonObject &args) {
            QStringList selected;
            for (const QJsonValue &entry : args.value("files").toArray()) {
                if (!entry.isString() || entry.toString().isEmpty()) {
                    return PluginEngineering::Result{"INVALID_ARGUMENT", "The files list must contain relative paths.", {}};
                }
                selected.append(entry.toString());
            }
            auto result = PluginDB::buildArtifact(args.value("source_directory").toString(), selected,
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
