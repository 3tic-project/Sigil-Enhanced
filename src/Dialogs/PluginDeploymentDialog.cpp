/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#include "Dialogs/PluginDeploymentDialog.h"

#include "Misc/PluginDB.h"
#include "Misc/Utility.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QtConcurrentRun>

PluginDeploymentDialog::PluginDeploymentDialog(QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("pluginVersionHistoryDialog"));
    setWindowTitle(tr("Plugin Version History"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(650, 420);
    auto *layout = new QVBoxLayout(this);
    auto *plugins = new QComboBox(this);
    plugins->setAccessibleName(tr("Installed plugin"));
    plugins->setObjectName(QStringLiteral("deploymentPlugins"));
    layout->addWidget(plugins);
    auto *state = new QLabel(this);
    state->setWordWrap(true);
    state->setTextFormat(Qt::PlainText);
    layout->addWidget(state);
    auto *versions = new QListWidget(this);
    versions->setAccessibleName(tr("Prior plugin versions"));
    versions->setObjectName(QStringLiteral("deploymentVersions"));
    layout->addWidget(versions);
    auto *restore = new QPushButton(tr("Restore selected version"), this);
    restore->setObjectName(QStringLiteral("deploymentRestore"));
    layout->addWidget(restore);

    auto &db = PluginDB::instance();
    const auto refreshVersions = [plugins, state, versions, restore, &db]() {
        versions->clear();
        restore->setEnabled(false);
        plugins->setProperty("installedDigest", QString());
        const QString id = plugins->currentData().toString();
        if (id.isEmpty()) {
            state->setText(tr("No installed plugins."));
            return;
        }
        const auto result = db.pluginVersions(id);
        if (!result.ok()) {
            state->setText(result.message);
            return;
        }
        const QString digest = result.data.value("installed_digest").toString();
        plugins->setProperty("installedDigest", digest);
        state->setText(tr("Current source digest %1").arg(digest));
        for (const QJsonValue &item : result.data.value("versions").toArray()) {
            const QJsonObject version = item.toObject();
            auto *row = new QListWidgetItem(tr("%1 · %2 · %3")
                .arg(version.value("version").toString(), version.value("saved_at").toString(),
                     version.value("source_digest").toString().left(12)), versions);
            row->setData(Qt::UserRole, version.value("version_id").toString());
        }
        if (versions->count() == 0) state->setText(tr("No versions have been saved for this plugin."));
    };

    const auto refreshPlugins = [plugins, refreshVersions, &db]() {
        {
            const QSignalBlocker block(plugins);
            const QString current = plugins->currentData().toString();
            plugins->clear();
            const auto installed = db.all_plugins();
            auto names = installed.keys();
            names.sort(Qt::CaseInsensitive);
            for (const QString &name : names) {
                const auto *plugin = installed.value(name);
                plugins->addItem(name + QStringLiteral(" · ") + plugin->get_version(), plugin->get_dirname());
            }
            const int index = plugins->findData(current);
            if (index >= 0) plugins->setCurrentIndex(index);
        }
        refreshVersions();
    };

    connect(plugins, &QComboBox::currentIndexChanged, this, refreshVersions);
    connect(versions, &QListWidget::currentItemChanged, this, [plugins, restore](const QListWidgetItem *item) {
        restore->setEnabled(item && !plugins->property("installedDigest").toString().isEmpty());
    });
    connect(restore, &QPushButton::clicked, this, [this, plugins, state, versions, &db]() {
        const auto *item = versions->currentItem();
        if (!item) return;
        const QString version = item->data(Qt::UserRole).toString();
        const auto result = db.rollbackPlugin(plugins->currentData().toString(), version,
            plugins->property("installedDigest").toString(), PluginLogging::Origin::Menu);
        if (!result.ok()) {
            state->setText(result.message);
            return;
        }
        state->setText(tr("Restored %1. Run ID %2")
            .arg(result.data.value("version").toString(), result.data.value("run_id").toString()));
    });
    connect(&db, &PluginDB::plugins_changed, this, refreshPlugins);
    refreshPlugins();
}

void PluginDeploymentDialog::BuildZip(QWidget *parent)
{
    const QString source = QFileDialog::getExistingDirectory(
        parent, tr("Choose plugin source folder"), {}, Utility::DlgOptions() | QFileDialog::ShowDirsOnly);
    if (source.isEmpty()) return;
    const QDir from(source);
    const QString proposed = QDir(from.absoluteFilePath(QStringLiteral("..")))
        .filePath(from.dirName() + QStringLiteral(".zip"));
    const QString destination = QFileDialog::getSaveFileName(
        parent, tr("Save Plugin ZIP"), proposed, tr("Plugin ZIP (*.zip)"), nullptr, Utility::DlgOptions());
    if (destination.isEmpty()) return;

    auto *task = new QFutureWatcher<PluginEngineering::Result>(parent);
    auto *status = new QDialog(parent);
    status->setWindowTitle(tr("Build Plugin ZIP"));
    auto *layout = new QVBoxLayout(status);
    auto *message = new QLabel(tr("Building and verifying the archive…"), status);
    message->setTextFormat(Qt::PlainText);
    message->setWordWrap(true);
    layout->addWidget(message);
    auto *close = new QPushButton(tr("Close"), status);
    close->setEnabled(false);
    layout->addWidget(close);
    connect(close, &QPushButton::clicked, status, &QDialog::accept);
    connect(task, &QFutureWatcher<PluginEngineering::Result>::finished, status, [task, message, close, destination]() {
        const auto result = task->result();
        message->setText(result.ok() ? tr("Saved %1").arg(destination) : result.message);
        close->setEnabled(true);
    });
    connect(task, &QFutureWatcher<PluginEngineering::Result>::finished, task, &QObject::deleteLater);
    status->setAttribute(Qt::WA_DeleteOnClose);
    status->show();
    task->setFuture(QtConcurrent::run([source, destination]() {
        auto result = PluginDB::buildArtifact(source, {}, {}, PluginLogging::Origin::Menu);
        if (!result.ok()) return result;
        return PluginEngineering::exportArtifact(Utility::DefinePrefsDir(),
                                                  result.data.value("artifact_digest").toString(), destination);
    }));
}
