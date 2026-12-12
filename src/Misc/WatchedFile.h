#pragma once

#include <QFile>
#include <QTimer>

namespace WatchedFile {

// Editors can unlink a watched file before atomically installing its successor.
// Retry for up to a second without blocking the watcher or dispatching input.
// Qt discards a pending retry when its model or book goes away.
template<class Callback>
void whenAvailable(const QObject *owner, const QString &path, Callback ready, int retries = 20)
{
    if (QFile::exists(path)) {
        ready();
    } else if (retries > 0) {
        QTimer::singleShot(50, owner, [owner, path, ready, retries] {
            whenAvailable(owner, path, ready, retries - 1);
        });
    }
}

} // namespace WatchedFile
