/************************************************************************
**
**  This file is part of Sigil.
**
*************************************************************************/

#ifndef SIGIL_PLUGIN_RUN_LOG_H
#define SIGIL_PLUGIN_RUN_LOG_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <memory>

namespace PluginLogging {

enum class Origin { Menu, Shortcut, Automation, Agent, Host };
enum class Stream { Stdout, Stderr };

struct RunInfo {
    QString id;
    QString path;
    QString name;
    QString version;
    QString runtime;
    QString origin;
    QString startedAt;
    QString status;
};

class Store
{
public:
    explicit Store(const QString &directory);
    ~Store();
    static Store &application(const QString &prefsDirectory);
    static QString directoryForPrefs(const QString &prefsDirectory);
    static QList<RunInfo> history(const QString &directory);
    static QList<QJsonObject> tail(const QString &path, bool *clipped = nullptr);

private:
    friend class RunLog;
    bool enqueue(const QString &id, const QJsonObject &event, bool output);
    struct Worker;
    std::unique_ptr<Worker> m_worker;
};

// A run is owned and used by one host thread. Disk writes are shared across runs.
class RunLog
{
public:
    static constexpr qsizetype OutputLimit = 1024 * 1024;
    RunLog(Store &store, const QString &name, const QString &version,
           const QString &runtime, Origin origin, const QJsonObject &details = {});
    ~RunLog();
    RunLog(const RunLog &) = delete;
    RunLog &operator=(const RunLog &) = delete;

    QString id() const { return m_id; }
    void capture(Stream stream, const QByteArray &bytes);
    void event(const QString &type, const QJsonObject &fields = {},
               const QString &message = {});
    void finish(const QString &status, const QJsonObject &fields = {},
                const QString &message = {});

private:
    void writeOutput(Stream stream, const QByteArray &bytes);
    bool write(const QString &type, const QString &stream, const QString &message,
               const QJsonObject &fields, bool output = false);

    Store &m_store;
    QString m_id;
    QElapsedTimer m_clock;
    QByteArray m_stdoutTail;
    QByteArray m_stderrTail;
    qsizetype m_received = 0;
    qint64 m_dropped = 0;
    qint64 m_sequence = 0;
    int m_outputEvents = 0;
    bool m_finished = false;
};

} // namespace PluginLogging

#endif
