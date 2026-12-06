/************************************************************************
**
**  This file is part of Sigil.
**
*************************************************************************/

#ifndef SIGIL_PLUGIN_LOGS_DIALOG_H
#define SIGIL_PLUGIN_LOGS_DIALOG_H

#include <QDialog>

class PluginLogsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PluginLogsDialog(QWidget *parent = nullptr);
};

#endif
