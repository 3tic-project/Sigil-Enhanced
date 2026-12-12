#pragma once

#include <QDebug>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QProgressBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include "BuiltinPlugins/BookTask.h"

namespace BookTaskProgress {

inline BuiltinPlugins::BookTask::Dispatcher forWindow(QWidget *parent, const QString &label)
{
    return [parent, label](const BuiltinPlugins::BookTask::Work &work) {
        QDialog dialog(parent);
        dialog.setWindowTitle(label);
        dialog.setWindowModality(Qt::ApplicationModal);
        dialog.setMinimumWidth(360);
        QVBoxLayout layout(&dialog);
        QProgressBar progress;
        progress.setRange(0, 0);
        QDialogButtonBox buttons(QDialogButtonBox::Cancel);
        layout.addWidget(&progress);
        layout.addWidget(&buttons);
        QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

        QFutureWatcher<void> watcher;
        QEventLoop wait;
        QObject::connect(&watcher, &QFutureWatcher<void>::progressRangeChanged,
                         &progress, &QProgressBar::setRange);
        QObject::connect(&watcher, &QFutureWatcher<void>::progressValueChanged,
                         &progress, &QProgressBar::setValue);
        QObject::connect(&watcher, &QFutureWatcher<void>::finished, &wait, &QEventLoop::quit);
        QObject::connect(&watcher, &QFutureWatcher<void>::finished, &dialog, &QDialog::accept);
        QObject::connect(&dialog, &QDialog::rejected, &watcher, &QFutureWatcher<void>::cancel);
        watcher.setFuture(QtConcurrent::run([work](QPromise<void> &promise) {
            int maximum = -1;
            work([&](int done, int total) {
                if (promise.isCanceled()) return false;
                if (maximum != total) {
                    maximum = total;
                    promise.setProgressRange(0, total);
                }
                promise.setProgressValue(done);
                return true;
            });
        }));

        // Fast operations need no dialog. At no point can user input reenter
        // the book window while the worker owns the stage.
        QTimer::singleShot(200, &wait, &QEventLoop::quit);
        if (!watcher.isFinished()) wait.exec(QEventLoop::ExcludeUserInputEvents);
        const bool accepted = watcher.isFinished() || dialog.exec() == QDialog::Accepted;
        if (!accepted) {
            watcher.cancel();
            if (!watcher.isFinished()) wait.exec(QEventLoop::ExcludeUserInputEvents);
        }
        // An application quit can also break a nested loop. Never return
        // with the worker still referencing the caller's staging buffers.
        try {
            watcher.waitForFinished();
        } catch (const std::exception &error) {
            qWarning() << "Book task failed:" << error.what();
            return false;
        }
        return accepted && !watcher.isCanceled();
    };
}

} // namespace BookTaskProgress
