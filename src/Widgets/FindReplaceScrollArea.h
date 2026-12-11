#pragma once

#include <QLayout>
#include <QScrollArea>
#include <QScrollBar>

class FindReplaceScrollArea final : public QScrollArea
{
public:
    FindReplaceScrollArea(QWidget* panel, QWidget* contents)
        : QScrollArea(panel)
    {
        QLayout* layout = panel->layout();
        delete layout->replaceWidget(contents, this);
        layout->setSizeConstraint(QLayout::SetNoConstraint);

        setFrameShape(QFrame::NoFrame);
        setWidgetResizable(true);
        setWidget(contents);
        panel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

    QSize minimumSizeHint() const override { return QSize(0, 0); }
    QSize sizeHint() const override { return widget()->sizeHint(); }
    bool hasHeightForWidth() const override { return true; }

    int heightForWidth(int width) const override
    {
        const int minimumWidth = widget()->minimumSizeHint().expandedTo(widget()->minimumSize()).width();
        const int scrollbarHeight = width < minimumWidth ? horizontalScrollBar()->sizeHint().height() : 0;
        return sizeHint().height() + scrollbarHeight;
    }
};
