#include "PluginLogging/PluginRunLog.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <algorithm>
#include <stdexcept>

using namespace PluginLogging;

namespace {

void require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    try {
        QTemporaryDir temp;
        require(temp.isValid(), "Temporary directory unavailable");
        const QString directory = Store::directoryForPrefs(temp.path());
        QString successId;
        QString noisyId;
        QString fragmentedId;
        {
            Store store(directory);
            RunLog success(store, QStringLiteral("Plugin"), QStringLiteral("1.0"),
                           QStringLiteral("live-v2"), Origin::Menu);
            RunLog noisy(store, QStringLiteral("Plugin"), QStringLiteral("1.0"),
                         QStringLiteral("legacy-v1"), Origin::Automation);
            RunLog fragmented(store, QStringLiteral("Fragmented"), QString(),
                              QStringLiteral("snippet"), Origin::Agent);
            fragmentedId = fragmented.id();
            successId = success.id();
            noisyId = noisy.id();
            require(successId != noisyId, "Repeated plugin runs need distinct IDs");

            const QByteArray glyph = QStringLiteral("𠮷").toUtf8();
            success.capture(Stream::Stdout, glyph.left(2));
            noisy.capture(Stream::Stdout, QByteArray(RunLog::OutputLimit + 1024, 'x'));
            success.capture(Stream::Stderr, QByteArray("progress\r"));
            success.capture(Stream::Stdout, glyph.mid(2) + " tail");
            success.finish(QStringLiteral("succeeded"));
            success.finish(QStringLiteral("failed"));
            noisy.finish(QStringLiteral("failed"));
            for (int i = 0; i < 4100; ++i) fragmented.capture(Stream::Stdout, QByteArray("a"));
            fragmented.finish(QStringLiteral("succeeded"));
        }

        const auto runs = Store::history(directory);
        require(runs.size() == 3, "All persisted runs must be discoverable");
        const auto findRun = [&](const QString &id) {
            const auto found = std::find_if(runs.cbegin(), runs.cend(), [&](const RunInfo &run) {
                return run.id == id;
            });
            require(found != runs.cend(), "Missing run ID");
            return *found;
        };
        const auto success = findRun(successId);
        const auto noisy = findRun(noisyId);
        require(success.status == QLatin1String("succeeded") && success.origin == QLatin1String("menu"),
                "Successful terminal status must be immutable");
        require(noisy.status == QLatin1String("failed"), "Flood obscured terminal status");
        qint64 seq = 0;
        QString out;
        QString err;
        for (const auto &row : Store::tail(success.path)) {
            require(row.value(QStringLiteral("seq")).toInteger() == ++seq, "Sequence is not contiguous");
            require(row.value(QStringLiteral("run_id")).toString() == successId, "Intermixed run IDs");
            const QString message = row.value(QStringLiteral("message")).toString();
            const auto stream = row.value(QStringLiteral("stream"));
            if (stream == QLatin1String("stdout")) out += message;
            if (stream == QLatin1String("stderr")) err += message;
        }
        require(seq == 4 && out == QStringLiteral("𠮷 tail") && err == QStringLiteral("progress\r"),
                "Split multibyte or independent stream decoding failed");
        bool clipped = false;
        const auto noisyEvents = Store::tail(noisy.path, &clipped);
        require(clipped && noisyEvents.size() >= 2, "A large run needs a bounded tail preview");
        const auto marker = noisyEvents.at(noisyEvents.size() - 2);
        require(marker.value(QStringLiteral("event_type")) == QLatin1String("output_truncated")
                    && marker.value(QStringLiteral("fields")).toObject()
                        .value(QStringLiteral("dropped_bytes")).toInteger() == 1024,
                "Flood did not leave an accurate truncation marker");
        const auto fragmented = Store::tail(findRun(fragmentedId).path);
        require(fragmented.size() >= 2
                    && fragmented.at(fragmented.size() - 2).value(QStringLiteral("fields")).toObject()
                        .value(QStringLiteral("dropped_bytes")).toInteger() == 4,
                "Tiny writes must be bounded independently of their payload size");

        // Leave a valid start event and a torn final write as after a crash.
        QFile interrupted(success.path);
        require(interrupted.open(QIODevice::ReadWrite), "Cannot open interrupted fixture");
        const qint64 headerBytes = interrupted.readLine().size();
        require(interrupted.resize(headerBytes) && interrupted.seek(headerBytes)
                    && interrupted.write("{\"event_type\":\"finished\"}") > 0,
                "Cannot write interrupted fixture");
        interrupted.close();
        const auto recovered = Store::history(directory);
        require(std::any_of(recovered.cbegin(), recovered.cend(), [&](const RunInfo &run) {
            return run.id == successId && run.status == QLatin1String("interrupted");
        }), "A torn terminal record must not imply a completed run");

        QFile oldLog(noisy.path);
        require(oldLog.open(QIODevice::ReadOnly)
                    && oldLog.setFileTime(QDateTime::currentDateTimeUtc().addDays(-31),
                                           QFileDevice::FileModificationTime),
                "Could not age a closed owner's log");
        oldLog.close();
        { Store reopened(directory); }
        require(!QFile::exists(noisy.path) && QFile::exists(success.path),
                "Retention must remove only expired logs");
    } catch (const std::exception &error) {
        qCritical("%s", error.what());
        return 1;
    }
    return 0;
}
