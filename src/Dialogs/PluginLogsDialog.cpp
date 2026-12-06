/************************************************************************
**
**  This file is part of Sigil.
**
*************************************************************************/

#include "Dialogs/PluginLogsDialog.h"

#include "Misc/Utility.h"
#include "PluginLogging/PluginRunLog.h"

#include <QFutureWatcher>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSplitter>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace {

struct HistoryView {
    QList<PluginLogging::RunInfo> runs;
    QList<QJsonObject> events;
    QString selectedPath;
    bool clipped = false;
};

QString formatEvents(const QList<QJsonObject> &events, bool clipped)
{
    QString text;
    if (clipped) {
        text += PluginLogsDialog::tr("Showing the latest events. Earlier events are in the JSONL file.\n\n");
    }
    for (const QJsonObject &event : events) {
        const QString type = event.value(QStringLiteral("event_type")).toString();
        const QString stream = event.value(QStringLiteral("stream")).toString();
        const QString message = event.value(QStringLiteral("message")).toString();
        const QJsonObject fields = event.value(QStringLiteral("fields")).toObject();
        text += QStringLiteral("[%1 · %2 ms] %3\n")
            .arg(event.value(QStringLiteral("seq")).toInteger())
            .arg(event.value(QStringLiteral("elapsed_ms")).toInteger())
            .arg(type == QLatin1String("output") ? stream : type);
        if (type == QLatin1String("output_truncated")) {
            text += PluginLogsDialog::tr("%1 output bytes omitted.\n")
                        .arg(fields.value(QStringLiteral("dropped_bytes")).toInteger());
        } else if (type == QLatin1String("rpc_completed") || type == QLatin1String("rpc_failed")) {
            text += PluginLogsDialog::tr("%1 · %2 ms · %3 response bytes")
                .arg(fields.value(QStringLiteral("method")).toString())
                .arg(fields.value(QStringLiteral("duration_ms")).toInteger())
                .arg(fields.value(QStringLiteral("response_bytes")).toInteger());
            if (fields.contains(QStringLiteral("code"))) {
                text += PluginLogsDialog::tr(" · error %1").arg(fields.value(QStringLiteral("code")).toInt());
            }
            text += QLatin1Char('\n');
        } else if (type == QLatin1String("transaction_recovery")) {
            text += fields.value(QStringLiteral("recovered")).toBool()
                ? PluginLogsDialog::tr("Applied changes were rolled back.\n")
                : PluginLogsDialog::tr("Rollback reported %1 errors.\n")
                      .arg(fields.value(QStringLiteral("recovery_error_count")).toInt());
        } else if (type == QLatin1String("finished")) {
            text += fields.value(QStringLiteral("status")).toString() + QLatin1Char('\n');
            const QString deploymentCode = fields.value(QStringLiteral("code")).toString();
            if (!deploymentCode.isEmpty()) text += deploymentCode + QLatin1Char('\n');
            const QString deploymentVersion = fields.value(QStringLiteral("version")).toString();
            if (!deploymentVersion.isEmpty()) text += PluginLogsDialog::tr("Plugin version %1\n").arg(deploymentVersion);
            const int omittedRpc = fields.value(QStringLiteral("omitted_rpc_events")).toInt();
            const int omittedRecovery = fields.value(QStringLiteral("omitted_recovery_events")).toInt();
            if (omittedRpc || omittedRecovery) {
                text += PluginLogsDialog::tr("%1 RPC events and %2 recovery events omitted.\n")
                            .arg(omittedRpc).arg(omittedRecovery);
            }
            if (fields.contains(QStringLiteral("exit_code"))) {
                text += PluginLogsDialog::tr("Exit code: %1\n")
                            .arg(fields.value(QStringLiteral("exit_code")).toInt());
            }
        }
        if (!message.isEmpty()) {
            text += message;
            if (!message.endsWith(QLatin1Char('\n'))) text += QLatin1Char('\n');
        }
    }
    return text;
}

} // namespace

PluginLogsDialog::PluginLogsDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Plugin Logs"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(1000, 560);
    const QString directory = PluginLogging::Store::directoryForPrefs(Utility::DefinePrefsDir());
    auto *layout = new QVBoxLayout(this);
    auto *filter = new QLineEdit(this);
    filter->setPlaceholderText(tr("Filter by plugin, runtime, source, status or run ID"));
    filter->setAccessibleName(tr("Filter plugin runs"));
    layout->addWidget(filter);

    auto *splitter = new QSplitter(this);
    auto *runs = new QListWidget(splitter);
    runs->setAccessibleName(tr("Plugin runs"));
    auto *output = new QPlainTextEdit(splitter);
    output->setAccessibleName(tr("Run events"));
    output->setReadOnly(true);
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter);

    auto *location = new QLabel(tr("Log directory: %1").arg(directory), this);
    location->setTextFormat(Qt::PlainText);
    location->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    layout->addWidget(location);

    const auto selectedPath = [runs]() {
        const auto *selected = runs->currentItem();
        return selected ? selected->data(Qt::UserRole).toString() : QString();
    };
    auto *watcher = new QFutureWatcher<HistoryView>(this);
    const auto refresh = [watcher, directory, selectedPath]() {
        if (watcher->isRunning()) return;
        const QString path = selectedPath();
        watcher->setFuture(QtConcurrent::run([directory, path]() {
            HistoryView result;
            result.runs = PluginLogging::Store::history(directory);
            result.selectedPath = path;
            if (!path.isEmpty()) result.events = PluginLogging::Store::tail(path, &result.clipped);
            return result;
        }));
    };

    connect(watcher, &QFutureWatcher<HistoryView>::finished, this,
            [this, watcher, filter, runs, output, location, directory, selectedPath]() {
        const HistoryView view = watcher->result();
        const QString previousPath = selectedPath();
        const QString query = filter->text().trimmed();
        int targetRow = -1;
        int row = 0;
        for (const auto &run : view.runs) {
            const QString label = QStringLiteral("%1 %2\n%3 · %4 · %5\n%6")
                .arg(run.name, run.version, run.runtime, run.origin, run.status, run.startedAt);
            if (!query.isEmpty() && !label.contains(query, Qt::CaseInsensitive)
                && !run.id.contains(query, Qt::CaseInsensitive)) continue;
            auto *item = runs->item(row);
            if (!item) {
                item = new QListWidgetItem(runs);
            }
            if (item->text() != label) item->setText(label);
            item->setData(Qt::UserRole, run.path);
            item->setToolTip(run.id);
            if (run.path == previousPath) targetRow = row;
            ++row;
        }
        while (runs->count() > row) delete runs->takeItem(runs->count() - 1);
        if (row > 0) runs->setCurrentRow(targetRow >= 0 ? targetRow : 0);

        const QString path = selectedPath();
        location->setText(path.isEmpty() ? tr("Log directory: %1").arg(directory) : path);
        if (path.isEmpty()) {
            output->setPlainText(tr("No matching plugin runs."));
        } else if (path == view.selectedPath) {
            const QString text = formatEvents(view.events, view.clipped);
            if (text != output->toPlainText()) {
                auto *scroll = output->verticalScrollBar();
                const int previous = scroll->value();
                const bool follow = previous == scroll->maximum();
                output->setPlainText(text);
                scroll->setValue(follow ? scroll->maximum() : previous);
            }
        } else {
            output->clear();
        }
    });
    connect(runs, &QListWidget::itemClicked, this, refresh);
    connect(filter, &QLineEdit::textChanged, this, refresh);
    auto *timer = new QTimer(this);
    timer->setInterval(1000);
    connect(timer, &QTimer::timeout, this, refresh);
    timer->start();
    refresh();
}
