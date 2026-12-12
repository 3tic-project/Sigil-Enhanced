/************************************************************************
**
**  Copyright (C) 2019-2026 Kevin B. Hendricks, Stratford Ontario Canada
**  Copyright (C) 2019-2023 Doug Massay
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

#include <QEvent>
#include <QEventLoop>
#include <QDeadlineTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <QSize>
#include <QUrl>
#include <QDir>
#include <QtWebEngineWidgets>
#include <QtWebEngineCore>
#include <QWebEngineSettings>
#include <QWebEngineProfile>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <QWebEngineScript>
#include <QApplication>
#include <QGuiApplication>
#include <QDebug>

#include "MainUI/MainApplication.h"
#include "Misc/WebProfileMgr.h"
#include "Misc/SettingsStore.h"
#include "Misc/Utility.h"
#include "sigil_constants.h"
#include "ViewEditors/WebEngPage.h"
#include "ViewEditors/ViewPreview.h"
#include "ViewEditors/Overlay.h"

#define DBG if(0)

static QString ScrollToElementScript(const QString &selector, const QString &viewportFraction)
{
    return QStringLiteral(R"JS(
((element) => {
    if (!element) return;
    const rect = element.getBoundingClientRect();
    window.scrollTo({
        top: window.scrollY + rect.top - window.innerHeight * %1,
        left: window.scrollX + rect.left,
        behavior: "instant"
    });
    window.getSelection().collapse(element, 0);
})(%2)
)JS").arg(viewportFraction, selector);
}

const QString SET_PREVIEW_COLORS =
    "document.body.style.backgroundColor=\"%1\"; "
    "document.body.style.color=\"%2\";";


struct JSResult {
  QVariant res;
  bool     finished;
  JSResult() : res(QVariant("")), finished(false) {}
  JSResult(JSResult * pRes) : res(pRes->res),  finished(pRes->finished) {}
  ~JSResult() { }
  bool isFinished() { return finished; }
};

struct SetJavascriptResultFunctor {
    JSResult * pres;
    SetJavascriptResultFunctor(JSResult * pres) : pres(pres) {}
    void operator()(const QVariant &result) {
        pres->res.setValue(result);
        pres->finished = true;
        DBG qDebug() << "javascript done";
    }
};

struct HTMLResult {
   QString res;
   bool finished;
   HTMLResult() : res(QString("")), finished(false) {}
   HTMLResult(HTMLResult * pRes) : res(pRes->res),  finished(pRes->finished) {}
   bool isFinished() { return finished; }
 };

 struct SetToHTMLResultFunctor {
     HTMLResult * pres;
     SetToHTMLResultFunctor(HTMLResult * pres) : pres(pres) {}
     void operator()(const QString &result) {
         pres->res = result;
         pres->finished = true;
     }
 };

ViewPreview::ViewPreview(QWidget *parent, bool setbackground)
    : QWebEngineView(parent),
      m_isLoadFinished(false),
      c_GetCaretLocation(Utility::ReadUnicodeTextFile(":/javascript/book_view_current_location.js")),
      m_CaretLocationUpdate(QString()),
      m_CustomSetDocumentInProgress(false),
      m_pendingScrollToFragment(QString()),
      m_LoadOkay(false),
      m_overlay(new LoadingOverlay(this))
{
    QWebEngineProfile* profile = WebProfileMgr::instance().GetPreviewProfile(this);
    m_ViewWebPage = new WebEngPage(profile, this, setbackground);
    setPage(m_ViewWebPage);
    
    setContextMenuPolicy(Qt::CustomContextMenu);
    // Set the Zoom factor but be sure no signals are set because of this.
    SettingsStore ss;
    SetCurrentZoomFactor(ss.zoomPreview());
    
    // Update the Preview's Profile Settings with User's Preferences
    m_ViewWebPage->profile()->settings()->setAttribute(QWebEngineSettings::JavascriptEnabled,
                                                       (ss.javascriptOn() == 1));
    m_ViewWebPage->profile()->settings()->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows,
                                                       (ss.javascriptOn() == 1));
    m_ViewWebPage->profile()->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls,
                                                       (ss.remoteOn() == 1));
    ConnectSignalsToSlots();
}

ViewPreview::~ViewPreview()
{
    // Drop GPU/renderer resources before QWebEngineView unbinds the page.
    // The page and its preview profile are children of this view and are
    // destroyed with it.
    WebProfileMgr::ReleaseEngineView(this);
    m_ViewWebPage = nullptr;
}


QString ViewPreview::GetCaretLocationUpdate()
{
    StoreCaretLocationUpdate(GetCaretLocation());
    return m_CaretLocationUpdate;
}

// Pick a sane/modest initial size for the Preview dockwidget
QSize ViewPreview::sizeHint() const
{
    return QSize(200, 400);
}

bool ViewPreview::IsLoadingFinished()
{
    return m_isLoadFinished;
}

QString ViewPreview::GetHoverUrl()
{
    return m_hoverUrl;
}

void ViewPreview::SetZoomFactor(float factor)
{
    SettingsStore settings;
    settings.setZoomPreview(factor);
    SetCurrentZoomFactor(factor);
    Zoom();
    emit ZoomFactorChanged(factor);
}

void ViewPreview::SetCurrentZoomFactor(float factor)
{
    m_CurrentZoomFactor = factor;
}

float ViewPreview::GetZoomFactor() const
{
    return m_CurrentZoomFactor;
}

void ViewPreview::Zoom()
{
    setZoomFactor(m_CurrentZoomFactor);
}

void ViewPreview::UpdateDisplay()
{
}

void ViewPreview::SetPreviewColors(const QString &bg, const QString &fg)
{
    DoJavascript(SET_PREVIEW_COLORS.arg(bg).arg(fg));
}

void ViewPreview::ScrollToTop()
{
    DoJavascript(ScrollToElementScript(QStringLiteral("document.body"), QStringLiteral("0.5")));
}

void ViewPreview::ScrollToFragment(const QString &fragment)
{
    if (IsLoadingFinished()) {
        ScrollToFragmentInternal(fragment);
    } else {
        m_pendingScrollToFragment = fragment;
    }
}

void ViewPreview::ScrollToFragmentInternal(const QString &fragment)
{
    if (fragment.isEmpty()) {
        ScrollToTop();
        return;
    }
    const auto id = QJsonDocument(QJsonArray{fragment}).toJson(QJsonDocument::Compact);
    const QString selector = QStringLiteral("document.getElementById(%1[0])").arg(QString::fromUtf8(id));
    DoJavascript(ScrollToElementScript(selector, QStringLiteral("0.4")));
}

void ViewPreview::LinkHovered(const QString &url)
{
    DBG qDebug() << "linkHovered received " << url;;
    m_hoverUrl = url;
}

void ViewPreview::LoadingStarted()
{
    DBG qDebug() << "Loading a page started";
    m_isLoadFinished = false;
    m_LoadOkay = false;
    ShowOverlay();
}


// AAARRRGGGHHHH - when a user hits a link that is a fragment
// that points to the current page, a load started signal is 
// generated but NO proper load finished signal ever comes.
// This is a horrible Qt bug to exist in a Qt 5.12.3 LTS release

// To workaround this keep track of our loading state
// and set it to finished when progress hits 100
void ViewPreview::LoadingProgress(int progress)
{
    DBG qDebug() << "Loading progress " << progress;
    if (progress >= 100 && !m_CustomSetDocumentInProgress) {
        m_isLoadFinished = true;
        m_LoadOkay = true;
    }
    if (zoomFactor() != m_CurrentZoomFactor) {
        setZoomFactor(m_CurrentZoomFactor);
    }
    emit ViewProgress(progress);
}

void ViewPreview::UpdateFinishedState(bool okay)
{
    // AAArrrrggggggghhhhhhhh - Qt 5.12.2 has a bug that returns 
    // loadFinished with okay set to false when caused by 
    // clicking a link that acceptNavigationRequest denies
    // even when there are no apparent errors!

    DBG qDebug() << "UpdateFinishedState with okay " << okay;
    m_LoadOkay = okay;
    m_isLoadFinished = true;
    HideOverlay();
    if (m_CustomSetDocumentInProgress) {
        m_CustomSetDocumentInProgress = false;
        if (!m_pendingScrollToFragment.isEmpty()) {
            ScrollToFragment(m_pendingScrollToFragment);
            m_pendingScrollToFragment.clear();
        }
    }
    emit DocumentLoaded();
}

void ViewPreview::HideOverlay()
{
    m_overlay->hide();
}

void ViewPreview::ShowOverlay()
{
    m_overlay->show();
}

QString ViewPreview::GetHTML() const 
 {
     HTMLResult * pres = new HTMLResult();
     page()->toHtml(SetToHTMLResultFunctor(pres));
     while(!pres->isFinished()) {
         qApp->processEvents(QEventLoop::ExcludeUserInputEvents | QEventLoop::ExcludeSocketNotifiers, 100);
     }
     QString res = pres->res;
     delete pres;
     return res;
 }


QVariant ViewPreview::EvaluateJavascript(const QString &javascript)
{
    DBG qDebug() << "EvaluateJavascript: " << m_isLoadFinished;

    // do not try to evaluate javascripts with the page not loaded yet
    if (!m_isLoadFinished) return QVariant();

    JSResult * pres = new JSResult();
    QDeadlineTimer deadline(10000);  // in milliseconds

    DBG qDebug() << "evaluate javascript" << javascript;

    page()->runJavaScript(javascript,QWebEngineScript::ApplicationWorld, SetJavascriptResultFunctor(pres));
    while(!pres->isFinished() && (!deadline.hasExpired())) {
        qApp->processEvents(QEventLoop::ExcludeUserInputEvents, 100);
    }
    QVariant res;
    if (pres->isFinished()) {
        res = pres->res;
        delete pres;
    } else {
        qDebug() << "Error: VP EvaluateJavascript timed out";
        qDebug() << "   ... intentionally leaking the JSResult structure";
    }
    return res;
}

void ViewPreview::DoJavascript(const QString &javascript)
{
    DBG qDebug() << "DoJavascript with " << m_isLoadFinished;
    // DBG qDebug() << "In DoJavaScript with: " << javascript;

     // do not try to evaluate javascripts with the page not loaded yet
    if (!m_isLoadFinished) return;

    page()->runJavaScript(javascript,QWebEngineScript::ApplicationWorld);
}


// If we don't steal focus first, then the QWebView
// can have focus (and its QWebFrame) and still not
// really have it (no blinking cursor).
//   We also still need to attempt to GrabFocus even
// when shown as a Preview page (even though no cursor
// is shown) or else the QStackWidget will explode on
// Windows when switching to another tab when it tries
// to determine where the previous focus was.
void ViewPreview::GrabFocus()
{
    // qobject_cast<QWidget *>(parent())->setFocus();
    QWebEngineView::setFocus();
}

QList<ElementIndex> ViewPreview::GetCaretLocation()
{
#if 0
    QDeadlineTimer deadline(1000);
    while(!IsLoadingFinished() && (!deadline.hasExpired())) {
        qApp->processEvents(QEventLoop::ExcludeUserInputEvents, 75);
    }
#endif
    // The location element hierarchy encoded in a string
    QString location_string = EvaluateJavascript(c_GetCaretLocation).toString();
    DBG qDebug() << "ViewPreview GetCaretLocation: " << location_string;
    return ConvertQWebPathToHierarchy(location_string);
}

QList<ElementIndex> ViewPreview::ConvertQWebPathToHierarchy(const QString & webpath) const
{
    // The location element hierarchy encoded in a string
    QString location_string = webpath;
    QStringList elements    = location_string.split(",", Qt::SkipEmptyParts);
    QList<ElementIndex> location;
    foreach(QString element, elements) {
        ElementIndex new_element;
        new_element.name  = element.split(" ")[ 0 ];
        new_element.index = element.split(" ")[ 1 ].toInt();
        location.append(new_element);
    }
    return location;
}

QString ViewPreview::ConvertHierarchyToQWebPath(const QList<ElementIndex>& hierarchy)
{
    QStringList pathparts;
    for (int i=0; i < hierarchy.count(); i++) {
        QString part = hierarchy.at(i).name + " " + QString::number(hierarchy.at(i).index);
        pathparts.append(part);
    }
    return pathparts.join(",");
}

QString ViewPreview::ElementSelectingJavascript(const QList<ElementIndex> &hierarchy) const
{
    // Each index selects an element child of the current node. When Preview
    // reports a text selection, its parent's index counts all child nodes,
    // so stop at that parent instead.
    int count = hierarchy.size() - 1;
    if (count > 0 && hierarchy.last().name == QL1SV("#text")) --count;
    QString selector = QStringLiteral("document.documentElement");
    for (int i = 0; i < count; ++i) {
        selector += QStringLiteral("?.children[%1]").arg(hierarchy.at(i).index);
    }
    return selector;
}

void ViewPreview::StoreCurrentCaretLocation()
{
    // Only overwrite the current location stored if it is empty, in case we specifically
    // want a new location when switching to a new view
    if (m_CaretLocationUpdate.isEmpty()) {
        StoreCaretLocationUpdate(GetCaretLocation());
    }
}

void ViewPreview::StoreCaretLocationUpdate(const QList<ElementIndex> &hierarchy)
{
    m_CaretLocationUpdate = ScrollToElementScript(ElementSelectingJavascript(hierarchy),
                                                 QStringLiteral("0.5"));
}

bool ViewPreview::ExecuteCaretUpdate(bool default_to_top)
{
    Q_UNUSED(default_to_top);
    // If there is no caret location update pending...
    if (m_CaretLocationUpdate.isEmpty()) {
        return false;
    }

    // run it...
    DoJavascript(m_CaretLocationUpdate);
    // ...and clear the update.
    m_CaretLocationUpdate.clear();
    return true;
}

bool ViewPreview::ExecuteCaretUpdate(const QString &caret_update)
{
    // This overload is for use with the Back To Link type functionality, where we have
    // a specific caret location javascript we want to force when the tab is fully loaded.
    if (!caret_update.isEmpty()) {
        m_CaretLocationUpdate = caret_update;
        return ExecuteCaretUpdate();
    }

    return false;
}

void ViewPreview::CustomSetDocument(const QString &path, const QString &html, bool clear_the_cache)
{
    if (html.isEmpty()) {
        return;
    }
    m_CustomSetDocumentInProgress = true;
    m_isLoadFinished = false;
    m_xhtml_to_load = html;
    m_xhtml_path = path;
    m_using_cache_clear = clear_the_cache;
    if (m_using_cache_clear) {
        ClearWebCache();
    } else {
        ContinueCustomLoadAfterClear();
    }
}

void ViewPreview::ClearWebCache()
{
    disconnect(page(), SIGNAL(loadStarted()), this, SLOT(LoadingStarted()));
    disconnect(page(), SIGNAL(loadProgress(int)), this, SLOT(LoadingProgress(int)));
    disconnect(page(), SIGNAL(loadFinished(bool)), this, SLOT(UpdateFinishedState(bool)));
    disconnect(page(), SIGNAL(LinkClicked(const QUrl &)), this, SIGNAL(LinkClicked(const QUrl &)));
    disconnect(page(), SIGNAL(linkHovered(const QString &)), this, SLOT(LinkHovered(const QString &)));
    { 
        // to force a true fresh load (absolutely nothing cached or leftover used)  we need to
        // setUrl(QUrl("")) first before the cache clear - but I have no idea why this is needed!
        // Do this safely without messing up the remainder of ViewPreview's load tracking logic
        QEventLoop loop;
        connect(page(), &QWebEnginePage::loadFinished, &loop, &QEventLoop::quit, Qt::QueuedConnection);
        setUrl(QUrl(""));
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    }
    connect(page(), SIGNAL(loadStarted()), this, SLOT(LoadingStarted()));
    connect(page(), SIGNAL(loadProgress(int)), this, SLOT(LoadingProgress(int)));
    connect(page(), SIGNAL(loadFinished(bool)), this, SLOT(UpdateFinishedState(bool)));
    connect(page(), SIGNAL(LinkClicked(const QUrl &)), this, SIGNAL(LinkClicked(const QUrl &)));
    connect(page(), SIGNAL(linkHovered(const QString &)), this, SLOT(LinkHovered(const QString &)));
    
    // tried the following but the entire cache still did not clear
    // QString html = "<html><head><title>blank<title></head><body></body></html>";
    // setHtml(html);

    DBG qDebug() <<  "clearing Preview's httpcache";

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    page()->profile()->clearAllVisitedLinks();
    page()->profile()->clearHttpCache();
#else
    page()->profile()->clearAllVisitedLinks();
    page()->profile()->clearHttpCache();
    ContinueCustomLoadAfterClear();
#endif
}


void ViewPreview::ContinueCustomLoadAfterClear()
{
    if (m_using_cache_clear) {
        DBG qDebug() <<  "Preview's httpcache was cleared";
        m_using_cache_clear = false;
    }

    // Sigil may explode if there is no xmlns
    // on the <html> element. So we will silently add it if needed to ensure
    // no errors occur, to allow loading of html documents created outside of
    // Sigil as well as catering for section splits etc.
    QString replaced_html = m_xhtml_to_load;
    replaced_html = replaced_html.replace("<html>", "<html xmlns=\"http://www.w3.org/1999/xhtml\">");

    // Because of Chrome's silly 2MB url (GURL) size limit, we must create our own
    // URL Scheme: (sigil) and then use our own scheme handler to directly load
    // local files thereby avoiding the 2mb data url limit from using:
    // setContent(replaced_html.toUtf8(),
    //            "application/xhtml+xml;charset=UTF-8",
    //            QUrl::fromLocalFile(path));

    // Since the replaced html has possibly been modified by injections for
    // dark mode, mathml, and etc., there is no original file that matches
    // this exact xhtml, so store it in an application level cache so that
    // our sigil URLSchemeHandler can find it. 
    MainApplication *mainApplication = qobject_cast<MainApplication *>(qApp);
    QUrl tgturl = QUrl::fromLocalFile(m_xhtml_path);
    tgturl.setScheme("sigil");
    tgturl.setHost("");
    QString key = tgturl.toString();
    mainApplication->saveInPreviewCache(key, replaced_html);
    page()->load(tgturl);
}


void ViewPreview::ConnectSignalsToSlots()
{
    DBG qDebug() << "In ViewPreview ConnectSignalsToSlots";
    connect(page(), SIGNAL(loadFinished(bool)), this, SLOT(UpdateFinishedState(bool)));
    connect(page(), SIGNAL(loadStarted()), this, SLOT(LoadingStarted()));
    connect(page(), SIGNAL(loadProgress(int)), this, SLOT(LoadingProgress(int)));
    connect(page(), SIGNAL(LinkClicked(const QUrl &)), this, SIGNAL(LinkClicked(const QUrl &)));
    connect(page(), SIGNAL(linkHovered(const QString &)), this, SLOT(LinkHovered(const QString &)));
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    connect(page()->profile(), SIGNAL(clearHttpCacheCompleted()), this, SLOT(ContinueCustomLoadAfterClear()));
#endif
}
