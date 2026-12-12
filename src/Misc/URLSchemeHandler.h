/************************************************************************
**
**  Copyright (C) 2020  Kevin B. Hendricks, Stratford Ontario Canada
**
**  This file is part of Sigil.
**
**  Sigil is free software: you can redistribute it and/or modify
**  it under the terms of the GNU General Public License as published by
**  the Free Software Foundation, either version 3 of the License, or
**  (at your option) any later version.
**
**  Sigil is distributed in the hope that it will be useful,
**  but WITHOUT ANY WARRANTY; without even the implied warranty of
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**  GNU General Public License for more details.
**
**  You should have received a copy of the GNU General Public License
**  along with Sigil.  If not, see <http://www.gnu.org/licenses/>.
**
*************************************************************************/

#ifndef URLSCHEMEHANDLER_H
#define URLSCHEMEHANDLER_H

#include <QWebEngineUrlRequestJob>
#include <QWebEngineUrlSchemeHandler>


class URLSchemeHandler : public QWebEngineUrlSchemeHandler
{
public:
    URLSchemeHandler(QObject *parent = nullptr);
    // A preview profile serves just its current in-memory document. Other
    // requests (stylesheets, images, etc.) continue to use the book files.
    void setPreviewDocument(const QUrl &url, const QString &xhtml)
    {
        m_previewUrl = url;
        m_previewText = xhtml;
    }
    QString previewDocument(const QUrl &url) const
    {
        return url == m_previewUrl ? m_previewText : QString();
    }
    void requestStarted(QWebEngineUrlRequestJob *job) Q_DECL_OVERRIDE;
private:
    QUrl m_previewUrl;
    QString m_previewText;
    bool can_polyfill_jxl;
};
#endif // URLSCHEMEHANDLER_H
