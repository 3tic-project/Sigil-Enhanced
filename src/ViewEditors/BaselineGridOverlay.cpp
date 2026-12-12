/************************************************************************
**
**  Copyright (C) 2026 Sigil-Ebook Contributors
**
**  This file is part of Sigil.
**
*************************************************************************/

#include "ViewEditors/BaselineGridOverlay.h"

#include <QPainter>
#include <QPaintEvent>

BaselineGridOverlay::BaselineGridOverlay(QWidget *parent)
    : OverlayWidget(parent)
{
    setObjectName(QStringLiteral("baselineGridOverlay"));
    setFocusPolicy(Qt::NoFocus);
    updateVisibility();
}

void BaselineGridOverlay::setGridSettings(const BaselineGridSettings &settings)
{
    m_settings = settings;
    updateVisibility();
    update();
}

void BaselineGridOverlay::setScrollPositionCssPx(const QPointF &scrollCssPx)
{
    // Horizontal lines only move with vertical scrolling, and vice versa.
    // Keep both coordinates current even if an axis is temporarily hidden.
    const bool moved = (m_settings.horizontalEnabled && m_scrollCssPx.y() != scrollCssPx.y())
        || (m_settings.verticalEnabled && m_scrollCssPx.x() != scrollCssPx.x());
    m_scrollCssPx = scrollCssPx;
    if (moved && isVisible()) update();
}

void BaselineGridOverlay::setZoomFactor(qreal zoomFactor)
{
    if (qFuzzyCompare(m_zoomFactor, zoomFactor)) {
        return;
    }
    m_zoomFactor = zoomFactor;
    update();
}

void BaselineGridOverlay::setOriginPositionCssPx(qreal originCssPx)
{
    if (qFuzzyCompare(m_originCssPx, originCssPx)) {
        return;
    }
    m_originCssPx = originCssPx;
    update();
}

void BaselineGridOverlay::setCleanPreviewActive(bool active)
{
    if (m_cleanPreviewActive == active) {
        return;
    }
    m_cleanPreviewActive = active;
    updateVisibility();
    update();
}

void BaselineGridOverlay::updateVisibility()
{
    setVisible(m_settings.enabled
               && (m_settings.horizontalEnabled || m_settings.verticalEnabled)
               && !m_cleanPreviewActive);
    if (isVisible()) {
        raise();
    }
}

void BaselineGridOverlay::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    if (!m_settings.enabled || m_cleanPreviewActive) {
        return;
    }

    const QVector<BaselineGridLine> horizontalLines = BaselineGridModel::linesForViewport(
        height(), m_scrollCssPx.y(), m_zoomFactor, m_originCssPx, m_settings,
        BaselineGridAxis::Horizontal);
    const QVector<BaselineGridLine> verticalLines = BaselineGridModel::linesForViewport(
        width(), m_scrollCssPx.x(), m_zoomFactor, 0.0, m_settings,
        BaselineGridAxis::Vertical);
    if (horizontalLines.isEmpty() && verticalLines.isEmpty()) {
        return;
    }

    QColor minor = m_settings.minorColor;
    minor.setAlphaF(m_settings.minorOpacity);
    QColor major = m_settings.majorColor;
    major.setAlphaF(m_settings.majorOpacity);

    QPen minorPen(minor);
    QPen majorPen(major);
    minorPen.setCosmetic(true);
    majorPen.setCosmetic(true);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);
    for (const BaselineGridLine &line : horizontalLines) {
        painter.setPen(line.major ? majorPen : minorPen);
        painter.drawLine(QPointF(0.0, line.position), QPointF(width(), line.position));
    }
    for (const BaselineGridLine &line : verticalLines) {
        painter.setPen(line.major ? majorPen : minorPen);
        painter.drawLine(QPointF(line.position, 0.0), QPointF(line.position, height()));
    }
}
