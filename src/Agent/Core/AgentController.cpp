/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#include "Agent/Core/AgentController.h"

#include "Agent/Tools/BookTools.h"
#include "Agent/Tools/DivParagraphTools.h"
#include "Agent/Tools/TocTools.h"
#include "Agent/Tools/InteractionTools.h"

#include <QScopedValueRollback>

namespace SigilAgent
{

AgentController::AgentController() :
    m_gate(&m_cancellation)
{
}

void AgentController::rebuildTools()
{
    m_tools = ToolRegistry();
    if (m_workspace) {
        registerBookTools(&m_tools, m_workspace, &m_session, &m_cancellation);
        registerDivParagraphTools(&m_tools, m_workspace, &m_cancellation);
        registerTocTools(&m_tools, m_workspace, &m_cancellation);
        if (m_enableInteractiveTools) registerInteractionTools(&m_tools, &m_session, m_workspace);
        if (m_extraTools) m_extraTools(&m_tools);
        PromptAssembler::registerDiscoveryTools(&m_tools, m_workspace, [this]() { return m_mode; });
    }
    m_runner = std::make_unique<AgentRunner>(
        &m_session, m_provider.get(), &m_tools, m_workspace, &m_policy, &m_gate, &m_cancellation);
    m_runner->setMode(m_mode);
    m_runner->setModel(m_model);
    m_runner->setThinking(m_thinkingEnabled, m_reasoningEffort);
    m_runner->setTokenUsage(m_tokenUsageEnabled);
    m_runner->setHistoryPreviousTurnBudget(m_historyPreviousTurnBudgetBytes);
    m_runner->setMaxSteps(m_maxModelSteps);
    m_runner->setMaxToolCalls(m_maxToolCalls);
}

bool AgentController::setWorkspace(IBookWorkspace *workspace)
{
    if (isRunning()) return false;
    m_workspace = workspace;
    rebuildTools();
    return true;
}

bool AgentController::setInteractiveToolsEnabled(bool enabled)
{
    if (isRunning()) return false;
    m_enableInteractiveTools = enabled;
    rebuildTools();
    return true;
}

bool AgentController::setExtraTools(std::function<void(ToolRegistry *)> registration)
{
    if (isRunning()) return false;
    m_extraTools = std::move(registration);
    rebuildTools();
    return true;
}

void AgentController::harvestProviderTraces()
{
    if (!m_provider) return;
    const QJsonArray traces = m_provider->debugTraces();
    for (const QJsonValue &value : traces) {
        m_httpTraces.append(value);
    }
    while (m_httpTraces.size() > 32) m_httpTraces.removeFirst();
}

bool AgentController::setProvider(std::unique_ptr<IModelProvider> provider)
{
    if (isRunning()) return false;
    harvestProviderTraces();
    m_provider = std::move(provider);
    rebuildTools();
    return true;
}

void AgentController::setMode(AgentMode mode)
{
    m_mode = mode;
    if (m_runner) m_runner->setMode(mode);
}

void AgentController::setModel(const QString &model)
{
    m_model = model;
    if (m_runner) m_runner->setModel(model);
}

void AgentController::setThinking(bool enabled, const QString &effort)
{
    m_thinkingEnabled = enabled;
    m_reasoningEffort = effort;
    if (m_runner) m_runner->setThinking(enabled, effort);
}

void AgentController::setTokenUsage(bool enabled)
{
    m_tokenUsageEnabled = enabled;
    if (m_runner) m_runner->setTokenUsage(enabled);
}

void AgentController::setHistoryPreviousTurnBudget(int bytes)
{
    m_historyPreviousTurnBudgetBytes =
        qBound(0, bytes, MAX_PREVIOUS_TURN_HISTORY_BUDGET_BYTES);
    if (m_runner) {
        m_runner->setHistoryPreviousTurnBudget(
            m_historyPreviousTurnBudgetBytes);
    }
}

void AgentController::setMaxModelSteps(int steps)
{
    m_maxModelSteps = qBound(1, steps, MAX_MODEL_STEPS);
    if (m_runner) m_runner->setMaxSteps(m_maxModelSteps);
}

void AgentController::setMaxToolCalls(int calls)
{
    m_maxToolCalls = qBound(1, calls, MAX_TOOL_CALLS);
    if (m_runner) m_runner->setMaxToolCalls(m_maxToolCalls);
}

AgentSession *AgentController::session()
{
    return &m_session;
}

AgentRunner *AgentController::runner()
{
    return m_runner.get();
}

AgentCancellation *AgentController::cancellation()
{
    return &m_cancellation;
}

GuiApprovalGate *AgentController::approvalGate()
{
    return &m_gate;
}

IBookWorkspace *AgentController::workspace()
{
    return m_workspace;
}

ToolRegistry *AgentController::tools()
{
    return &m_tools;
}

bool AgentController::isRunning() const
{
    if (m_inTurn) return true;
    if (!m_runner) return false;
    const AgentRunState state = m_runner->state();
    return state != AgentRunState::Idle
        && state != AgentRunState::Completed
        && state != AgentRunState::Cancelled
        && state != AgentRunState::Failed;
}

AgentRunResult AgentController::send(const QString &text, const QStringList &handles)
{
    if (isRunning()) {
        AgentRunResult result;
        result.state = AgentRunState::Failed;
        result.error = QStringLiteral("An Agent run is already in progress");
        return result;
    }
    if (!m_runner) rebuildTools();
    QScopedValueRollback<bool> executing(m_inTurn, true);
    AgentRunResult result = m_runner->runTurn(text, handles);
    if (m_resetSessionAfterRun) {
        resetSessionNow();
    }
    return result;
}

AgentRunResult AgentController::continueAfterBackground(const QString &text, const QString &sessionId, const QString &bookSessionId)
{
    if (isRunning() || m_session.id() != sessionId || !m_workspace || m_workspace->bookSessionId() != bookSessionId
        || (m_mode != AgentMode::Auto && m_mode != AgentMode::Edit) || m_cancellation.isCancelled()) {
        AgentRunResult result; result.state = AgentRunState::Cancelled; return result;
    }
    if (!m_runner) rebuildTools();
    QScopedValueRollback<bool> executing(m_inTurn, true);
    auto result = m_runner->runTurn(text, {}, true);
    if (m_resetSessionAfterRun) resetSessionNow();
    return result;
}

AgentRunResult AgentController::resolveInteraction(const QString &requestId, const ToolResult &response)
{
    if (!m_runner || m_inTurn) return {};
    QScopedValueRollback<bool> executing(m_inTurn, true);
    const AgentRunResult result = m_runner->resumeInteraction(requestId, response);
    if (m_resetSessionAfterRun) resetSessionNow();
    return result;
}

BookOpResult AgentController::restoreTask(const QString &checkpoint_id,
                                          const QString &expected_book_session_id)
{
    BookOpResult result;
    if (isRunning()) {
        result = BookOpResult::error(QStringLiteral("AGENT_RUN_ACTIVE"),
                                     QStringLiteral("Stop the active Agent run before restoring"));
    } else if (!m_workspace) {
        result = BookOpResult::error(QStringLiteral("NO_BOOK"),
                                     QStringLiteral("No book is open"));
    } else if (expected_book_session_id.isEmpty()
               || m_workspace->bookSessionId() != expected_book_session_id) {
        result = BookOpResult::error(QStringLiteral("BOOK_TARGET_CHANGED"),
                                     QStringLiteral("The restore point belongs to another book"));
    } else {
        result = m_workspace->restoreTaskRestorePoint(checkpoint_id);
    }

    QJsonObject payload = result.data;
    payload.insert(QStringLiteral("checkpoint_id"), checkpoint_id);
    payload.insert(QStringLiteral("book_session_id"), expected_book_session_id);
    if (!result.code.isEmpty()) payload.insert(QStringLiteral("code"), result.code);
    if (!result.message.isEmpty()) payload.insert(QStringLiteral("message"), result.message);
    m_session.append(result.ok ? AgentEventType::TaskRestoreCompleted
                               : AgentEventType::TaskRestoreFailed,
                     payload);
    if (result.ok && m_workspace) {
        m_session.append(AgentEventType::BookRevisionObserved, QJsonObject {
            { QStringLiteral("book_revision"),
              static_cast<qint64>(m_workspace->revision()) }
        });
    }
    return result;
}

void AgentController::stop(AgentCancellationReason reason)
{
    m_cancellation.request(reason);
    m_gate.cancel();
    if (m_runner && !m_inTurn && !m_runner->pendingInteraction().isEmpty()) {
        QScopedValueRollback<bool> executing(m_inTurn, true);
        m_runner->cancelInteraction();
        if (m_resetSessionAfterRun) resetSessionNow();
    }
}

void AgentController::newSession()
{
    if (isRunning()) {
        m_resetSessionAfterRun = true;
        stop(AgentCancellationReason::NewSession);
        return;
    }
    resetSessionNow();
}

void AgentController::resetSessionNow()
{
    if (m_workspace && m_workspace->hasOpenTransaction()) {
        m_workspace->rollbackTransaction();
    }
    m_resetSessionAfterRun = false;
    m_cancellation.reset();
    m_session.clear();
    m_httpTraces = QJsonArray();
    rebuildTools();
}

void AgentController::resolveApproval(const QString &toolCallId, bool approved,
                                      const QJsonObject &argument_overrides)
{
    m_gate.resolve(toolCallId, approved, argument_overrides);
}

QJsonArray AgentController::debugTraces() const
{
    QJsonArray traces = m_httpTraces;
    if (m_provider) {
        for (const QJsonValue &value : m_provider->debugTraces()) {
            traces.append(value);
        }
    }
    return traces;
}

} // namespace SigilAgent
