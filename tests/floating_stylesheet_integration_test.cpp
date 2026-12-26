#include "EmbedPython/EmbeddedPython.h" // Python must precede Qt's slots macro.

#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QMenu>
#include <QPushButton>
#include <QResource>
#include <QTextBlock>
#include <QTextLayout>
#include <QTimer>
#include <QTreeView>
#include <QWebEngineScript>
#include <QWebEngineUrlScheme>
#include <QWebEngineView>
#include <QWindow>

#include <memory>
#include <stdexcept>

#include "BookManipulation/FolderKeeper.h"
#include "MainUI/BookBrowser.h"
#include "MainUI/MainApplication.h"
#include "MainUI/MainWindow.h"
#include "MainUI/PreviewWindow.h"
#include "ResourceObjects/CSSResource.h"
#include "ResourceObjects/HTMLResource.h"
#include "Tabs/CSSTab.h"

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

bool stylesheetMenu(BookBrowser &browser, Resource *resource, bool open)
{
    auto *tree = browser.findChild<QTreeView *>();
    require(tree, "Missing Book Browser tree");
    browser.UpdateSelection(resource);
    tree->scrollTo(tree->currentIndex());
    const QPoint point = tree->visualRect(tree->currentIndex()).center();
    bool found = false;
    QTimer::singleShot(0, &browser, [&]() {
        auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!popup) return;
        for (QAction *action : popup->actions()) {
            if (action->text() == "Open in Floating Window") {
                found = true;
                if (open) action->trigger();
                break;
            }
        }
        popup->close();
    });
    require(QMetaObject::invokeMethod(&browser, "OpenContextMenu", Qt::DirectConnection,
                                     Q_ARG(QPoint, point)), "Cannot open Book Browser menu");
    return found;
}

bool waitForPreviewColor(QWebEngineView &view, const QString &expected)
{
    auto color = std::make_shared<QString>();
    QElapsedTimer deadline;
    deadline.start();
    while (*color != expected && deadline.elapsed() < 5000) {
        view.page()->runJavaScript("document.querySelector('p') && getComputedStyle(document.querySelector('p')).color",
                                   QWebEngineScript::ApplicationWorld,
                                   [color](const QVariant &value) { *color = value.toString(); });
        settle();
    }
    if (*color != expected) qWarning() << "Preview at" << view.url() << "has color" << *color << "instead of" << expected;
    return *color == expected;
}

QByteArray diskText(const Resource &resource)
{
    QFile file(resource.GetFullPath());
    require(file.open(QIODevice::ReadOnly), "Cannot read working stylesheet");
    return file.readAll();
}

void run(const QString &fixture)
{
    SettingsStore settings;
    settings.setUIPreviewTimeout(180);
    MainWindow window(fixture);
    window.showNormal();
    auto *browser = window.findChild<BookBrowser *>();
    auto *preview = window.findChild<PreviewWindow *>();
    auto *view = preview ? preview->findChild<QWebEngineView *>() : nullptr;
    auto book = window.GetCurrentBook();
    auto *keeper = book->GetFolderKeeper();
    auto *chapter = qobject_cast<HTMLResource *>(keeper->GetResourceByBookPath("OEBPS/a.xhtml"));
    auto *css = qobject_cast<CSSResource *>(keeper->GetResourceByBookPath("OEBPS/shared.css"));
    require(browser && preview && view && chapter && css, "Missing stylesheet test fixture");
    browser->show();
    preview->show();
    window.OpenResourceAndWaitUntilLoaded(chapter);
    require(waitForPreviewColor(*view, "rgb(1, 2, 3)"), "Preview did not load the imported stylesheet");
    ContentTab *chapterTab = window.GetCurrentContentTab();

    // Open the normal stylesheet tab first. A busy renderer must not run
    // a nested event loop on the editor thread while preserving selection.
    window.OpenResourceAndWaitUntilLoaded(css);
    auto *firstTab = qobject_cast<CSSTab *>(window.GetCurrentContentTab());
    require(firstTab && firstTab->IsLoadingFinished(), "Direct CSS open did not complete");
    firstTab->ReplaceDocumentText("p { color: rgb(2, 3, 4); }\n");
    view->page()->runJavaScript("(() => { const end = performance.now() + 650; while (performance.now() < end) {} })()",
                                QWebEngineScript::ApplicationWorld);
    QElapsedTimer elapsed;
    elapsed.start();
    require(QMetaObject::invokeMethod(&window, "UpdatePreview", Qt::DirectConnection), "Cannot trigger CSS refresh");
    require(elapsed.elapsed() < 300, "CSS editing blocked on the WebEngine renderer");
    require(waitForPreviewColor(*view, "rgb(2, 3, 4)"), "Direct CSS edit did not reach Preview");
    firstTab->Undo();
    require(waitForPreviewColor(*view, "rgb(1, 2, 3)"), "CSS undo did not reach Preview");
    window.OpenResourceAndWaitUntilLoaded(chapter);

    require(!stylesheetMenu(*browser, chapter, false), "XHTML offered the stylesheet action");
    require(stylesheetMenu(*browser, css, true), "Stylesheet action is missing");
    const QString windowName = QStringLiteral("floatingStylesheetEditor");
    QPointer<QDialog> floating = window.findChild<QDialog *>(windowName);
    auto *tab = floating ? floating->findChild<CSSTab *>() : nullptr;
    require(tab && floating->isVisible() && !floating->isModal() && floating->windowType() == Qt::Tool,
            "Stylesheet is not in a modeless tool window");
    require(floating->windowHandle()->transientParent() == window.windowHandle(), "Tool window lost its owner");
    const QSize size = floating->size() + QSize(45, 30);
    const QPoint position = floating->pos() + QPoint(20, 15);
    floating->resize(size);
    floating->move(position);
    settle();
    require(floating->size() == size && floating->pos() == position, "Tool window could not be moved or resized");
    require(window.GetCurrentContentTab() == chapterTab, "Opening CSS changed the chapter tab");
    require(tab->IsLoadingFinished() && stylesheetMenu(*browser, css, true), "Cannot reopen the stylesheet editor");
    require(window.findChildren<QDialog *>(windowName).size() == 1, "Opening the same CSS created two windows");

    tab->ReplaceDocumentText("p { color: rgb(4, 5, 6); }\n");
    require(!diskText(*css).contains("4, 5, 6"), "CSS was written before the preview delay");
    require(waitForPreviewColor(*view, "rgb(4, 5, 6)"), "Idle edit did not refresh the imported CSS");
    require(book->IsModified() && diskText(*css).contains("4, 5, 6"), "Idle edit did not update the book and working file");

    window.OpenResourceAndWaitUntilLoaded(css);
    auto *regularTab = qobject_cast<CSSTab *>(window.GetCurrentContentTab());
    require(regularTab && regularTab->GetText() == tab->GetText(), "Ordinary CSS tab has stale text");
    regularTab->Undo();
    require(tab->GetText().contains("1, 2, 3"), "Floating CSS did not share the tab's undo history");
    tab->Redo();
    require(regularTab->GetText().contains("4, 5, 6"), "Ordinary CSS tab did not share the floating redo history");
    window.OpenResourceAndWaitUntilLoaded(chapter);
    bool editedDuringLoad = false;
    const auto editDuringLoad = QObject::connect(view, &QWebEngineView::loadFinished, &window, [&](bool ok) {
        if (!ok || view->url().scheme() != "sigil" || editedDuringLoad) return;
        editedDuringLoad = true;
        tab->ReplaceDocumentText("p { color: rgb(5, 6, 7); }\n");
        window.SaveTabData();
    });
    chapter->SetTextAsUndoableEdit(chapter->GetText().replace("Original paragraph", "Edited paragraph"));
    require(waitForPreviewColor(*view, "rgb(5, 6, 7)"), "An in-flight preview load lost the next CSS update");
    QObject::disconnect(editDuringLoad);

    tab->ReplaceDocumentText("p { color: rgb(7, 8, 9); }\n");
    floating->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Close)->click();
    require(diskText(*css).contains("7, 8, 9"), "Close button did not apply the pending CSS");
    require(waitForPreviewColor(*view, "rgb(7, 8, 9)"), "Closing CSS left a stale preview");
    require(floating.isNull() && !regularTab->GetText().isEmpty(), "Closing CSS removed the ordinary editor");
    require(!css->GetTextDocumentForWriting().firstBlock().layout()->formats().isEmpty(),
            "Closing the floating editor removed CSS highlighting");

    require(stylesheetMenu(*browser, css, true), "Cannot open the stylesheet after closing its window");
    floating = window.findChild<QDialog *>(windowName);
    settle();
    floating->findChild<CSSTab *>()->ReplaceDocumentText("p { color: rgb(10, 11, 12); }\n");
    require(window.SaveCurrentBook(), "Book save failed with CSS pending");
    require(diskText(*css).contains("10, 11, 12"), "Book save did not write the pending CSS");
    require(window.LoadFile(fixture) && (!floating || !floating->isVisible()),
            "Changing books left the previous CSS window open");
    settle();
    require(floating.isNull(), "The previous book's CSS window was not destroyed");

    keeper = window.GetCurrentBook()->GetFolderKeeper();
    css = qobject_cast<CSSResource *>(keeper->GetResourceByBookPath("OEBPS/shared.css"));
    require(css && css->GetText().contains("10, 11, 12"), "Saved EPUB lost the floating edit");
    require(stylesheetMenu(*browser, css, true), "Cannot open the saved stylesheet");
    floating = window.findChild<QDialog *>(windowName);
    require(css->RenameTo("renamed.css") && floating->windowTitle().endsWith("renamed.css"),
            "Renamed stylesheet did not update the window title");
    require(css->Delete() && !floating->isVisible(), "Deleting the stylesheet left its editor open");
    settle();
    require(floating.isNull(), "Deleted stylesheet retained its editor");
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
