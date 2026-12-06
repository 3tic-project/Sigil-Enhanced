#include <QMessageBox>

#include "PluginWidget.h"
#include "Misc/PluginDB.h"
#include "Misc/Utility.h"

//------------ modified: removeSelectedPlugins -------------
void PluginWidget::removeSelectedPlugins() {
    QMessageBox msgBox;

    msgBox.setIcon(QMessageBox::Warning);
    msgBox.setWindowFlags(Qt::Window | Qt::WindowStaysOnTopHint);
    msgBox.setWindowTitle(tr("Remove Selected Plugins"));
    msgBox.setText(tr("Are you sure to remove these selected plugins?"));
    QPushButton* yesButton = msgBox.addButton(QMessageBox::Yes);
    QPushButton* noButton = msgBox.addButton(QMessageBox::No);
    msgBox.setDefaultButton(noButton);
    msgBox.exec();
    if (msgBox.clickedButton() != yesButton) {
        return;
    }

    QList<QTableWidgetItem*> itemlist = ui.pluginTable->selectedItems();
    ui.pluginTable->setSortingEnabled(false);

    QStringList vals;
    for (auto *combo : m_qlcbxs) vals.append(combo->currentText());
    QStringList names;
    for (auto *item : itemlist) {
        const QString name = ui.pluginTable->item(ui.pluginTable->row(item), NameField)->text();
        if (!names.contains(name)) names.append(name);
    }
    QStringList failed;
    PluginDB &db = PluginDB::instance();
    for (const QString &name : names) {
        if (!db.remove_plugin(name)) {
            failed.append(name);
            continue;
        }
        m_RuntimeModes.remove(name);
        m_isDirty = true;
        for (int row = 0; row < ui.pluginTable->rowCount(); ++row) {
            if (ui.pluginTable->item(row, NameField)->text() == name) {
                ui.pluginTable->removeRow(row);
                break;
            }
        }
        for (auto *combo : m_qlcbxs) {
            const int index = combo->findText(name);
            if (index >= 0) combo->removeItem(index);
        }
        for (QString &value : vals) {
            if (value == name) value.clear();
        }
    }
    if (!failed.isEmpty()) {
        Utility::DisplayStdWarningDialog(tr("Could not remove these plugins: %1").arg(failed.join(QStringLiteral(", "))));
    }

    // now put back their current assigned plugins
    int i = 0;
    foreach(QComboBox * cb, m_qlcbxs) {
        int target = cb->findText(vals.at(i));
        cb->setCurrentIndex(target);
        i++;
    }

    ui.pluginTable->resizeColumnsToContents();
    ui.pluginTable->setSortingEnabled(true);
}
//----------------------------------------------------------

//---------------- modified: reInstallPlugin ---------------
void PluginWidget::reInstallPlugin(const QString &zippath, const QString &expectedDigest)
{
    QString pluginname, error;
    PluginDB &pdb = PluginDB::instance();
    const auto result = pdb.add_plugin(zippath, true, &pluginname, &error, expectedDigest);
    if (result != PluginDB::AR_SUCCESS) {
        Utility::DisplayStdWarningDialog(error);
        return;
    }
    auto *p = pdb.get_plugin(pluginname);
    if (!p) return;

    QList<QTableWidgetItem*> items = ui.pluginTable->findItems(pluginname, Qt::MatchExactly);
    foreach(QTableWidgetItem * item, items) {
        if (item->column() != 0)
            continue;
        int row = item->row();
        ui.pluginTable->removeRow(row);
    }

    addNewPluginAssignment(pluginname);

    ui.pluginTable->setSortingEnabled(false);
    int rows = ui.pluginTable->rowCount();
    ui.pluginTable->insertRow(rows);
    setPluginTableRow(p, rows);
    ui.pluginTable->resizeColumnsToContents();
    ui.pluginTable->setSortingEnabled(true);
}
//----------------------------------------------------------

//--------------  modified: addNewPluginAssignment -----------------
void PluginWidget::addNewPluginAssignment(QString pluginname) {
    QStringList vals;
    foreach(QComboBox * cb, m_qlcbxs) {
        vals.append(cb->currentText());
    }
    if (vals.indexOf(pluginname) == -1) {
        int insert_index = vals.indexOf(QString());
        if (insert_index > -1) {
            m_qlcbxs[insert_index]->setCurrentText(pluginname);
        }
    }
}
//-----------------------------------------------------------------
