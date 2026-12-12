/************************************************************************
**
**  This file is part of Sigil.
**
*************************************************************************/

#include "PluginAPI/PluginSessionManager.h"

#include "MainUI/MainWindow.h"
#include "Misc/Plugin.h"
#include "PluginAPI/PluginSession.h"

#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QMessageBox>
#include <QPointer>
#include <QTemporaryFile>
#include <QTimer>

#include <utility>

PluginSessionManager::PluginSessionManager(MainWindow *main_window, TabManager *tab_manager) :
    QObject(main_window),
    m_MainWindow(main_window),
    m_TabManager(tab_manager)
{
}

PluginSessionManager::~PluginSessionManager()
{
    StopAll();
}

bool PluginSessionManager::StartPlugin(const Plugin &plugin, QString *error, PluginLogging::Origin origin)
{
    return StartSession(plugin, error, false, {}, false, origin) != nullptr;
}

PluginSession *PluginSessionManager::StartSession(const Plugin &plugin, QString *error, bool quiet,
                                                  const QString &snippet_path,
                                                  bool snippet_read_only,
                                                  PluginLogging::Origin origin,
                                                  const QString &source_digest, QString *run_id, bool development_test, bool sandbox_copy)
{
    if (plugin.get_lifetime() == QStringLiteral("book-session")) {
        for (PluginSession *running : std::as_const(m_Sessions)) {
            if (running->IsBookSession() && running->PluginName() == plugin.get_name()) {
                if (error) {
                    *error = tr("This book-session plugin is already running for the current Book.");
                }
                return nullptr;
            }
        }
    }

    auto *session = new PluginSession(plugin, m_MainWindow, m_TabManager, this);
    session->setQuiet(quiet);
    if (!snippet_path.isEmpty()) session->setSnippetPath(snippet_path);
    session->setSnippetReadOnly(snippet_read_only);
    session->setDevelopmentTest(development_test, sandbox_copy);
    const QUuid id = session->SessionId();
    connect(session, &PluginSession::Ended, this, [this, id]() {
        PluginSession *finished = m_Sessions.take(id);
        if (finished) {
            const QString input_path = finished->PendingInputEpubPath();
            finished->disconnect(this);
            if (!input_path.isEmpty()) {
                bool proceed = true;
                if (m_MainWindow->GetCurrentBook()->IsModified()) {
                    proceed = QMessageBox::question(
                        m_MainWindow, tr("Input Plugin"),
                        tr("Your current book will be completely replaced, losing any unsaved changes. Continue?"),
                        QMessageBox::Yes | QMessageBox::No,
                        QMessageBox::No) == QMessageBox::Yes;
                }
                const bool loaded = proceed && m_MainWindow->LoadFile(input_path, true, true);
                finished->RecordInputLoad(proceed, loaded);
            }
            finished->deleteLater();
        }
    });
    const bool started = session->Start(error, origin, source_digest);
    if (run_id) *run_id = session->RunLogId();
    if (!started) {
        delete session;
        return nullptr;
    }
    m_Sessions.insert(id, session);
    return session;
}

bool PluginSessionManager::RunPluginAndWait(const Plugin &plugin, QString *status,
                                            QString *plugin_type,
                                            int *validation_error_count,
                                            QString *error, int timeout_ms,
                                            QString *output, bool quiet)
{
    if (plugin.get_lifetime() == QStringLiteral("book-session")) {
        if (error) *error = tr("Book-session plugins cannot run as an Automate step.");
        return false;
    }
    PluginSession *session = StartSession(plugin, error, quiet, {}, false,
                                          PluginLogging::Origin::Automation);
    if (!session) return false;
    return WaitForSession(session, status, plugin_type, validation_error_count,
                          error, timeout_ms, output);
}

bool PluginSessionManager::RunSnippetAndWait(const QString &script, QString *status, QString *error,
                                             int timeout_ms, QString *output)
{
    SnippetRunOutcome outcome;
    const bool ok = RunSnippetDetailed(script, &outcome, error, timeout_ms, false);
    if (status) *status = outcome.status;
    if (output) *output = outcome.output;
    return ok;
}

bool PluginSessionManager::RunSnippetDetailed(const QString &script, SnippetRunOutcome *outcome,
                                              QString *error, int timeout_ms, bool read_only)
{
    if (outcome) *outcome = {};
    QTemporaryFile file(QDir::temp().filePath(QStringLiteral("sigil-agent-XXXXXX.py")));
    file.setAutoRemove(true);
    const QByteArray bytes = script.toUtf8();
    if (!file.open() || file.write(bytes) != bytes.size() || !file.flush()) {
        if (error) *error = tr("Could not write a temporary Python snippet.");
        return false;
    }
    file.close();
    Plugin host;
    host.set_name(QStringLiteral("AgentSnippet"));
    host.set_type(QStringLiteral("edit"));
    host.set_engine(QStringLiteral("python3"));
    host.set_api(2, QStringLiteral("live"));
    host.set_lifetime(QStringLiteral("command"));
    const QString digest = QString::fromLatin1(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    PluginSession *session = StartSession(host, error, true, file.fileName(), read_only,
                                          PluginLogging::Origin::Agent,
                                          QStringLiteral("sha256:") + digest,
                                          outcome ? &outcome->runId : nullptr);
    if (!session) return false;
    return WaitForSession(session, nullptr, nullptr, nullptr, error, timeout_ms,
                          nullptr, outcome);
}

bool PluginSessionManager::RunDevelopmentTest(const Plugin &plugin, const QString &sourceDigest,
                                               SnippetRunOutcome *outcome, QString *error, int timeoutMs,
                                               const std::function<bool()> &cancelled, bool sandboxCopy)
{
    if (outcome) *outcome = {};
    if (cancelled && cancelled()) {
        if (error) *error = tr("The development test was cancelled.");
        return false;
    }
    PluginSession *session = StartSession(plugin, error, true, {}, false,
                                          PluginLogging::Origin::Agent, sourceDigest,
                                          outcome ? &outcome->runId : nullptr, true, sandboxCopy);
    if (!session) return false;
    const quint64 initialRevision = session->BookRevision();
    const bool passed = WaitForSession(session, nullptr, nullptr, nullptr, error, timeoutMs,
                                       nullptr, outcome, cancelled);
    if (outcome && outcome->liveBookRevision != 0) {
        outcome->bookChanged = outcome->liveBookRevision != initialRevision;
    }
    return passed;
}

bool PluginSessionManager::WaitForSession(PluginSession *session, QString *status, QString *plugin_type,
                                          int *validation_error_count, QString *error, int timeout_ms,
                                          QString *output, SnippetRunOutcome *outcome,
                                          const std::function<bool()> &cancelled)
{
    QEventLoop loop;
    const QPointer<PluginSession> live = session;
    bool timed_out = false;
    QString completed_status;
    QString completed_message;
    connect(session, &QObject::destroyed, &loop, [&]() {
        loop.quit();
    });
    connect(session, &PluginSession::Ended, &loop, [&]() {
        completed_status = session->Status();
        completed_message = session->FinishMessage();
        if (status) *status = completed_status;
        if (plugin_type) *plugin_type = session->PluginType();
        if (validation_error_count) {
            *validation_error_count = session->ValidationErrorCount();
        }
        if (output) *output = session->CapturedOutput();
        if (outcome) {
            outcome->sandboxReport = session->sandboxReport();
            outcome->status = completed_status;
            outcome->message = session->FinishMessage();
            outcome->stdoutText = session->CapturedStdout();
            outcome->stderrText = session->CapturedStderr();
            outcome->stdoutLength = session->CapturedStdoutLength();
            outcome->stderrLength = session->CapturedStderrLength();
            outcome->output = session->CapturedOutput();
            outcome->exitCode = session->ExitCode();
            outcome->bookChanged = session->SnippetMutated();
            outcome->liveBookRevision = session->BookRevision();
        }
        loop.quit();
    });
    QTimer timeout;
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, &loop, [&]() {
        timed_out = true;
        if (live) live->CancelForTimeout();
    });
    timeout.start(qMax(1, timeout_ms));
    QTimer stop;
    if (cancelled) {
        connect(&stop, &QTimer::timeout, &loop, [&]() {
            if (cancelled()) {
                stop.stop();
                if (live) live->Cancel();
            }
        });
        stop.start(50);
    }
    loop.exec();
    if (timed_out) {
        if (error) *error = tr("Live plugin timed out.");
        return false;
    }
    if (completed_status.isEmpty() && error) *error = tr("The plugin target closed.");
    if (completed_status != QStringLiteral("success") && error
        && !completed_message.isEmpty()) {
        *error = completed_message;
    }
    return completed_status == QStringLiteral("success");
}

bool PluginSessionManager::AcquireWriter(const QUuid &session_id)
{
    return m_WriterLock.Acquire(session_id);
}

void PluginSessionManager::ReleaseWriter(const QUuid &session_id)
{
    m_WriterLock.Release(session_id);
}

void PluginSessionManager::StopAll()
{
    const QList<PluginSession *> sessions = m_Sessions.values();
    m_Sessions.clear();
    for (PluginSession *session : sessions) {
        session->Cancel();
        delete session;
    }
    m_WriterLock.Clear();
}

int PluginSessionManager::SessionCount() const
{
    return m_Sessions.size();
}

bool PluginSessionManager::HasWriter() const
{
    return m_WriterLock.IsHeld();
}

void PluginSessionManager::SetCommitFailureAfterMutationForTesting(int successful_mutations)
{
    m_CommitMutationsBeforeFailure = successful_mutations;
}

void PluginSessionManager::SetCommitMutationCallbackForTesting(
    std::function<void()> callback)
{
    m_CommitMutationCallbackForTesting = std::move(callback);
}

bool PluginSessionManager::ConsumeCommitMutationForTesting()
{
    if (m_CommitMutationCallbackForTesting) m_CommitMutationCallbackForTesting();
    if (m_CommitMutationsBeforeFailure < 0) return false;
    if (m_CommitMutationsBeforeFailure == 0) {
        m_CommitMutationsBeforeFailure = -1;
        return true;
    }
    --m_CommitMutationsBeforeFailure;
    return false;
}
