#include "EmbedPython/EmbeddedPython.h" // Python must precede Qt's slots macro.

#include <QElapsedTimer>
#include <QEventLoop>
#include <QResource>
#include <QTimer>
#include <QWebEnginePage>
#include <QWebEngineScript>
#include <QWebEngineUrlScheme>

#include <memory>
#include <stdexcept>

#include "BookManipulation/FolderKeeper.h"
#include "MainUI/MainApplication.h"
#include "MainUI/MainWindow.h"
#include "MainUI/PreviewWindow.h"
#include "ResourceObjects/HTMLResource.h"
#include "Tabs/FlowTab.h"
#include "ViewEditors/CodeViewEditor.h"
#include "ViewEditors/Overlay.h"
#include "ViewEditors/ViewPreview.h"

namespace {

void require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

void settle(int milliseconds = 30)
{
    QEventLoop loop;
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    loop.exec();
}

bool waitFor(ViewPreview &view, const QString &expression)
{
    auto matched = std::make_shared<bool>(false);
    QElapsedTimer deadline;
    deadline.start();
    while (!*matched && deadline.elapsed() < 5000) {
        if (view.IsLoadingFinished()) {
            view.page()->runJavaScript(expression, QWebEngineScript::ApplicationWorld,
                [matched](const QVariant &value) { *matched = value.toBool(); });
        }
        settle();
    }
    return *matched;
}

void run(const QString &fixture)
{
    SettingsStore settings;
    settings.setUIPreviewTimeout(120);
    settings.setZoomPreview(1.0f);
    MainWindow window(fixture);
    window.showNormal();
    auto *preview = window.findChild<PreviewWindow *>();
    auto *view = preview ? preview->findChild<ViewPreview *>("webpreview") : nullptr;
    auto *keeper = window.GetCurrentBook()->GetFolderKeeper();
    auto *chapter = qobject_cast<HTMLResource *>(keeper->GetResourceByBookPath("OEBPS/a.xhtml"));
    require(preview && view && chapter, "Preview fixture is unavailable");
    preview->show();
    window.OpenResourceAndWaitUntilLoaded(chapter);
    auto *tab = qobject_cast<FlowTab *>(window.GetCurrentContentTab());
    auto *editor = tab ? tab->findChild<CodeViewEditor *>() : nullptr;
    require(editor, "Chapter was not opened in Code View");
    const QString source = QStringLiteral(
        "<!DOCTYPE html><html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>Scroll</title></head>"
        "<body><p style=\"height:3000px\">First</p>\n"
        "<p id=\"target\"><!-- note -->Destination</p>"
        "<p id=\"a&quot;b\" style=\"height:3000px\">Last</p></body></html>");
    chapter->SetTextAsUndoableEdit(source);
    require(waitFor(*view, "!!document.getElementById('target')"), "Preview failed to load the chapter");
    settle(200);
    auto move = [&](int pos) {
        QTextCursor cursor(editor->document());
        cursor.setPosition(pos);
        editor->setTextCursor(cursor);
    };

    int automatic = 0;
    int forced = 0;
    QObject observer;
    QObject::connect(tab, &FlowTab::ScrollPreviewRequested, &observer, [&](bool force) {
        if (force) ++forced;
        else ++automatic;
    });
    const int target = source.indexOf("Destination");
    move(source.indexOf("First"));
    for (int i = 0; i < 8; ++i) move(target + i);
    require(automatic == 0, "A burst of cursor moves dispatched synchronously");
    const QString centered = QStringLiteral(
        "getSelection().anchorNode === document.getElementById('target') && "
        "Math.abs(document.getElementById('target').getBoundingClientRect().top - innerHeight/2) < 2");
    require(waitFor(*view, centered), "The last caret in the burst was not centered");
    require(automatic == 1 && forced == 0, "A cursor burst was not coalesced");

    view->page()->runJavaScript("window.scrollTo(0,0)", QWebEngineScript::ApplicationWorld);
    require(waitFor(*view, "scrollY === 0"), "Manual scroll failed");
    move(target + 8);
    settle(180);
    require(automatic == 2 && waitFor(*view, "scrollY === 0"),
            "Movement within one element overrode manual scrolling");

    move(target + 9);
    editor->PageClicked();
    require(forced == 1, "An explicit click did not synchronize immediately");
    require(waitFor(*view, centered), "A click could not recenter the same paragraph");
    settle(120);
    require(automatic == 2, "A delayed cursor update survived an explicit click");

    require(waitFor(*view, "typeof window.jQuery === 'undefined'"), "Preview still injects jQuery");
    require(view->GetCaretLocation() == editor->GetCaretLocation(),
            "Preview did not round trip the element path");
    view->page()->runJavaScript(
        "getSelection().collapse(document.getElementById('target').lastChild, 3)",
        QWebEngineScript::ApplicationWorld);
    require(waitFor(*view, "getSelection().anchorNode.nodeType === Node.TEXT_NODE"),
            "Could not place a text caret in Preview");
    const auto textPath = view->GetCaretLocation();
    require(textPath.size() == 4 && textPath.at(1).index == 1
                && textPath.at(2).index == 1 && textPath.last().name == "#text",
            "Text caret ignored a preceding comment or counted whitespace between elements");
    require(waitFor(*view, view->ElementSelectingJavascript(textPath) + " === document.getElementById('target')"),
            "Metrics selector failed to resolve a text caret's parent");
    view->StoreCaretLocationUpdate(textPath);
    view->ExecuteCaretUpdate();
    require(waitFor(*view, centered), "Restoring a text path failed");
    view->ScrollToTop();
    require(waitFor(*view, "scrollY === 0 && getSelection().anchorNode === document.body"),
            "Scroll to top did not reset the caret");
    view->ScrollToFragment(QStringLiteral("a\"b"));
    require(waitFor(*view, "getSelection().anchorNode.textContent === 'Last' && scrollY > 0"),
            "A fragment containing a quote was not selected");
    view->ScrollToFragment(QStringLiteral("missing"));
    require(waitFor(*view, "getSelection().anchorNode.textContent === 'Last'"),
            "A missing fragment changed the selection");

    int loads = 0;
    bool reentered = false;
    QObject::connect(view, &ViewPreview::DocumentLoaded, &observer, [&]() { ++loads; });
    QTimer::singleShot(0, &observer, [&]() { reentered = true; });
    preview->setCacheClearNeeded();
    require(preview->UpdatePage(chapter->GetFullPath(), source, editor->GetCaretLocation()),
            "Cache refresh request was rejected");
    require(!reentered && loads == 0, "Cache refresh ran a nested event loop");
    require(waitFor(*view, centered) && reentered && loads == 1,
            "Cache refresh lost the caret or published an intermediate blank document");

    auto *overlay = view->findChild<LoadingOverlay *>();
    require(overlay, "Missing loading overlay");
    bool started = false;
    bool coveredOnStart = false;
    QObject::connect(view->page(), &QWebEnginePage::loadStarted, &observer, [&]() {
        started = true;
        coveredOnStart = overlay->isVisible();
    });
    view->SetCurrentZoomFactor(1.25f);
    const QString edited = QString(source).replace("Destination", "Updated");
    require(preview->UpdatePage(chapter->GetFullPath(), edited, editor->GetCaretLocation()),
            "Same-chapter refresh was rejected");
    require(waitFor(*view, centered + " && document.getElementById('target').textContent === 'Updated'"),
            "A zoom change lost the updated chapter or its caret");
    require(started && !coveredOnStart && loads == 2 && qAbs(view->zoomFactor() - 1.25) < 0.01,
            "Same-chapter reload covered the old frame immediately or failed to zoom");
    settle(150);
    require(!overlay->isVisible(), "Delayed overlay appeared after the load finished");
}

} // namespace

int main(int argc, char **argv)
{
    QWebEngineUrlScheme scheme("sigil");
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Path);
    scheme.setFlags(QWebEngineUrlScheme::SecureScheme | QWebEngineUrlScheme::LocalScheme |
                    QWebEngineUrlScheme::LocalAccessAllowed | QWebEngineUrlScheme::ContentSecurityPolicyIgnored |
                    QWebEngineUrlScheme::FetchApiAllowed);
    QWebEngineUrlScheme::registerScheme(scheme);
    MainApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
#ifdef Q_OS_MAC
    QResource::registerResource(app.applicationDirPath() + "/../Resources/main.rcc");
#else
    QResource::registerResource(app.applicationDirPath() + "/iconthemes/main.rcc");
#endif
    try {
        require(argc == 3, "Expected source root and disposable EPUB fixture");
        const QString root = QString::fromLocal8Bit(argv[1]);
        auto &python = EmbeddedPython::instance();
        python.addToPythonSysPath(qEnvironmentVariable("SIGIL_TEST_PYTHON_ROOT"));
        python.addToPythonSysPath(root + "/src/Resource_Files/plugin_launchers/python");
        python.addToPythonSysPath(root + "/src/Resource_Files/python3lib");
        run(QString::fromLocal8Bit(argv[2]));
    } catch (const std::exception &error) {
        qCritical("%s", error.what());
        return 1;
    }
    return 0;
}
