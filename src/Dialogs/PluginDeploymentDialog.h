/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#pragma once

#include <QDialog>

class PluginDeploymentDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PluginDeploymentDialog(QWidget *parent);
    static void BuildZip(QWidget *parent);
};
