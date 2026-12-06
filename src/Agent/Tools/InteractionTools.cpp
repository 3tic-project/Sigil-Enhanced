/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#include "Agent/Tools/InteractionTools.h"

#include "Agent/Tools/ToolRegistry.h"
#include "Agent/Core/AgentSession.h"
#include "Agent/Execution/IBookWorkspace.h"

namespace SigilAgent {
namespace {

const QJsonObject StringType{{"type", "string"}};
const QJsonObject IntegerType{{"type", "integer"}};
const QJsonObject StringArrayType{{"type", "array"}, {"items", StringType}};

class RequestTool final : public IAgentTool
{
public:
    RequestTool(const QString &name, const QString &description, QJsonObject properties,
                const QJsonArray &required)
    {
        properties.insert(QStringLiteral("prompt"), StringType);
        m_descriptor = {name, description, {
            {"type", "object"}, {"properties", properties}, {"required", required},
            {"additionalProperties", false}
        }};
    }

    AgentToolDescriptor descriptor() const override { return m_descriptor; }

    ToolResult execute(const QJsonObject &arguments) override
    {
        const QString prompt = arguments.value(QStringLiteral("prompt")).toString().trimmed();
        if (prompt.isEmpty() || prompt.size() > 600) {
            return ToolResult::failure(QStringLiteral("INVALID_ARGUMENT"),
                                       QStringLiteral("The prompt must contain 1–600 characters."));
        }
        QJsonObject request{{"prompt", prompt}};
        if (m_descriptor.name == QLatin1String("interaction.selection.request")) {
            const QString surface = arguments.value("surface").toString();
            const int limit = surface == QLatin1String("text_ranges") ? 8
                : surface == QLatin1String("book_files") ? 64 : 0;
            const int minimum = arguments.value("min_items").toInt(1);
            const int maximum = arguments.value("max_items").toInt(qMax(0, limit));
            if (minimum < 1 || maximum < minimum || maximum > limit
                || (arguments.contains("min_items") && arguments.value("min_items").toInt() != minimum)
                || (arguments.contains("max_items") && arguments.value("max_items").toInt() != maximum)) {
                return ToolResult::failure(QStringLiteral("INVALID_ARGUMENT"),
                                           QStringLiteral("Invalid selection surface or item limits."));
            }
            request.insert("kind", surface);
            request.insert("min_items", minimum);
            request.insert("max_items", maximum);
        } else if (m_descriptor.name == QLatin1String("interaction.path.request")) {
            const QString mode = arguments.value("mode").toString();
            if (mode != QLatin1String("file") && mode != QLatin1String("files")
                && mode != QLatin1String("directory") && mode != QLatin1String("save_file")) {
                return ToolResult::failure(QStringLiteral("INVALID_ARGUMENT"),
                                           QStringLiteral("Invalid path selection mode."));
            }
            request.insert("kind", QStringLiteral("paths"));
            request.insert("mode", mode);
        } else {
            const QJsonArray choices = arguments.value("choices").toArray();
            if (choices.size() > 12 || (arguments.contains("choices") && !arguments.value("choices").isArray())) {
                return ToolResult::failure(QStringLiteral("INVALID_ARGUMENT"),
                                           QStringLiteral("Provide at most 12 answer choices."));
            }
            QJsonArray checked;
            for (const QJsonValue &choice : choices) {
                const QString text = choice.toString().trimmed();
                if (text.isEmpty() || text.size() > 120 || checked.contains(text)) {
                    return ToolResult::failure(QStringLiteral("INVALID_ARGUMENT"),
                                               QStringLiteral("Answer choices must be unique strings of 1–120 characters."));
                }
                checked.append(text);
            }
            request.insert("kind", QStringLiteral("input"));
            request.insert("choices", checked);
        }
        ToolResult pending;
        pending.interaction = request;
        return pending;
    }

private:
    AgentToolDescriptor m_descriptor;
};

class ContextTool final : public IAgentTool
{
public:
    ContextTool(const AgentSession *session, const IBookWorkspace *workspace)
        : m_session(session), m_workspace(workspace) {}

    AgentToolDescriptor descriptor() const override
    {
        return {QStringLiteral("interaction.context.get"),
                QStringLiteral("Read one item from a confirmed interaction. Use a zero-based index and the returned next_offset_utf16 to read more of a text range."),
                {{"type", "object"}, {"properties", QJsonObject{
                    {"selection_id", StringType}, {"index", IntegerType}, {"offset_utf16", IntegerType}
                }}, {"required", QJsonArray{"selection_id"}}}};
    }

    ToolResult execute(const QJsonObject &arguments) override
    {
        const QString id = arguments.value("selection_id").toString();
        const int index = arguments.value("index").toInt(arguments.contains("index") ? -1 : 0);
        const int offset = arguments.value("offset_utf16").toInt(arguments.contains("offset_utf16") ? -1 : 0);
        if (id.isEmpty() || index < 0 || offset < 0) {
            return ToolResult::failure(QStringLiteral("INVALID_ARGUMENT"),
                                       QStringLiteral("A selection ID and nonnegative index and offset are required."));
        }
        const auto &events = m_session->events();
        for (auto it = events.crbegin(); it != events.crend(); ++it) {
            if (it->type != AgentEventType::InteractionResolved || it->payload.value("selection_id") != id) continue;
            if (it->payload.value("book_session_id") != m_workspace->bookSessionId()) {
                return ToolResult::failure(QStringLiteral("TARGET_CLOSED"),
                                           QStringLiteral("That selection belongs to another book."));
            }
            const QJsonArray items = it->payload.value("snapshot").toArray();
            if (index >= items.size()) break;
            QJsonObject item = items.at(index).toObject();
            const QString text = item.value("raw_xhtml").toString();
            if (offset > text.size() || (offset < text.size() && text.at(offset).isLowSurrogate())) {
                return ToolResult::failure(QStringLiteral("INVALID_ARGUMENT"),
                                           QStringLiteral("The offset is outside the sample or splits a Unicode character."));
            }
            if (item.contains("raw_xhtml")) {
                qsizetype end = qMin<qsizetype>(offset + 512, text.size());
                if (end < text.size() && text.at(end).isLowSurrogate()) --end;
                item.insert("raw_xhtml", text.mid(offset, end - offset));
                item.insert("offset_utf16", offset);
                if (end < text.size()) item.insert("next_offset_utf16", end);
            }
            return ToolResult::success({
                {"item", item}, {"index", index}, {"item_count", items.size()}
            });
        }
        return ToolResult::failure(QStringLiteral("SELECTION_NOT_FOUND"),
                                   QStringLiteral("No confirmed selection item matches the requested ID and index."));
    }

private:
    const AgentSession *m_session;
    const IBookWorkspace *m_workspace;
};

} // namespace

void registerInteractionTools(ToolRegistry *registry, const AgentSession *session,
                              const IBookWorkspace *workspace)
{
    registry->add(std::make_unique<RequestTool>(
        QStringLiteral("interaction.selection.request"),
        QStringLiteral("Ask the user for Code View text ranges or Book Browser files. The current tool call pauses until the user confirms or cancels. Request only samples needed for the task. Close an open book transaction first."),
        QJsonObject{{"surface", QJsonObject{{"type", "string"},
            {"enum", QJsonArray{"text_ranges", "book_files"}}}},
            {"min_items", IntegerType}, {"max_items", IntegerType}},
        QJsonArray{"prompt", "surface"}));
    registry->add(std::make_unique<RequestTool>(
        QStringLiteral("interaction.path.request"),
        QStringLiteral("Ask the user to choose local input files, a directory, or an output file path. Returns selected paths and metadata. Close an open book transaction first."),
        QJsonObject{{"mode", QJsonObject{{"type", "string"},
            {"enum", QJsonArray{"file", "files", "directory", "save_file"}}}}},
        QJsonArray{"prompt", "mode"}));
    registry->add(std::make_unique<ContextTool>(session, workspace));
    registry->add(std::make_unique<RequestTool>(
        QStringLiteral("interaction.input.request"),
        QStringLiteral("Ask one focused question. Include choices for a single-choice answer, or omit choices for a short text answer. Close an open book transaction first."),
        QJsonObject{{"choices", StringArrayType}}, QJsonArray{"prompt"}));
}

} // namespace SigilAgent
