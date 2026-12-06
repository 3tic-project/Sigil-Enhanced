/************************************************************************
**
**  This file is part of Sigil.
**
*************************************************************************/

#include "PluginLogging/PluginRunLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLockFile>
#include <QUuid>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace PluginLogging {
namespace {

constexpr qsizetype ChunkSize = 16 * 1024;
constexpr qsizetype TailSize = 128 * 1024;
constexpr qsizetype TerminalSize = 16 * 1024;
constexpr qsizetype QueueLimit = 4 * 1024 * 1024;
constexpr int OutputEventLimit = 4096;
constexpr int RetentionDays = 30;

QString originName(Origin origin)
{
    switch (origin) {
    case Origin::Menu: return QStringLiteral("menu");
    case Origin::Shortcut: return QStringLiteral("shortcut");
    case Origin::Automation: return QStringLiteral("automation");
    case Origin::Agent: return QStringLiteral("agent");
    case Origin::Host: return QStringLiteral("host");
    }
    Q_UNREACHABLE();
}

QJsonObject parseEvent(const QByteArray &line)
{
    // An application crash can leave a partial final record.
    return line.endsWith('\n') ? QJsonDocument::fromJson(line).object() : QJsonObject();
}

bool isOwnerActive(const QDir &owner)
{
    QLockFile lock(owner.filePath(QStringLiteral("writer.lock")));
    lock.setStaleLockTime(0);
    return !lock.tryLock() && lock.error() == QLockFile::LockFailedError;
}

void pruneOldLogs(const QDir &root, const QDir &currentOwner)
{
    const auto cutoff = QDateTime::currentDateTimeUtc().addDays(-RetentionDays);
    const auto owners = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &entry : owners) {
        const QDir owner(entry.absoluteFilePath());
        if (owner == currentOwner || QUuid::fromString(entry.fileName()).isNull()) continue;
        const auto files = owner.entryInfoList({QStringLiteral("*.jsonl")}, QDir::Files | QDir::NoSymLinks);
        // A new writer may have created its directory but not acquired its lock yet.
        if (files.isEmpty() || isOwnerActive(owner)) continue;
        for (const QFileInfo &log : files) {
            if (log.lastModified() < cutoff && !QUuid::fromString(log.completeBaseName()).isNull()) {
                QFile::remove(log.absoluteFilePath());
            }
        }
        root.rmdir(entry.fileName());
    }
}

// Decode complete UTF-8 sequences now and keep an incomplete final character
// for the next chunk on this same stream.
qsizetype completePrefix(const QByteArray &bytes)
{
    qsizetype lead = bytes.size() - 1;
    while (lead >= 0 && bytes.size() - lead <= 4 && (uchar(bytes.at(lead)) & 0xc0) == 0x80) {
        --lead;
    }
    if (lead < 0 || bytes.size() - lead >= 4) return bytes.size();
    const uchar byte = uchar(bytes.at(lead));
    const int width = byte >= 0xc2 && byte <= 0xdf ? 2
        : byte >= 0xe0 && byte <= 0xef ? 3
        : byte >= 0xf0 && byte <= 0xf4 ? 4 : 1;
    return bytes.size() - lead < width ? lead : bytes.size();
}

} // namespace

struct Store::Worker {
    struct Record {
        QString id;
        QByteArray line;
    };

    explicit Worker(const QString &directory)
        : root(directory), owner(root.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces))),
          thread([this]() { run(); })
    {
    }

    ~Worker()
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        ready.notify_one();
        thread.join();
    }

    bool enqueue(const QString &id, QByteArray line, bool output)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (output && queuedBytes + line.size() > QueueLimit) return false;
        queuedBytes += line.size();
        queue.push_back({id, std::move(line)});
        ready.notify_one();
        return true;
    }

    void run()
    {
        if (!root.mkpath(owner.absolutePath())) {
            qWarning("Could not create the plugin log directory.");
            return;
        }
        QLockFile ownerLock(owner.filePath(QStringLiteral("writer.lock")));
        ownerLock.setStaleLockTime(0);
        if (!ownerLock.tryLock()) {
            qWarning("Could not open the plugin log writer lock.");
            return;
        }

        pruneOldLogs(root, owner);
        bool warned = false;
        for (;;) {
            std::deque<Record> batch;
            {
                std::unique_lock<std::mutex> lock(mutex);
                ready.wait(lock, [this]() { return stopping || !queue.empty(); });
                if (queue.empty()) break;
                queue.swap(batch);
                queuedBytes = 0;
            }
            QFile file;
            QString currentId;
            for (const Record &record : batch) {
                if (record.id != currentId) {
                    if (file.isOpen()) file.close();
                    currentId = record.id;
                    file.setFileName(owner.filePath(currentId + QStringLiteral(".jsonl")));
                    file.open(QIODevice::WriteOnly | QIODevice::Append);
                }
                if ((!file.isOpen() || file.write(record.line) != record.line.size()
                     || !file.flush()) && !warned) {
                    qWarning("Could not persist a plugin log event.");
                    warned = true;
                }
            }
        }
    }

    const QDir root;
    const QDir owner;
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<Record> queue;
    qsizetype queuedBytes = 0;
    bool stopping = false;
    // Keep last so the worker cannot observe partially initialized members.
    std::thread thread;
};

Store::Store(const QString &directory) : m_worker(std::make_unique<Worker>(directory)) {}
Store::~Store() = default;

Store &Store::application(const QString &prefsDirectory)
{
    static Store store(directoryForPrefs(prefsDirectory));
    return store;
}

QString Store::directoryForPrefs(const QString &prefsDirectory)
{
    return QDir(prefsDirectory).filePath(QStringLiteral("plugin-logs"));
}

bool Store::enqueue(const QString &id, const QJsonObject &event, bool output)
{
    QByteArray line = QJsonDocument(event).toJson(QJsonDocument::Compact);
    line.append('\n');
    return m_worker->enqueue(id, std::move(line), output);
}

QList<RunInfo> Store::history(const QString &directory)
{
    QList<RunInfo> runs;
    const QDir root(directory);
    const auto owners = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &entry : owners) {
        if (QUuid::fromString(entry.fileName()).isNull()) continue;
        const QDir owner(entry.absoluteFilePath());
        const auto files = owner.entryInfoList({QStringLiteral("*.jsonl")}, QDir::Files | QDir::NoSymLinks);
        if (files.isEmpty()) continue;
        const bool active = isOwnerActive(owner);
        for (const QFileInfo &log : files) {
            QFile file(log.absoluteFilePath());
            if (!file.open(QIODevice::ReadOnly)) continue;
            const QJsonObject first = parseEvent(file.readLine(TailSize));
            if (first.value(QStringLiteral("event_type")) != QLatin1String("started")) continue;

            // A terminal event is small and is always the final complete row.
            if (!file.seek(qMax<qint64>(0, file.size() - TerminalSize))) continue;
            const QByteArray ending = file.read(TerminalSize);
            const qsizetype lastNewline = ending.lastIndexOf('\n');
            QString status = active ? QStringLiteral("running") : QStringLiteral("interrupted");
            if (lastNewline >= 0) {
                const qsizetype rowStart = lastNewline > 0
                    ? ending.lastIndexOf('\n', lastNewline - 1) + 1 : 0;
                const QJsonObject last = parseEvent(ending.mid(rowStart, lastNewline + 1 - rowStart));
                if (last.value(QStringLiteral("event_type")) == QLatin1String("finished")) {
                    status = last.value(QStringLiteral("fields")).toObject()
                                 .value(QStringLiteral("status")).toString();
                }
            }
            const QJsonObject fields = first.value(QStringLiteral("fields")).toObject();
            runs.append({first.value(QStringLiteral("run_id")).toString(), log.absoluteFilePath(),
                         fields.value(QStringLiteral("name")).toString(),
                         fields.value(QStringLiteral("version")).toString(),
                         fields.value(QStringLiteral("runtime")).toString(),
                         fields.value(QStringLiteral("origin")).toString(),
                         first.value(QStringLiteral("timestamp_utc")).toString(), status});
        }
    }
    std::sort(runs.begin(), runs.end(), [](const RunInfo &lhs, const RunInfo &rhs) {
        if (lhs.startedAt == rhs.startedAt) return lhs.id > rhs.id;
        return lhs.startedAt > rhs.startedAt;
    });
    return runs;
}

QList<QJsonObject> Store::tail(const QString &path, bool *clipped)
{
    if (clipped) *clipped = false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const qint64 offset = qMax<qint64>(0, file.size() - TailSize);
    if (!file.seek(offset)) return {};
    if (clipped) *clipped = offset > 0;
    if (offset > 0) file.readLine(TailSize);
    QList<QJsonObject> events;
    while (!file.atEnd()) {
        QJsonObject row = parseEvent(file.readLine(TailSize));
        if (!row.isEmpty()) events.append(std::move(row));
    }
    return events;
}

RunLog::RunLog(Store &store, const QString &name, const QString &version,
               const QString &runtime, Origin origin, const QJsonObject &details)
    : m_store(store), m_id(QUuid::createUuid().toString(QUuid::WithoutBraces))
{
    m_clock.start();
    QJsonObject fields = details;
    fields.insert(QStringLiteral("name"), name.left(256));
    fields.insert(QStringLiteral("version"), version.left(128));
    fields.insert(QStringLiteral("runtime"), runtime);
    fields.insert(QStringLiteral("origin"), originName(origin));
    event(QStringLiteral("started"), fields);
}

RunLog::~RunLog()
{
    finish(QStringLiteral("interrupted"));
}

void RunLog::capture(Stream stream, const QByteArray &bytes)
{
    if (m_finished || bytes.isEmpty()) return;
    const qsizetype accepted = qMin(bytes.size(), OutputLimit - m_received);
    m_received += accepted;
    m_dropped += bytes.size() - accepted;
    QByteArray &tail = stream == Stream::Stdout ? m_stdoutTail : m_stderrTail;
    for (qsizetype offset = 0; offset < accepted; offset += ChunkSize) {
        QByteArray chunk = tail;
        chunk.append(bytes.constData() + offset, qMin(ChunkSize, accepted - offset));
        const qsizetype end = completePrefix(chunk);
        writeOutput(stream, chunk.left(end));
        tail = chunk.mid(end);
    }
}

void RunLog::writeOutput(Stream stream, const QByteArray &bytes)
{
    if (bytes.isEmpty()) return;
    // Bound JSON overhead even when a slow producer writes one byte at a time.
    if (m_outputEvents == OutputEventLimit) {
        m_dropped += bytes.size();
        return;
    }
    if (write(QStringLiteral("output"),
              stream == Stream::Stdout ? QStringLiteral("stdout") : QStringLiteral("stderr"),
              QString::fromUtf8(bytes), {}, true)) {
        ++m_outputEvents;
    } else {
        m_dropped += bytes.size();
    }
}

void RunLog::event(const QString &type, const QJsonObject &fields, const QString &message)
{
    if (!m_finished) write(type, QStringLiteral("host"), message.left(2048), fields);
}

void RunLog::finish(const QString &status, const QJsonObject &fields, const QString &message)
{
    if (m_finished) return;
    writeOutput(Stream::Stdout, m_stdoutTail);
    writeOutput(Stream::Stderr, m_stderrTail);
    if (m_dropped > 0) {
        event(QStringLiteral("output_truncated"), {{QStringLiteral("dropped_bytes"), m_dropped}});
    }
    QJsonObject result = fields;
    result.insert(QStringLiteral("status"), status);
    event(QStringLiteral("finished"), result, message);
    m_finished = true;
}

bool RunLog::write(const QString &type, const QString &stream, const QString &message,
                   const QJsonObject &fields, bool output)
{
    if (!m_store.enqueue(m_id, {
            {QStringLiteral("schema_version"), 1},
            {QStringLiteral("run_id"), m_id},
            {QStringLiteral("seq"), m_sequence + 1},
            {QStringLiteral("timestamp_utc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
            {QStringLiteral("elapsed_ms"), m_clock.elapsed()},
            {QStringLiteral("event_type"), type},
            {QStringLiteral("stream"), stream},
            {QStringLiteral("message"), message},
            {QStringLiteral("fields"), fields}
        }, output)) {
        return false;
    }
    ++m_sequence;
    return true;
}

} // namespace PluginLogging
