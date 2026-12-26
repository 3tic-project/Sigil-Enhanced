#include "EmbedPython/EmbeddedPython.h" // Python must precede Qt's slots macro.

#include <QAction>
#include <QCheckBox>
#include <QDockWidget>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QMouseEvent>
#include <QResource>
#include <QLabel>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStyleOptionDockWidget>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QTimer>
#include <QToolBar>
#include <QWebEngineUrlScheme>

#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>

#include "Dialogs/PreferenceWidgets/GeneralSettingsWidget.h"
#include "BookManipulation/Book.h"
#include "BookManipulation/FolderKeeper.h"
#include "MainUI/BookBrowser.h"
#include "MainUI/MainApplication.h"
#include "MainUI/MainWindow.h"
#include "MainUI/FindReplace.h"
#include "MainUI/FindReplacePlus.h"
#include "MainUI/ValidationResultsView.h"
#include "Misc/SettingsStore.h"
#include "Misc/SettingsStoreExtend.h"
#include "ResourceObjects/HTMLResource.h"
#include "ResourceObjects/OPFResource.h"
#include "Tabs/TabManager.h"
#include "Widgets/AlertBox.h"

namespace
{

void require(bool condition, const QString& message)
{
    if (!condition) throw std::runtime_error(message.toStdString());
}

void settle()
{
    QEventLoop loop;
    QTimer::singleShot(100, &loop, &QEventLoop::quit);
    loop.exec();
}

// Dock restoration must work even if the OS does not activate the window.
class IgnoreActivation final : public QObject
{
    bool eventFilter(QObject*, QEvent* event) override
    {
        return event->type() == QEvent::ActivationChange;
    }
};

class DockPaintStyle final : public QProxyStyle
{
public:
    DockPaintStyle() : QProxyStyle(QStyleFactory::create("Windows")) {}
    mutable int customTitlePaints = 0;
    mutable QHash<const QWidget*, QString> titles;

    void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                     const QWidget* widget = nullptr) const override
    {
        if (element == CE_DockWidgetTitle) {
            if (auto* dock = qobject_cast<const QDockWidget*>(widget)) {
                if (dock->titleBarWidget()) ++customTitlePaints;
                if (auto* title = qstyleoption_cast<const QStyleOptionDockWidget*>(option)) {
                    titles.insert(dock, title->title);
                }
            }
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }
};

QVariantMap layoutSettings()
{
    SettingsStore settings;
    QVariantMap result;
    for (const QString& key : settings.backend().allKeys()) {
        if (key == "mainwindow/geometry" || key == "mainwindow/maximized" ||
            key == "mainwindow/fullscreen" || key == "mainwindow/toolbars" ||
            key == "mainwindow/windowStateVersion" || key == "mainwindow/layoutWidth" ||
            key == "mainwindow/windowsStartupVersion" ||
            key.startsWith("editorGroups/") || key.startsWith("previewwindow/devTools")) {
            result.insert(key, settings.value(key));
        }
    }
    return result;
}

void checkPreferences()
{
    SettingsStore settings;
    require(settings.rememberWindowLayout(), "Remember window layout must default to enabled");
    GeneralSettingsWidget preferences;
    auto* check = preferences.findChild<QCheckBox*>("RememberWindowLayout");
    require(check && check->isChecked(), "Default preference checkbox is missing or unchecked");
    check->setChecked(false);
    require(settings.rememberWindowLayout(), "Editing an unsaved preference changed stored settings");
    preferences.saveSettings();
    require(!settings.rememberWindowLayout(), "Saving the unchecked preference did not persist");
    GeneralSettingsWidget reopened;
    check = reopened.findChild<QCheckBox*>("RememberWindowLayout");
    require(check && !check->isChecked(), "Reopened preferences forgot the disabled option");
    check->setChecked(true);
    reopened.saveSettings();
    require(settings.rememberWindowLayout(), "Saving the checked preference did not persist");
}

void checkValidationLayout(MainWindow& window, TabManager& tabs, BookBrowser& browser,
                           QDockWidget& preview, QDockWidget& toc, bool enhanced)
{
    auto* validation = window.findChild<ValidationResultsView*>("validationresultsname");
    auto* action = window.findChild<QAction*>("actionWellFormedCheckEpub");
    require(validation && action && action->shortcuts().contains(QKeySequence(Qt::Key_F7)),
            "The EPUB validation action has no F7 shortcut");
    const auto book = window.GetCurrentBook();
    require(!book->GetHTMLResources().isEmpty(), "The test book has no chapter");
    auto* chapter = book->GetHTMLResources().first();
    auto* opf = book->GetOPF();
    auto* search = enhanced ? static_cast<QWidget*>(window.findChild<FindReplacePlus*>())
                            : static_cast<QWidget*>(window.findChild<FindReplace*>());
    auto* previewPage = preview.findChild<QWidget*>("webpreview");
    auto* agent = window.findChild<QDockWidget*>("agentDock");
    auto* composer = window.findChild<QWidget*>("agentComposer");
    auto* composerHint = window.findChild<QWidget*>("agentComposerHint");
    require(search && previewPage && agent && composer && composerHint, "Cannot find the layout test panels");

    const auto checkGeometry = [&](const QString& state) {
        const auto windowRect = [&window](const QWidget* widget) {
            return QRect(widget->mapTo(&window, QPoint()), widget->size());
        };
        const QList<QWidget*> panels {window.centralWidget(), &browser, &preview, &toc, validation, agent};
        for (int i = 0; i < panels.size(); ++i) {
            auto* panel = panels.at(i);
            if (!panel->isVisible() || panel->visibleRegion().isEmpty() || panel->isWindow()) continue;
            const QRect bounds = windowRect(panel);
            require(!bounds.isEmpty() && window.rect().contains(bounds),
                    state + ": " + panel->objectName() + " is clipped by the main window");
            for (int j = 0; j < i; ++j) {
                auto* other = panels.at(j);
                if (!other->isVisible() || other->visibleRegion().isEmpty() || other->isWindow()) continue;
                require(!bounds.intersects(windowRect(other)),
                        state + ": " + panel->objectName() + " overlaps " + other->objectName());
            }
        }
        if (search->isVisible()) {
            require(windowRect(search).top() > windowRect(&tabs).bottom() &&
                    windowRect(search).width() == windowRect(&tabs).width(),
                    state + ": the search panel moved away from the editor column");
        }
        if (preview.isVisible() && !preview.visibleRegion().isEmpty()) {
            require(previewPage->isVisible() && previewPage->height() >= previewPage->fontMetrics().lineSpacing(),
                    state + ": the Preview toolbar is visible but the page is clipped");
        }
        if (agent->isVisible() && !agent->visibleRegion().isEmpty()) {
            require(composerHint->height() >= composerHint->fontMetrics().lineSpacing() &&
                    windowRect(composerHint).top() > windowRect(composer).bottom(),
                    state + ": the Agent input overlaps its keyboard hint");
        }
        std::cout << "Verified panel geometry: " << state.toStdString() << '\n';
        const auto pictures = qEnvironmentVariable("SIGIL_LAYOUT_SCREENSHOTS");
        if (!pictures.isEmpty()) {
            const QString mode = enhanced ? "plus-" : "original-";
            require(window.grab().save(pictures + "/" + mode + state + ".png"), "Cannot save the layout capture");
        }
    };

    window.showNormal();
    window.resize(1280, 850);
    window.addDockWidget(Qt::LeftDockWidgetArea, &browser);
    window.addDockWidget(Qt::RightDockWidgetArea, &preview);
    window.splitDockWidget(&preview, agent, Qt::Vertical);
    window.addDockWidget(Qt::BottomDockWidgetArea, validation);
    browser.show();
    preview.show();
    agent->show();
    std::cout << "Opening chapter for F7" << std::endl;
    window.OpenResourceAndWaitUntilLoaded(chapter);
    require(QMetaObject::invokeMethod(&window, "Find", Qt::DirectConnection), "Cannot show Find");
    settle();

    const auto validate = [&](const QString& state) {
        require(action->isEnabled(), "The F7 action is disabled");
        std::cout << "Running validation: " << state.toStdString() << std::endl;
        action->trigger();
        settle();
        require(validation->isVisible(), "The F7 action did not open validation results");
        require(!QApplication::overrideCursor(), "The wait cursor stayed active after F7");
        checkGeometry(state);
    };
    // Put an unlisted resource in the working copy so the first validation
    // must refresh the real Book Browser even when using the synthetic EPUB.
    const QString unlisted = QStringLiteral("validation-layout-unlisted.css");
    QFile stylesheet(book->GetFolderKeeper()->GetFullPathToMainFolder() + '/' + unlisted);
    const QByteArray css = "body { margin: 0; }\n";
    require(stylesheet.open(QIODevice::WriteOnly | QIODevice::NewOnly) && stylesheet.write(css) == css.size(),
            "Cannot create the unlisted validation resource");
    stylesheet.close();
    bool browserRefreshed = false;
    {
        QObject observer;
        QObject::connect(&browser, &BookBrowser::UpdateBrowserSelection, &observer,
                         [&browserRefreshed] { browserRefreshed = true; });
        validate("f7-chapter");
    }
    const QString repaired = opf->GetText();
    require(repaired.contains(unlisted) && browserRefreshed,
            "F7 must register the unlisted resource and refresh the Book Browser");
    std::cout << "Opening package tab for F7" << std::endl;
    window.OpenResourceAndWaitUntilLoaded(opf);
    validate("f7-opf-active");
    tabs.SplitEditorDown();
    window.OpenResourceAndWaitUntilLoaded(chapter);
    validate("f7-opf-background");
    require(opf->GetText() == repaired, "Repeated F7 changed the repaired OPF");

    validation->setFloating(true);
    preview.setFloating(true);
    settle();
    checkGeometry("floating");
    validation->setFloating(false);
    preview.setFloating(false);
    validation->hide();
    search->hide();
    tabs.JoinEditorGroups();
    window.resize(1120, 740);
    settle();
    checkGeometry("redocked");
    require(QMetaObject::invokeMethod(&window, "Find", Qt::DirectConnection), "Cannot reopen Find");
    window.showMaximized();
    validate("f7-maximized");
}

}

int main(int argc, char** argv)
{
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QWebEngineUrlScheme scheme("sigil");
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Path);
    scheme.setFlags(QWebEngineUrlScheme::SecureScheme |
                    QWebEngineUrlScheme::LocalScheme |
                    QWebEngineUrlScheme::LocalAccessAllowed |
                    QWebEngineUrlScheme::ContentSecurityPolicyIgnored |
                    QWebEngineUrlScheme::FetchApiAllowed);
    QWebEngineUrlScheme::registerScheme(scheme);
    // Give the real toolbars and docks enough room to test exact geometry.
    // Qt correctly clamps oversized windows to the default 800px test screen.
    if (argc > 2 && qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen") {
        const QString config = QFileInfo(QString::fromLocal8Bit(argv[2])).absolutePath() + "/offscreen.json";
        qputenv("QT_QPA_PLATFORM", ("offscreen:configfile=" + config).toLocal8Bit());
    }
    MainApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);

    try {
#ifdef Q_OS_WIN
        const QString iconPath = QCoreApplication::applicationDirPath() + "/iconthemes/main.rcc";
#else
        const QString iconPath = QCoreApplication::applicationDirPath() + "/../Resources/main.rcc";
#endif
        require(QResource::registerResource(iconPath), "Cannot load the main icon theme for layout testing");
        require(argc == 4, "Expected source root, disposable EPUB and scenario");
        const QString root = QString::fromLocal8Bit(argv[1]);
        const QString input = QString::fromLocal8Bit(argv[2]);
        const QString scenario = QString::fromLocal8Bit(argv[3]);
        const bool validation_case = scenario.startsWith("f7-layout-");
        DockPaintStyle* paint_style = nullptr;
        if (scenario.startsWith("search-") || scenario == "dock-paint" ||
            (validation_case && qEnvironmentVariableIsSet("SIGIL_LAYOUT_WINDOWS_STYLE"))) {
            paint_style = new DockPaintStyle;
            app.setStyle(paint_style);
        }
        auto& python = EmbeddedPython::instance();
        python.addToPythonSysPath(qEnvironmentVariable("SIGIL_TEST_PYTHON_ROOT"));
        python.addToPythonSysPath(root + "/src/Resource_Files/plugin_launchers/python");
        python.addToPythonSysPath(root + "/src/Resource_Files/python3lib");
        SettingsStore settings;
        settings.setPreserveOPFSource(true);
        settings.setCleanOn(0);
        const bool search_case = scenario.startsWith("search-");
        if (validation_case) SettingsStoreExtend().setFindReplaceEnhancedMode(scenario.endsWith("plus"));
        if (search_case) {
            SettingsStoreExtend extended;
            extended.setFindReplaceEnhancedMode(scenario.endsWith("plus"));
            if (scenario.startsWith("search-write-") || scenario.startsWith("search-compact-")) {
                settings.remove("mainwindow/toolbars");
                settings.setValue("find_replace/visible", false);
                extended.setValue("find_replace_plus/visible", false);
            } else {
                // Old installations can have both modes marked visible.
                settings.setValue("find_replace/visible", true);
                extended.setValue("find_replace_plus/visible", true);
            }
        }
        if (scenario == "fresh") checkPreferences();
        if (scenario == "legacy") {
            QMainWindow legacy;
            legacy.setGeometry(40, 50, 700, 650);
            settings.setValue("mainwindow/geometry", legacy.saveGeometry());
            settings.setValue("mainwindow/fullscreen", false);
            settings.setValue("mainwindow/maximized", false);
            settings.remove("mainwindow/windowStateVersion");
        }
        if (scenario == "disabled") settings.setRememberWindowLayout(false);
        if (scenario == "reenabled") settings.setRememberWindowLayout(true);
        if (scenario == "corrupt") settings.setValue("mainwindow/geometry", QByteArray("invalid"));
        if (scenario == "offscreen") {
            QMainWindow previous;
            previous.setGeometry(5000, -300, 2200, 1800);
            settings.setValue("mainwindow/geometry", previous.saveGeometry());
            settings.setValue("mainwindow/windowStateVersion", 1);
            settings.setValue("mainwindow/fullscreen", false);
            settings.setValue("mainwindow/maximized", false);
        }
        const QVariantMap before = layoutSettings();

        auto window = std::make_unique<MainWindow>(input);
        require(!window->isVisible(), "Restoring state showed the window before construction completed");
        window->setAttribute(Qt::WA_DeleteOnClose, false);
        window->setAttribute(Qt::WA_ShowWithoutActivating);
        IgnoreActivation ignore_activation;
        window->installEventFilter(&ignore_activation);
        QTimer openingWarnings;
        if (validation_case) {
            QObject::connect(&openingWarnings, &QTimer::timeout, window.get(), [&]() {
                for (auto* widget : QApplication::topLevelWidgets()) {
                    auto* alert = qobject_cast<AlertBox*>(widget);
                    if (!alert || !alert->isVisible() || alert->parentWidget() != window.get()) continue;
                    std::cout << "EPUB open message: " << alert->text().toStdString() << std::endl;
                    if (alert->icon() != AlertBox::Warning) std::exit(EXIT_FAILURE);
                    QMetaObject::invokeMethod(alert, "accept", Qt::QueuedConnection);
                }
            });
            openingWarnings.start(20);
        }
        // A platform can initially show a smaller normal window before
        // delivering the final maximized client size.
        const QSize savedSize = window->size();
        if (scenario == "wide-read") window->resize(1080, 750);
        window->show();
        settle();
        if (scenario == "wide-read") {
            window->resize(savedSize);
            settle();
        }
        openingWarnings.stop();
        auto* browser = window->findChild<BookBrowser*>("bookbrowser");
        auto* toc = window->findChild<QDockWidget*>("tableofcontents");
        auto* preview = window->findChild<QDockWidget*>("previewwindow");
        auto* toolbar = window->findChild<QToolBar*>("toolBarFileActions");
        auto* tabs = window->findChild<TabManager*>();
        auto* splitter = window->findChild<QSplitter*>("editorGroupSplitter");
        require(browser && toc && preview && toolbar && tabs && splitter,
                "Cannot find the real dock widgets, toolbar or editor splitter");

        if (validation_case) {
            checkValidationLayout(*window, *tabs, *browser, *preview, *toc, scenario.endsWith("plus"));
        } else if (scenario == "wide-write") {
            window->showNormal();
            window->resize(1650, 930);
            window->addDockWidget(Qt::LeftDockWidgetArea, browser);
            window->addDockWidget(Qt::RightDockWidgetArea, preview);
            toc->hide();
            browser->show();
            preview->show();
            preview->raise();
            settle();
            window->resizeDocks({browser, preview}, {650, 780}, Qt::Horizontal);
            settle();
            settings.setValue("windowLayoutTest/wideLeft", browser->width());
            settings.setValue("windowLayoutTest/wideRight", preview->width());
            require(browser->width() + preview->width() > 1250, "Side panels were not widened");
            require(window->close(), "Cannot close wide layout");
            window.reset();
            settings.sync();
        } else if (scenario == "wide-read") {
            require(qAbs(browser->width() - settings.value("windowLayoutTest/wideLeft").toInt()) <= 5 &&
                    qAbs(preview->width() - settings.value("windowLayoutTest/wideRight").toInt()) <= 5,
                    "Transient startup geometry lost the two wide side panels");
        } else if (scenario == "dock-paint") {
            window->showNormal();
            window->resize(1500, 900);
            auto* validation = window->findChild<QDockWidget*>("validationresultsname");
            auto* clips = window->findChild<QDockWidget*>("clipswindow");
            require(validation && clips && paint_style, "Cannot find real dock paint subjects");
            require(QMetaObject::invokeMethod(preview, "setTitleText", Qt::DirectConnection,
                                             Q_ARG(QString, QString("Independent Preview title"))),
                    "Cannot set the independent Preview title");
            for (auto* dock : QList<QDockWidget*>{browser, toc, preview, validation, clips}) {
                window->removeDockWidget(dock);
                window->addDockWidget(dock == validation ? Qt::BottomDockWidgetArea : Qt::LeftDockWidgetArea, dock);
                dock->show();
                settle();
                if (dock == preview) {
                    require(QMetaObject::invokeMethod(preview, "setTitleText", Qt::DirectConnection,
                                                     Q_ARG(QString, QString("Independent Preview title"))),
                            "Cannot set Preview's independent title after layout");
                }
                dock->grab();
                require(paint_style->titles.contains(dock), "Default dock title was not painted");
                if (dock == preview) {
                    require(paint_style->titles.value(dock) == "Independent Preview title",
                            "Native dock painting lost Preview's independent title");
                }
                dock->setTitleBarWidget(new QLabel("Custom title", dock));
                settle();
                dock->grab();
            }
            require(paint_style->customTitlePaints == 0,
                    "A dock painted its old title over a custom or suppressed title bar");
        } else if (search_case) {
            auto* original = window->findChild<FindReplace*>();
            auto* enhanced = window->findChild<FindReplacePlus*>();
            require(original && enhanced, "Cannot find both real search panels");
            QWidget* active = scenario.endsWith("plus") ? static_cast<QWidget*>(enhanced) : original;
            QWidget* inactive = active == original ? static_cast<QWidget*>(enhanced) : original;
            const auto checkSearchPosition = [&]() {
                require(active->parentWidget() == window->centralWidget() &&
                        tabs->parentWidget() == window->centralWidget(),
                        "Search must stay in the editor column");
                require(active->geometry().top() >= tabs->geometry().bottom() &&
                        active->width() == tabs->width(),
                        "Search moved away from its original position below the editor");
            };
            if (scenario.startsWith("search-compact-")) {
                window->showMaximized();
                browser->show();
                preview->show();
                preview->raise();
                window->findChild<QDockWidget*>("agentDock")->hide();
                tabs->SplitEditorDown();
                auto* validation = window->findChild<QDockWidget*>("validationresultsname");
                validation->show();
                settle();
                // Leave less space than a full search bar under the split editor.
                validation->setMinimumHeight(validation->minimumSizeHint().height() +
                                             window->height() - window->minimumHeight() - 40);
                settle();
                const QRect maximized = window->geometry();
                const QSize minimum = window->minimumSize();
                const int browserWidth = browser->width();
                const int previewWidth = preview->width();
                require(window->isMaximized() && active->isHidden(), "Expected a maximized window with search closed");
                require(QMetaObject::invokeMethod(window.get(), "Find", Qt::DirectConnection), "Cannot open search");
                settle();
                require(window->isMaximized() && window->geometry() == maximized && window->minimumSize() == minimum,
                        "The first Find changed the maximized window geometry or minimum size");
                require(browser->width() == browserWidth && preview->width() == previewWidth,
                        "The first Find resized one of the side docks");
                checkSearchPosition();

                const auto dragTowardOppositeDock = [&](QDockWidget* moving, QDockWidget* opposite, bool fromLeft) {
                    const QRect editor = window->centralWidget()->geometry();
                    const int startX = fromLeft ? editor.left() - 1 : editor.right() + 1;
                    const int targetX = fromLeft ? opposite->geometry().left() : opposite->geometry().right();
                    const int y = editor.center().y();
                    const int oldWidth = moving->width();
                    const int fixedWidth = opposite->width();
                    const int editorWidth = editor.width();
                    const auto sendMouse = [&](QEvent::Type type, int x, Qt::MouseButton button, Qt::MouseButtons buttons) {
                        const QPoint pos(x, y);
                        QMouseEvent event(type, pos, window->mapToGlobal(pos), button, buttons, Qt::NoModifier);
                        QApplication::sendEvent(window.get(), &event);
                        settle();
                    };
                    sendMouse(QEvent::MouseButtonPress, startX, Qt::LeftButton, Qt::LeftButton);
                    sendMouse(QEvent::MouseMove, targetX, Qt::NoButton, Qt::LeftButton);
                    sendMouse(QEvent::MouseButtonRelease, targetX, Qt::LeftButton, Qt::NoButton);
                    require(moving->width() > oldWidth && window->centralWidget()->width() < editorWidth,
                            "Dragging the separator did not resize the dock and editor");
                    require(opposite->width() == fixedWidth, "Dragging one side squeezed the opposite dock");
                    checkSearchPosition();
                };
                dragTowardOppositeDock(browser, preview, true);
                auto* scroll = active->findChild<QScrollArea*>();
                require(scroll && scroll->horizontalScrollBar()->maximum() > 0,
                        "Search controls are not scrollable in the narrowed editor");

                window->resizeDocks({browser, preview}, {browserWidth, previewWidth}, Qt::Horizontal);
                settle();
                dragTowardOppositeDock(preview, browser, false);

                active->hide();
                window->showFullScreen();
                settle();
                const QRect fullscreen = window->geometry();
                require(QMetaObject::invokeMethod(window.get(), "Find", Qt::DirectConnection), "Cannot reopen search");
                settle();
                require(window->isFullScreen() && window->geometry() == fullscreen,
                        "Find changed the full-screen window geometry");
            } else if (scenario.startsWith("search-write-")) {
                window->showNormal();
                window->setGeometry(window->screen()->availableGeometry().adjusted(30, 40, -30, -40));
                window->addDockWidget(Qt::LeftDockWidgetArea, browser);
                window->addDockWidget(Qt::RightDockWidgetArea, preview);
                toc->hide();
                browser->show();
                preview->show();
                original->HideFindReplace();
                enhanced->HideFindReplace();
                settle();
                window->resizeDocks({browser, preview}, {260, 1100}, Qt::Horizontal);
                settle();
                require(QMetaObject::invokeMethod(window.get(), "Find", Qt::DirectConnection), "Cannot open search");
                settle();
                require(active->isVisible() && inactive->isHidden(), "Find did not open only the active search panel");
                checkSearchPosition();
                // Keep the original editor column. With search open, give it
                // enough width for the real controls before saving a wide Preview.
                window->resizeDocks({browser, preview}, {260, 900}, Qt::Horizontal);
                settle();
                const int browser_width = browser->width(), preview_width = preview->width();
                require(browser_width >= 240 && preview_width >= 850,
                        "The saved layout fixture already compressed a side panel");
                for (int toggle = 0; toggle < 3; ++toggle) {
                    if (active == original) original->HideFindReplace(); else enhanced->HideFindReplace();
                    settle();
                    require(!active->isVisible(), "Closing search left its panel visible");
                    require(qAbs(browser->width() - browser_width) <= 1 && qAbs(preview->width() - preview_width) <= 1,
                            "Closing search changed the side panel widths");
                    require(QMetaObject::invokeMethod(window.get(), "Find", Qt::DirectConnection), "Cannot reopen search");
                    settle();
                    checkSearchPosition();
                    require(qAbs(browser->width() - browser_width) <= 1 && qAbs(preview->width() - preview_width) <= 1,
                            "Reopening search changed a fitting layout's side panel widths");
                }
                settings.setValue("windowLayoutTest/browserWidth", browser->width());
                settings.setValue("windowLayoutTest/previewWidth", preview->width());
                std::cout << "Saved search layout: browser=" << browser->width() << " preview=" << preview->width()
                          << " central=" << window->centralWidget()->width() << " search minimum="
                          << active->minimumSizeHint().width() << '\n';
                require(window->close(), "Cannot save layout with the search panel open");
                window.reset();
                settings.sync();
            } else {
                require(active->isVisible() && inactive->isHidden(), "Startup restored the wrong search panel visibility");
                checkSearchPosition();
                require(qAbs(browser->width() - settings.value("windowLayoutTest/browserWidth").toInt()) <= 5,
                        "Reopening with search and a wide Preview squeezed the Book Browser");
                require(qAbs(preview->width() - settings.value("windowLayoutTest/previewWidth").toInt()) <= 5,
                        "Reopening changed the saved Preview width");
            }
        } else if (scenario.startsWith("write-")) {
            window->showNormal();
            window->setGeometry(window->screen()->availableGeometry().adjusted(30, 40, -30, -40));
            window->addDockWidget(Qt::BottomDockWidgetArea, browser);
            browser->show();
            window->addDockWidget(Qt::LeftDockWidgetArea, preview);
            preview->show();
            toc->hide();
            window->addToolBar(Qt::BottomToolBarArea, toolbar);
            tabs->SplitEditorDown();
            settle();
            window->resizeDocks({browser}, {150}, Qt::Vertical);
            splitter->setSizes({150, 350});
            settle();
            settings.setValue("windowLayoutTest/normalGeometry", window->geometry());
            if (scenario == "write-maximized") window->showMaximized();
            if (scenario == "write-fullscreen") window->showFullScreen();
            if (scenario == "write-minimized") window->showMinimized();
            settle();
            settings.setValue("windowLayoutTest/browserHeight", browser->height());
            const auto sizes = splitter->sizes();
            settings.setValue("windowLayoutTest/splitRatio",
                              double(sizes.at(0)) / (sizes.at(0) + sizes.at(1)));
            require(window->close(), "Cannot close window to save its real layout");
            window.reset();
            settings.sync();
            require(settings.backend().status() == QSettings::NoError, "Window settings could not be written");
        } else if (scenario == "fresh" || scenario == "legacy" || scenario == "disabled" || scenario == "corrupt") {
#ifdef Q_OS_WIN
            require(window->isMaximized() && !window->isFullScreen(),
                    "A Windows default startup did not retain the title bar in maximized mode");
#else
            require(window->isFullScreen(), "A default startup did not enter full screen");
#endif
            require(!window->isMinimized(), "A default startup opened minimized");
            if (scenario == "legacy") {
                require(window->dockWidgetArea(browser) == Qt::BottomDockWidgetArea &&
                        window->dockWidgetArea(preview) == Qt::LeftDockWidgetArea,
                        "Migrating the startup state discarded the previous panel layout");
            }
            if (scenario == "disabled") {
                require(window->dockWidgetArea(browser) == Qt::LeftDockWidgetArea && !tabs->IsSplit(),
                        "Disabling the preference still restored a previous layout");
                window->addDockWidget(Qt::RightDockWidgetArea, browser);
                tabs->SplitEditorDown();
                require(window->close(), "Cannot close window with remembering disabled");
                window.reset();
                settings.sync();
                require(layoutSettings() == before, "Disabled remembering overwrote the saved layout");
            }
        } else if (scenario == "offscreen") {
            require(!window->isFullScreen() && !window->isMaximized(), "Offscreen geometry changed normal state");
            const QRect frame = window->frameGeometry();
            const QPoint title(frame.center().x(), (frame.top() + window->geometry().top()) / 2);
            require(window->screen()->availableGeometry().contains(title),
                    "Restoring offscreen/oversized geometry left the title region inaccessible");
        } else {
            const bool fullscreen = scenario == "read-fullscreen";
            const bool maximized = scenario == "read-maximized";
            require(window->isFullScreen() == fullscreen && window->isMaximized() == maximized &&
                    !window->isMinimized(), "The previous normal/maximized/full-screen state was not restored");
            require(window->dockWidgetArea(browser) == Qt::BottomDockWidgetArea &&
                    window->dockWidgetArea(preview) == Qt::LeftDockWidgetArea && toc->isHidden() &&
                    window->toolBarArea(toolbar) == Qt::BottomToolBarArea,
                    "Panel locations, visibility or toolbar position were not restored without activation");
            require(tabs->IsSplit(), "Editor group layout was not restored");
            const auto sizes = splitter->sizes();
            const double ratio = double(sizes.at(0)) / (sizes.at(0) + sizes.at(1));
            require(qAbs(ratio - settings.value("windowLayoutTest/splitRatio").toDouble()) < 0.05,
                    "Editor group sizes were not restored");
            require(qAbs(browser->height() - settings.value("windowLayoutTest/browserHeight").toInt()) <= 5,
                    "Dock panel size was not restored");
            if (!fullscreen && !maximized) {
                const QRect expected = settings.value("windowLayoutTest/normalGeometry").toRect();
                require(window->geometry() == expected,
                        QString("Normal window geometry was not restored: got %1,%2 %3x%4; expected %5,%6 %7x%8")
                            .arg(window->x()).arg(window->y()).arg(window->width()).arg(window->height())
                            .arg(expected.x()).arg(expected.y()).arg(expected.width()).arg(expected.height()));
            }
            // Hiding/showing or reactivating a live window must not reset a layout the user just changed.
            window->addDockWidget(Qt::RightDockWidgetArea, browser);
            window->hide();
            window->show();
            settle();
            require(window->dockWidgetArea(browser) == Qt::RightDockWidgetArea,
                    "Showing the same window reapplied an old saved layout");
        }
        std::cout << "MainWindow layout integration passed: " << scenario.toStdString() << '\n';
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
