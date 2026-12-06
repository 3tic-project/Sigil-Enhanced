/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#pragma once
#ifndef SIGIL_AGENT_CONTROLLER_H
#define SIGIL_AGENT_CONTROLLER_H

#include <memory>
#include <functional>

#include <QJsonArray>

#include "Agent/Core/AgentCancellation.h"
#include "Agent/Core/AgentRunner.h"
#include "Agent/Core/AgentSession.h"
#include "Agent/Execution/IBookWorkspace.h"
#include "Agent/Model/IModelProvider.h"
#include "Agent/Security/PermissionPolicy.h"
#include "Agent/Tools/ToolRegistry.h"
#include "Agent/UI/GuiApprovalGate.h"

namespace SigilAgent
{

class AgentController
{
public:
    AgentController();

    bool setWorkspace(IBookWorkspace *workspace);
    bool setProvider(std::unique_ptr<IModelProvider> provider);
    bool setInteractiveToolsEnabled(bool enabled);
    bool setExtraTools(std::function<void(ToolRegistry *)> registration);
    void setMode(AgentMode mode);
    void setModel(const QString &model);
    void setThinking(bool enabled, const QString &effort);
    void setTokenUsage(bool enabled);
    void setHistoryPreviousTurnBudget(int bytes);
    void setMaxModelSteps(int steps);
    void setMaxToolCalls(int calls);

    AgentSession *session();
    AgentRunner *runner();
    AgentCancellation *cancellation();
    GuiApprovalGate *approvalGate();
    IBookWorkspace *workspace();
    ToolRegistry *tools();
    bool isRunning() const;

    AgentRunResult resolveInteraction(const QString &requestId, const ToolResult &result);
    AgentRunResult send(const QString &text, const QStringList &handles);
    AgentRunResult continueAfterBackground(const QString &text, const QString &sessionId, const QString &bookSessionId);
    BookOpResult restoreTask(const QString &checkpointId,
                             const QString &expectedBookSessionId);
    void stop(AgentCancellationReason reason = AgentCancellationReason::UserStop);
    void newSession();
    void resolveApproval(const QString &toolCallId, bool approved,
                         const QJsonObject &argumentOverrides = QJsonObject());
    QJsonArray debugTraces() const;

private:
    void rebuildTools();
    void resetSessionNow();

    AgentSession m_session;
    void harvestProviderTraces();

    AgentCancellation m_cancellation;
    PermissionPolicy m_policy;
    GuiApprovalGate m_gate;
    ToolRegistry m_tools;
    std::function<void(ToolRegistry *)> m_extraTools;
    IBookWorkspace *m_workspace = nullptr;
    std::unique_ptr<IModelProvider> m_provider;
    std::unique_ptr<AgentRunner> m_runner;
    QJsonArray m_httpTraces;
    AgentMode m_mode = AgentMode::Auto;
    QString m_model;
    bool m_thinkingEnabled = true;
    bool m_tokenUsageEnabled = true;
    int m_historyPreviousTurnBudgetBytes =
        DEFAULT_PREVIOUS_TURN_HISTORY_BUDGET_BYTES;
    int m_maxModelSteps = DEFAULT_MAX_MODEL_STEPS;
    int m_maxToolCalls = DEFAULT_MAX_TOOL_CALLS;
    QString m_reasoningEffort = QStringLiteral("medium");
    bool m_resetSessionAfterRun = false;
    bool m_enableInteractiveTools = false;
    bool m_inTurn = false;
};

} // namespace SigilAgent

#endif
