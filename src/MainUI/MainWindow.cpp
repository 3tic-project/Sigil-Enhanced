/************************************************************************
**
**  Copyright (C) 2015-2026 Kevin B. Hendricks, Stratford Ontario Canada
**  Copyright (C) 2015-2026 Doug Massay
**  Copyright (C) 2012-2015 John Schember <john@nachtimwald.com>
**  Copyright (C) 2012-2013 Dave Heiland
**  Copyright (C) 2009-2011 Strahinja Markovic  <strahinja.markovic@gmail.com>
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

#include <memory>
#include <utility>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QThread>
#include <QTimer>
#include <QtConcurrent>
#include <QFuture>
#include <QDesktopServices>
#include <QImage>
#include <QGuiApplication>
#include <QScreen>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QInputDialog>
#include <QMessageBox>
#include <QLineEdit>
#include <QPushButton>
#include <QProgressDialog>
#include <QToolBar>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QScopedValueRollback>
#include <QUrl>
#include <QtWebEngineWidgets>
#include <QtWebEngineCore>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QString>
#include <QStringList>
#include <QFont>
#include <QFontMetrics>
#include <QEvent>
#include <QWindowStateChangeEvent>
#include <QStyleFactory>
#include <QStyle>
#include <QSizePolicy>
#include <QDirIterator>
#include <QDebug>
#include <QReadLocker>
#include <QPointer>
#include <QTemporaryDir>
#include <QVBoxLayout>

#include "BookManipulation/CleanSource.h"
#include "BookManipulation/Index.h"
#include "BookManipulation/FolderKeeper.h"
#include "BookManipulation/NavigationRepair.h"
#include "BookManipulation/NcxGenerator.h"
#include "BuiltinPlugins/KfxImportProtocol.h"
#include "Dialogs/About.h"
#include "Dialogs/AddClips.h"
#include "Dialogs/AddRoles.h"
#include "Dialogs/ClipEditor.h"
#include "Dialogs/ClipboardHistorySelector.h"
#include "Dialogs/DeleteStyles.h"
#include "Dialogs/EditTOC.h"
#include "Dialogs/NavigationRepairDialog.h"
#include "Dialogs/EmptyLayout.h"
#include "Dialogs/HeadingSelector.h"
#include "Dialogs/LinkStylesheets.h"
#include "Dialogs/LinkJavascripts.h"
#include "Dialogs/ManageRepos.h"
#include "Dialogs/ManageAutomation.h"
#include "Dialogs/MetaEditor.h"
#include "Dialogs/PluginRunner.h"
#include "Dialogs/PluginLogsDialog.h"
#include "Dialogs/PluginDeploymentDialog.h"
#include "Dialogs/Preferences.h"
#include "Dialogs/RegexWorkbenchDialog.h"
#include "Dialogs/RepoLog.h"
#include "Dialogs/ChgViewer.h"
#include "Dialogs/CPCompare.h"
#include "Dialogs/SearchEditor.h"
#include "Dialogs/SelectCharacter.h"
#include "Dialogs/SelectCheckpoint.h"
#include "Dialogs/SelectFiles.h"
#include "Dialogs/SelectHyperlink.h"
#include "Dialogs/SelectId.h"
#include "Dialogs/SelectIndexTitle.h"
#include "Exporters/ExportEPUB.h"
#include "Exporters/ExporterFactory.h"
#include "Importers/ImporterFactory.h"
#include "Importers/ImportHTML.h"
#include "MainUI/BookBrowser.h"
#include "MainUI/ClipsWindow.h"
#include "MainUI/MainWindow.h"
#include "MainUI/FindReplace.h"
#include "MainUI/PreviewWindow.h"
#include "Agent/Core/AgentController.h"
#include "Agent/Execution/SigilBookWorkspace.h"
#include "Agent/Model/AgentProviderPreset.h"
#include "Agent/Model/OpenAICompatibleProvider.h"
#include "Agent/Persistence/AgentSettings.h"
#include "Agent/Persistence/AgentSessionExport.h"
#include "Agent/UI/AgentDock.h"
#include "BuiltinPlugins/Translation/TranslationController.h"
#include "MainUI/TableOfContents.h"
#include "MainUI/ValidationResultsView.h"
#include "Misc/HTMLSpellCheck.h"
#include "Misc/HTMLSpellCheckML.h"
#include "Misc/KeyboardShortcutManager.h"
#include "Misc/Landmarks.h"
#include "Misc/AriaRoles.h"
#include "Misc/CheckpointIdentifier.h"
#include "Misc/MediaTypes.h"
#include "Misc/OpenExternally.h"
#include "Misc/Plugin.h"
#include "Misc/PluginDB.h"
#include "PluginAPI/PluginSessionManager.h"
#include "Misc/ResourceInsertion.h"
#include "Misc/CodepointNames.h"
#include "EmbedPython/PythonRoutines.h"
#include "Misc/SettingsStore.h"
#include <QEventLoop>
#include "Misc/SpellCheck.h"
#include "Misc/TempFolder.h"
#include "Misc/WindowStartupPolicy.h"
#include "Misc/TOCHTMLWriter.h"
#include "Misc/Utility.h"
#include "MiscEditors/IndexHTMLWriter.h"
#include "Parsers/HTMLStyleInfo.h"
#include "ResourceObjects/HTMLResource.h"
#include "ResourceObjects/NCXResource.h"
#include "ResourceObjects/OPFResource.h"
#include "ResourceObjects/TextResource.h"
#include "ResourceObjects/NavProcessor.h"
#include "sigil_constants.h"
#include "sigil_exception.h"
#include "SourceUpdates/LinkUpdates.h"
#include "SourceUpdates/JavascriptUpdates.h"
#include "SourceUpdates/WordUpdates.h"
#include "SourceUpdates/FragmentUpdates.h"
#include "Tabs/FlowTab.h"
#include "Tabs/CSSTab.h"
#include "Tabs/OPFTab.h"
#include "Tabs/TextTab.h"
#include "Tabs/TabManager.h"
#include "MainUI/MainApplication.h"
#include "Widgets/FileDropZone.h"
#include "Widgets/ActionShortcutBadge.h"
#include "Widgets/ShortcutBadgeModel.h"
#include "Misc/SettingsStoreExtend.h" //modified: SettingsStoreExtend
#ifdef Q_OS_MAC  // allow MacOS to build its own recent files menu in dock
extern void addFileToRecentDocs(const QString &filePath);
#endif

#define DWINGEO if(0)
#define DBG if(0)

static const int TEXT_ELIDE_WIDTH   = 300;
static const QString SETTINGS_GROUP = "mainwindow";
static constexpr int WINDOW_STATE_VERSION = 1;
const float ZOOM_STEP               = 0.1f;
const float ZOOM_MIN                = 0.09f;
const float ZOOM_MAX                = 5.0f;
const float ZOOM_NORMAL             = 1.0f;
static const int ZOOM_SLIDER_MIN    = 0;
static const int ZOOM_SLIDER_MAX    = 1000;
static const int ZOOM_SLIDER_MIDDLE = 500;
static const int ZOOM_SLIDER_WIDTH  = 140;

static const QString APP_DISPLAY_NAME     = QStringLiteral("Sigil-Enhanced");
static const QString APP_STD_DISPLAY_NAME = QStringLiteral("Sigil-Enhanced [std]");
static const QString DONATE         = "https://sigil-ebook.com/donate";
static const QString SIGIL_WEBSITE  = "https://github.com/3tic-project/Sigil-Enhanced";
static const QString USER_GUIDE_URL = "https://sigil-ebook.com//sigil/guide";

static const QString BOOK_BROWSER_NAME            = "bookbrowser";
static const QString FIND_REPLACE_NAME            = "findreplace";
static const QString TAB_MANAGER_NAME             = "tabmgr";
static const QString VALIDATION_RESULTS_VIEW_NAME = "validationresultsname";
static const QString TABLE_OF_CONTENTS_NAME       = "tableofcontents";
static const QString PREVIEW_WINDOW_NAME          = "previewwindow";
static const QString CLIPS_WINDOW_NAME            = "clipswindow";
static const QString FRAME_NAME                   = "managerframe";
static const QString HTML_TOC_FILE = "TOC.xhtml";
static const QString HTML_INDEX_FILE = "Index.xhtml";
const QString HTML_COVER_FILENAME = "cover.xhtml";
const QString CUSTOM_ICON_THEME_FILENAME = "custom_icon_theme.rcc";

// External constant (sigil_contants.h) used to consolidate the upper clipboard history limit.
const int CLIPBOARD_HISTORY_MAX = 20;

static const QStringList SUPPORTED_SAVE_TYPE = QStringList() << "epub";

static const QString DEFAULT_FILENAME = "untitled.epub";
static const QString CUSTOM_PREVIEW_STYLE_FILENAME = "custom_preview_style.css";
static const QString CUSTOM_PREVIEW_STYLE_ALT_FILENAME = "custom_preview_style_alt.css";

QStringList MainWindow::s_RecentFiles = QStringList();

static QStringList GetLocalDroppedFilePaths(const QMimeData *mime_data)
{
    QStringList filepaths;
    if (!mime_data || !mime_data->hasUrls()) {
        return filepaths;
    }

    const QList<QUrl> urls = mime_data->urls();
    foreach(const QUrl &url, urls) {
        if (!url.isLocalFile()) {
            return QStringList();
        }
        const QString filepath = url.toLocalFile();
        const QFileInfo file_info(filepath);
        if (filepath.isEmpty() || !file_info.isFile()) {
            return QStringList();
        }
        filepaths << filepath;
    }
    return filepaths;
}

static bool AreAllDroppedFilesEpub(const QStringList &filepaths)
{
    if (filepaths.isEmpty()) {
        return false;
    }

    foreach(const QString &filepath, filepaths) {
        if (QFileInfo(filepath).suffix().compare("epub", Qt::CaseInsensitive) != 0) {
            return false;
        }
    }
    return true;
}

// This list needs to be kept in exact sync with AutomateEditor.cpp in Dialogs
static const QStringList AUTOMATE_TOOLS = QStringList() <<
    "AddCover" <<
    "AddNavToSpine" <<
    "AddNavToSpineNonLinear" <<
    "CreateHTMLTOC" <<
    "DeleteUnusedMedia" <<
    "DeleteUnusedStyles" <<
    "GenerateNCXGuideFromNav" <<
    "GenerateTOC" <<
    "AnalyzeBookLiveParagraphs" <<
    "AnalyzeBrParagraphs" <<
    "AnalyzeKfxParagraphs" <<
    "AnalyzeVerticalLayout" <<
    "ConvertHorizontalToVertical" <<
    "ConvertVerticalToHorizontal" <<
    "EnhanceSourceFormatting" <<
    "MendPrettifyHTML" <<
    "MendHTML" <<
    "NormalizeBookLiveParagraphs" <<
    "NormalizeBrParagraphs" <<
    "NormalizeEpubStructure" <<
    "NormalizeKfxParagraphs" <<
    "OnFailedRunSavedSearchReplaceAll" <<
    "OnSuccessRunSavedSearchReplaceAll" <<
    "RebaseManifestIDs" <<
    "ReformatCSSMultipleLines" <<
    "ReformatCSSSingleLines" <<
    "RemoveNavFromSpine" <<
    "RemoveNCXGuideFromEpub3" <<
    "RepoCommit" <<
    "RunRegexWorkbenchRecipe" <<
    "RunSavedSearchReplaceAll" <<
    "Save" <<
    "SetBookBrowserToAllCSS" <<
    "SetBookBrowserToAllHTML" <<
    "SetBookBrowserToAllImages" <<
    "SetBookBrowserToInitialSelection" <<
    "SetPluginParameter" <<
    "SplitOnSGFSectionMarkers" <<
    "StandardizeEpub" <<
    "UseStandardFileExtensions" <<
    "UpdateManifestProperties" <<
    "ValidateStylesheetsWithW3C" <<
    "WellFormedCheckEpub";

MainWindow::MainWindow(const QString &openfilepath,
                       const QString version,
                       bool is_internal,
                       QWidget *parent,
                       Qt::WindowFlags flags)
    :
    QMainWindow(parent, flags),
    m_LastOpenFileWarnings(QStringList()),
    m_IsInitialLoad(true),
    m_LastState(QByteArray()),
    m_CurrentFilePath(QString()),
    m_CurrentFileName(QString()),
    m_Book(new Book()),
    m_LastFolderOpen(QString()),
    m_SaveACopyFilename(QString()),
    m_LastInsertedFile(QString()),
    m_TabManager(new TabManager(this)),
    m_PluginSessionManager(new PluginSessionManager(this, m_TabManager)),
    m_BookBrowser(NULL),
    m_Clips(NULL),
    m_FindReplace(new FindReplace(this)),
    m_FindReplacePlus(new FindReplacePlus(this)), //modified: FindReplacePlus
    m_TableOfContents(NULL),
    m_ValidationResultsView(NULL),
    m_PreviewWindow(NULL),
    m_AgentDock(NULL),
    m_DeveloperToolsAction(NULL),
    m_SplitEditorDownAction(NULL),
    m_JoinEditorGroupsAction(NULL),
    m_FocusUpperEditorGroupAction(NULL),
    m_FocusLowerEditorGroupAction(NULL),
    m_lbCursorPosition(NULL),
    m_lbLayoutMetrics(NULL),
    m_lbDropZone(NULL),
    m_slZoomSlider(NULL),
    m_lbZoomLabel(NULL),
    c_SaveFilters(GetSaveFiltersMap()),
    c_LoadFilters(GetLoadFiltersMap()),
    m_casingChangeGroup(new QActionGroup(this)),
    //m_SearchEditor(new SearchEditor(this)), //modified: SavedSearchPlus
    m_ClipEditor(new ClipEditor(this)),
    m_IndexEditor(new IndexEditor(this)),
    m_SpellcheckEditor(new SpellcheckEditor(this)),
    m_SelectCharacter(new SelectCharacter(this)),
    m_ViewImage(new ViewImage(this)),
    m_Reports(new Reports(this)),
    m_preserveHeadingAttributes(true),
    m_LinkOrStyleBookmark(new LocationBookmark()),
    m_ClipboardHistorySelector(new ClipboardHistorySelector(this)),
    m_ClipboardHistoryLimit(CLIPBOARD_HISTORY_MAX),
    m_LastPasteTarget(NULL),
    m_ZoomPreview(false),
    m_FirstTime(true),
    m_PreviousHTMLResource(NULL),
    m_PreviousHTMLText(QString()),
    m_PreviousHTMLLocation(QList<ElementIndex>()),
    m_menuPluginsInput(NULL),
    m_menuPluginsOutput(NULL),
    m_menuPluginsEdit(NULL),
    m_menuPluginsValidation(NULL),
    m_pluginList(QStringList()),
    m_SaveTab(false),
    m_IsClosing(false),
    m_headingActionGroup(new QActionGroup(this)),
    m_UsingAutomate(false),
    m_automateLists(QStringList())
{
    ui.setupUi(this);
    auto *pluginLogs = ui.menuPlugins->addAction(tr("Plugin Logs"));
    pluginLogs->setObjectName(QStringLiteral("actionPluginLogs"));
    connect(pluginLogs, &QAction::triggered, this, [this]() {
        auto *dialog = findChild<PluginLogsDialog *>();
        if (!dialog) dialog = new PluginLogsDialog(this);
        dialog->show();
        dialog->raise();
        dialog->activateWindow();
    });
    auto *buildPlugin = ui.menuPlugins->addAction(tr("Build Plugin ZIP…"));
    buildPlugin->setObjectName(QStringLiteral("actionBuildPluginZip"));
    connect(buildPlugin, &QAction::triggered, this, [this]() { PluginDeploymentDialog::BuildZip(this); });
    auto *pluginVersions = ui.menuPlugins->addAction(tr("Plugin Version History…"));
    pluginVersions->setObjectName(QStringLiteral("actionPluginVersionHistory"));
    connect(pluginVersions, &QAction::triggered, this, [this]() {
        auto *dialog = findChild<PluginDeploymentDialog *>();
        if (!dialog) dialog = new PluginDeploymentDialog(this);
        dialog->show();
        dialog->raise();
    });
    // Telling Qt to delete this window
    // from memory when it is closed
    setAttribute(Qt::WA_DeleteOnClose);
    setAcceptDrops(true);
    ExtendUI();
    PlatformSpecificTweaks();
    // Needs to come before signals connect and after ExtendUI
    // (avoiding side-effects)
    ReadSettings();
    // Clip shortcuts are registered while reading settings, so create and
    // refresh their badges only after the effective bindings are available.
    UpdateClipsUI();
    {
        SettingsStore settings;
        ui.actionOpenRegexWorkbench->setVisible(
            settings.value(QStringLiteral("enhanced/regex_workbench_enabled"),
                           true).toBool());
    }
    //modified: SavedSearchPlus
    if (m_findReplaceMode == EnhancedMode) {
        m_SearchEditorPlus = new SearchEditorPlus(this);
        m_SearchEditor = nullptr;
    }
    else {
        m_SearchEditor = new SearchEditor(this);
        m_SearchEditorPlus = nullptr;
    }
    //--------------------------
    // Ensure the UI is properly set to the saved view state.
    SetupPreviewTimer();
    ConnectSignalsToSlots();
    CreateRecentFilesActions();
    UpdateRecentFileActions();
    ChangeSignalsWhenTabChanges(NULL, m_TabManager->GetCurrentContentTab());
    LoadInitialFile(openfilepath, version, is_internal);
    loadPluginsMenu();
    UpdateAutomationMenu();
}

MainWindow::~MainWindow()
{
    m_IsClosing = true;
    for (CSSTab *tab : std::as_const(m_FloatingStylesheetTabs)) {
        delete tab->window();
    }

    // Retiring the book can remove tabs while the child widgets are being
    // destroyed. Those notifications must not call back into this window.
    if (m_TabManager) disconnect(m_TabManager, nullptr, this, nullptr);
    m_TranslationController.reset();
    ClearTransientSource();
    if (m_RegexWorkbenchDialog) {
        delete m_RegexWorkbenchDialog.data();
    }
    delete m_PluginSessionManager;
    m_PluginSessionManager = nullptr;
    // Make sure that any modeless windows that are visible are closed first
    // to prevent crashes on Windows.
    if (m_SelectCharacter && m_SelectCharacter->isVisible()) {
        m_SelectCharacter->close();
        m_SelectCharacter = NULL;
    }
    if (m_ViewImage && m_ViewImage->isVisible()) {
        m_ViewImage->close();
        m_ViewImage = NULL;
    }

#ifdef Q_OS_MAC  // speeds cleaningup of old modal dialogs
    if (m_ClipboardHistorySelector) delete m_ClipboardHistorySelector;
    if (m_LinkOrStyleBookmark) delete m_LinkOrStyleBookmark;
    if (m_Reports) delete m_Reports;
    if (m_ViewImage) delete m_ViewImage;
    if (m_SelectCharacter) delete m_SelectCharacter;
    if (m_SpellcheckEditor) delete m_SpellcheckEditor;
    if (m_IndexEditor) delete m_IndexEditor;
    if (m_ClipEditor) delete m_ClipEditor;
    delete m_SearchEditor;
    m_SearchEditor = nullptr;
    delete m_SearchEditorPlus;
    m_SearchEditorPlus = nullptr;
    if (m_casingChangeGroup) delete m_casingChangeGroup;
    if (m_headingActionGroup) delete m_headingActionGroup;
    if (m_lbZoomLabel) delete m_lbZoomLabel;
    if (m_slZoomSlider) delete m_slZoomSlider;
    if (m_ValidationResultsView) delete m_ValidationResultsView;
    if (m_TableOfContents) delete m_TableOfContents;
    if (m_FindReplace) delete m_FindReplace;
    if (m_FindReplacePlus) delete m_FindReplacePlus; //modified: FindReplacePlus
    if (m_Clips) delete m_Clips;
    if (m_BookBrowser) delete m_BookBrowser;
    if (m_TabManager) delete m_TabManager;
    if (m_PreviewWindow) delete m_PreviewWindow;
    if (m_AgentDock) delete m_AgentDock;
#endif
}

void MainWindow::runAutomate(QAction *action)
{
    QString lname = action->text();
    QString automatefile = Utility::DefinePrefsDir() + "/automate" + lname + ".txt";
    RunAutomate(automatefile);
}

void MainWindow::RunAutomate(const QString &automatefile)
{
    if (m_UsingAutomate) {
        ShowMessageOnStatusBar(tr("Error: Automation Already in Use"));
        return;
    }
    m_AutomateLog.clear();
    m_UsingAutomate = true;
    if (!QFile::exists(automatefile)) {
        ShowMessageOnStatusBar(tr("Missing Automation List") + ": " + automatefile );
        m_UsingAutomate = false;
        return;
    }
    QString data = Utility::ReadUnicodeTextFile(automatefile);
    QStringList datalines = data.split('\n');
    QStringList commands;
    foreach(QString aline, datalines) {
        QString cmd = aline.trimmed();
        if (!cmd.isEmpty()) commands << cmd;
    }
    if (!commands.isEmpty()) Automate(commands);
    m_UsingAutomate = false;
    m_AutomateLog.clear();
    m_AutomatePluginParameter = "";
}

void MainWindow::ManageAutomateListsDialog()
{
    ManageAutomation ma(m_automateLists);
    ma.exec();
    UpdateAutomationMenu();
}

bool MainWindow::Automate(const QStringList &commands)
{
    // store away the set of resources selected in BookBrowser at the start
    QList<Resource*> selected_resources = m_BookBrowser->AllSelectedResources();
    QHash<QString, Plugin *> plugins = PluginDB::instance().all_plugins();
    QStringList plugin_names = plugins.keys();
    bool has_error = false;
    int countReplaced = -1;

    foreach(QString cmd , commands) {
        bool success = false;
        QString plugin_type;
        int validation_error_count = 0;

        // allow lines to be commented out by starting with #
        if (cmd.startsWith('#')) continue;
        ShowMessageOnStatusBar(cmd + " " + tr("running"));

        if (plugin_names.contains(cmd)) {
            QString plugin_error;
            success = ExecutePluginByName(cmd, true, PluginLogging::Origin::Automation, &plugin_type,
                                          &validation_error_count, &plugin_error);
            if (!plugin_error.isEmpty()) m_AutomateLog << plugin_error;
            // plugin done rubnning clear any set plugin parameter
            m_AutomatePluginParameter = "";

        } else if (AUTOMATE_TOOLS.contains(cmd)) {
            if (cmd == "Save")                            success = Save();
            else if (cmd == "WellFormedCheckEpub")        success = WellFormedCheckEpub();
            else if (cmd == "MendPrettifyHTML")           success = MendPrettifyHTML();
            else if (cmd == "MendHTML")                   success = MendHTML();
            else if (cmd == "AnalyzeBookLiveParagraphs")  success = AnalyzeBookLiveParagraphs();
            else if (cmd == "AnalyzeBrParagraphs")        success = AnalyzeBrParagraphs();
            else if (cmd == "AnalyzeKfxParagraphs")       success = AnalyzeKfxParagraphs();
            else if (cmd == "AnalyzeVerticalLayout")      success = AnalyzeVerticalLayout();
            else if (cmd == "ConvertHorizontalToVertical") success = ConvertHorizontalToVertical();
            else if (cmd == "ConvertVerticalToHorizontal") success = ConvertVerticalToHorizontal();
            else if (cmd == "EnhanceSourceFormatting")    success = EnhanceSourceFormatting();
            else if (cmd == "NormalizeBookLiveParagraphs") success = RunBookLiveCompatibilityAutomation();
            else if (cmd == "NormalizeBrParagraphs")       success = NormalizeAllBrParagraphs();
            else if (cmd == "NormalizeEpubStructure")     success = NormalizeEpubStructure();
            else if (cmd == "NormalizeKfxParagraphs")      success = NormalizeAllKfxParagraphs();
            else if (cmd == "ValidateStylesheetsWithW3C") success = ValidateStylesheetsWithW3C();
            else if (cmd == "RepoCommit")                 success = RepoCommit();
            else if (cmd == "RunRegexWorkbenchRecipe")    success = RunRegexWorkbenchRecipe(QString());
            else if (cmd == "DeleteUnusedMedia")          success = DeleteUnusedMedia(true);
            else if (cmd == "DeleteUnusedStyles")         success = DeleteUnusedStyles(true);
            else if (cmd == "StandardizeEpub")            success = StandardizeEpub();
            else if (cmd == "UseStanadrdFileExtensions")  success = UseStandardFileExtensions();
            else if (cmd == "SplitOnSGFSectionMarkers")   success = SplitOnSGFSectionMarkers();
            else if (cmd == "AddCover")                   success = AddCover();
            else if (cmd == "GenerateTOC")                success = GenerateTOC(true);
            else if (cmd == "CreateHTMLTOC")              success = CreateHTMLTOC();
            else if (cmd == "RebaseManifestIDs")          success = RebaseManifestIDs();
            else if (cmd == "ReformatCSSMultipleLines")   success = ReformatAllStylesheets(true);
            else if (cmd == "ReformatCSSSingleLines")     success = ReformatAllStylesheets(false);
            // allow some control over what is selected in BookBrowser because some plugins
            // use that to control which files they work on
            else if (cmd == "SetBookBrowserToAllCSS")   {
                SelectResources(GetAllCSSResources());
                success = true;
            } else if (cmd == "SetBookBrowserToAllHTML")   {
                SelectResources(GetAllHTMLResources());
                success = true;
            } else if (cmd == "SetBookBrowserToAllImages") {
                SelectResources(m_BookBrowser->AllImageResources());
                success = true;
            } else if (cmd == "SetBookBrowserToInitialSelection") {
                // net initial selection against all existing resources in case some have been
                // deleted in earlier steps
                QList<Resource*> resources_to_select;
                QList<Resource*> all_resources = m_Book->GetFolderKeeper()->GetResourceList();
                foreach(Resource * resource, selected_resources) {
                    if (all_resources.contains(resource)) resources_to_select << resource;
                }
                SelectResources(resources_to_select);
                success = true;
            } else {
                // these tools are epub3 specific
                QString version = m_Book->GetOPF()->GetEpubVersion();
                if (version.startsWith('3')) {
                    if (cmd == "GenerateNCXGuideFromNav")  success = GenerateNCXGuideFromNav();
                    if (cmd == "RemoveNCXGuideFromEpub3")  success = RemoveNCXGuideFromEpub3();
                    if (cmd == "UpdateManifestProperties") success = UpdateManifestProperties();
                    if (cmd == "RemoveNavFromSpine")       success = RemoveNavFromSpine();
                    if (cmd == "AddNavToSpine")            success = AddNavToSpine(false);
                    if (cmd == "AddNavToSpineNonLinear")   success = AddNavToSpine(true);

                } else {
                    ShowMessageOnStatusBar(cmd + " " + tr("skipped since not an epub3"));
                    success = true;
                }
            }

        // Allow Automate to set a Plugin Parameter
        } else if (cmd.startsWith("SetPluginParameter")) {
            m_AutomatePluginParameter  = cmd.mid(19, -1).trimmed();
            success = true;

        // Run a named Regex Workbench recipe against all text resources.
        } else if (cmd.startsWith("RunRegexWorkbenchRecipe ")) {
            const QString identifier = cmd.mid(
                QStringLiteral("RunRegexWorkbenchRecipe").size()).trimmed();
            success = RunRegexWorkbenchRecipe(identifier);

        // handle saved search and its full name parameter
        } else if (cmd.startsWith("RunSavedSearchReplaceAll")) {
            QString fullname = cmd.mid(25, -1).trimmed();
            m_SearchEditor->SetCurrentEntriesFromFullName(fullname);

            if (m_SearchEditor->GetCurrentEntriesCount() > 0) {
                // m_FindReplace handles deleting each searchEntry that was created with new
                // Temporarily reroute FindReplace Messages to the Status Bar so they are logged
                connect(m_FindReplace, SIGNAL(ShowMessageRequest(const QString &)),
                        this, SLOT(ShowMessageOnStatusBar(const QString &)));
                countReplaced = m_FindReplace->ReplaceAllSearch();
                disconnect(m_FindReplace, SIGNAL(ShowMessageRequest(const QString &)),
                           this, SLOT(ShowMessageOnStatusBar(const QString &)));
                success = countReplaced >= 0;
            } else {
                ShowMessageOnStatusBar(tr("Missing or unknown Saved Search name") + ": " + cmd);
                success = false;
            }
        // handle On Failed conditional saved search and its full name parameter
        } else if (cmd.startsWith("OnFailedRunSavedSearchReplaceAll")) {
            if (countReplaced == 0) {
                QString fullname = cmd.mid(33, -1).trimmed();
                m_SearchEditor->SetCurrentEntriesFromFullName(fullname);

                if (m_SearchEditor->GetCurrentEntriesCount() > 0) {
                    // m_FindReplace handles deleting each searchEntry that was created with new
                    // Temporarily reroute FindReplace Messages to the Status Bar so they are logged
                    connect(m_FindReplace, SIGNAL(ShowMessageRequest(const QString &)),
                            this, SLOT(ShowMessageOnStatusBar(const QString &)));
                    countReplaced = m_FindReplace->ReplaceAllSearch();
                    disconnect(m_FindReplace, SIGNAL(ShowMessageRequest(const QString &)),
                            this, SLOT(ShowMessageOnStatusBar(const QString &)));
                    success = countReplaced >= 0;
                } else {
                    ShowMessageOnStatusBar(tr("Missing or unknown Saved Search name") + ": " + cmd);
                    success = false;
                }
            } else {
                ShowMessageOnStatusBar(tr("Conditional search did not run.") + ": " + cmd);
                success = true;
            }

        // handle On Success conditional saved search and its full name parameter
        } else if (cmd.startsWith("OnSuccessRunSavedSearchReplaceAll")) {
            if (countReplaced > 0) {
                QString fullname = cmd.mid(34, -1).trimmed();
                m_SearchEditor->SetCurrentEntriesFromFullName(fullname);

                if (m_SearchEditor->GetCurrentEntriesCount() > 0) {
                    // m_FindReplace handles deleting each searchEntry that was created with new
                    // Temporarily reroute FindReplace Messages to the Status Bar so they are logged
                    connect(m_FindReplace, SIGNAL(ShowMessageRequest(const QString &)),
                            this, SLOT(ShowMessageOnStatusBar(const QString &)));
                    countReplaced = m_FindReplace->ReplaceAllSearch();
                    disconnect(m_FindReplace, SIGNAL(ShowMessageRequest(const QString &)),
                            this, SLOT(ShowMessageOnStatusBar(const QString &)));
                    success = countReplaced >= 0;
                } else {
                    ShowMessageOnStatusBar(tr("Missing or unknown Saved Search name") + ": " + cmd);
                    success = false;
                }
            } else {
                ShowMessageOnStatusBar(tr("Conditional Search did not run.") + ": " + cmd);
                success = true;
            }
        } else {
            ShowMessageOnStatusBar(tr("Missing or unknown plugin or tool") + ": " + cmd);
            has_error = true;
            break;
        }
        if (!success) {
            ShowMessageOnStatusBar(cmd + " " + tr("failed"));
            has_error = true;
            break;
        }
        if ((plugin_type == "validation") || (cmd == "WellFormedCheckEpub")) {
            validation_error_count = m_ValidationResultsView->ResultCount();
            if (validation_error_count > 0) {
                // Try to pause to see if can ignore or not in a non-modal way
                ShowMessageOnStatusBar(tr("Validation tool") + ": " + cmd + " "
                                       + tr("found errors") + " " + QString::number(validation_error_count));
                QMessageBox msgBox;
                msgBox.setModal(false);
                msgBox.setText(tr("Validation tool found errors - Abort or Ignore?"));
                msgBox.addButton(QMessageBox::Abort);
                QPushButton * ignoreButton = msgBox.addButton(QMessageBox::Ignore);
                QEventLoop decision;
                const auto originalBook = m_Book;
                connect(&msgBox, &QDialog::finished, &decision, &QEventLoop::quit);
                connect(qApp, &QCoreApplication::aboutToQuit, &decision, &QEventLoop::quit);
                msgBox.show();
                // Leave the validation results accessible while the user decides.
                if (msgBox.isVisible()) decision.exec();
                if (msgBox.clickedButton() != ignoreButton || m_Book != originalBook) {
                    has_error = true;
                    ShowMessageOnStatusBar(tr("Aborted due to Validation Errors"));
                    break;
                } else {
                    ShowMessageOnStatusBar(tr("Ignored Validation Errors"));
                }
            } else {
                ShowMessageOnStatusBar(tr("Validation Tool Reported No Problems Found"));
            }
        }
        m_AutomateLog << "";
    }
    if (has_error) {
        ShowMessageOnStatusBar(tr("Automation List Failed"));
    } else {
        ShowMessageOnStatusBar(tr("Automation List Completed"));
    }
    RepoLog alog(tr("Automate Log"), m_AutomateLog.join('\n'), this);
    alog.exec();
    return has_error == false;
}


// Note on Mac OS X you may only add a QMenu or SubMenu to the MenuBar Once!
// Actions can be removed
void MainWindow::loadPluginsMenu()
{
    m_menuPlugins = ui.menuPlugins;
    m_actionManagePlugins = ui.actionManage_Plugins;

    unloadPluginsMenu();

    connect(m_actionManagePlugins, SIGNAL(triggered()), this, SLOT(ManagePluginsDialog()));

    // Setup up for quick launch of plugins
    int i = 0;
    foreach(QAction* pa, m_qlactions){
        // Use the new signal/slot syntax and use a lambda to
        // eliminate the need for the obsoleted QSignalMapper.
        // [captured variables]() {...anonymous processing to do...;}
        connect(pa, &QAction::triggered, this, [this,i]() {
            MainWindow::QuickLaunchPlugin(i);
        });
        i++;
    }

    QHash<QString, Plugin *> plugins = PluginDB::instance().all_plugins();

    // first set default icons for quick launch plugin buttons
    // Do we need this?  Aren't these set in Form_Files/main.ui
    i = 1;
    foreach(QAction* pa, m_qlactions) {
        QString resource = ":/main/plugin_" + QString::number(i) + "pips.svg";
        pa->setIcon(QIcon(resource));
        i++;
    }

    // now set any custom icons
    SettingsStore ss;
    QStringList namemap = ss.pluginMap();
    int pos = 0;
    foreach (QString name, namemap) {
        if (!name.isEmpty()) {
            Plugin * p = plugins.value(name);
            if (p != NULL) {
                QString iconpath = p->get_iconpath();
                if (!iconpath.isEmpty()) {
                    m_qlactions.at(pos)->setIcon(QIcon(iconpath));
                }
            }
        }
        pos++;
    }

    updateToolTipsOnPluginIcons();

    QStringList keys = plugins.keys();
    keys.sort(Qt::CaseInsensitive);
    m_pluginList = keys;

    foreach(QString key, keys) {
        Plugin *p = plugins.value(key);
        if (p == NULL) {
            continue;
        }
        QString pname = p->get_name();
        QString ptype = p->get_type();

        if (ptype == "input") {
            if (m_menuPluginsInput == NULL) {
                m_menuPluginsInput  = m_menuPlugins->addMenu(tr("Input"));
                connect(m_menuPluginsInput,  SIGNAL(triggered(QAction *)), this, SLOT(runPlugin(QAction *)));
            }
            m_menuPluginsInput->addAction(pname);
        } else if (ptype == "output") {
            if (m_menuPluginsOutput == NULL) {
                m_menuPluginsOutput = m_menuPlugins->addMenu(tr("Output"));
                connect(m_menuPluginsOutput, SIGNAL(triggered(QAction *)), this, SLOT(runPlugin(QAction *)));
            }
            m_menuPluginsOutput->addAction(pname);
        } else if (ptype == "edit") {
            if (m_menuPluginsEdit == NULL) {
                m_menuPluginsEdit = m_menuPlugins->addMenu(tr("Edit"));
                connect(m_menuPluginsEdit,   SIGNAL(triggered(QAction *)), this, SLOT(runPlugin(QAction *)));
            }
            m_menuPluginsEdit->addAction(pname);
        } else if (ptype == "validation") {
            if (m_menuPluginsValidation == NULL) {
                m_menuPluginsValidation = m_menuPlugins->addMenu(tr("Validation"));
                connect(m_menuPluginsValidation,   SIGNAL(triggered(QAction *)), this, SLOT(runPlugin(QAction *)));
            }
            m_menuPluginsValidation->addAction(pname);
        }
    }
}

// Keeps the Plugins menu and ManagePlugins submenu arround even if no plugins added yet
void MainWindow::unloadPluginsMenu()
{
    if (m_menuPlugins != NULL) {
        if (m_menuPluginsInput != NULL) {
            disconnect(m_menuPluginsInput, SIGNAL(triggered(QAction *)), this, SLOT(runPlugin(QAction *)));
            m_menuPluginsInput->clear();
            m_menuPlugins->removeAction(m_menuPluginsInput->menuAction());
            m_menuPluginsInput = NULL;
        }
        if (m_menuPluginsOutput != NULL) {
            disconnect(m_menuPluginsOutput, SIGNAL(triggered(QAction *)), this, SLOT(runPlugin(QAction *)));
            m_menuPluginsOutput->clear();
            m_menuPlugins->removeAction(m_menuPluginsOutput->menuAction());
            m_menuPluginsOutput = NULL;
        }
        if (m_menuPluginsEdit != NULL) {
            disconnect(m_menuPluginsEdit, SIGNAL(triggered(QAction *)), this, SLOT(runPlugin(QAction *)));
            m_menuPluginsEdit->clear();
            m_menuPlugins->removeAction(m_menuPluginsEdit->menuAction());
            m_menuPluginsEdit = NULL;
        }
        if (m_menuPluginsValidation != NULL) {
            disconnect(m_menuPluginsValidation, SIGNAL(triggered(QAction *)), this, SLOT(runPlugin(QAction *)));
            m_menuPluginsValidation->clear();
            m_menuPlugins->removeAction(m_menuPluginsValidation->menuAction());
            m_menuPluginsValidation = NULL;
        }
    }
    disconnect(m_actionManagePlugins, SIGNAL(triggered()), this, SLOT(ManagePluginsDialog()));
    foreach(QAction * pa, m_qlactions) {
        disconnect(pa, &QAction::triggered, this, nullptr);
    }
}


void MainWindow::UpdateAutomationMenu()
{
    m_menuAutomate = ui.menuAutomate;
    QAction* automate_menu_action = ui.menuAutomate->menuAction();

    m_actionManageAutomate = ui.actionManage_AutomateLists;

    // first dismantle any existing Automation menus
    if (m_menuAutomate != NULL) {
        if (m_menuAutomateRun != NULL) {
            disconnect(m_menuAutomateRun, SIGNAL(triggered(QAction *)), this, SLOT(runAutomate(QAction *)));
            m_menuAutomateRun->clear();
            m_menuAutomate->removeAction(m_menuAutomateRun->menuAction());
            m_menuAutomateRun = NULL;
        }
        disconnect(m_actionManageAutomate, SIGNAL(triggered()), this, SLOT(ManageAutomateListsDialog()));
        foreach(QAction * aa, m_auactions) {
            if (aa) {
                disconnect(aa, &QAction::triggered, this, nullptr);
            }
        }
    }

    // rebuild the Automation Lists menus
    connect(m_actionManageAutomate, SIGNAL(triggered()), this, SLOT(ManageAutomateListsDialog()));

    // Setup up for quick launch of automation lists
    int i = 0;
    foreach(QAction* aa, m_auactions){
        // Use the new signal/slot syntax and use a lambda to
        // eliminate the need for the obsoleted QSignalMapper.
        // [captured variables]() {...anonymous processing to do...;}
        connect(aa, &QAction::triggered, this, [this,i]() {
            MainWindow::QuickLaunchAutomate(i);
        });
        i++;
    }

    // build a current list of automation lists
    QString directoryPath = Utility::DefinePrefsDir();
    QStringList nameFilters = QStringList() << "automate*.txt";
    m_automateLists.clear();
    QDirIterator it(directoryPath, nameFilters, QDir::Files | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        it.next();
        QString key = it.fileName();
        if (key.startsWith("automate") && key.endsWith(".txt")) {
            int nc = key.length() - 12; // 12 is length of "automate" + ".txt"
            QString lname = key.sliced(8, nc);
            if (!lname.isEmpty()) {
                m_automateLists << lname;
            }
        }
    }
    QStringList keys = m_automateLists;
    keys.sort(Qt::CaseInsensitive);

    foreach(QString key, keys) {
        if (!key.isEmpty()) {
            // add it to run menu
            if (m_menuAutomateRun == NULL) {
                m_menuAutomateRun  = m_menuAutomate->addMenu(tr("Run"));
                connect(m_menuAutomateRun,  SIGNAL(triggered(QAction *)), this, SLOT(runAutomate(QAction *)));
            }
            m_menuAutomateRun->addAction(key);
        }
    }

    updateToolTipsOnAutomateIcons();

    SettingsStore settings;
    automate_menu_action->setVisible(settings.automateShowMenu());

}

bool MainWindow::StandardizeEpub()
{
    SaveTabData();

    // ask to be sure
    QMessageBox::StandardButton button_pressed;
    button_pressed = Utility::warning(this, APP_DISPLAY_NAME,
                                      tr("Are you sure you want to restructure this epub?\nThis action cannot be reversed."),
                                      QMessageBox::Ok | QMessageBox::Cancel);
    if (button_pressed != QMessageBox::Ok) {
      return false;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);

    if (!CanStandardizeEpubLayout(tr("Restructure"))) {
        QApplication::restoreOverrideCursor();
        return false;
    }

    QList<ValidationResult> layout_results;
    bool changed = ApplyStandardEpubLayout(&layout_results);
    QApplication::restoreOverrideCursor();

    m_ValidationResultsView->LoadResults(layout_results);
    ShowMessageOnStatusBar(changed ? tr("Restructure completed.") : tr("No restructure changes needed."));
    return true;
}

bool MainWindow::CanStandardizeEpubLayout(const QString& action_name)
{
    QList<HTMLResource *> htmlresources = m_Book->GetHTMLResources();
    foreach (HTMLResource * hresource, htmlresources) {
        if (!hresource->FileIsWellFormed()) {
            Utility::warning(this, APP_DISPLAY_NAME,
                                 tr("%1 cancelled: %2, XML not well formed.").arg(action_name, hresource->ShortPathName()));
            return false;
        }
    }

    OPFResource* opfresource = m_Book->GetOPF();
    if (!opfresource->FileIsWellFormed()) {
        Utility::warning(this, APP_DISPLAY_NAME,
                             tr("%1 cancelled: %2, XML not well formed.").arg(action_name, opfresource->ShortPathName()));
        return false;
    }

    NCXResource* ncxresource = m_Book->GetNCX();
    if (ncxresource && !ncxresource->FileIsWellFormed()) {
        Utility::warning(this, APP_DISPLAY_NAME,
                             tr("%1 cancelled: %2, XML not well formed.").arg(action_name, ncxresource->ShortPathName()));
        return false;
    }

    return true;
}

bool MainWindow::ApplyStandardEpubLayout(QList<ValidationResult>* results)
{
    bool changed = false;

    QList<Resource*> resources;
    QStringList newfilenames;
    QString opfname = m_Book->GetOPF()->Filename();
    if (opfname != "content.opf") {
        resources << m_Book->GetOPF();
        newfilenames << "content.opf";
    }
    NCXResource * ncx = m_Book->GetNCX();
    if (ncx && (ncx->Filename() != "toc.ncx")) {
        resources << m_Book->GetNCX();
        newfilenames << "toc.ncx";
    }
    if (!newfilenames.isEmpty()) {
        QStringList oldbookpaths;
        foreach(Resource* resource, resources) {
            oldbookpaths << resource->GetRelativePath();
        }
        m_BookBrowser->RenameResourceList(resources, newfilenames);
        for (int i = 0; i < resources.count(); i++) {
            const QString newbookpath = resources.at(i)->GetRelativePath();
            const bool renamed = newbookpath != oldbookpaths.at(i);
            if (renamed && results) {
                results->append(ValidationResult(
                    ValidationResult::ResType_Info, newbookpath, -1, -1,
                    tr("标准目录整理：已将【%1】重命名为【%2】。").arg(oldbookpaths.at(i), newbookpath)));
            }
            changed = renamed || changed;
        }
    }

    changed = FixDuplicateFilenames(results) || changed;

    bool fs_case_sensitive = false;
    QString mainfolder = m_Book->GetFolderKeeper()->GetFullPathToMainFolder();
    QString apath = mainfolder + "/oebps/images";
    QString bpath = mainfolder + "/OEBPS/Images";
    if (QFileInfo(apath) != QFileInfo(bpath)) {
        fs_case_sensitive = true;
    }
    DBG qDebug() << "file system is case sensitive: " << fs_case_sensitive;

    if (!fs_case_sensitive) {
        // opf is first to handle OEBPS before fighting with its subdirectories
        QStringList groups = QStringList() << "opf" << "Text" << "Styles" << "Images"
                                           << "Fonts" << "Audio" << "Video" << "Misc";
        // try renaming all matching existing directories to what we want
        QDir mf(mainfolder);
        foreach(QString group, groups) {
            QString folderpath = m_Book->GetFolderKeeper()->GetStdFolderForGroup(group);
            apath = mainfolder + "/" + folderpath.toLower();
            bpath = mainfolder + "/" + folderpath;
            if (QFileInfo(apath).exists() && QFileInfo(apath).isDir()) {
                bool result = mf.rename(folderpath.toLower(), folderpath);
                if (result && results) {
                    results->append(ValidationResult(
                        ValidationResult::ResType_Info, folderpath, -1, -1,
                        tr("标准目录整理：已将目录【%1】大小写规范化为【%2】。")
                            .arg(folderpath.toLower(), folderpath)));
                }
                changed = result || changed;
                DBG qDebug() << "rename directory: " << folderpath << result;
            }
        }
    }

    changed = MoveContentFilesToStdFolders(results) || changed;

    m_Book->GetFolderKeeper()->updateShortPathNames();
    QList<Resource*> allresources = m_Book->GetFolderKeeper()->GetResourceList();
    QStringList bookpaths;
    QStringList mtypes;
    foreach(Resource* res, allresources) {
        bookpaths << res->GetRelativePath();
        mtypes << res->GetMediaType();
    }
    m_Book->GetFolderKeeper()->SetGroupFolders(bookpaths, mtypes);
    m_BookBrowser->Refresh();
    if (changed) {
        m_Book->SetModified();
    }
    ResourcesAddedOrDeletedOrMoved();
    return changed;
}


bool MainWindow::UseStandardFileExtensions()
{
    SaveTabData();

    QApplication::setOverrideCursor(Qt::WaitCursor);

    // perform well-formed check on all the html resources
    QList<HTMLResource *> htmlresources = m_Book->GetHTMLResources();
    foreach (HTMLResource * hresource, htmlresources) {
        if (!hresource->FileIsWellFormed()) {
            Utility::warning(this, APP_DISPLAY_NAME,
                                 tr("Bulk rename cancelled: %1, XML not well formed.").arg(hresource->ShortPathName()));
            QApplication::restoreOverrideCursor();
            return false;
        }
    }
    // make sure opf is in good shape as well
    OPFResource* opfresource = m_Book->GetOPF();
    if (!opfresource->FileIsWellFormed()) {
        Utility::warning(this, APP_DISPLAY_NAME,
                             tr("Bulk rename cancelled: %1, OPF not well formed.").arg(opfresource->ShortPathName()));
        QApplication::restoreOverrideCursor();
        return false;
    }

    QList<Resource*> resources;
    QStringList newfilenames;

    // first special case the opf and ncx by handling them first
    QString opfname = m_Book->GetOPF()->Filename();
    if (!opfname.endsWith(".opf")) {
        QStringList parts = opfname.split('.');
        if (parts.size() > 1) {
            parts.last() = "opf";
        } else {
            parts << "opf";
        }
        resources << m_Book->GetOPF();
        newfilenames << parts.join('.');
    }
    NCXResource * ncx = m_Book->GetNCX();
    if (ncx) {
        QString ncxname = ncx->Filename();
        if (!ncxname.endsWith(".ncx")) {
            QStringList parts = ncxname.split('.');
            if (parts.size() > 1) {
                parts.last() = "ncx";
            } else {
                parts << "ncx";
            }
            resources << m_Book->GetNCX();
            newfilenames << parts.join('.');
        }
    }
    if (!newfilenames.isEmpty()) {
        m_BookBrowser->RenameResourceList(resources, newfilenames);
    }

    //now handle all other files
    newfilenames.clear();
    resources.clear();

    foreach(Resource* resource, m_Book->GetFolderKeeper()->GetResourceList()) {
        QString aname = resource->Filename();
        QString mt = resource->GetMediaType();
        QString ext = MediaTypes::instance().GetFileExtFromMediaType(mt);
        if (!ext.isEmpty()) {
            if (!aname.endsWith("." + ext)) {
                QStringList parts = aname.split('.');
                if (parts.size() > 1) {
                    parts.last() = ext;
                } else {
                    parts << ext;
                }
                resources << resource;
                newfilenames << parts.join('.');
            }
        }
    }
    if (!newfilenames.isEmpty()) {
        m_BookBrowser->RenameResourceList(resources, newfilenames);
    }

    // update what is needed
    m_Book->GetFolderKeeper()->updateShortPathNames();
    m_BookBrowser->Refresh();
    m_Book->SetModified();
    QApplication::restoreOverrideCursor();

    ShowMessageOnStatusBar(tr("Bulk rename completed."));
    return true;
}


bool MainWindow::RebaseManifestIDs()
{
    SaveTabData();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    OPFResource* opfresource = m_Book->GetOPF();
    if (!opfresource->FileIsWellFormed()) {
        Utility::warning(this, APP_DISPLAY_NAME,
                             tr("Rebase cancelled: %1, XML not well formed.").arg(opfresource->ShortPathName()));
        QApplication::restoreOverrideCursor();
        return false;
    }
    opfresource->RebaseManifestIDs();
    m_BookBrowser->Refresh();
    m_Book->SetModified();
    QApplication::restoreOverrideCursor();
    ShowMessageOnStatusBar(tr("Rebase completed."));
    return true;
}


bool MainWindow::FixDuplicateFilenames(QList<ValidationResult>* results)
{
    bool changed = false;
    QStringList bookpaths = m_Book->GetFolderKeeper()->GetAllBookPaths();
    QStringList problem_bookpaths;
    QSet<QString>UsedSet;

    foreach(QString bkpath, bookpaths) {
        QString aname =bkpath.split('/').last().toLower();
        if (UsedSet.contains(aname)) {
            problem_bookpaths << bkpath;
        }
        UsedSet.insert(aname);
    }
    foreach(QString bkpath, problem_bookpaths) {
        QString aname = bkpath.split('/').last().toLower();
        QString newname = m_Book->GetFolderKeeper()->GetUniqueFilenameVersion(aname);
        Resource * resource = m_Book->GetFolderKeeper()->GetResourceByBookPath(bkpath);
        QList<Resource*> resources = QList<Resource*>() << resource;
        QStringList newfilenames = QStringList() << newname;
        QString oldbookpath = resource->GetRelativePath();
        m_BookBrowser->RenameResourceList(resources, newfilenames);
        const QString newbookpath = resource->GetRelativePath();
        const bool renamed = newbookpath != oldbookpath;
        if (renamed && results) {
            results->append(ValidationResult(
                ValidationResult::ResType_Info, newbookpath, -1, -1,
                tr("标准目录整理：发现重复文件名，已将【%1】重命名为【%2】。").arg(oldbookpath, newbookpath)));
        }
        changed = renamed || changed;
    }
    return changed;
}


bool MainWindow::MoveContentFilesToStdFolders(QList<ValidationResult>* results)
{
    QList<Resource*> resources = m_Book->GetFolderKeeper()->GetResourceList();
    QList<Resource*> resources_to_move;
    QStringList newbookpaths;
    QStringList oldbookpaths;
    QString MainFolder = m_Book->GetFolderKeeper()->GetFullPathToMainFolder();
    QDir epub_root(MainFolder);
    foreach(Resource* resource, resources) {
        QString group = MediaTypes::instance().GetGroupFromMediaType(resource->GetMediaType(), "other");
        if ((group == "other") || group.isEmpty()) continue;
        QString stdfolder = m_Book->GetFolderKeeper()->GetStdFolderForGroup(group);
        QString filename = resource->Filename();
        QString newbookpath = filename;
        if (!stdfolder.isEmpty()) {
            newbookpath = stdfolder + "/" + filename;
        }
        if (newbookpath != resource->GetRelativePath()) {
            // remember to create the destination directory if needed
            if (!stdfolder.isEmpty()) {
                epub_root.mkpath(stdfolder);
            }
            resources_to_move << resource;
            newbookpaths << newbookpath;
            oldbookpaths << resource->GetRelativePath();
        }
    }
    bool changed = false;
    if (!newbookpaths.isEmpty()) {
        m_BookBrowser->MoveResourceList(resources_to_move, newbookpaths);
        for (int i = 0; i < resources_to_move.count(); i++) {
            const QString newbookpath = resources_to_move.at(i)->GetRelativePath();
            const bool moved = newbookpath != oldbookpaths.at(i);
            if (moved && results) {
                results->append(ValidationResult(
                    ValidationResult::ResType_Info, newbookpath, -1, -1,
                    tr("标准目录整理：已将资源【%1】移动到标准目录【%2】。").arg(oldbookpaths.at(i), newbookpath)));
            }
            changed = moved || changed;
        }
    }
    return changed;
}

bool MainWindow::RepoCommit()
{
    return CreateRepoCheckpoint(true, true);
}

bool MainWindow::CreateRecoveryCheckpoint(bool preserve_package_source)
{
    return CreateRepoCheckpoint(false, false, preserve_package_source);
}

bool MainWindow::CreateRepoCheckpoint(bool update_book_metadata, bool save_tab_data,
                                      bool preserve_package_source)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);

    // make sure that the Sigil-Preferences directory has a "repo" folder
    // and a tempwork folder inside of it
    QString localRepo = Utility::DefinePrefsDir() + "/repo";
    QDir repoDir(localRepo);
    if (!repoDir.exists()) {
        repoDir.mkpath(localRepo);
    }

    OPFResource* opf = m_Book->GetOPF();
    QString checkpointOpfText;
    QString liveOpfBeforeIdentity;
    QString bookid = opf->GetUUIDIdentifierValue(update_book_metadata);
    if (bookid.isEmpty() && preserve_package_source) {
        // Repository identity is outside the publication. Taking a staged
        // transaction's backup must not insert an unreviewed UUID into OPF.
        bookid = m_RecoveryCheckpointBookId.isEmpty()
            ? QUuid::createUuid().toString(QUuid::WithoutBraces) : m_RecoveryCheckpointBookId;
    }
    if (bookid.isEmpty() && !update_book_metadata) {
        // Some otherwise usable EPUBs have a dangling unique-identifier or
        // only vendor identifiers such as "none". Prepare the UUID entirely
        // in memory first. The temporary snapshot receives that OPF text; the
        // live resource is updated as one undoable edit only after the
        // checkpoint commit has succeeded.
        {
            QReadLocker locker(&opf->GetLock());
            liveOpfBeforeIdentity = opf->GetText();
        }
        const CheckpointIdentifier::Result identity =
            CheckpointIdentifier::ensureUuid(liveOpfBeforeIdentity);
        if (!identity.ok || !identity.changed || identity.bookId.isEmpty()) {
            qWarning() << "Could not prepare recovery checkpoint OPF identity:"
                       << identity.error;
            ShowMessageOnStatusBar(tr("Checkpoint generation failed."));
            QApplication::restoreOverrideCursor();
            return false;
        }
        bookid = identity.bookId;
        checkpointOpfText = identity.text;
    }
    if (bookid.isEmpty()) {
        ShowMessageOnStatusBar(tr("Checkpoint generation failed."));
        QApplication::restoreOverrideCursor();
        return false;
    }

    // collect additional book info (file name, title, datetime)
    QStringList bookinfo;
    bookinfo << QFileInfo(m_CurrentFileName).completeBaseName();
    bookinfo << m_Book->GetOPF()->GetPrimaryBookTitle();

    if (update_book_metadata) {
        // Follow the epub3 spec for user-requested commits. Recovery checkpoints used by
        // staged batch operations must not mutate OPF text before staged text is applied.
        bookinfo << m_Book->GetOPF()->AddModificationDateMeta();
        m_Book->SetModified();
    } else {
        bookinfo << QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ssZ"));
    }

    // User-requested checkpoints retain the historical save/normalise behaviour.
    // Recovery checkpoints instead materialise an isolated tree so taking the
    // snapshot cannot rewrite QTextDocuments, OPF source, or the working files.
    if (save_tab_data) {
        SaveTabData();
    }
    QString bookroot = m_Book->GetFolderKeeper()->GetFullPathToMainFolder();
    QStringList bookfiles = m_Book->GetFolderKeeper()->GetAllBookPaths();
    bookfiles << "META-INF/container.xml";

    std::unique_ptr<QTemporaryDir> recoveryRoot;
    if (update_book_metadata) {
        m_Book->SaveAllResourcesToDisk();
    } else {
        recoveryRoot = std::make_unique<QTemporaryDir>();
        if (!recoveryRoot->isValid()) {
            ShowMessageOnStatusBar(tr("Checkpoint generation failed."));
            QApplication::restoreOverrideCursor();
            return false;
        }

        bookroot = recoveryRoot->path();
        const QList<Resource*> resources = m_Book->GetFolderKeeper()->GetResourceList();
        try {
            for (Resource* resource : resources) {
                if (!resource) {
                    continue;
                }
                const QString destination = QDir(bookroot).filePath(resource->GetRelativePath());
                if (!QDir().mkpath(QFileInfo(destination).path())) {
                    throw CannotOpenFile(destination.toStdString());
                }

                TextResource* textResource = qobject_cast<TextResource*>(resource);
                if (resource == opf && preserve_package_source) {
                    const QByteArray bytes = opf->GetSourceBytes();
                    QFile snapshot(destination);
                    if (!snapshot.open(QIODevice::WriteOnly) || snapshot.write(bytes) != bytes.size()
                        || !snapshot.flush()) throw CannotOpenFile(destination.toStdString());
                } else if (resource == opf && !checkpointOpfText.isEmpty()) {
                    Utility::WriteUnicodeTextFile(checkpointOpfText, destination);
                } else if (textResource && textResource->IsLoaded()) {
                    QReadLocker locker(&textResource->GetLock());
                    Utility::WriteUnicodeTextFile(textResource->GetText(), destination);
                } else if (!QFile::copy(resource->GetFullPath(), destination)) {
                    throw CannotOpenFile(resource->GetFullPath().toStdString());
                }
            }

            const QString containerPath = QStringLiteral("META-INF/container.xml");
            const QString containerSource = QDir(
                m_Book->GetFolderKeeper()->GetFullPathToMainFolder()).filePath(containerPath);
            const QString containerDestination = QDir(bookroot).filePath(containerPath);
            if (!QDir().mkpath(QFileInfo(containerDestination).path()) ||
                !QFile::copy(containerSource, containerDestination)) {
                throw CannotOpenFile(containerSource.toStdString());
            }
        } catch (const std::exception &exception) {
            qWarning() << "Could not materialize recovery checkpoint:" << exception.what();
            ShowMessageOnStatusBar(tr("Checkpoint generation failed."));
            QApplication::restoreOverrideCursor();
            return false;
        }
    }

    // now perform the commit using python in a separate thread since this
    // may take a while depending on the speed of the filesystem
    PythonRoutines pr;
    QFuture<QString> future = QtConcurrent::run(&PythonRoutines::PerformRepoCommitInPython, &pr,
                                                localRepo, bookid, bookinfo, bookroot, bookfiles);
    future.waitForFinished();
    QString commit_result = future.result();

    if (commit_result.isEmpty()) {
        ShowMessageOnStatusBar(tr("Checkpoint generation failed."));
        QApplication::restoreOverrideCursor();
        return false;
    }

    if (!checkpointOpfText.isEmpty()) {
        {
            QWriteLocker locker(&opf->GetLock());
            if (opf->GetText() != liveOpfBeforeIdentity) {
                qWarning() << "Live OPF changed while creating a recovery checkpoint";
                ShowMessageOnStatusBar(tr("Checkpoint generation failed."));
                QApplication::restoreOverrideCursor();
                return false;
            }
            opf->SetTextAsUndoableEdit(checkpointOpfText);
        }
        // ModifiedStateChanged updates the Agent dock, which reads OPF metadata.
        // Qt recursive QReadWriteLock cannot convert a write lock into a read lock
        // on the same thread, so this must happen after the write locker is gone.
        m_Book->SetModified();
    }

    QApplication::restoreOverrideCursor();
    if (update_book_metadata) m_RecoveryCheckpointBookId.clear();
    else if (preserve_package_source) m_RecoveryCheckpointBookId = bookid;
    ShowMessageOnStatusBar(tr("Checkpoint saved."));
    return true;
}

// handle both the current epub and the general case
void MainWindow::RepoCheckout(QString bookid, QString destdir, QString filename, bool loadnow)
{
    QString localRepo = Utility::DefinePrefsDir() + "/repo";

    if (destdir.isEmpty()) {
        destdir = Utility::DefinePrefsDir() + "/checkouts";
    }
    QDir coDir(destdir);
    if (!coDir.exists()) {
        coDir.mkpath(destdir);
    }

    if (bookid.isEmpty()) {
        // use current epub's bookid and create one if needed
        bookid = m_RecoveryCheckpointBookId.isEmpty()
            ? m_Book->GetOPF()->GetUUIDIdentifierValue() : m_RecoveryCheckpointBookId;
    }

    if (filename.isEmpty()) {
        // use current epub's filename
        filename = QFileInfo(m_CurrentFileName).completeBaseName();
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);

    // now perform the operation using python in a separate thread since this
    // may take a while depending on the speed of the filesystem
    PythonRoutines pr;
    QFuture<QStringList> future = QtConcurrent::run(&PythonRoutines::GetRepoTagsInPython, &pr,
                                                         localRepo, bookid);
    future.waitForFinished();
    QStringList tag_results = future.result();
    if (tag_results.isEmpty()) {
        ShowMessageOnStatusBar(tr("Checkout Failed. No checkpoints found"));
        QApplication::restoreOverrideCursor();
        return;
    }

    QApplication::restoreOverrideCursor();

    // Now create a Dialog to allow the user to select a tag (checkpoint)
    QString tagname;
    SelectCheckpoint gettag(tag_results, this);
    if (gettag.exec() == QDialog::Accepted) {
        QStringList taglst  = gettag.GetSelectedEntries();
        if (!taglst.isEmpty()) {
            tagname = taglst.at(0);
        }
    }
    if (tagname.isEmpty()) {
        ShowMessageOnStatusBar(tr("Checkout Failed. No checkpoint selected"));
        return;
    }

    // Save the current state of open tabs, putting the current tab last
    QStringList open_tab_bookpaths;
    QList<int> open_tab_positions;
    Resource * current_resource = m_TabManager->GetCurrentContentTab()->GetLoadedResource();
    foreach(ContentTab* tab, m_TabManager->GetContentTabs()) {
        Resource* res = tab->GetLoadedResource();
        if (res != current_resource) {
            open_tab_bookpaths << res->GetRelativePath();
            open_tab_positions << tab->GetCursorPosition();
        }
    }
    open_tab_bookpaths << current_resource->GetRelativePath();
    open_tab_positions << m_TabManager->GetCurrentContentTab()->GetCursorPosition();

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QFuture<QString> afuture = QtConcurrent::run(&PythonRoutines::GenerateEpubFromTagInPython, &pr,
                                                 localRepo, bookid, tagname, filename, destdir);
    afuture.waitForFinished();
    QString epub_result = afuture.result();
    if (epub_result.isEmpty()) {
        ShowMessageOnStatusBar(tr("Epub Generate from Tag Failed."));
        QApplication::restoreOverrideCursor();
        return;
    }
    QApplication::restoreOverrideCursor();
    ShowMessageOnStatusBar(tr("Epub Generation succeeded"));

    if (loadnow) {
        // on macOS bad things with checkpoints could happen if we have
        // two different epubs open but both with the exact same book id
        // so treat macOS just like Linux and Windows when restoring from
        // a checkpoint

        // For Linux and Windows (and macOS in this one case) will replace
        // current book So Throw Up a Dialog to See if they want to proceed
        bool proceed = false;
        QMessageBox msgBox;
        msgBox.setIcon(QMessageBox::Warning);
        msgBox.setWindowFlags(Qt::Window | Qt::WindowStaysOnTopHint);
        msgBox.setWindowTitle(tr("Repository Checkout"));
        msgBox.setText(tr("Your current book will be replaced losing any unsaved changes ... Are you sure you want to proceed?"));
        QPushButton *yesButton = msgBox.addButton(QMessageBox::Yes);
        QPushButton *noButton =  msgBox.addButton(QMessageBox::No);
        msgBox.setDefaultButton(noButton);
        msgBox.exec();
        if (msgBox.clickedButton() == yesButton) {
            proceed = true;
        }
        if (proceed) {
            LoadFile(epub_result, true);
            // restore what we can of the open tabs
            for(int i=0; i < open_tab_bookpaths.length(); i++) {
                OpenFile(open_tab_bookpaths.at(i), -1, open_tab_positions.at(i));
            }
        }
    }
}

void MainWindow::RepoDiff(QString bookid)
{
    QString localRepo = Utility::DefinePrefsDir() + "/repo";
    QDir repoDir(localRepo);
    if (!repoDir.exists()) {
        // No repo folder, no checkpoints
        ShowMessageOnStatusBar(tr("Diff Failed. No checkpoints found"));
        return;
    }
    QString workRepo = localRepo + "/tempwork";
    QDir repoWorkDir(workRepo);
    if (!repoWorkDir.exists()) {
        repoWorkDir.mkpath(workRepo);
    }
    if (bookid.isEmpty()) {
        // use current epub's bookid and create one if needed
        bookid = m_Book->GetOPF()->GetUUIDIdentifierValue();
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);

    // force all changes to Disk
    SaveTabData();
    m_Book->GetFolderKeeper()->SuspendWatchingResources();
    m_Book->SaveAllResourcesToDisk();
    m_Book->GetFolderKeeper()->ResumeWatchingResources();

    // Get tags using python in a separate thread since this
    // may take a while depending on the speed of the filesystem
    PythonRoutines pr;
    QFuture<QStringList> future = QtConcurrent::run(&PythonRoutines::GetRepoTagsInPython, &pr,
                                                          localRepo, bookid);
    future.waitForFinished();
    QStringList tag_results = future.result();
    if (tag_results.isEmpty()) {
        ShowMessageOnStatusBar(tr("Diff Failed. No checkpoints found"));
        QApplication::restoreOverrideCursor();
        return;
    }
    QApplication::restoreOverrideCursor();

    // Now use a Dialog to allow the user to select the base tag
    QString chkpoint1;
    SelectCheckpoint gettagleft(tag_results, this);
    if (gettagleft.exec() == QDialog::Accepted) {
        QStringList taglst  = gettagleft.GetSelectedEntries();
        if (!taglst.isEmpty()) {
            chkpoint1 = taglst.at(0);
        }
    }
    if (chkpoint1.isEmpty()) {
        ShowMessageOnStatusBar(tr("Diff Failed. No checkpoint selected for comparison"));
        return;
    }

    // checkout this tag version and copy it to a tempfolder
    TempFolder destdir(workRepo);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QFuture<QString> cfuture = QtConcurrent::run(&PythonRoutines::CopyTagToDestDirInPython, &pr,
                                                 localRepo, bookid, chkpoint1, destdir.GetPath() );
    cfuture.waitForFinished();
    QString copied = cfuture.result();
    QApplication::restoreOverrideCursor();

    // get  the status of the changes since that tag
    QString bookroot = m_Book->GetFolderKeeper()->GetFullPathToMainFolder();
    QStringList bookfiles = m_Book->GetFolderKeeper()->GetAllBookPaths();
    bookfiles << "META-INF/container.xml";

    QApplication::setOverrideCursor(Qt::WaitCursor);

    QFuture<QList<QStringList> > dfuture = QtConcurrent::run(&PythonRoutines::GetCurrentStatusVsDestDirInPython,
                                             &pr, bookroot, bookfiles, destdir.GetPath());
    dfuture.waitForFinished();
    QList<QStringList> sres = dfuture.result();
    QApplication::restoreOverrideCursor();
    // order is deleted, added, and modified
    QStringList dlist(sres.at(0));
    QStringList alist(sres.at(1));
    QStringList mlist(sres.at(2));

    if (dlist.isEmpty() && alist.isEmpty() && mlist.isEmpty()) {
        Utility::information(this, tr("Results of Comparison"), tr("No differences were found."));
        return;
    }

    // use CPCompare dialog modally to allow the user to explore the changes
    CPCompare comp(bookroot, destdir.GetPath(), dlist, alist, mlist, this);
    comp.exec();
}

void MainWindow::RepoManage()
{
    ManageRepos mr(this);
    mr.exec();
}

void MainWindow::RepoEditTagDescription()
{
    QString localRepo = Utility::DefinePrefsDir() + "/repo";
    QDir repoDir(localRepo);
    if (!repoDir.exists()) {
        // No repo folder, no checkpoints
        ShowMessageOnStatusBar(tr("Description Edit Failed. No checkpoints found"));
        return;
    }
    QString bookid;
    bookid = m_Book->GetOPF()->GetUUIDIdentifierValue();

    QApplication::setOverrideCursor(Qt::WaitCursor);
    // Get tags using python in a separate thread since this
    // may take a while depending on the speed of the filesystem
    PythonRoutines pr;
    QFuture<QStringList> future = QtConcurrent::run(&PythonRoutines::GetRepoTagsInPython, &pr,
                                                          localRepo, bookid);
    future.waitForFinished();
    QStringList tag_results = future.result();
    if (tag_results.isEmpty()) {
        ShowMessageOnStatusBar(tr("Description Edit Failed. No checkpoints found"));
        QApplication::restoreOverrideCursor();
        return;
    }
    QApplication::restoreOverrideCursor();

    // Now use a Dialog to allow the user to select the tag to edit
    QString tagname;
    QStringList taglst;
    SelectCheckpoint gettag(tag_results, this);
    if (gettag.exec() == QDialog::Accepted) {
        taglst  = gettag.GetSelectedEntries();
        if (!taglst.isEmpty()) {
            tagname = taglst.at(0);
        }
    }
    if (tagname.isEmpty()) {
        ShowMessageOnStatusBar(tr("Description Edit Failed. No checkpoint selected to edit"));
        return;
    }

    // Get current tag message of selected tag
    QString currmsg;
    foreach(QString atag, tag_results) {
        QStringList fields = atag.split("|");
        if (fields.length() == 3) {
            if (fields.at(0) == tagname)
            currmsg = fields.at(2);
        }
    }

    // Use QInputDialog to get new tag message
    // Is multi line necessary here?
    bool ok;
    QString newmessage = QInputDialog::getMultiLineText(this, tr("Edit checkpoint Description"),
                                                        tr("New Checkpoint Description:"), currmsg.trimmed(), &ok);

    // Update Tag message with new message
    if (ok && !newmessage.isEmpty()) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        PythonRoutines pr;
        QFuture<bool> afuture = QtConcurrent::run(&PythonRoutines::ChangeRepoTagMsgInPython, &pr,
                                                 localRepo, bookid, tagname, newmessage);
        afuture.waitForFinished();
        bool res = afuture.result();
        if (!res) {
            ShowMessageOnStatusBar(tr("Description Edit Failed for unknown reason"));
            QApplication::restoreOverrideCursor();
            return;
        }
        QApplication::restoreOverrideCursor();
    } else {
        ShowMessageOnStatusBar(tr("Description edit cancelled or empty"));
        return;
    }
    ShowMessageOnStatusBar(tr("Description successfully updated"));
}


void MainWindow::RepoShowLog()
{
    QString bookid = m_Book->GetOPF()->GetUUIDIdentifierValue();
    QString localRepo = Utility::DefinePrefsDir() + "/repo/";

    QApplication::setOverrideCursor(Qt::WaitCursor);

    // generate the repo log using python in a separate thread since this
    // may take a while depending on the speed of the filesystem
    PythonRoutines pr;
    QFuture<QString> future =
    QtConcurrent::run(&PythonRoutines::GenerateRepoLogSummaryInPython,
                      &pr,
                      localRepo,
                      bookid);
    future.waitForFinished();
    QString logData = future.result();

    QApplication::restoreOverrideCursor();

    RepoLog log(tr("Repository Log"), logData, this);
    log.exec();
}


void MainWindow::launchExternalXEditor()
{
    // For simplicity for new users always launch the PageEdit external
    // editor with the opf so that all xhtml files are findable and editable.
    // Otherwise launch other external editors with the open html resource.

    // Launch external xhtml editor for current tab resource
    // ONLY if the current tab resource is a HTMLResource and
    // ONLY if an external editor path is set and still exists

    HTMLResource *html_resource = NULL;
    OPFResource * opf_resource = NULL;

    ContentTab *tab = GetCurrentContentTab();
    if (tab) {
        html_resource = qobject_cast<HTMLResource *>(tab->GetLoadedResource());
        opf_resource = qobject_cast<OPFResource *>(tab->GetLoadedResource());
    }

    // get currenttext position if xhtml file is currently being edited
    int filepos = -1;
    if (html_resource) filepos = tab->GetCursorPosition();

    SettingsStore ss;
    QString XEditorPath = ss.externalXEditorPath();
    if (XEditorPath.isEmpty()) {
        ShowMessageOnStatusBar(tr("No External Xhtml Editor has been specified:  See Preferences"));
        return;
    }

    // make sure XEditor Path actually exists
    QFileInfo xeditorinfo(XEditorPath);
    if (!xeditorinfo.exists()) {
        ShowMessageOnStatusBar(tr("Specified External Xhtml Editor path does not exist"));
        return;
    }

    //bool isPageEdit = ss.externalXEditorPath().contains("pageedit", Qt::CaseInsensitive);
    bool isPageEdit = xeditorinfo.baseName().toLower().startsWith("pageedit");
    // qDebug() << "External editor is PageEdit: " << isPageEdit;

    if (isPageEdit) {
        if (!html_resource && !opf_resource) {
            ShowMessageOnStatusBar(tr("PageEdit XHtml Editor works only on Html/OPF Resources"));
            return;
        }
    } else {
        // PageEdit isn't being used, so only an open html resource will work
        if (!html_resource ) {
            ShowMessageOnStatusBar(tr("External XHtml Editor works only on Html Resources"));
            return;
        }
    }

    Resource * resource;

    if (isPageEdit) {
        resource = m_Book->GetOPF();

        // an OPF Resource could be used to access every xhtml file in the spine
        // including the nav no matter if present in the spine or not
        // so save all of these resources to disk and set a fswatcher on them
        QList<Resource *> all_resources = m_Book->GetFolderKeeper()->GetResourceList();
        QList<Resource*> spine_resources = m_Book->GetOPF()->GetSpineOrderResources(all_resources);

        int spinenum = 0;

        // first suspend file watching and then save all of these to disk
        // AND while doing so record where in the spine any current html tab might be
        m_Book->GetFolderKeeper()->SuspendWatchingResources();
        resource->SaveToDisk();
        int i = 0;
        foreach(Resource * spineres, spine_resources) {
            HTMLResource* xhtmlres = qobject_cast<HTMLResource *>(spineres);
            if (xhtmlres) {
                spineres->SaveToDisk();
            }
            if (html_resource && (html_resource == xhtmlres)) spinenum = i;
            i++;
        }
        m_Book->GetFolderKeeper()->ResumeWatchingResources();
        // after re-enabling file watching, add all of these to list of files to be watched
        foreach(Resource * spineres, spine_resources) {
            HTMLResource* xhtmlres = qobject_cast<HTMLResource *>(spineres);
            if (xhtmlres) {
                m_Book->GetFolderKeeper()->WatchResourceFile(spineres);
            }
        }

        if (OpenExternally::openFileWithXEditor(resource->GetFullPath(), XEditorPath, spinenum, filepos)) {
            m_Book->GetFolderKeeper()->WatchResourceFile(resource);
            ShowMessageOnStatusBar(tr("Executing PageEdit Xhtml Editor"));
            return;
        }

    } else {
        // Not PageEdit. Load single xhtml resource
        resource = qobject_cast<Resource *>(html_resource);
        m_Book->GetFolderKeeper()->SuspendWatchingResources();
        resource->SaveToDisk();
        m_Book->GetFolderKeeper()->ResumeWatchingResources();

        if (OpenExternally::openFile(resource->GetFullPath(), XEditorPath)) {
            m_Book->GetFolderKeeper()->WatchResourceFile(resource);
            ShowMessageOnStatusBar(tr("Executing External Xhtml Editor"));
            return;
        }
    }
    ShowMessageOnStatusBar(tr("Failed to Launch External Xhtml Editor"));
}

bool MainWindow::ExecutePluginByName(const QString &plugin_name, bool wait_for_completion,
                                     PluginLogging::Origin origin,
                                     QString *plugin_type, int *validation_error_count,
                                     QString *error)
{
    SettingsStore settings;
    Plugin plugin;
    const auto lease = PluginDB::instance().pluginForRun(plugin_name, &plugin, error);
    if (!lease) return false;
    const QString declared_mode = plugin.get_declared_runtime() == Plugin::LiveRuntime
        ? QStringLiteral("live") : QStringLiteral("legacy");
    const QString runtime_mode = settings.pluginRuntimeModes().value(plugin_name, declared_mode);
    if (runtime_mode == QStringLiteral("live")) {
        if (wait_for_completion) {
            QString status;
            return m_PluginSessionManager->RunPluginAndWait(
                plugin, &status, plugin_type, validation_error_count, error);
        }
        return m_PluginSessionManager->StartPlugin(plugin, error, origin);
    }

    PluginRunner runner(m_TabManager, this);
    runner.setLogOrigin(origin);
    runner.exec(plugin_name);
    if (plugin_type) *plugin_type = runner.getPluginType();
    if (validation_error_count) *validation_error_count = runner.getValidationErrorCount();
    return !wait_for_completion || runner.getResult() == QStringLiteral("success");
}

void MainWindow::runPlugin(QAction *action)
{
    QString pname = action->text();
#if !defined(Q_OS_WIN32) && !defined(Q_OS_MAC)
    // Workaround for a bug in the KDE Qt5 plugin that injects accelerator shortcuts
    // into QAction->text(). So return the toolTip() text in those cases where it
    // differs from text(). Everybody else uses text().
    // https://bugs.kde.org/show_bug.cgi?format=multiple&id=345023
    QString altname = action->toolTip();
    if (pname != altname && !altname.isEmpty()) {
        pname = altname;
    }
#endif
    QString error;
    if (!ExecutePluginByName(pname, false, PluginLogging::Origin::Menu, nullptr, nullptr, &error)) {
        Utility::DisplayStdErrorDialog(error.isEmpty() ? tr("Unable to start plugin.") : error);
    }
}

QList<Resource*>  MainWindow::GetBookBrowserSelectedResources() {
    return m_BookBrowser->AllSelectedResources();
}

void MainWindow::SelectResources(QList<Resource *> resources)
{
    return m_BookBrowser->SelectResources(resources);
}


QList <Resource *> MainWindow::GetValidSelectedHTMLResources()
{
    return m_BookBrowser->ValidSelectedHTMLResources();
}


QList <Resource *> MainWindow::GetValidSelectedCSSResources()
{
    return m_BookBrowser->ValidSelectedCSSResources();
}


QList <Resource *> MainWindow::GetValidSelectedSVGResources()
{
    return m_BookBrowser->ValidSelectedSVGResources();
}


QList <Resource *> MainWindow::GetValidSelectedJSResources()
{
    return m_BookBrowser->ValidSelectedJSResources();
}


QList <Resource *> MainWindow::GetValidSelectedMiscXMLResources()
{
    return m_BookBrowser->ValidSelectedMiscXMLResources();
}


QList <Resource*> MainWindow::GetTabbedHTMLResources()
{
    return m_TabManager->GetTabResourcesOfType(Resource::HTMLResourceType);
}


QList <Resource*> MainWindow::GetTabbedCSSResources()
{
    return m_TabManager->GetTabResourcesOfType(Resource::CSSResourceType);
}


QList <Resource *> MainWindow::GetAllHTMLResources()
{
    return m_BookBrowser->AllHTMLResources();
}


QList <Resource *> MainWindow::GetAllCSSResources()
{
    return m_BookBrowser->AllCSSResources();
}


QString MainWindow::GetOPFMetadataXML()
{
    return m_Book->GetOPF()->GetMetadataXML();
}


QList <Resource *> MainWindow::GetOPFResource()
{
    QList<Resource *> resources;
    Resource * resource = m_Book->GetOPF();
    resources << resource;
    return resources;
}


QList <Resource *> MainWindow::GetNCXResource()
{
    QList<Resource *> resources;
    Resource * resource = m_Book->GetNCX();
    /* need not exist */
    if (resource) resources << resource;
    return resources;
}


QSharedPointer<Book> MainWindow::GetCurrentBook()
{
    return m_Book;
}


BookBrowser *MainWindow::GetBookBrowser()
{
    return m_BookBrowser;
}


ContentTab *MainWindow::GetCurrentContentTab()
{
    return m_TabManager->GetCurrentContentTab();
}

FlowTab *MainWindow::GetCurrentFlowTab()
{
    return qobject_cast<FlowTab *>(GetCurrentContentTab());
}

QString MainWindow::GetCurrentFilePath()
{
    return m_CurrentFilePath;
}

void MainWindow::ResetLinkOrStyleBookmark()
{
    ResetLocationBookmark(m_LinkOrStyleBookmark);
}

void MainWindow::ResetLocationBookmark(MainWindow::LocationBookmark *locationBookmark)
{
    locationBookmark->bookpath.clear();
    ui.actionGoBackFromLinkOrStyle->setEnabled(false);
}

void MainWindow::GoBackFromLinkOrStyle()
{
    GoToBookmark(m_LinkOrStyleBookmark);
    UpdateBrowserSelectionToTab();
}

void MainWindow::GoToBookmark(MainWindow::LocationBookmark *locationBookmark)
{
    if (locationBookmark->bookpath.isEmpty()) {
        return;
    }

    try {
        Resource *resource = m_Book->GetFolderKeeper()->GetResourceByBookPath(locationBookmark->bookpath);
        OpenResource(resource, -1, locationBookmark->cv_cursor_position, locationBookmark->bv_caret_location_update);
        ShowMessageOnStatusBar();
    } catch (ResourceDoesNotExist&) {
        // Nothing. Old file must have been deleted.
        ShowMessageOnStatusBar(tr("Navigation cancelled as location no longer exists."));
        ResetLocationBookmark(locationBookmark);
    }
}

void MainWindow::GoToPreviewLocation()
{
    DBG qDebug() << "In MainWindow: GoToPreviewLocation";
    FlowTab *flow_tab = GetCurrentFlowTab();
    if (flow_tab && flow_tab->GetLoadedResource()->Type() == Resource::HTMLResourceType) {
        flow_tab->GoToCaretLocation(m_PreviewWindow->GetCaretLocation());
    }
}

void MainWindow::BookmarkLocation()
{
    BookmarkLinkOrStyleLocation();
    ShowMessageOnStatusBar(tr("Location bookmarked."));
}

void MainWindow::BookmarkLinkOrStyleLocation()
{
    ResetLinkOrStyleBookmark();
    ContentTab *tab = GetCurrentContentTab();

    if (tab == NULL) {
        return;
    }

    Resource *current_resource = tab->GetLoadedResource();
    m_LinkOrStyleBookmark->bookpath = current_resource->GetRelativePath();
    m_LinkOrStyleBookmark->cv_cursor_position = tab->GetCursorPosition();
    m_LinkOrStyleBookmark->bv_caret_location_update = tab->GetCaretLocationUpdate();
    ui.actionGoBackFromLinkOrStyle->setEnabled(!m_LinkOrStyleBookmark->bookpath.isEmpty());
}

void MainWindow::ScrollCVToFragment(const QString &fragment)
{
    ContentTab *tab = GetCurrentContentTab();
    if (tab != NULL) {
        HTMLResource * html_resource = qobject_cast<HTMLResource *>(tab->GetLoadedResource());
        if (html_resource) {
            FlowTab *flow_tab = qobject_cast<FlowTab *>(tab);
            if (flow_tab) {
                if (fragment.isEmpty()) {
                    flow_tab->ScrollToLine(1);
                } else {
                    flow_tab->ScrollToFragment(fragment);
                }
            }
        }
    }
}

void MainWindow::OpenUrl(const QUrl &url)
{
    if (url.isEmpty()) {
        return;
    }

    BookmarkLinkOrStyleLocation();

    // note: TabManager generates book: urls and PreviewWindow generates file: urls
    if (url.scheme() == "book" || url.scheme() == "file" || url.scheme() == "sigil") {
        Resource *resource = m_BookBrowser->GetUrlResource(url);

        if (resource == NULL) {
            ResetLinkOrStyleBookmark();
            return;
        }

        int line = -1;

        if (url.fragment().isEmpty()) {
            ;
            // If empty fragment force view to top of page
            line = 1;
        }

        OpenResource(resource, line, -1, QString(), url.fragment());
    } else {
        QMessageBox::StandardButton button_pressed;
        button_pressed = Utility::warning(this, APP_DISPLAY_NAME, tr("Are you sure you want to open this external link?\n\n%1").arg(url.toString()), QMessageBox::Ok | QMessageBox::Cancel);

        if (button_pressed == QMessageBox::Ok) {
            QDesktopServices::openUrl(url);
        }
    }
}

void MainWindow::OpenResource(Resource *resource,
                              int line_to_scroll_to,
                              int position_to_scroll_to,
                              const QString &caret_location_to_scroll_to,
                              const QUrl &fragment,
                              bool precede_current_tab)
{
    m_TabManager->OpenResource(resource, line_to_scroll_to, position_to_scroll_to, caret_location_to_scroll_to,
                              fragment, precede_current_tab);
}

void MainWindow::OpenResourceInOtherGroup(Resource *resource)
{
    if (m_TabManager && resource) {
        m_TabManager->OpenResourceInOtherGroup(resource);
    }
}

void MainWindow::OpenStylesheetInFloatingWindow(CSSResource *resource)
{
    if (CSSTab *tab = m_FloatingStylesheetTabs.value(resource)) {
        tab->window()->show();
        tab->window()->raise();
        tab->window()->activateWindow();
        tab->setFocus();
        return;
    }

    auto *window = new QDialog(this, Qt::Tool | Qt::WindowCloseButtonHint);
    window->setObjectName(QStringLiteral("floatingStylesheetEditor"));
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle(resource->ShortPathName());
    window->setSizeGripEnabled(true);
    window->addAction(ui.actionSave);

    auto *tab = new CSSTab(resource, -1, -1, window);
    m_FloatingStylesheetTabs.insert(resource, tab);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, window);
    buttons->button(QDialogButtonBox::Close)->setAutoDefault(false);
    auto *layout = new QVBoxLayout(window);
    layout->addWidget(tab, 1);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::rejected, window, &QDialog::reject);
    connect(tab, &ContentTab::DeleteMe, window, &QDialog::reject);
    connect(tab, &ContentTab::TabRenamed, window, [tab, window]() {
        window->setWindowTitle(tab->GetShortPathName());
    });
    connect(tab, &ContentTab::MarkSelectionRequest, tab, &TextTab::MarkSelection);
    connect(tab, &ContentTab::ClearMarkedTextRequest, tab, &TextTab::ClearMarkedText);
    connect(tab, &ContentTab::ContentChanged, m_Book.data(), &Book::RefreshModifiedFromTextDocuments,
            Qt::QueuedConnection);
    connect(tab, &ContentTab::ContentChanged, this, &MainWindow::UpdatePreviewRequest);

    // Preview also reads stylesheets brought in through CSS @import from disk.
    const auto diskUpdate = connect(resource, &Resource::ResourceUpdatedOnDisk, this, [this]() {
        m_PreviewWindow->setCacheClearNeeded();
        if (!m_IsClosing) UpdatePreviewRequest();
    });
    connect(window, &QDialog::finished, this, [this, resource, tab, diskUpdate]() {
        m_FloatingStylesheetTabs.remove(resource);
        tab->SaveTabContent();
        disconnect(diskUpdate);
    });

    window->resize(560, 440);
    window->show();
    tab->setFocus();
}

void MainWindow::CloseFloatingStylesheetWindows()
{
    for (CSSTab *tab : m_FloatingStylesheetTabs.values()) {
        tab->window()->close();
    }
}

void MainWindow::SaveFloatingStylesheets()
{
    for (CSSTab *tab : std::as_const(m_FloatingStylesheetTabs)) {
        if (tab->IsModified()) {
            tab->SaveTabContent();
        }
    }
}

void MainWindow::OpenResourceAndWaitUntilLoaded(Resource *resource,
        int line_to_scroll_to,
        int position_to_scroll_to,
        const QString &caret_location_to_scroll_to,
        const QUrl &fragment,
        bool precede_current_tab)
{
    if (!resource) return;
    OpenResource(resource, line_to_scroll_to, position_to_scroll_to, caret_location_to_scroll_to, fragment, precede_current_tab);
    const QPointer<ContentTab> tab(GetCurrentContentTab());
    if (tab && !tab->GetResourceWasDeleted() && !tab->IsLoadingFinished()) {
        QEventLoop loading;
        QTimer poll;
        connect(&poll, &QTimer::timeout, &loading, [&] {
            if (!tab || tab->GetResourceWasDeleted() || tab->IsLoadingFinished()) loading.quit();
        });
        connect(tab, &QObject::destroyed, &loading, &QEventLoop::quit);
        poll.start(20);
        QTimer::singleShot(10000, &loading, &QEventLoop::quit);
        loading.exec(QEventLoop::ExcludeUserInputEvents);
    }
}

void MainWindow::ResourceUpdatedFromDisk(Resource *resource)
{
    SettingsStore ss;
    QString message = QString(tr("File")) + " " + resource->ShortPathName() + " " + tr("was updated") + ".";
    int duration = 10000;
    if (resource->Type() == Resource::HTMLResourceType) {
        HTMLResource *html_resource = qobject_cast<HTMLResource *>(resource);
        if (!m_Book->IsDataOnDiskWellFormed(html_resource)) {
            OpenResource(resource, -1, -1, QString());
            message = QString(tr("Warning")) + ": " + message + " " + tr("The file was NOT well formed and may be corrupted.");
            duration = 20000;
        }
    }
    // we should force a cache clear so that the external file changes appear
    if (m_PreviewWindow) m_PreviewWindow->setCacheClearNeeded();
    ShowMessageOnStatusBar(message, duration);
}

void MainWindow::ShowMessageOnStatusBar(const QString &message,
                                        int millisecond_duration)
{
    // It is only safe to add messages to the status bar on the GUI thread.
    Q_ASSERT(QThread::currentThread() == QCoreApplication::instance()->thread());
    // The MainWindow has to have a status bar initialised
    Q_ASSERT(statusBar());

    if (message.isEmpty()) {
        statusBar()->clearMessage();
    } else {
        if (m_UsingAutomate) m_AutomateLog << message;
        statusBar()->showMessage(message, millisecond_duration);
    }
}

void MainWindow::UpdateLayoutMetricsLabel(const QString &text)
{
    if (!m_lbLayoutMetrics) {
        return;
    }
    m_lbLayoutMetrics->setText(text);
    m_lbLayoutMetrics->setToolTip(text.isEmpty() ? QString() :
        text + QStringLiteral("\n")
            + tr("Computed Preview values. MBS/MBE are block margins; PBS/PBE are block padding."));
    m_lbLayoutMetrics->setVisible(!text.isEmpty());
}

void MainWindow::ShowLastOpenFileWarnings()
{
    if (m_inShowLastOpenWarnings) return;
    m_inShowLastOpenWarnings = true;
    const auto errors = std::exchange(m_LastOpenFileErrors, {});
    const auto warnings = std::exchange(m_LastOpenFileWarnings, {});
    const Qt::WindowStates displayMode = windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen);
    for (const auto &error : errors) {
        Utility::DisplayStdErrorDialog(error.first, error.second, this, Qt::WindowModal);
    }
    if (!warnings.isEmpty()) {
        foreach(QString info, warnings) {
            QString msg;
            QString details;
            if (!info.isEmpty()) {
                if (info.contains(QChar(31))) {
                    QStringList warning = info.split(QChar(31), Qt::KeepEmptyParts);
                    msg = warning[0];
                    details = warning[1];
                } else {
                    msg = info;
                    details = "";
                }
                Utility::DisplayStdWarningDialog(
                "<p><b>" %
                tr("Warning: ") % msg %
                "</b><p>", details, this, Qt::WindowModal);
            }
        }
    }
    if (displayMode && !(windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen))) {
        setWindowState(windowState() | displayMode);
    }
    m_inShowLastOpenWarnings = false;
}

void MainWindow::ReportOpenFileError(const QString &message, const QString &details)
{
    m_LastOpenFileErrors.append({message, details});
    if (!m_IsInitialLoad) ShowLastOpenFileWarnings();
}

namespace
{

class SideDockResizeLimiter final : public QObject
{
public:
    explicit SideDockResizeLimiter(QMainWindow* window) : QObject(window), m_Window(window)
    {
        window->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (m_Forwarding) return false;
        switch (event->type()) {
        case QEvent::MouseButtonPress:
            beginDrag(*static_cast<QMouseEvent*>(event));
            break;
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease:
            if (m_Side != Qt::NoDockWidgetArea) return limitDrag(*static_cast<QMouseEvent*>(event));
            break;
        case QEvent::UngrabMouse:
        case QEvent::WindowDeactivate:
            m_Side = Qt::NoDockWidgetArea;
            break;
        default:
            break;
        }
        return false;
    }

private:
    void beginDrag(const QMouseEvent& mouse)
    {
        m_Side = Qt::NoDockWidgetArea;
        QWidget* editor = m_Window->centralWidget();
        if (mouse.button() != Qt::LeftButton || !editor) return;

        const QRect column = editor->geometry();
        const QPointF pos = mouse.position();
        if (pos.y() < column.top() || pos.y() > column.bottom()) return;

        const int gap = m_Window->style()->pixelMetric(QStyle::PM_DockWidgetSeparatorExtent, nullptr, m_Window);
        const int right = column.right() + 1;
        const int minimumWidth = editor->minimumSizeHint().expandedTo(editor->minimumSize()).width();
        const int available = qMax(0, column.width() - minimumWidth);
        if (pos.x() >= column.left() - gap && pos.x() < column.left()) {
            m_Side = Qt::LeftDockWidgetArea;
            m_Limit = pos.x() + available;
        } else if (pos.x() >= right && pos.x() < right + gap) {
            m_Side = Qt::RightDockWidgetArea;
            m_Limit = pos.x() - available;
        }
    }

    bool limitDrag(const QMouseEvent& mouse)
    {
        const bool releasing = mouse.button() == Qt::LeftButton;
        if (!releasing && !mouse.buttons().testFlag(Qt::LeftButton)) {
            m_Side = Qt::NoDockWidgetArea;
            return false;
        }

        // Once the editor reaches its minimum width, Qt would take space from
        // the opposite dock. Limit the drag while letting Qt move the separator.
        const qreal x = mouse.position().x();
        const qreal bounded = m_Side == Qt::LeftDockWidgetArea ? qMin(x, m_Limit) : qMax(x, m_Limit);
        if (releasing) m_Side = Qt::NoDockWidgetArea;
        if (bounded == x) return false;

        const QPointF delta(bounded - x, 0);
        QMouseEvent limited(mouse.type(), mouse.position() + delta, mouse.scenePosition() + delta,
                            mouse.globalPosition() + delta, mouse.button(), mouse.buttons(),
                            mouse.modifiers(), mouse.pointingDevice());
        limited.setTimestamp(mouse.timestamp());
        const QScopedValueRollback<bool> forwarding(m_Forwarding, true);
        QCoreApplication::sendEvent(m_Window, &limited);
        return true;
    }

    QMainWindow* m_Window;
    Qt::DockWidgetArea m_Side = Qt::NoDockWidgetArea;
    qreal m_Limit = 0;
    bool m_Forwarding = false;
};

}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    if (!m_WindowLayoutRestoreScheduled) {
        m_WindowLayoutRestoreScheduled = true;
        // Restore docks after the first show/resize has established the real
        // geometry. Activation events are not guaranteed during startup.
        QTimer::singleShot(0, this, [this]() {
            // Search visibility has already been restored for the selected
            // mode. Resolve its minimum size before fitting the saved docks.
            centralWidget()->layout()->activate();
            layout()->activate();
            if (!m_LastState.isEmpty()) {
                // Qt can fit wide docks to the smaller, temporary client area
                // before Windows delivers the maximized size. Keep the original
                // state for one more resize, only during startup.
                if (!restoreState(m_LastState) || width() >= m_SavedLayoutWidth) {
                    m_LastState.clear();
                } else {
                    QTimer::singleShot(1500, this, [this] { m_LastState.clear(); });
                }
            }
            m_IsInitialLoad = false;
            ShowLastOpenFileWarnings();
        });
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (!GetLocalDroppedFilePaths(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        return;
    }
    QMainWindow::dragEnterEvent(event);
}

void MainWindow::dragMoveEvent(QDragMoveEvent *event)
{
    if (!GetLocalDroppedFilePaths(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        return;
    }
    QMainWindow::dragMoveEvent(event);
}

void MainWindow::dropEvent(QDropEvent *event)
{
    const QStringList filepaths = GetLocalDroppedFilePaths(event->mimeData());
    if (!filepaths.isEmpty()) {
        AddDroppedFiles(filepaths);
        event->acceptProposedAction();
        return;
    }
    QMainWindow::dropEvent(event);
}

void MainWindow::DebugCurrentWidgetSizes()
{
    DWINGEO {
        qDebug() << "visible: " << isVisible();
        qDebug() << "maximized: " << isMaximized();
        qDebug() << "full screen: " << isFullScreen();

        QRect r = geometry();
        qDebug() << "main window: " << r.x() << r.y() << r.width() << r.height();

        r = centralWidget()->geometry();
        qDebug() << "central widget: " << r.x() << r.y() << r.width() << r.height();

        r = m_TabManager->geometry();
        qDebug() << "tab manager: " << r.x() << r.y() << r.width() << r.height();

        r = m_FindReplace->geometry();
        qDebug() << "find replace: " << r.x() << r.y() << r.width() << r.height();
        qDebug() << "find replace visible: " << m_FindReplace->isVisible();
    }
}

void MainWindow::moveEvent(QMoveEvent *event)
{
    DWINGEO DebugCurrentWidgetSizes();
    QMainWindow::moveEvent(event);
}

// AAARRRRGGGGHHHHHHH!  This is invoked during the resize to fullscreen or maximize
// *BEFORE* those WindowStates are actually set!!!!!  The Window size has already been
// maximized or fullscreened but isFullScreen() and isMaximized() still returns FALSE.
// So we can not use it to record last known good sizes of these windows before maximize
// or full screen is done by the user.
// Furthermore this can be invoked more than once for Maximize while it is adjusted in size
// to fit the available geometry

void MainWindow::resizeEvent(QResizeEvent *event)
{
    DWINGEO qDebug() << "old size: " << event->oldSize();
    DWINGEO qDebug() << "new size: " << event->size();
    DWINGEO qDebug() << "primary screen total size: " << qApp->primaryScreen()->geometry();
    DWINGEO qDebug() << "primary screen available size: " << qApp->primaryScreen()->availableGeometry();
    DWINGEO DebugCurrentWidgetSizes();
    QMainWindow::resizeEvent(event);
    if (!m_IsInitialLoad && !m_LastState.isEmpty() && width() >= m_SavedLayoutWidth) {
        QTimer::singleShot(0, this, [this] {
            if (!m_IsClosing && !m_LastState.isEmpty() && width() >= m_SavedLayoutWidth)
                restoreState(std::exchange(m_LastState, QByteArray()));
        });
    }
}


void MainWindow::closeEvent(QCloseEvent *event)
{
    // A non-modal validation prompt still has an automation frame on the stack.
    if (m_UsingAutomate) {
        event->ignore();
        return;
    }
    if (m_TranslationController) m_TranslationController->control({{"action", "stop"}});
    if (m_AgentController && m_AgentController->isRunning()) {
        m_CloseAfterAgentRun = true;
        m_AgentController->stop(SigilAgent::AgentCancellationReason::WindowClosing);
        if (!m_AgentController->isRunning()) FinishAgentUiAction();
        event->ignore();
        return;
    }
    m_IsClosing = true;


    // stop any further UpdatePreview timer actions
    // and prevent UpdatePage from running
    if (m_PreviewTimer.isActive()) {
        m_PreviewTimer.stop();
    }
    disconnect(&m_PreviewTimer, SIGNAL(timeout()), this, SLOT(UpdatePreview()));

    DBG qDebug() << "in close event before maybe save";

#if 0
    bool find_was_open = m_FindReplace->isVisible();
#endif

    // this should be done first to save all geometry
    // extra saves should not be an issue if the window close is abandoned
    WriteSettings();

    if (MaybeSaveDialogSaysProceed()) {

        DBG qDebug() << "in close event after maybe save";
        CloseFloatingStylesheetWindows();

        // Retire widgets here and remove the extracted files in one pass.
        // Application shutdown drains pending cleanup after the last window.
        if (m_Book) m_Book->GetFolderKeeper()->DeferWorkspaceCleanup();

#ifdef Q_OS_MAC
        // since we are closing this window, disconnect signals that might be invoked
        // by a user during closing operations to help prevent segfaults on close
        disconnect(ui.actionNew,           SIGNAL(triggered()), this, SLOT(NewDefault()));
        disconnect(ui.actionNewEpub2,      SIGNAL(triggered()), this, SLOT(NewEpub2()));
        disconnect(ui.actionNewEpub3,      SIGNAL(triggered()), this, SLOT(NewEpub3()));
        disconnect(ui.actionOpen,          SIGNAL(triggered()), this, SLOT(Open()));
        disconnect(ui.actionPreferences,   SIGNAL(triggered()), this, SLOT(PreferencesDialog()));
#endif
        ShowMessageOnStatusBar(tr("%1 is closing...").arg(APP_DISPLAY_NAME));

        KeyboardShortcutManager::instance().removeActionsOf(this);

        // The user may have unsaved search/clip/index/meta entries if dialogs are open.
        // Prompt them to save or discard their changes if any.
        if (m_SearchEditor && m_SearchEditor->isVisible()) {
            m_SearchEditor->ForceClose();
        }

        if (m_ClipEditor && m_ClipEditor->isVisible()) {
            m_ClipEditor->ForceClose();
        }

        if (m_IndexEditor && m_IndexEditor->isVisible()) {
            m_IndexEditor->ForceClose();
        }

        if (m_SpellcheckEditor && m_SpellcheckEditor->isVisible()) {
            m_SpellcheckEditor->ForceClose();
        }

        if ((m_PreviewWindow)  && m_PreviewWindow->isVisible()) {
            DBG qDebug() << "in close event hiding Preview Window";
            m_PreviewWindow->hide();
        }

        event->accept();
    } else {
        event->ignore();
        SetupPreviewTimer();

#if 0
        // WriteSettings closes F&R if open so reopen if needed
        if (find_was_open) {
            QTimer::singleShot(10, this, SLOT(Find()));
        }
#endif
        m_IsClosing = false;
        if (!m_FloatingStylesheetTabs.isEmpty()) UpdatePreviewRequest();
    }
}

// quick and dirty way to map various actions for New()
// we could move these to exist only in the header
void MainWindow::NewDefault() { New("");    }
void MainWindow::NewEpub2()   { New("2.0"); }
void MainWindow::NewEpub3()   { New("3.0"); }

void MainWindow::New(const QString version)
{
    // The nasty IFDEFs are here to enable the multi-document
    // interface on the Mac; Lin and Win just use multiple
    // instances of the Sigil application
#ifndef Q_OS_MAC
    if (MaybeSaveDialogSaysProceed())
#endif
    {
#ifdef Q_OS_MAC
        MainWindow *new_window = new MainWindow("", version);
        new_window->show();
        new_window->activateWindow();
#else
        CreateNewBook(version);
#endif
    }

    ShowMessageOnStatusBar(tr("New file created."));
}


void MainWindow::Open()
{
    // The nasty IFDEFs are here to enable the multi-document
    // interface on the Mac; Lin and Win just use multiple
    // instances of the Sigil application
#ifndef Q_OS_MAC
    if (MaybeSaveDialogSaysProceed())
#endif
    {
        QStringList filters(c_LoadFilters.values());
        filters.removeDuplicates();
        QString filter_string = "";
        foreach(QString filter, filters) {
            filter_string += filter + ";;";
        }
        QString default_filter = c_LoadFilters.value("epub");
        QFileDialog::Options options = Utility::DlgOptions();

        QString filename = QFileDialog::getOpenFileName(this,
                           tr("Open File"),
                           m_LastFolderOpen,
                           filter_string,
                           &default_filter,
                           options
                                                       );

        if (!filename.isEmpty()) {
#ifdef Q_OS_MAC
            MainWindow *new_window = new MainWindow(filename);
            new_window->show();
            new_window->activateWindow();
#else
            LoadFile(filename);
#endif
        }
    }
}


void MainWindow::OpenRecentFile()
{
    // The nasty IFDEFs are here to enable the multi-document
    // interface on the Mac; Lin and Win just use multiple
    // instances of the Sigil application
    QAction *action = qobject_cast<QAction *>(sender());

    if (action != NULL) {
#ifndef Q_OS_MAC

        if (MaybeSaveDialogSaysProceed())
#endif
        {
            // It is possible that the file in the recent file menu no longer exists.
            // Prompt the user asking them if they want to remove it.
            const QString &filename = action->data().toString();

            if (!QFile::exists(filename)) {
                QMessageBox::StandardButton button_pressed;
                const QString &msg = tr("This file no longer exists. Click OK to remove it from the menu.\n%1");
                button_pressed = Utility::warning(this, APP_DISPLAY_NAME,
                                                      msg.arg(filename), QMessageBox::Ok | QMessageBox::Cancel);

                if (button_pressed == QMessageBox::Ok) {
                    s_RecentFiles.removeAll(filename);
                    UpdateRecentFileActions();
                }

                return;
            }

#ifdef Q_OS_MAC
            MainWindow *new_window = new MainWindow(filename);
            new_window->show();
            new_window->activateWindow();

#else
            LoadFile(filename);
#endif
        }
    }
}


bool MainWindow::Save()
{
    if (m_CurrentFilePath.isEmpty()) {
        return SaveAs();
    } else {
        QString extension = QFileInfo(m_CurrentFilePath).suffix().toLower();

        if (!SUPPORTED_SAVE_TYPE.contains(extension)) {
            return SaveAs();
        }

        return SaveFile(m_CurrentFilePath);
    }
}


bool MainWindow::SaveAs()
{
    QStringList filters(c_SaveFilters.values());
    filters.removeDuplicates();
    QString filter_string = "";
    foreach(QString filter, filters) {
        filter_string += filter + ";;";
    }
    QString save_path       = "";
    QString default_filter  = "";

    QString main_title = m_Book->GetOPF()->GetPrimaryBookTitle();
    QString sanitized_title = Utility::CleanFileName(main_title);

    QString proposed_name;
    if ((m_CurrentFileName.isEmpty() || m_CurrentFileName == DEFAULT_FILENAME) && !sanitized_title.isEmpty() && sanitized_title[0] != '[') {
        proposed_name = sanitized_title + ".epub";
    } else {
        proposed_name = QFileInfo(m_CurrentFilePath).fileName();
        if (proposed_name.isEmpty()) {
            proposed_name = (m_CurrentFileName.isEmpty())?DEFAULT_FILENAME:m_CurrentFileName;
        }
    }

    if (m_LastFolderOpen.isEmpty()) {
        m_LastFolderOpen = QDir::homePath();
    }

    // If we can save this file type, then we use the current filename
    if (c_SaveFilters.contains(QFileInfo(m_CurrentFilePath).suffix().toLower())) {
        save_path       = m_LastFolderOpen + "/" + proposed_name;
        default_filter  = c_SaveFilters.value(QFileInfo(m_CurrentFilePath).suffix().toLower());
    }
    // If not, we change the extension to EPUB
    else {
        save_path       = m_LastFolderOpen + "/" + QFileInfo(proposed_name).completeBaseName() + ".epub";
        default_filter  = c_SaveFilters.value("epub");
    }
    QFileDialog::Options options = Utility::DlgOptions();

    QString filename = QFileDialog::getSaveFileName(this,
                       tr("Save File"),
                       save_path,
                       filter_string,
                       &default_filter,
                       options
                                                   );

    // QFileDialog cancelled
    if (filename.isEmpty()) {
        // The only time m_CurrentFilePath should be cleared after the SaveAs dialog is
        // cancelled, is when it's populated with the "untitled.epub" default filename.
        if (m_CurrentFilePath == DEFAULT_FILENAME) {
            m_CurrentFilePath.clear();
        }
        return false;
    }

    QString extension = QFileInfo(filename).suffix().toLower();
    if (extension.isEmpty()) {
        filename += ".epub";
    }


    // Store the folder the user saved to
    m_LastFolderOpen = QFileInfo(filename).absolutePath();
    bool save_result = SaveFile(filename);

    if (!save_result) {
        m_CurrentFilePath.clear();
    } else {
        // Save OK
        m_CurrentFileName = QFileInfo(filename).fileName();
        m_CurrentFilePath = filename;
    }

    return save_result;
}


bool MainWindow::SaveACopy()
{
    if (m_CurrentFilePath.isEmpty()) {
        m_CurrentFilePath = (m_CurrentFileName.isEmpty())?DEFAULT_FILENAME:m_CurrentFileName;
    }

    if (m_SaveACopyFilename.isEmpty()) {
        m_SaveACopyFilename = m_LastFolderOpen + "/" + QFileInfo(m_CurrentFilePath).completeBaseName() + "_copy." + QFileInfo(m_CurrentFilePath).suffix();
    }

    QStringList filters(c_SaveFilters.values());
    filters.removeDuplicates();
    QString filter_string = "*.epub";
    QString default_filter  = "*.epub";
    QFileDialog::Options options = Utility::DlgOptions();

    QString filename = QFileDialog::getSaveFileName(this,
                       tr("Save a Copy"),
                       m_SaveACopyFilename,
                       filter_string,
                       &default_filter,
                       options
                                                   );

    // QFileDialog cancelled
    if (filename.isEmpty()) {
        // The only time m_CurrentFilePath should be cleared after the SaveAs dialog is
        // cancelled, is when it's populated with the "untitled.epub" default filename.
        if (m_CurrentFilePath == DEFAULT_FILENAME) {
            m_CurrentFilePath.clear();
        }
        return false;
    }

    QString extension = QFileInfo(filename).suffix();

    if (extension.isEmpty()) {
        filename += ".epub";
    }

    // Store the filename the user saved to
    m_SaveACopyFilename = filename;
    return SaveFile(filename, false);
}


void MainWindow::CreateEpubLayout()
{
    SettingsStore ss;
    QString version = ss.defaultVersion();

    EmptyLayout edesign(version, this);
    edesign.exec();

    QStringList bookpaths = edesign.GetBookPaths();
    if (bookpaths.isEmpty()) {
        ShowMessageOnStatusBar(tr("Epub layout discarded."));
        return;
    }

    if (MaybeSaveDialogSaysProceed()) {
        CreateNewBook(version, bookpaths);
    }
    ShowMessageOnStatusBar(tr("New epub created."));
}


void MainWindow::Exit()
{
    DBG qDebug() << "In Exit";
    qApp->closeAllWindows();
#ifdef Q_OS_MAC
    MainWindow *mw;
    foreach (QWidget *w, qApp->topLevelWidgets()) {
        mw = qobject_cast<MainWindow *>(w);
        if (mw && !mw->isHidden()) {
            return;
        }
    }
    qApp->quit();
#endif
}

void MainWindow::Find()
{
    SaveTabData();
    const bool was_maximized = isMaximized();
    const bool was_fullscreen = isFullScreen();
    //--------- modified: FindReplacePlus ---------
    //m_FindReplace->SetUpFindText();
    //m_FindReplace->show();
    if (m_findReplaceMode == FindReplaceMode::EnhancedMode) {
        m_FindReplacePlus->SetUpFindText();
        m_FindReplacePlus->show();
    }
    else if (m_findReplaceMode == FindReplaceMode::OriginalMode) {
        m_FindReplace->SetUpFindText();
        m_FindReplace->show();
    }
    // Showing the panel can drop a maximized or full-screen window back to a
    // normal frame when its minimum size no longer fits. Put that state back.
    if (was_fullscreen && !isFullScreen()) showFullScreen();
    else if (was_maximized && !isMaximized()) showMaximized();

    //---------------------------------------------
}

void MainWindow::GoToLine()
{
    ContentTab *tab = GetCurrentContentTab();

    if (tab == NULL) {
        return;
    }

    int line = QInputDialog::getInt(this, tr("Go To Line"), tr("Line #"), -1, 1);

    if (line >= 1) {
        OpenResource(tab->GetLoadedResource(), line, -1, QString());
    }
}

void MainWindow::ViewImageDialog(const QUrl &url)
{
    if (url.scheme() != "book") return;

    // non-modal dialog
    m_ViewImage->show();
    m_ViewImage->raise();
    m_ViewImage->activateWindow();

    QString image_bookpath = url.path().remove(0,1);
    try {
        Resource *resource = m_Book->GetFolderKeeper()->GetResourceByBookPath(image_bookpath);
        if (resource->Type() == Resource::ImageResourceType || resource->Type() == Resource::SVGResourceType) {
            m_ViewImage->ShowImage(resource->GetFullPath());
        }
    } catch (ResourceDoesNotExist&) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("Image does not exist: ") + image_bookpath);
    }
}

void MainWindow::GoToLinkedStyleDefinition(const QString &element_name, const QString &style_class_name)
{
    // Invoked via a signal when the user has requested to navigate to a
    // style definition and none was found in the inline styles, so look
    // at the linked resources for this tab instead.
    ContentTab *tab = GetCurrentContentTab();

    if (tab == NULL) {
        return;
    }

    Resource *current_resource = tab->GetLoadedResource();

    if (current_resource->Type() == Resource::HTMLResourceType) {
        BookmarkLinkOrStyleLocation();
        // Look in the linked stylesheets for a match
        QList<Resource *> css_resources = m_BookBrowser->AllCSSResources();
        QStringList stylesheets = GetStylesheetsAlreadyLinked(current_resource);
        bool found_match = false;
        CSSResource *first_css_resource = 0;
        foreach(QString bookpath, stylesheets) {
            Resource * resource = m_Book->GetFolderKeeper()->GetResourceByBookPath(bookpath);
            CSSResource *css_resource = qobject_cast<CSSResource*>( resource );
            if (!first_css_resource) {
                first_css_resource = css_resource;
            }
            if (css_resource) {
                CSSInfo css_info(css_resource->GetText());
                CSSInfo::CSSSelector *selector = css_info.getCSSSelectorForElementClass(element_name, style_class_name);

                // All of this is actually handled in CSSInfo and is NOT needed here

                // If we fail to find a matching element.class, search again with just the class
                // if (!style_class_name.isEmpty() && !selector) {
                //    selector = css_info.getCSSSelectorForElementClass("", style_class_name);
                // }
                //
                // If we fail to find a matching selector search again with just the element
                // if (style_class_name.isEmpty() && !selector) {
                //     selector = css_info.getCSSSelectorForElementClass(element_name, "");
                // }

                if (selector) {
                    m_TabManager->OpenResource(css_resource, -1, selector->pos);
                    found_match = true;
                    break;
                }
            }
        }
        // if nothing found try one last time looking in selectors with combinators for a close match
        if (!found_match) {
            QString sel1 = element_name + "." + style_class_name + " ";
            QString sel2 = "." + style_class_name + " ";
            foreach(QString bookpath, stylesheets) {
                Resource * resource = m_Book->GetFolderKeeper()->GetResourceByBookPath(bookpath);
                CSSResource *css_resource = qobject_cast<CSSResource*>( resource );
                if (css_resource) {
                    CSSInfo css_info(css_resource->GetText());
                    QList<CSSInfo::CSSSelector*> combinators = css_info.getAllSelectorsWithCombinators();
                    foreach(CSSInfo::CSSSelector* selector, combinators) {
                        QString asel = selector->text;
                        if (asel.startsWith(sel1) || asel.startsWith(sel2)) {
                            m_TabManager->OpenResource(css_resource, -1, selector->pos);
                            found_match = true;
                            break;
                        }
                    }
                }
            }
        }
        if (!found_match) {
            QString display_name;

            if (style_class_name.isEmpty()) {
                display_name = element_name;
            } else {
                display_name = QString("\".%1\" " + tr("or") + " \"%2.%1\"").arg(style_class_name).arg(element_name);
            }

            // Open the first linked stylesheet if any
            if (first_css_resource) {
                OpenResource(first_css_resource, 1);
            }

            ShowMessageOnStatusBar(QString(tr("No CSS styles named") +  " " + display_name + " " + tr("found, or stylesheet not linked.")), 7000);

        }
    }
}


void MainWindow::ZoomIn()
{
    ZoomByStep(true);
}


void MainWindow::ZoomOut()
{
    ZoomByStep(false);
}


void MainWindow::ZoomReset()
{
    ZoomByFactor(ZOOM_NORMAL);
}


void MainWindow::IndexEditorDialog(IndexEditorModel::indexEntry *index_entry)
{
    SaveTabData();
    // non-modal dialog
    m_IndexEditor->show();
    m_IndexEditor->raise();
    m_IndexEditor->activateWindow();

    if (index_entry) {
        m_IndexEditor->AddEntry(false, index_entry, false);
    }
}

void MainWindow::SpellcheckEditorDialog()
{
    SaveTabData();
    // non-modal dialog
    m_SpellcheckEditor->show();
    m_SpellcheckEditor->raise();
    m_SpellcheckEditor->activateWindow();
}


void MainWindow::clearMemoryCaches()
{
    // the equivalent in QtWebEngine does not really exist
    // the closest thing is page()->profile() which gets you the QWebEngineProfile
    // You can then use on a page by page basis:

    //      clearHttpCache()
    //      clearVisitedLinks()

    //      setHttpCacheMaximumSize() in bytes but 0 means "auto"
    //      httpCacheMaximumSize()

    //      setHttpCacheType() (MemoryHtttpCache, DiskHttpCache, NoCache)
    //      httpCacheType()

    //      setCachPath()
    //      cachePath()
}


bool MainWindow::ProceedWithUndefinedUrlFragments()
{
    std::tuple<bool, QString, QString> result = m_Book->HasUndefinedURLFragments();
    if (std::get<0>(result)) {
        QMessageBox::StandardButton button_pressed;
        const QString &msg = tr("<html><p>The href <b>%1</b> found in <b>%2</b> does not exist (and there may be more)."
                                " Splitting or merging under these conditions can result in broken links.</p>"
                                "<p>Do you still wish to continue?</p></html>");

        button_pressed = Utility::warning(this, APP_DISPLAY_NAME,
                                msg.arg(std::get<1>(result), std::get<2>(result)),
                                QMessageBox::Yes | QMessageBox::No);
        if (button_pressed != QMessageBox::Yes) {
            return false;
        }
        return true;
    }
    return true;
}


void MainWindow::AddDroppedFiles(const QStringList& filepaths)
{
    if (filepaths.isEmpty()) {
        return;
    }

    QStringList kfx_paths;
    QStringList other_paths;
    foreach(const QString& filepath, filepaths) {
        if (BuiltinPlugins::KfxImportProtocol::isKfxPath(filepath)) {
            kfx_paths << filepath;
        } else {
            other_paths << filepath;
        }
    }

    if (!kfx_paths.isEmpty()) {
        QMessageBox msgbox(this);
        msgbox.setIcon(QMessageBox::Question);
        msgbox.setWindowTitle(APP_DISPLAY_NAME);
        msgbox.setText(kfx_paths.count() == 1
                           ? tr("The dropped file is a KFX book.")
                           : tr("The dropped files include %1 KFX books.").arg(kfx_paths.count()));
        msgbox.setInformativeText(
            tr("Only DRM-free KFX files can be converted; DRM-protected files are rejected. "
               "Convert the KFX book(s) to EPUB and open each result in a new window?"));
        QCheckBox* normalize_checkbox = new QCheckBox(
            tr("Also normalize EPUB structure after conversion"), &msgbox);
        normalize_checkbox->setToolTip(
            tr("Repair OPF and link-case issues, then move resources to Sigil's standard folders."));
        normalize_checkbox->setChecked(false);
        msgbox.setCheckBox(normalize_checkbox);
        QPushButton* convert_button = msgbox.addButton(
            kfx_paths.count() == 1 ? tr("Convert and Open") : tr("Convert and Open All"),
            QMessageBox::AcceptRole);
        msgbox.addButton(QMessageBox::Cancel);
        msgbox.setDefaultButton(convert_button);
        msgbox.setMinimumSize(680, 240);
        msgbox.exec();
        if (msgbox.clickedButton() == convert_button) {
            const bool normalize_structure = normalize_checkbox->isChecked();
            foreach(const QString& filepath, kfx_paths) {
                ConvertKfxFile(filepath, true, normalize_structure);
            }
        }
    }

    if (other_paths.isEmpty()) {
        return;
    }

    if (AreAllDroppedFilesEpub(other_paths)) {
        QMessageBox msgbox(this);
        msgbox.setIcon(QMessageBox::Question);
        msgbox.setWindowTitle(APP_DISPLAY_NAME);
        msgbox.setText(other_paths.count() == 1 ?
                       tr("The dropped file is an EPUB.") :
                       tr("The dropped files are EPUB files."));
        msgbox.setInformativeText(other_paths.count() == 1 ?
                                  tr("Do you want to add it to the current book, or open it for editing in a new window?\n\n%1")
                                  .arg(QDir::toNativeSeparators(other_paths.at(0))) :
                                  tr("Do you want to add them to the current book, or open them for editing in new windows?\n\n%1")
                                  .arg(QDir::toNativeSeparators(other_paths.join("\n"))));
        QPushButton *add_button = msgbox.addButton(tr("Add to Current Book"), QMessageBox::AcceptRole);
        QPushButton *open_button = msgbox.addButton(other_paths.count() == 1 ?
                                                    tr("Open in New Window") :
                                                    tr("Open in New Windows"),
                                                    QMessageBox::ActionRole);
        msgbox.addButton(QMessageBox::Cancel);
        msgbox.setDefaultButton(open_button);
        msgbox.exec();

        if (msgbox.clickedButton() == open_button) {
            MainWindow *last_window = nullptr;
            foreach(const QString &filepath, other_paths) {
                MainWindow *new_window = new MainWindow(filepath);
                new_window->show();
                last_window = new_window;
            }
            if (last_window) {
                last_window->activateWindow();
            }
            return;
        }
        if (msgbox.clickedButton() != add_button) {
            return;
        }
    }

    QStringList added_book_paths = m_BookBrowser->AddExisting(false, false, other_paths);
    if (!added_book_paths.isEmpty()) {
        m_BookBrowser->Refresh();
        m_Book->SetModified();
        ShowMessageOnStatusBar(tr("Dropped files added."));
    }
}


bool MainWindow::AddCover()
{
    if (!EnsureNavigationDocument()) return false;
    QString version = m_Book->GetOPF()->GetEpubVersion();

    // Get the image to use.
    QStringList selected_files;
    // Get just images, not svg files.
    QList<Resource *> image_resources = m_Book->GetFolderKeeper()->GetResourceListByType(Resource::ImageResourceType);
    QString title = tr("Add Cover");
    // SelectFiles returns the bookpaths of all selected resources
    SelectFiles select_files(title, image_resources, m_LastInsertedFile, this);

    if (select_files.exec() == QDialog::Accepted) {
        if (select_files.IsInsertFromDisk()) {
            // m_BookBrowser->AddExisting returns the full file paths
            QStringList added_book_paths = m_BookBrowser->AddExisting(false, true);
            foreach(QString bookpath, added_book_paths) {
                selected_files.append(bookpath);
            }
        } else {
            selected_files = select_files.SelectedImages();
        }
    }
    if (selected_files.count() == 0) {
        return false;
    }
    QString image_bookpath = selected_files.first();

    QApplication::setOverrideCursor(Qt::WaitCursor);

    // -------------------------- modified: Optimize the efficency of setting Cover Page -------------------------------
    /*
    // Find existing cover HTML file if there is one.
    // First collect information on semantic codes already set to find existing html cover
    QHash<QString, QStringList> semantic_code_info;
    if (version.startsWith('3')) {
        NavProcessor navproc(m_Book->GetConstOPF()->GetNavResource());
        semantic_code_info = navproc.GetLandmarkCodeForPaths();
    } else {
        semantic_code_info = m_Book->GetOPF()->GetSemanticCodeForPaths();
    }

    HTMLResource *html_cover_resource = NULL;
    QList<Resource *> resources = GetAllHTMLResources();

    foreach(Resource * resource, resources) {
        HTMLResource *html_resource = qobject_cast<HTMLResource *>(resource);
        if (html_resource) {
            // Check if this is an existing cover file.
            QStringList semcodes = semantic_code_info.value(html_resource->GetRelativePath(), QStringList() << "");
            if (semcodes.contains("cover")) {
                html_cover_resource = html_resource;
            } else if (html_resource->Filename().toLower() == HTML_COVER_FILENAME && html_cover_resource == NULL) {
                html_cover_resource = html_resource;
            }
        }
    }
    */

    // Find the first HTML file that is setted the semantic "cover"
    OPFResource* m_OPF = m_Book->GetOPF();
    OPFParser p;
    p.parse(m_OPF->GetText());
    QList<GuideEntry> guides = p.m_guide;

    QString cover_href = "";
    if (version.startsWith('2') && !guides.isEmpty()) {
        for (unsigned short i = 0; i < guides.count(); ++i) {
            GuideEntry ref = guides.at(i);
            if (ref.m_type == QString("cover")) {
                cover_href = ref.m_href;
                break;
            }
        }
    }
    else if (version.startsWith('3')) {
        NavProcessor navproc(m_Book->GetConstOPF()->GetNavResource());
        QList<NavLandmarkEntry> landmarks = navproc.GetLandmarks();
        foreach(NavLandmarkEntry landmark, landmarks) {
            if (landmark.etype == QString("cover")) {
                cover_href = landmark.href;
                break;
            }
        }
    }

    if (cover_href == QString("") && HTML_COVER_FILENAME != QString("")) {
        cover_href = HTML_COVER_FILENAME;
    }

    QList<Resource*> resources = GetAllHTMLResources();
    HTMLResource* html_cover_resource = NULL;
    if (cover_href != QString("")) {
        foreach(Resource * resource, resources) {
            HTMLResource* html_resource = qobject_cast<HTMLResource*>(resource);
            if (html_resource->GetRelativePathFromResource(m_Book->GetOPF()) == cover_href) {
                html_cover_resource = html_resource;
                break;
            }
        }
    }
    //-------------------------------------------------------------------------------------------

    if (html_cover_resource != NULL) {
        QString msg = tr("An existing Cover file has been found.");
        if (!ProceedToOverwrite(msg, html_cover_resource->ShortPathName())) {
            html_cover_resource = NULL;
        }
    }

    // Populate the HTML cover file with the necessary text.
    // If a template file exists, use its text for the cover source.
    QString text;
    QString cover_path;
    if (version.startsWith('3')) {
        text = HTML5_COVER_SOURCE;
        cover_path = Utility::DefinePrefsDir() + "/cover-template3.xhtml";
    } else {
        text = HTML_COVER_SOURCE;
        cover_path = Utility::DefinePrefsDir() + "/cover-template2.xhtml";
    }
    if (QFile::exists(cover_path)) {
        text = Utility::ReadUnicodeTextFile(cover_path);
    }

    // Create an HTMLResource for the cover if it doesn't exist.
    if (html_cover_resource == NULL) {
        html_cover_resource = m_Book->CreateHTMLCoverFile(text);
    } else {
        html_cover_resource->SetText(text);
    }

    try {
        Resource *image_resource = m_Book->GetFolderKeeper()->GetResourceByBookPath(image_bookpath);

        // Set cover semantics
        if (version.startsWith('3')) {
            NavProcessor navproc(m_Book->GetOPF()->GetNavResource());
            navproc.AddLandmarkCode(html_cover_resource, "cover", false);
        } else {
            m_Book->GetOPF()->AddGuideSemanticCode(html_cover_resource, "cover", false);
        }
        ImageResource *image_type_resource = qobject_cast<ImageResource *>(image_resource);
        if (image_type_resource) {
            if (!m_Book->GetOPF()->IsCoverImage(image_type_resource)) {
                m_Book->GetOPF()->SetResourceAsCoverImage(image_type_resource);
            }

            // Add the filename and dimensions of the image to the HTML source.
            QString image_relative_path = image_resource->GetRelativePathFromResource(html_cover_resource);
            image_relative_path = Utility::URLEncodePath(image_relative_path);
            QImage img(image_resource->GetFullPath());
            QString text = html_cover_resource->GetText();
            QString width = QString::number(img.width());
            QString height = QString::number(img.height());
            text.replace("SGC_IMAGE_FILENAME", image_relative_path);
            text.replace("SGC_IMAGE_WIDTH", width);
            text.replace("SGC_IMAGE_HEIGHT", height);
            html_cover_resource->SetText(text);

            // Finally, if epub3 update the html resource manifest properties
            if (version.startsWith('3')) {
                QList<Resource*> resources_to_update;
                resources_to_update.append(html_cover_resource);
                m_Book->GetOPF()->UpdateManifestProperties(resources_to_update);
            }
        } else {
            Utility::DisplayStdErrorDialog(tr("Unexpected error. Only image files can be used for the cover."));
            return false;
        }
    } catch (ResourceDoesNotExist&) {
        return false;
        //
    }

    m_BookBrowser->Refresh();
    m_Book->SetModified();
    MainWindow::clearMemoryCaches();
    OpenResourceAndWaitUntilLoaded(html_cover_resource);
    // Reload the tab to ensure it reflects updated image.
    FlowTab *flow_tab = GetCurrentFlowTab();
    if (flow_tab) {
        flow_tab->LoadTabContent();
        flow_tab->ScrollToTop();
    }

    ShowMessageOnStatusBar(tr("Cover added."));
    QApplication::restoreOverrideCursor();
    return true;
}

bool MainWindow::UpdateManifestMediaTypes()
{

    SaveTabData();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_Book->GetFolderKeeper()->SuspendWatchingResources();
    m_Book->SaveAllResourcesToDisk();
    m_Book->GetFolderKeeper()->ResumeWatchingResources();
    QList<Resource*> all_resources = m_Book->GetFolderKeeper()->GetResourceList();
    m_Book->GetOPF()->UpdateManifestMediaTypes(all_resources);
    m_Book->SetModified();
    ShowMessageOnStatusBar(tr("OPF Manifest Mimetypes Updated."));
    QApplication::restoreOverrideCursor();
    return true;
}

bool MainWindow::UpdateManifestProperties()
{
    QString version = m_Book->GetConstOPF()->GetEpubVersion();
    if (!version.startsWith('3')) {
        ShowMessageOnStatusBar(tr("Not Available for epub2."));
        return false;
    }
    SaveTabData();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QList<Resource *> resources = GetAllHTMLResources();
    m_Book->GetOPF()->UpdateManifestProperties(resources);
    m_Book->SetModified();
    ShowMessageOnStatusBar(tr("OPF Manifest Properties Updated."));
    QApplication::restoreOverrideCursor();
    return true;
}

bool MainWindow::RemoveNavFromSpine()
{
    QString version = m_Book->GetConstOPF()->GetEpubVersion();
    if (!version.startsWith('3')) {
        ShowMessageOnStatusBar(tr("Not Available for epub2."));
        return false;
    }
    SaveTabData();
    Resource * navrsc = m_Book->GetConstOPF()->GetNavResource();
    if (!navrsc) return false;
    m_Book->GetOPF()->RemoveResourceFromSpine(navrsc);
    ShowMessageOnStatusBar(tr("Nav removed from OPF Spine."));
    m_BookBrowser->BookContentModified();
    m_BookBrowser->Refresh();
    m_Book->SetModified();
    return true;
}

bool MainWindow::AddNavToSpine() { return AddNavToSpine(false); }
bool MainWindow::AddNavToSpineNonLinear() { return AddNavToSpine(true); }

bool MainWindow::AddNavToSpine(bool nonlinear)
{
    QString version = m_Book->GetConstOPF()->GetEpubVersion();
    if (!version.startsWith('3')) {
        ShowMessageOnStatusBar(tr("Not Available for epub2."));
        return false;
    }
    SaveTabData();
    Resource * navrsc = m_Book->GetConstOPF()->GetNavResource();
    if (!navrsc) return false;
    m_Book->GetOPF()->AppendResourceToSpine(navrsc, nonlinear);
    if (nonlinear) {
        ShowMessageOnStatusBar(tr("Nav added to OPF Spine with linear=\"no\""));
    } else {
        ShowMessageOnStatusBar(tr("Nav added to OPF Spine."));
    }
    m_BookBrowser->BookContentModified();
    m_BookBrowser->Refresh();
    m_Book->SetModified();
    return true;
}



bool MainWindow::RemoveNCXGuideFromEpub3()
{
    QString version = m_Book->GetConstOPF()->GetEpubVersion();
    if (!version.startsWith('3')) {
        ShowMessageOnStatusBar(tr("Not Available for epub2."));
        return false;
    }

    SaveTabData();
    QApplication::setOverrideCursor(Qt::WaitCursor);

    NCXResource * ncx_resource = m_Book->GetNCX();
    if (ncx_resource) {
        m_Book->GetOPF()->RemoveNCXOnSpine();
        m_Book->GetFolderKeeper()->RemoveNCXFromFolder();
        ncx_resource->Delete();
    }

    // clear the guide
    m_Book->GetOPF()->ClearSemanticCodesInGuide();

    // and finally remove any old meta for the cover image
    m_Book->GetOPF()->RemoveExistingEpub2CoverMeta();
    
    m_TableOfContents->Refresh();
    m_BookBrowser->BookContentModified();
    m_BookBrowser->Refresh();
    m_Book->SetModified();

    ShowMessageOnStatusBar(tr("NCX and Guide removed."));
    QApplication::restoreOverrideCursor();
    return true;
}


bool MainWindow::GenerateNCXGuideFromNav()
{
    QString version = m_Book->GetConstOPF()->GetEpubVersion();
    if (!version.startsWith('3')) {
        ShowMessageOnStatusBar(tr("Not Available for epub2."));
        return false;
    }

    SaveTabData();
    QApplication::setOverrideCursor(Qt::WaitCursor);

    // find existing nav document if there is one
    HTMLResource * nav_resource = m_Book->GetConstOPF()->GetNavResource();
    QString navbkpath = "";
    QString navdata = "";
    if (nav_resource) {
        navdata = CleanSource::Mend(nav_resource->GetText(),"3.0");
        navbkpath = nav_resource->GetRelativePath();
    }

    if ((!nav_resource) || navdata.isEmpty()) {
        ShowMessageOnStatusBar(tr("NCX and Guide generation failed."));
        QApplication::restoreOverrideCursor();
        return false;
    }

    NCXResource * ncx_resource = m_Book->GetNCX();
    // generate a new empty NCX if one does not exist in this epub3
    if (!ncx_resource) {
        ncx_resource = m_Book->GetFolderKeeper()->AddNCXToFolder(version);
        // We manually created an NCX file because there wasn't one in the manifest.
        // Need to create a new manifest id for it.
        // and take that manifest id and add it to the spine attribute
        QString NCXId = m_Book->GetOPF()->AddNCXItem(ncx_resource->GetFullPath(),"ncx");
        m_Book->GetOPF()->UpdateNCXOnSpine(NCXId);
    }

    QString ncxdir = Utility::startingDir(ncx_resource->GetRelativePath());

    QStringList mvalues = m_Book->GetConstOPF()->GetDCMetadataValues("dc:title");
    QString doctitle = "UNKNOWN";
    if (!mvalues.isEmpty()) {
        doctitle = mvalues.at(0);
    }
    QString mainid = m_Book->GetConstOPF()->GetMainIdentifierValue();

    // Build the NCX on a worker thread because a large navigation document can take time.
    QFuture<QString> future = QtConcurrent::run(&NcxGenerator::Generate, navdata,
                                                 navbkpath, ncxdir, doctitle, mainid);
    future.waitForFinished();
    QString ncxdata = future.result();

    if (ncxdata.isEmpty()) {
        ShowMessageOnStatusBar(tr("NCX and Guide generation failed."));
        QApplication::restoreOverrideCursor();
        return false;
    }

    ncx_resource->SetText(ncxdata);
    ncx_resource->SaveToDisk();

    // now create the opf guide from the nav
    // start by clearing whatever old info is in the guide now
    m_Book->GetOPF()->ClearSemanticCodesInGuide();

    // collect all of the current nav landmark codes
    NavProcessor navproc(nav_resource);

    QStringList landmark_info = navproc.GetAllLandmarkInfoByBookPath();

    // Walk through the landmark info and convert to guide entries where possible
    foreach(QString lm, landmark_info) {
        HTMLResource * html_resource = nullptr;
        QStringList parts = lm.split(QChar(30), Qt::KeepEmptyParts);
        // parts(0)=bookpath, parts(1)=fragment, parts(2)=code, parts.at(3)=title
        Resource* resource = m_Book->GetFolderKeeper()->GetResourceByBookPathNoThrow(parts.at(0));
        if (resource) html_resource = qobject_cast<HTMLResource *>(resource);
        if (html_resource) {
            QString guide_code =  Landmarks::instance().GuideLandMapping(parts.at(2));
            if (!guide_code.isEmpty()) {
                m_Book->GetOPF()->AddGuideSemanticCode(html_resource, guide_code, false, parts.at(1));
            }
        }
    }

    // add back in Epub2 Cover Meta if needed
    QString cover_bookpath = m_Book->GetOPF()->GetCoverImagePath();
    Resource * cover_resource = m_Book->GetFolderKeeper()->GetResourceByBookPathNoThrow(cover_bookpath);
    if (cover_resource) {
        m_Book->GetOPF()->AddEpub2CoverMeta(cover_resource);
    }
    m_TableOfContents->Refresh();
    m_BookBrowser->BookContentModified();
    m_BookBrowser->Refresh();
    m_Book->SetModified();

    ShowMessageOnStatusBar(tr("NCX and Guide generated."));
    QApplication::restoreOverrideCursor();
    return true;
}


void MainWindow::CreateIndex()
{
    if (!EnsureNavigationDocument()) return;
    SaveTabData();
    QApplication::setOverrideCursor(Qt::WaitCursor);

    // First handle the css file for the index
    bool found_css = false;
    Resource * styleresource = NULL;

    QList<Resource*> style_resources = m_Book->GetFolderKeeper()->GetResourceTypeAsGenericList<CSSResource>(false);
    foreach(Resource *resource, style_resources) {
        if (resource->Filename() == SGC_INDEX_CSS_FILENAME) {
            styleresource = resource;
            found_css = true;
            break;
        }
    }
    // If CSS file does not exist look for a default file
    // in preferences directory and if none create one.
    if (!found_css) {
        QString css_path = Utility::DefinePrefsDir() + "/" + SGC_INDEX_CSS_FILENAME;
        if (!QFile::exists(css_path)) {
            styleresource = m_BookBrowser->CreateIndexCSSFile();
        } else {
            styleresource = m_Book->GetFolderKeeper()->AddContentFileToFolder(css_path, true, "text/css");
        }
        CSSResource *css_resource = qobject_cast<CSSResource *> (styleresource);
        // Need to make sure InitialLoad is done in newly added css resource object to prevent
        // blank css issues after a save to disk
        if (css_resource) css_resource->InitialLoad();
    }

    // get semantic (guide/landmark) information for all resources
    QString version = m_Book->GetOPF()->GetEpubVersion();
    HTMLResource * nav_resource = m_Book->GetConstOPF()->GetNavResource();
    QHash <QString, QStringList> semantic_codes;
    if (version.startsWith('3')) {
        if (nav_resource) {
            NavProcessor navproc(nav_resource);
            semantic_codes = navproc.GetLandmarkCodeForPaths();
        } else {
            semantic_codes = m_Book->GetOPF()->GetSemanticCodeForPaths();
        }
    } else {
        semantic_codes = m_Book->GetOPF()->GetSemanticCodeForPaths();
    }
    QStringList allow_index;
    allow_index  << "bodymatter" << "chapter" << "conclusion" << "division" << "epilogue" <<
                    "introduction" << "part" << "preamble" << "prologue" << "subchapter" <<
                    "text" << "volume";

    HTMLResource *index_resource = nullptr;

    QList<HTMLResource *> html_resources;

    // Turn the list of Resources that are really HTMLResources to a real list
    // of HTMLResources stripping out any front or back matter

    QList<Resource *> resources = GetAllHTMLResources();
    foreach(Resource * resource, resources) {
        QStringList codeslist;
        bool keepit = false;
        HTMLResource *html_resource = qobject_cast<HTMLResource *>(resource);

        if (html_resource) {

            QString resource_path = html_resource->GetRelativePath();

            codeslist = semantic_codes.value(resource_path, QStringList());
            if (codeslist.isEmpty()) {
                keepit = true;
            }

            if (!keepit) {
                foreach(QString code, allow_index) {
                    if (codeslist.contains(code)) keepit = true;
                }
            }

            if (keepit) html_resources.append(html_resource);

            // Check if this is an existing index file.
            if (codeslist.contains("index")) {
                index_resource = html_resource;
            } else if (resource->Filename() == HTML_INDEX_FILE && html_resource == NULL) {
                index_resource = html_resource;
            }
        }
    }

    if (index_resource) {
        QString msg = tr("An existing Index file has been found.");
        if (!ProceedToOverwrite(msg, index_resource->ShortPathName())) {
            index_resource = nullptr;
        }
    }

    // Close the tab so the focus saving doesn't overwrite the text were
    // replacing in the resource.
    if (index_resource) {
        m_TabManager->CloseTabForResource(index_resource);
    }

    // Create an HTMLResource for the INDEX if it doesn't exist.
    if (index_resource == nullptr) {
        index_resource = m_Book->CreateEmptyHTMLFile();
        index_resource->RenameTo(HTML_INDEX_FILE);
    }

    // Make sure you not indexing the index page itself
    html_resources.removeOne(index_resource);

    // Skip indexing any epub3 nav document
    if (nav_resource) {
        html_resources.removeOne(nav_resource);
    }

    // Scan the book, add ids for any tag containing at least one index entry and store the
    // document index entry at the same time (including custom and from the index editor).
    if (!Index::BuildIndex(html_resources)) {
        QApplication::restoreOverrideCursor();
        return;
    }

    // Collect the information to fill int the appropriate templates
    QString indexbookpath = index_resource->GetRelativePath();
    QString stylebookpath = styleresource->GetRelativePath();

    // Write out the HTML index file.
    IndexHTMLWriter makeindex(indexbookpath, stylebookpath);
    index_resource->SetText(makeindex.WriteXML(version));

    // Normally Setting a semantic on a resource that already has it set will remove the semantic.
    //  Pass along toggle as false to disable this default behaviour
    if (version.startsWith('3')) {
        NavProcessor navproc(m_Book->GetOPF()->GetNavResource());
        navproc.AddLandmarkCode(index_resource, "index", false);
    } else {
        m_Book->GetOPF()->AddGuideSemanticCode(index_resource, "index", false);
    }
    m_Book->SetModified();
    m_BookBrowser->Refresh();
    OpenResource(index_resource);
    QApplication::restoreOverrideCursor();
}

void MainWindow::DeleteReportsStyles(QList<BookReports::StyleData *> reports_styles_to_delete)
{
    // html_filename and css_filename fields in StyleData have been converted to bookpaths

    // Convert the styles to CSS Selectors
    QHash<QString, QList<CSSInfo::CSSSelector *>> css_styles_to_delete;
    foreach(BookReports::StyleData * report_style, reports_styles_to_delete) {
        CSSInfo::CSSSelector *selector = new CSSInfo::CSSSelector();
        selector->text = report_style->css_selector_text;
        selector->pos = report_style->css_selector_position;
        QString css_filename = report_style->css_filename;
        css_styles_to_delete[css_filename].append(selector);
    }
    // Confirm which styles to delete
    DeleteStyles delete_styles(css_styles_to_delete, this);
    connect(&delete_styles, SIGNAL(OpenFileRequest(QString, int, int)), this, SLOT(OpenFile(QString, int, int)));

    if (delete_styles.exec() != QDialog::Accepted) {
        return;
    }

    css_styles_to_delete = delete_styles.GetStylesToDelete();

    if (css_styles_to_delete.count() < 1) {
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);

    // Actually delete the styles
    QHashIterator<QString, QList<CSSInfo::CSSSelector *>> stylesheets_to_delete(css_styles_to_delete);

    while (stylesheets_to_delete.hasNext()) {
        stylesheets_to_delete.next();
        DeleteCSSStyles(stylesheets_to_delete.key(), stylesheets_to_delete.value());
    }

    ShowMessageOnStatusBar(tr("Styles deleted."));

    QApplication::restoreOverrideCursor();
}


void MainWindow::ReportsDialog()
{
    ShowMessageOnStatusBar(tr("Reports Being Generated."));

    QApplication::setOverrideCursor(Qt::WaitCursor);

    // since we do report file sizes, we have to flush all changes to disk
    SaveTabData();
    m_Book->GetFolderKeeper()->SuspendWatchingResources();
    m_Book->SaveAllResourcesToDisk();
    m_Book->GetFolderKeeper()->ResumeWatchingResources();

    if (!m_Book.data()->GetNonWellFormedHTMLFiles().isEmpty()) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("Reports cancelled due to XML not well formed."));
        QApplication::restoreOverrideCursor();
        return;
    }

    DBG qDebug() << "Creating All of the Reports";
    m_Reports->CreateReports(m_Book);

    QApplication::restoreOverrideCursor();

    // non-modal dialog
    m_Reports->show();
    m_Reports->raise();
    m_Reports->activateWindow();
}

// This routine accepts a file_path that is a book path
void MainWindow::OpenFile(QString bookpath, int line, int position)
{
    if (bookpath.isEmpty()) {
        return;
    }
    // if position exists use it as is is more precise
    // otherwise use line
    if (position < 0) {
        if (line < 1) line = 1;
    }

    try {
        Resource *resource = m_Book->GetFolderKeeper()->GetResourceByBookPath(bookpath);
        OpenResource(resource, line, position);
    } catch (ResourceDoesNotExist&) {
        //
    }
}

void MainWindow::OpenFileAndSelect(QString bookpath, int line, int start, int end)
{
    if (bookpath.isEmpty()) {
        return;
    }
    if (start < 0) {
        OpenFile(bookpath, line, -1);
        return;
    }

    try {
        Resource* resource = m_Book->GetFolderKeeper()->GetResourceByBookPath(bookpath);
        OpenResourceAndWaitUntilLoaded(resource, line, start);
        ContentTab* tab = GetCurrentContentTab();
        if (end > start && tab && tab->GetLoadedResource() == resource) {
            tab->SetSelectionRange(start, end);
        }
    } catch (ResourceDoesNotExist&) {
        // The result refers to a resource that no longer exists.
    }
}

// note the files_to_delete is a list of Resource Book Paths
// for safety
void MainWindow::DeleteFilenames(QStringList files_to_delete)
{
    if (files_to_delete.count() <= 0) {
        return;
    }

    QList <Resource *> resources;
    foreach(QString file_path, files_to_delete) {
        try {
            Resource *resource = m_Book->GetFolderKeeper()->GetResourceByBookPath(file_path);
            resources.append(resource);
        } catch (ResourceDoesNotExist&) {
            continue;
        }
    }
    RemoveResources(resources);
}

bool MainWindow::DeleteCSSStyles(const QString &bookpath, QList<CSSInfo::CSSSelector *> css_selectors)
{
    // Save our tabs data as we will be modifying the underlying resources
    SaveTabData();
    bool is_modified = false;
    bool is_found = false;
    // Try our CSS resources first as most likely place for a style
    QList<Resource *> css_resources = m_BookBrowser->AllCSSResources();
    foreach(Resource * resource, css_resources) {
        if (resource->GetRelativePath() == bookpath) {
            CSSResource *css_resource = qobject_cast<CSSResource *>(resource);
            is_found = true;
            is_modified = css_resource->DeleteCSStyles(css_selectors);
            break;
        }
    }

    if (!is_found) {
        // Try an inline style instead
        QList<Resource *> html_resources = GetAllHTMLResources();
        foreach(Resource * resource, html_resources) {
            if (resource->GetRelativePath() == bookpath) {
                HTMLResource *html_resource = qobject_cast<HTMLResource *>(resource);
                is_modified = html_resource->DeleteCSStyles(css_selectors);
                break;
            }
        }
    }

    if (is_modified) {
        m_Book->SetModified();
    }

    return is_modified;
}

bool MainWindow::DeleteUnusedMedia(bool in_automate)
{
    SaveTabData();
    if (!m_Book.data()->GetNonWellFormedHTMLFiles().isEmpty()) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("Delete Unused Media Files cancelled due to XML not well formed."));
        return false;
    }

    QRegularExpression url_file_search("url\\s*\\(\\s*['\"]?([^\\(\\)'\"]*)[\"']?\\)");

    QList<Resource *> resources;
    // hash key is media bookpath which returns a list of all html bookpaths that use it
    QHash<QString, QStringList> html_files_hash = m_Book->GetHTMLFilesUsingMedia();

    // Get file urls from HTML internal style tags
    QStringList style_bookpaths = m_Book->GetStyleUrlsInHTMLFiles();

    // Get files urls from CSS files
    QList<Resource *> css_resources = m_BookBrowser->AllCSSResources();
    foreach(Resource *resource, css_resources) {
        CSSResource *css_resource = qobject_cast<CSSResource *>(resource);
        QString startdir = css_resource->GetFolder();
        CSSInfo css_info(css_resource->GetText());
            QStringList urllist = css_info.getAllPropertyValues("");
            foreach (QString url, urllist) {
                QRegularExpressionMatch match = url_file_search.match(url);
                if (match.hasMatch()) {
                    QString ahref = match.captured(1);
                    if (ahref.indexOf(":") == -1) {
                        style_bookpaths << Utility::buildBookPath(ahref, startdir);
                    }
                }
            }
    }

    style_bookpaths.removeDuplicates();

    QString cover_image_bookpath = m_Book->GetConstOPF()->GetCoverImagePath();

    foreach(Resource * resource, m_BookBrowser->AllMediaResources()) {
        QString filepath = resource->GetRelativePath();

        // Include the file in the list to delete if it was not referenced
        if (html_files_hash[filepath].count() == 0 && !style_bookpaths.contains(filepath)) {
            // If used as cover image, consider it referenced.
            ImageResource *image_resource = qobject_cast<ImageResource *>(resource);
            if (!image_resource || (filepath != cover_image_bookpath)) {
                resources.append(resource);
            }
        }
    }

    if (resources.count() > 0) {
        RemoveResources(resources);
        ShowMessageOnStatusBar(tr("Unused media files deleted."));
    } else {
        if (in_automate) {
            ShowMessageOnStatusBar(tr("There are no unused image, video or audio files to delete."));
        } else {
            // Utility::information(this, APP_DISPLAY_NAME, tr("There are no unused image, video or audio files to delete."));
            Utility::information(this, APP_DISPLAY_NAME, tr("There are no unused image, video or audio files to delete."));
        }
    }
    return true;
}

bool MainWindow::DeleteUnusedStyles(bool in_automate)
{
    SaveTabData();
    if (!m_Book.data()->GetNonWellFormedHTMLFiles().isEmpty()) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("Delete Unused Styles cancelled due to XML not well formed."));
        return false;
    }

    // get list of any media overlay active class selectors from the opf
    QStringList activeclassselectors = m_Book->GetOPF()->GetMediaOverlayActiveClassSelectors();

    // This one handles all selector types
    QList<BookReports::StyleData *> css_selector_usage = BookReports::GetAllCSSSelectorsUsed(m_Book, true);
    QList<BookReports::StyleData *> css_selectors_to_delete;
    foreach(BookReports::StyleData *selector, css_selector_usage) {
        if (selector->html_filename.isEmpty()) {
            if (!activeclassselectors.contains(selector->css_selector_text)) {
                css_selectors_to_delete.append(selector);
            }
        }
    }

    if (css_selectors_to_delete.count() > 0) {
        DeleteReportsStyles(css_selectors_to_delete);
    } else {
        if (in_automate) {
            ShowMessageOnStatusBar(tr("There are no unused stylesheet selectors to delete."));
        } else {
            Utility::information(this, APP_DISPLAY_NAME, tr("There are no unused stylesheet selectors to delete."));
        }
    }
    qDeleteAll(css_selector_usage);
    return true;
}

void MainWindow::InsertFileDialog()
{
    SaveTabData();
    ShowMessageOnStatusBar();

    FlowTab *flow_tab = GetCurrentFlowTab();
    if (!flow_tab || !flow_tab->InsertFileEnabled()) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("You cannot insert a file at this position."));
        return;
    }

    QStringList selected_files;
    QList<Resource *> media_resources = m_BookBrowser->AllMediaResources();

    QString title = tr("Insert File");
    SelectFiles select_files(title, media_resources, m_LastInsertedFile, this);

    if (select_files.exec() == QDialog::Accepted) {
        if (select_files.IsInsertFromDisk()) {
            InsertFilesFromDisk();
        } else {
            selected_files = select_files.SelectedImages();
            InsertFiles(selected_files);
        }
    }
}

// selected_files is a list of existing book paths
void MainWindow::InsertFiles(const QStringList &selected_files)
{
    if (!selected_files.isEmpty()) {

        FlowTab *flow_tab = GetCurrentFlowTab();
        if (!flow_tab) {
            return;
        }

        HTMLResource* tab_resource = qobject_cast<HTMLResource *>(flow_tab->GetLoadedResource());
        if (!tab_resource) {
            return;
        }

        if (flow_tab->InsertFileEnabled()) {
            foreach(QString selected_file, selected_files) {
                try {
                    Resource *resource = m_Book->GetFolderKeeper()->GetResourceByBookPath(selected_file);
                    QString html = ResourceInsertion::TextForResource(resource, tab_resource, ResourceInsertion::Context::HTML);
                    if (!html.isEmpty()) {
                        flow_tab->InsertFile(html);
                    }
                } catch (ResourceDoesNotExist&) {
                    Utility::DisplayStdErrorDialog(tr("The file \"%1\" does not exist.") .arg(selected_file));
                }
            }
        }

        flow_tab->ResumeTabReloading();
        m_LastInsertedFile = selected_files.last();
    }
}

void MainWindow::InsertFilesFromDisk()
{
    // Prompt the user for the images to add.
    // Workaround for insert same image twice from disk causing a book view refresh
    // due to the linked resource being modified. Will perform the refresh afterwards.
    FlowTab *flow_tab = GetCurrentFlowTab();
    if (flow_tab) {
        flow_tab->SuspendTabReloading();
    }

    // We must disconnect the ResourcesAdded signal to avoid LoadTabContent being called
    // which results in the inserted image being cleared from the BV page immediately.
    disconnect(m_BookBrowser, SIGNAL(ResourcesAdded()), this, SLOT(ResourcesAddedOrDeletedOrMoved()));
    QStringList bookpaths = m_BookBrowser->AddExisting(true);
    connect(m_BookBrowser, SIGNAL(ResourcesAdded()), this, SLOT(ResourcesAddedOrDeletedOrMoved()));
    // Since we disconnected the signal we will have missed forced clearing of cache
    MainWindow::clearMemoryCaches();
    InsertFiles(bookpaths);
}

void MainWindow::InsertSpecialCharacter()
{
    // non-modal dialog
    m_SelectCharacter->show();
    m_SelectCharacter->raise();
    m_SelectCharacter->activateWindow();
}

void MainWindow::InsertId()
{
    SaveTabData();
    // Get current id attribute value if any
    ShowMessageOnStatusBar();

    FlowTab *flow_tab = GetCurrentFlowTab();
    if (!flow_tab || !flow_tab->InsertIdEnabled()) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("You cannot insert an id at this position."));
        return;
    }

    QString id = flow_tab->GetAttributeId();

    HTMLResource *html_resource = qobject_cast<HTMLResource *>(flow_tab->GetLoadedResource());

    SelectId select_id(id, html_resource, m_Book, this);

    if (select_id.exec() == QDialog::Accepted) {
        QString selected_id = select_id.GetId();
        QRegularExpression invalid_id("(^[^A-Za-z]|[^A-Za-z0-9_:\\.-])");
        QRegularExpressionMatch mo = invalid_id.match(selected_id);

        if (mo.hasMatch()) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("ID is invalid - must start with a letter, followed by letter number _ : - or ."));
            return;
        };

        if (!flow_tab->InsertId(select_id.GetId())) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("You cannot insert an id at this position."));
        }
    }
}


void MainWindow::InsertClip()
{
    SaveTabData();
    ShowMessageOnStatusBar();

    FlowTab *flow_tab = GetCurrentFlowTab();
    if (!flow_tab) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("You can only insert an aria clips in xhtml files."));
        return;
    }
    HTMLResource* html_resource = qobject_cast<HTMLResource*>(flow_tab->GetLoadedResource());
    QString book_lang;
    if (html_resource) book_lang = html_resource->GetLanguageAttribute();
    if (book_lang.isEmpty()) {
        book_lang = m_Book->GetOPF()->GetPrimaryBookLanguage();
    }

    QString selected_text = flow_tab->GetSelectedText();


    AddClips addclip(selected_text, book_lang, this);

    if (addclip.exec() == QDialog::Accepted) {
        QString new_clip = addclip.GetSelectedClip();
        if (!new_clip.isEmpty()) {
            if (!flow_tab->PasteClipText(new_clip)) {
                Utility::warning(this, APP_DISPLAY_NAME, tr("Inserting an aria clip failed."));
                return;
            }
        }
    }
}

void MainWindow::InsertRole()
{
    SaveTabData();
    ShowMessageOnStatusBar();

    FlowTab *flow_tab = GetCurrentFlowTab();
    if (!flow_tab || !flow_tab->InsertRoleEnabled()) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("You cannot insert an aria role at this position."));
        return;
    }

    QString tagname = flow_tab->GetCurrentTag();

    AddRoles addmeaning(tagname, this);

    if (addmeaning.exec() == QDialog::Accepted) {
        QStringList codes = addmeaning.GetSelectedEntries();
        if (!codes.isEmpty()) {
            QString new_code = codes.at(0);
            QStringList allowed_tags = AriaRoles::instance().AllowedTags(new_code);
            if (!allowed_tags.isEmpty()) {
                if (!allowed_tags.contains(tagname)) {
                    Utility::warning(this, APP_DISPLAY_NAME, tr("The selected role cannot be used on this tag."));
                    return;
                }
                if (!flow_tab->InsertRole(new_code)) {
                    Utility::warning(this, APP_DISPLAY_NAME, tr("You cannot insert an aria role at this position."));
                    return;
                }
            }
        }
    }
}

void MainWindow::InsertHyperlink()
{
    SaveTabData();
    // Get current id attribute value if any
    ShowMessageOnStatusBar();

    FlowTab *flow_tab = GetCurrentFlowTab();
    if (!flow_tab || !flow_tab->InsertHyperlinkEnabled()) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("You cannot insert a link at this position."));
        return;
    }

    QString href = flow_tab->GetAttributeHref();

    HTMLResource *html_resource = qobject_cast<HTMLResource *>(flow_tab->GetLoadedResource());
    QList<Resource *> resources = GetAllHTMLResources() + m_BookBrowser->AllMediaResources();
    SelectHyperlink select_hyperlink(href, html_resource, "html", resources, m_Book, this);

    if (select_hyperlink.exec() == QDialog::Accepted) {
        QString target = select_hyperlink.GetTarget();
        if (target.contains("<") || target.contains(">")) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("Link is invalid - cannot contain '<' or '>'"));
            return;
        };

        if (!flow_tab->InsertHyperlink(target)) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("You cannot insert a link at this position."));
        }
    }
}

void MainWindow::MarkForIndex()
{
    SaveTabData();
    ShowMessageOnStatusBar();

    FlowTab *flow_tab = GetCurrentFlowTab();
    if (!flow_tab || !flow_tab->MarkForIndexEnabled()) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("You cannot mark an index at this position or without selecting text."));
        return;
    }

    // Get current id attribute value if any
    QString title = flow_tab->GetAttributeIndexTitle();
    SelectIndexTitle select_index_title(title, this);
    if (select_index_title.exec() == QDialog::Accepted) {
        QString entry = select_index_title.GetTitle();
        if (entry.contains("<") || entry.contains(">")) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("Entry is invalid - cannot contain '<' or '>'"));
            return;
        };

        if (!flow_tab->MarkForIndex(entry)) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("You cannot mark an index at this position."));
        }
    }
}

void MainWindow::ApplicationPaletteChanged()
{
    // CodeView documents use hard coded syntax highlighting and line
    // numbering colours (one set for light and one for dark).
    // So we need to tell each CodeView in the TabManager to do a Refresh
    // Same goes with AV, Image, Font, and Pdf tabs that inject dark
    // css.  Same for our Preview Window.
    DBG qDebug() << "ApplicationPaletteChanged";
    m_TabManager->PerformThemeChangeRefresh();
    for (CSSTab *tab : std::as_const(m_FloatingStylesheetTabs)) {
        tab->ThemeChangeRefresh();
    }
    if (m_PreviewWindow) {
        m_PreviewWindow->RefreshVisualTypesettingTheme();
    }
    UpdatePreview();
}

void MainWindow::ApplicationFocusChanged(QWidget *old, QWidget *now)
{
    DBG qDebug() << "focus changed: " << old << now;
    QWidget *window = QApplication::activeWindow();
    DBG qDebug() << "active window is: " << window;

    // sometimes QApplication::activeWindow() returns nullptr but
    // the destination for focus (now) exists.  What we really
    // need to know is the QMainWindow whose descendent is now
    if (!window) {
        DBG qDebug() << "searching for active window";
        window = now;
        while(window && !(qobject_cast<QMainWindow *>(window))) {
            window = window->parentWidget();
        }
    }

    DBG qDebug() << "final active window: " << window;

    if (!window || !now) {
        DBG qDebug() << "returning since no active window or no new focus point";
        // Nothing to do - application is exiting
        return;
    }

    // We are only interested in focus events that take place in this MainWindow
    if (window != this) {
        DBG qDebug() << "returning since active window is not this: " << window << this;
        return;
    }

    // only update the last paste target when a new one paste target is moved to
    PasteTarget* npt = dynamic_cast<PasteTarget*>(now);
    if (npt) {
        m_LastPasteTarget = npt;
        DBG qDebug() << "updating m_LastPasteTarget to: " << m_LastPasteTarget;
    }

    // Update the zoom target based on current window.
    if (m_PreviewWindow->HasFocus()) {
        m_ZoomPreview = true;
        float zoom_factor = GetZoomFactor();
        UpdateZoomLabel(zoom_factor);
        UpdateZoomSlider(zoom_factor);
    } else {
        ContentTab *tab = m_TabManager->GetCurrentContentTab();
        if (tab != NULL && tab->hasFocus()) {
            m_ZoomPreview = false;
            float zoom_factor = GetZoomFactor();
            UpdateZoomLabel(zoom_factor);
            UpdateZoomSlider(zoom_factor);
        }
    }
}

void MainWindow::QuickLaunchPlugin(int i)
{
    SettingsStore ss;
    QStringList namemap = ss.pluginMap();
    if ((i >= 0) && (namemap.count() > i)) {
        QString pname = namemap.at(i);
        if (m_pluginList.contains(pname)) {
            QString error;
            if (!ExecutePluginByName(pname, false, PluginLogging::Origin::Shortcut, nullptr, nullptr, &error)) {
                Utility::DisplayStdErrorDialog(
                    error.isEmpty() ? tr("Unable to start plugin.") : error);
            }
        }
    }
}

void MainWindow::QuickLaunchAutomate(int i)
{
    SettingsStore ss;
    QStringList namemap = ss.automateMap();
    if ((i >= 0) && (namemap.count() > i)) {
        QString lname = namemap.at(i);
        if (m_automateLists.contains(lname)) {
            // QApplication keeps a single modalWindowList across multiple main
            // windows and this list is not updated until modal dialog is deleted
            {
                QString automatefile = Utility::DefinePrefsDir() + "/automate" + lname + ".txt";
                RunAutomate(automatefile);
            }
        }
    }
}

void MainWindow::PasteTextIntoCurrentTarget(const QString &text)
{
    if (m_LastPasteTarget == NULL) {
        ShowMessageOnStatusBar(tr("Select the destination to paste into first."));
        return;
    }

    ShowMessageOnStatusBar();
    m_LastPasteTarget->PasteText(text);
}


void MainWindow::PasteClipIntoCurrentTarget(int clip_number)
{
    if (m_LastPasteTarget == NULL) {
        ShowMessageOnStatusBar(tr("Select the destination to paste into first."));
        return;
    }

    bool applied = m_LastPasteTarget->PasteClipNumber(clip_number);

    if (applied) {
        // Clear the statusbar afterwards but only if entries were pasted.
        ShowMessageOnStatusBar(tr("Pasted clip entry %1.").arg(clip_number));
    }
}

// How to deal with this as each clipEntry struct created with new and passed via
// emit signal to here?  Where and show should their memory be freed.
// Perhaps we need to make clipEntry a QObject instead of just a struct or use
// smart pointers
void MainWindow::PasteClipEntriesIntoCurrentTarget(const QList<ClipEditorModel::clipEntry *> &clips)
{
    if (m_LastPasteTarget == NULL) {
        ShowMessageOnStatusBar(tr("Select the destination to paste into first."));
        foreach(ClipEditorModel::clipEntry * entry, clips) {
            if (entry) delete entry;
        }
        return;
    }

    bool applied = m_LastPasteTarget->PasteClipEntries(clips);

    if (applied) {
        // Clear the statusbar afterwards but only if entries were pasted.
        ShowMessageOnStatusBar();
    }

    foreach(ClipEditorModel::clipEntry * entry, clips) {
        if (entry) delete entry;
    }

}

void MainWindow::PasteClipEntriesIntoPreviousTarget(const QList<ClipEditorModel::clipEntry *> &clips)
{
    if (m_LastPasteTarget) {
        bool applied = m_LastPasteTarget->PasteClipEntries(clips);
        if (applied) {
            // Clear the statusbar afterwards but only if entries were pasted.
            ShowMessageOnStatusBar();
            return;
        }
    }
    // default to the CV tab if it is editable
    ContentTab *tab = GetCurrentContentTab();
    if (tab == NULL)  return;
    FlowTab *flow_tab = qobject_cast<FlowTab *>(tab);
    if (flow_tab && flow_tab->PasteClipEntries(clips)) {
        flow_tab->setFocus();
        ShowMessageOnStatusBar();
        return;
    }
    TextTab * txt_tab = qobject_cast<TextTab *>(tab);
    if (txt_tab && txt_tab->PasteClipEntries(clips)) {
        txt_tab->setFocus();
        ShowMessageOnStatusBar();
    }
}

void MainWindow::MergeResources(QList <Resource *> resources)
{
    if (resources.isEmpty()) {
        return;
    }

    // Save the tab data
    SaveTabData();

    // Convert merge previous to merge selected so all files can be checked for validity
    if (resources.count() == 1) {
        Resource *resource = m_Book->PreviousResource(resources.first());

        if (!resource || resource == resources.first()) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("One resource selected and there is no previous resource to merge into."));
            return;
        }

        resources.prepend(resource);
    } else {
        QMessageBox::StandardButton button_pressed;
        button_pressed = Utility::warning(this, APP_DISPLAY_NAME,
                                              tr("Are you sure you want to merge the selected files?\nThis action cannot be reversed."),
                                              QMessageBox::Ok | QMessageBox::Cancel);

        if (button_pressed != QMessageBox::Ok) {
            return;
        }
    }

    // Check if data is well formed
    QList<HTMLResource*> html_resources;
    foreach(Resource* resource, resources) {
        HTMLResource* htmlresource = qobject_cast<HTMLResource*>(resource);
        if (htmlresource) html_resources << htmlresource;
    }
    if (!m_Book->CheckHTMLFilesForWellFormedness(html_resources)) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("Merge cancelled: XHTML files involved in merge are not well formed."));
            return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);

    // we need to check for duplicate ids being used in any of the files to be merged
    // and fix them here first before proceeding
    QHash<QString,QStringList> BookPathIds = m_Book->GetIdsInHTMLFiles();
    QSet<QString> Duplicates;
    QSet<QString> UsedIds;
    QHash<QString, QStringList> IdBookPaths;
    // for the set of files involved, invert BookPathIds to identify duplicates
    foreach(Resource * resource, resources) {
        QString bookpath = resource->GetRelativePath();
        QStringList ids=BookPathIds.value(bookpath, QStringList());
        foreach(QString id, ids) {
            QStringList bpaths = IdBookPaths.value(id, QStringList());
            bpaths << bookpath;
            if (bpaths.size() >= 2) Duplicates.insert(id);
            IdBookPaths[id] = bpaths;
            UsedIds.insert(id);
        }
    }
    QStringList Dups = Duplicates.values();
    if (!Dups.isEmpty()) {
        // if duplicates exist, run the SourceUpdates/FragmentUpdates
        QHash<QString, QString> Updates;
        foreach(QString id, Dups) {
            // qDebug() << "Id duplicated: " << id << " in " << IdBookPaths[id];
            QStringList bpaths = IdBookPaths[id];
            for (int i=1; i < bpaths.size(); i++) {
                QString newid = Utility::GenerateUniqueId(id, UsedIds);
                Updates[bpaths.at(i) + "#" + id] = newid;
                UsedIds.insert(newid);
            }

        }
        QList<HTMLResource *> AllHTMLResources= m_Book->GetHTMLResources();
        FragmentUpdates::UpdateFragments(AllHTMLResources, Updates);
        QString version = m_Book->GetOPF()->GetEpubVersion();
        if (version.startsWith("2")) {
            m_Book->GetOPF()->UpdateGuideFragments(Updates);
        }
    }

    // Close all tabs being updated to prevent BV overwriting the new data
    foreach(Resource *resource, resources) {
        m_TabManager->CloseTabForResource(resource);
    }

    // Close the OPF tab
    bool opf_was_open = m_TabManager->CloseOPFTabIfOpen();

    Resource *resource_to_open = resources.first();
    Resource *failed_resource = m_Book->MergeResources(resources);

    if (failed_resource != NULL) {
        QApplication::restoreOverrideCursor();
        Utility::critical(this, APP_DISPLAY_NAME, tr("Cannot merge file %1").arg(failed_resource->ShortPathName()));
        QApplication::setOverrideCursor(Qt::WaitCursor);
        resource_to_open = failed_resource;
    } else {
        m_BookBrowser->Refresh();
    }

    // Reopen OPF tab if it got closed
    if (opf_was_open) {
        OpenResource(m_Book->GetOPF());
    }
    OpenResource(resource_to_open);
    UpdateBrowserSelectionToTab();
    QApplication::restoreOverrideCursor();
    ShowMessageOnStatusBar(tr("Merge completed. You may need to regenerate or edit your Table Of Contents."));
}

void MainWindow::LinkStylesheetsToResources(QList <Resource *> resources)
{
    if (resources.isEmpty()) {
        return;
    }

    SaveTabData();

    // Check if data is well formed before saving
    foreach (Resource *r, resources) {
        HTMLResource *h = qobject_cast<HTMLResource *>(r);
        if (!h) {
            continue;
        }
        if (!h->FileIsWellFormed()) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("Link Stylesheets cancelled: %1, XML not well formed.").arg(h->ShortPathName()));
            return;
        }
    }

    // Choose which stylesheets to link
    LinkStylesheets link(GetStylesheetsMap(resources), this);

    if (link.exec() != QDialog::Accepted) {
        return;
    }

    Resource *current_resource = NULL;
    ContentTab *tab = m_TabManager->GetCurrentContentTab();

    if (tab != NULL) {
        current_resource = tab->GetLoadedResource();
    }

    QStringList stylesheets = link.GetStylesheets();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    // Convert HTML resources into HTMLResource types
    QList<HTMLResource *>html_resources;
    foreach(Resource *resource, resources) {
        html_resources.append(qobject_cast<HTMLResource *>(resource));
    }
    LinkUpdates::UpdateLinksInAllFiles(html_resources, stylesheets);
    m_Book->SetModified();

    if (current_resource && resources.contains(current_resource)) {
        OpenResource(current_resource);
    }

    SelectResources(resources);
    QApplication::restoreOverrideCursor();
}

void MainWindow::FindWord(QString word)
{
    SaveTabData();

    // Note the current tab if it is an HTML file.
    HTMLResource *current_html_resource = NULL;
    QString current_html_filename;
    FlowTab *flow_tab = GetCurrentFlowTab();
    if (flow_tab) {
        Resource *resource = flow_tab->GetLoadedResource();
        if (resource->Type() == Resource::HTMLResourceType) {
            current_html_resource = qobject_cast<HTMLResource *>(resource);
            current_html_filename = current_html_resource->ShortPathName();
        }
    }

    // Get list of files from current to end followed
    // by start to just before current file.
    QList<Resource *> html_resources;
    QList<Resource *> resources = GetAllHTMLResources();
    int passed_current = false;
    foreach(Resource *resource, resources) {
        if (!passed_current && resource->ShortPathName() != current_html_filename) {
            continue;
        }
        passed_current = true;
        html_resources.append(resource);
    }
    foreach(Resource * resource, resources) {
        html_resources.append(resource);
        if (resource->ShortPathName() == current_html_filename) {
            break;
        }
    }

    // Search for the word.
    QString default_lang = m_Book->GetConstOPF()->GetPrimaryBookLanguage();
    default_lang.replace('_','-');

    bool done_current = false;
    foreach (Resource *resource, html_resources) {
        HTMLResource *html_resource = qobject_cast<HTMLResource *>(resource);
        if (!html_resource) {
            continue;
        }
        int start_pos = 0;
        // Reset the start to current cursor position only if this is the
        // first time we are in the current file.
        if (resource->ShortPathName() == current_html_filename) {
            if (!done_current) {
                FlowTab *flow_tab = GetCurrentFlowTab();
                if (flow_tab) {
                    start_pos = flow_tab->GetCursorPosition();
                }
            }
            done_current = true;
        }
        QString text = html_resource->GetText();
        int found_pos = HTMLSpellCheckML::WordPosition(text, word, start_pos, default_lang);
        // int found_pos = HTMLSpellCheck::WordPosition(text, word, start_pos);
        if (found_pos >= 0) {
            if (resource->ShortPathName() != current_html_filename) {
                OpenResourceAndWaitUntilLoaded(resource, -1, found_pos);
            }
            FlowTab *flow_tab = GetCurrentFlowTab();
            if (flow_tab) {
                flow_tab->HighlightWord(HTMLSpellCheckML::textOf(word), found_pos);
                break;
            }
        }
    }
}

void MainWindow::UpdateWord(QString old_word, QString new_word)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);

    SaveTabData();

    QList<HTMLResource *> html_resources;
    QList<Resource *> resources = GetAllHTMLResources();
    foreach(Resource * resource, resources) {
        HTMLResource *html_resource = qobject_cast<HTMLResource *>(resource);
        if (html_resource) {
            html_resources.append(html_resource);
        }
    }
    QString default_lang = m_Book->GetOPF()->GetPrimaryBookLanguage();
    default_lang.replace('_','-');

    WordUpdates::UpdateWordInAllFiles(html_resources, default_lang, old_word, new_word);
    m_Book->SetModified();
    m_SpellcheckEditor->Refresh();
    ShowMessageOnStatusBar(tr("Word updated."));

    QApplication::restoreOverrideCursor();
}

QList<std::pair<QString, bool>> MainWindow::GetStylesheetsMap(QList<Resource *> resources)
{
    QList<std::pair<QString, bool>> stylesheet_map;
    QList<Resource *> css_resources = m_BookBrowser->AllCSSResources();
    // Use the first resource to get a list of known linked stylesheets in order.
    QStringList checked_linked_bookpaths = GetStylesheetsAlreadyLinked(resources.at(0));
    // Then only consider them included if every selected resource includes
    // the same stylesheets in the same order.
    foreach(Resource * valid_resource, resources) {
        QStringList linked_bookpaths = GetStylesheetsAlreadyLinked(valid_resource);
        foreach(QString bookpath, checked_linked_bookpaths) {
            if (!linked_bookpaths.contains(bookpath)) {
                checked_linked_bookpaths.removeOne(bookpath);
            }
        }
    }
    // Save the paths included in all resources in order
    foreach(QString bookpath, checked_linked_bookpaths) {
        stylesheet_map.append(std::make_pair(bookpath, true));
    }
    // Save all the remaining paths and mark them not included
    foreach(Resource * resource, css_resources) {
        QString abookpath = resource->GetRelativePath();

        if (!checked_linked_bookpaths.contains(abookpath)) {
            stylesheet_map.append(std::make_pair(abookpath, false));
        }
    }
    return stylesheet_map;
}


QStringList MainWindow::GetStylesheetsAlreadyLinked(Resource *resource)
{
    HTMLResource *html_resource = qobject_cast<HTMLResource *>(resource);
    QStringList linked_stylesheets;
    QStringList existing_stylesheets;
    foreach(Resource * css_resource, m_BookBrowser->AllCSSResources()) {
        existing_stylesheets.append(css_resource->GetRelativePath());
    }
    foreach(QString bookpath, html_resource->GetLinkedStylesheets()) {
        // Only list the stylesheet if it exists in the book
        if (existing_stylesheets.contains(bookpath)) {
            linked_stylesheets.append(bookpath);
        }
    }
    return linked_stylesheets;
}

void MainWindow::LinkJavascriptsToResources(QList <Resource *> resources)
{
    if (resources.isEmpty()) {
        return;
    }

    SaveTabData();

    // Check if data is well formed before saving
    foreach (Resource *r, resources) {
        HTMLResource *h = qobject_cast<HTMLResource *>(r);
        if (!h) {
            continue;
        }
        if (!h->FileIsWellFormed()) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("Link Javascripts cancelled: %1, XML not well formed.").arg(\
h->ShortPathName()));
            return;
        }
    }

    // Choose which javascripts to link
    LinkJavascripts link(GetJavascriptsMap(resources), this);

    if (link.exec() != QDialog::Accepted) {
        return;
    }

    Resource *current_resource = NULL;
    ContentTab *tab = m_TabManager->GetCurrentContentTab();

    if (tab != NULL) {
        current_resource = tab->GetLoadedResource();
    }

    QStringList javascripts = link.GetJavascripts();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    // Convert HTML resources into HTMLResource types
    QList<HTMLResource *>html_resources;
    foreach(Resource *resource, resources) {
        html_resources.append(qobject_cast<HTMLResource *>(resource));
    }
    JavascriptUpdates::UpdateJavascriptsInAllFiles(html_resources, javascripts);

    m_Book->GetOPF()->UpdateManifestProperties(resources);

    m_Book->SetModified();

    if (current_resource && resources.contains(current_resource)) {
        OpenResource(current_resource);
    }

    SelectResources(resources);
    QApplication::restoreOverrideCursor();
}

QList<std::pair<QString, bool>> MainWindow::GetJavascriptsMap(QList<Resource *> resources)
{
    QList<std::pair<QString, bool>> javascript_map;
    QStringList mtypes = QStringList() << "application/javascript" << "application/ecmascript" << "text/javascript";
    QList<Resource *> js_resources = m_Book->GetFolderKeeper()->GetResourceListByMediaTypes(mtypes);
    // Use the first resource to get a list of known linked javascripts in order.
    QStringList checked_linked_bookpaths = GetJavascriptsAlreadyLinked(resources.at(0));
    // Then only consider them included if every selected resource includes
    // the same javascripts in the same order.
    foreach(Resource * valid_resource, resources) {
        QStringList linked_bookpaths = GetJavascriptsAlreadyLinked(valid_resource);
        foreach(QString bookpath, checked_linked_bookpaths) {
            if (!linked_bookpaths.contains(bookpath)) {
                checked_linked_bookpaths.removeOne(bookpath);
            }
        }
    }
    // Save the paths included in all resources in order
    foreach(QString bookpath, checked_linked_bookpaths) {
        javascript_map.append(std::make_pair(bookpath, true));
    }
    // Save all the remaining paths and mark them not included
    foreach(Resource * resource, js_resources) {
        QString abookpath = resource->GetRelativePath();

        if (!checked_linked_bookpaths.contains(abookpath)) {
            javascript_map.append(std::make_pair(abookpath, false));
        }
    }
    return javascript_map;
}

QStringList MainWindow::GetJavascriptsAlreadyLinked(Resource *resource)
{
    HTMLResource *html_resource = qobject_cast<HTMLResource *>(resource);
    QStringList linked_javascripts;
    QStringList existing_javascripts;
    QStringList mtypes = QStringList() << "application/javascript" << "application/ecmascript" << "text/javascript";
    foreach(Resource * js_resource, m_Book->GetFolderKeeper()->GetResourceListByMediaTypes(mtypes)) {
        existing_javascripts.append(js_resource->GetRelativePath());
    }
    foreach(QString bookpath, html_resource->GetLinkedJavascripts()) {
        // Only list the javascript if it exists in the book
        if (existing_javascripts.contains(bookpath)) {
            linked_javascripts.append(bookpath);
        }
    }
    return linked_javascripts;
}


void MainWindow::RemoveResources(QList<Resource *> resources)
{
    // Provide the open tab list to ensure one tab stays open
    if (resources.count() > 0) {
        m_BookBrowser->RemoveResources(m_TabManager->GetTabResources(), resources);
    } else {
        m_BookBrowser->RemoveSelection(m_TabManager->GetTabResources());
    }

    // check if user deleted the html resource last shown in Preview
    // and if removed update Preview's cache resource, text, and location
    QList<Resource *> current_resources = m_Book->GetFolderKeeper()->GetResourceListByType(Resource::HTMLResourceType);
    if (!current_resources.contains(m_PreviousHTMLResource)) {
        m_PreviousHTMLResource = NULL;
        m_PreviousHTMLText = "";
        m_PreviousHTMLLocation = QList<ElementIndex>();
    }

    ShowMessageOnStatusBar(tr("File(s) deleted."));
}

bool MainWindow::EnsureNavigationDocument()
{
    if (!m_Book->GetOPF()->GetEpubVersion().startsWith('3') || m_Book->GetOPF()->GetNavResource()) return true;
    return RepairMissingNavigation();
}

bool MainWindow::RepairMissingNavigation()
{
    SaveTabData();
    NavigationRepair::Plan plan;
    QString error;
    if (!NavigationRepair::Prepare(m_Book, plan, error)) {
        Utility::DisplayStdErrorDialog(error);
        return false;
    }
    NavigationRepairDialog preview(plan, this);
    if (preview.exec() != QDialog::Accepted) return false;
    if (!NavigationRepair::Apply(m_Book, plan, error)) {
        Utility::DisplayStdErrorDialog(error);
        return false;
    }
    ResourcesAddedOrDeletedOrMoved();
    ShowMessageOnStatusBar(tr("Navigation document generated."));
    return true;
}

void MainWindow::EditTOCDialog()
{
    SaveTabData();
    if (!EnsureNavigationDocument()) return;

    QList<Resource *> resources = GetAllHTMLResources() + m_BookBrowser->AllMediaResources();
    EditTOC toc(m_Book, resources, this);

    if (toc.exec() != QDialog::Accepted) {
        ShowMessageOnStatusBar(tr("Edit Table of Contents cancelled."));
        return;
    }

    if (toc.DidSaveChanges()) {
        m_Book.data()->SetModified();
        ShowMessageOnStatusBar(tr("Table Of Contents edited."));
    } else {
        ShowMessageOnStatusBar(tr("No changes to save."));
    }
}

// For epub2 this set the NCX, for epub3 this sets the Nav TOC section
bool MainWindow::GenerateTOC(bool skip_selector)
{
    SaveTabData();
    if (m_Book->GetOPF()->GetEpubVersion().startsWith('3') && !m_Book->GetOPF()->GetNavResource()) {
        if (skip_selector) {
            ShowMessageOnStatusBar(tr("Generate a navigation document from the Table of Contents panel first."));
            return false;
        }
        if (!EnsureNavigationDocument()) return false;
    }
    QList<Resource *> resources = GetAllHTMLResources();

    if (resources.isEmpty()) {
        return false;
    }

    bool is_headings_changed = false;
    if (!skip_selector) {
        HeadingSelector toc(m_Book, this);

        if (toc.exec() != QDialog::Accepted) {
            ShowMessageOnStatusBar(tr("Generate TOC cancelled."));
            return false;
        }

        is_headings_changed = toc.IsBookChanged();
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);

    bool is_toc_changed = false;

    QString version = m_Book->GetConstOPF()->GetEpubVersion();

    if (version.startsWith('3')) {
        NavProcessor navproc(m_Book->GetOPF()->GetNavResource());
        is_toc_changed = navproc.GenerateTOCFromBookContents(m_Book.data());
    } else {
        // Regenerate the NCX regardless of whether headings were changed, in case the user erased it.
        // using GetNCX() here will never return a nullptr on epub2
        is_toc_changed = m_Book->GetNCX()->GenerateNCXFromBookContents(m_Book.data());
    }
    if (is_headings_changed || is_toc_changed) {
        // Reload the current tab to see visual impact if user changed heading level(s)
        // It might not have been the current tab, but what the heck, possible user has the NCX open even.
        ResourcesAddedOrDeletedOrMoved();
        m_Book.data()->SetModified();
        ShowMessageOnStatusBar(tr("Table Of Contents generated."));
    } else {
        ShowMessageOnStatusBar(tr("No Table Of Contents changes were necessary."));
    }

    QApplication::restoreOverrideCursor();
    return true;
}


bool MainWindow::CreateHTMLTOC()
{
    if (!EnsureNavigationDocument()) return false;
    SaveTabData();
    QApplication::setOverrideCursor(Qt::WaitCursor);

    QString version = m_Book->GetOPF()->GetEpubVersion();

    CSSResource* css_resource;
    bool found_css = false;
    foreach(Resource *resource, m_BookBrowser->AllCSSResources()) {
        if (resource->Filename() == SGC_TOC_CSS_FILENAME) {
            css_resource = qobject_cast<CSSResource *> (resource);
            found_css = true;
        }
    }

    // If HTML TOC CSS file does not exist look for a default file
    // in preferences directory and if none create one.
    if (!found_css) {
        QString css_path = Utility::DefinePrefsDir() + "/" + SGC_TOC_CSS_FILENAME;
        if (QFile::exists(css_path)) {
            // Need to make sure InitialLoad is done in newly added css resource object to prevent
            // blank css issues after a save to disk
            Resource * resource = m_Book->GetFolderKeeper()->AddContentFileToFolder(css_path);
            css_resource = qobject_cast<CSSResource *> (resource);
            css_resource->InitialLoad();
        } else {
            css_resource = m_BookBrowser->CreateHTMLTOCCSSFile();
        }
    }

    HTMLResource *tocResource = NULL;
    HTMLResource *navResource = m_Book->GetOPF()->GetNavResource();
    QList<HTMLResource *> htmlResources;

    // list is built in spine order by the BookBrowser
    QList<Resource *> resources = GetAllHTMLResources();
    if (version.startsWith("3")) {
        if (!m_Book->GetConstOPF()->isNavInSpine()) {
            resources.removeOne(m_Book->GetConstOPF()->GetNavResource());
        }
    }
    foreach(Resource * resource, resources) {
        HTMLResource *htmlResource = qobject_cast<HTMLResource *>(resource);
        if (htmlResource) {

            htmlResources.append(htmlResource);

            // prevent the nav resource from being chosen or used for an html toc
            if (htmlResource != navResource) {

                // Check if this is an existing HTML toc file.
                QString semantic_code;
                if (version.startsWith('3')) {
                    NavProcessor navproc(navResource);
                    semantic_code = navproc.GetLandmarkCodeForResource(htmlResource);
                } else {
                    semantic_code = m_Book->GetOPF()->GetGuideSemanticCodeForResource(htmlResource);
                }
                if (semantic_code == "toc") {
                    tocResource = htmlResource;
                } else if (resource->Filename() == HTML_TOC_FILE && tocResource == NULL) {
                    tocResource = htmlResource;
                }
            }
        }
    }

    if (tocResource != NULL) {
        QApplication::restoreOverrideCursor();
        QString msg = tr("An existing HTML Table of Contents file has been found.");
        if (!ProceedToOverwrite(msg, tocResource->ShortPathName())) {
            tocResource = NULL;
        }
        QApplication::setOverrideCursor(Qt::WaitCursor);
    }

    // If you found an existing one, close the tab so the focus
    // saving doesn't overwrite the text we are replacing in the resource.
    if (tocResource != NULL) {
        m_TabManager->CloseTabForResource(tocResource);
    }

    // Create the an HTMLResource for the TOC if it doesn't exit.
    if (tocResource == NULL) {
        tocResource = m_Book->CreateEmptyHTMLFile();
        tocResource->RenameTo(HTML_TOC_FILE);
        htmlResources.insert(0, tocResource);
        m_Book->GetOPF()->UpdateSpineOrder(htmlResources);
    }

    // Get Primary language from the OPF and use it to Translate "toc" for title
    QString lang = m_Book->GetOPF()->GetPrimaryBookLanguage();
    QString title = Landmarks::instance().GetTitle("toc", lang);
    TOCHTMLWriter toc(tocResource->GetRelativePath(),
                      css_resource->GetRelativePath(),
                      m_TableOfContents->GetRootEntry(),
                      title);
    tocResource->SetText(toc.WriteXML(version));

    // For epub3 now allow multiple landmarks with the toc semantic set, this is legal as long
    // as only the toc nav exists uniquely

    // Setting a semantic on a resource that already has it set will remove the semantic.
    // Unless you pass toggle as false as the final parameter
    if (version.startsWith('3')) {
        NavProcessor navproc(navResource);
        navproc.AddLandmarkCode(tocResource, "toc", false);
    } else {
        m_Book->GetOPF()->AddGuideSemanticCode(tocResource, "toc", false);
    }
    m_Book->SetModified();
    m_BookBrowser->Refresh();
    OpenResource(tocResource);
    QApplication::restoreOverrideCursor();
    return true;
}


void MainWindow::ChangeCasing(QAction* act)
{
    ContentTab *tab = GetCurrentContentTab();

    if (tab == NULL) {
        return;
    }

    QString name = act->objectName();
    Utility::Casing casing;

    if (name.contains("lowercase", Qt::CaseInsensitive)) {
        casing = Utility::Casing_Lowercase;
    }
    if (name.contains("uppercase", Qt::CaseInsensitive)) {
        casing = Utility::Casing_Uppercase;
    }
    if (name.contains("titlecase", Qt::CaseInsensitive)) {
        casing = Utility::Casing_Titlecase;
    }
    if (name.contains("capitalize", Qt::CaseInsensitive)) {
        casing = Utility::Casing_Capitalize;
    }

    tab->ChangeCasing(casing);
}

void MainWindow::MarkSelection()
{
    ContentTab *tab = GetCurrentContentTab();
    if (tab == NULL) {
        return;
    }
    bool marked = tab->MarkSelection();
    m_FindReplace->ShowHideMarkedText(marked);
    m_FindReplacePlus->ShowHideMarkedText(marked); // modified: FindReplacePlus
    if (marked) {
        ShowMessageOnStatusBar(tr("Text selection marked."));
    } else {
        ShowMessageOnStatusBar(tr("Text selection unmarked."));
    }
}

void MainWindow::ClearMarkedText(ContentTab *old_tab)
{
    bool cleared = false;
    if (old_tab) {
        cleared = old_tab->ClearMarkedText();
    } else {
        ContentTab *tab = GetCurrentContentTab();
        if (tab == NULL) {
            return;
        }
        cleared = tab->ClearMarkedText();
    }
    if (cleared) {
        // Only show message if there was a selection to clear.
        ShowMessageOnStatusBar(tr("Text selection unmarked."));
    }

    m_FindReplace->ShowHideMarkedText(false);
    m_FindReplacePlus->ShowHideMarkedText(false); //modified: FindReplacePlus
}

void MainWindow::CodeView()
{
    UpdateBrowserSelectionToTab();
}

void MainWindow::SearchEditorDialog(SearchEditorModel::searchEntry *search_entry)
{
    // non-modal dialog
    m_SearchEditor->show();
    m_SearchEditor->raise();
    m_SearchEditor->activateWindow();

    if (search_entry) {
        m_SearchEditor->AddEntry(search_entry->is_group, search_entry, false);
    }
}

void MainWindow::ClipEditorDialog(ClipEditorModel::clipEntry *clip_entry)
{
    // non-modal dialog
    m_ClipEditor->show();
    m_ClipEditor->raise();
    m_ClipEditor->activateWindow();

    if (clip_entry) {
        m_ClipEditor->AddEntry(clip_entry->is_group, clip_entry, false);
    }
}

void MainWindow::CloseAllTabs()
{
    m_TabManager->CloseAllTabs();
}

void MainWindow::SaveTabData()
{
    SaveFloatingStylesheets();
    m_TabManager->SaveTabData();
}

void MainWindow::MetaEditorDialog()
{
    MetaEditor medit(this);
    if (medit.exec() != QDialog::Accepted) {
        ShowMessageOnStatusBar(tr("Metadata Editor cancelled."));
        return;
    }
    ShowMessageOnStatusBar(tr("Metadata edited."));
    m_Book->SetModified();
}

void MainWindow::UserGuide()
{
    QDesktopServices::openUrl(QUrl(USER_GUIDE_URL));
}


void MainWindow::Donate()
{
    QDesktopServices::openUrl(QUrl(DONATE));
}


void MainWindow::SigilWebsite()
{
    QDesktopServices::openUrl(QUrl(SIGIL_WEBSITE));
}


void MainWindow::AboutDialog()
{
    About about(this);
    about.exec();
}


void MainWindow::PreferencesDialog()
{
    if (m_IsClosing) return;

    // QApplication keeps a single modalWindowList across multiple main
    // windows and this list is not updated until modal dialog is deleted

    Preferences prefers(this);
    prefers.exec();

    if (prefers.isReloadTabsRequired()) {
        m_TabManager->ReopenTabs();
        m_BookBrowser->Refresh();
    } else if (prefers.isRefreshBookBrowserRequired()) {
        m_BookBrowser->Refresh();
    } else if (prefers.isRefreshSpellingHighlightingRequired()) {
        RefreshSpellingHighlighting();
        // Make sure menu state is set
        SettingsStore settings;
        ui.actionAutoSpellCheck->setChecked(settings.spellCheck());
    }
    if (prefers.isRefreshClipHistoryLimitRequired()) {
        SettingsStore settings;
        m_ClipboardHistoryLimit = settings.clipboardHistoryLimit();
    }
    if (prefers.isReloadPreviewRequired()) {
        if (m_PreviewWindow) {
            UpdatePreview();
        }
    }
    //----------------- modified: RefreshToolBarPlugins ---------------
    if (prefers.isRefreshToolBarPluginsRequired()) {
        loadPluginsMenu();
    }
    //-----------------------------------------------------------------
    //----------------- modified: FindReplacePlus ---------------
    if (prefers.isRefreshFindRepWidgetRequired()) {
        changeFindReplaceMode();
    }
    //-----------------------------------------------------------

    if (m_SelectCharacter->isVisible()) {
        // To ensure any font size changes are immediately applied.
        m_SelectCharacter->show();
    }
    SettingsStore ss;
    if (ss.fileDropZoneEnabled()) {
        m_lbDropZone->show();
    } else {
        m_lbDropZone->hide();
    }
    loadPluginsMenu();
    UpdateAutomationMenu();
    ConfigureAgentProvider();
}


void MainWindow::ManagePluginsDialog()
{
    if (m_IsClosing) return;

    Preferences prefers(this);
    prefers.makeActive(Preferences::PluginsPrefs);
    prefers.exec();

    // other preferences may have been changed as well
    if (prefers.isReloadTabsRequired()) {
        m_TabManager->ReopenTabs();
        m_BookBrowser->Refresh();
    } else if (prefers.isRefreshBookBrowserRequired()) {
        m_BookBrowser->Refresh();
    } else if (prefers.isRefreshSpellingHighlightingRequired()) {
        RefreshSpellingHighlighting();
        // Make sure menu state is set
        SettingsStore settings;
        ui.actionAutoSpellCheck->setChecked(settings.spellCheck());
    }
    if (prefers.isRefreshClipHistoryLimitRequired()) {
        SettingsStore settings;
        m_ClipboardHistoryLimit = settings.clipboardHistoryLimit();
    }

    if (m_SelectCharacter->isVisible()) {
        // To ensure any font size changes are immediately applied.
        m_SelectCharacter->show();
    }
    SettingsStore ss;
    if (ss.fileDropZoneEnabled()) {
        m_lbDropZone->show();
    } else {
        m_lbDropZone->hide();
    }
    loadPluginsMenu();
    UpdateAutomationMenu();
    ConfigureAgentProvider();
}

void MainWindow::updateToolTipsOnPluginIcons()
{
    SettingsStore ss;
    QStringList namemap = ss.pluginMap();
    int i=0;
    foreach(QAction* pa, m_qlactions) {
        QString pname = tr("RunPlugin") + QString::number(i+1);
        if (namemap.count() > i) pname = namemap.at(i);
        pa->setToolTip(pname);
        i++;
    }
}

void MainWindow::updateToolTipsOnAutomateIcons()
{
    SettingsStore ss;
    QStringList namemap = ss.automateMap();
    int i=0;
    foreach(QAction* aa, m_auactions) {
        QString lname = tr("RunAutomate") + QString::number(i+1);
        if (namemap.count() > i) lname = namemap.at(i);
        aa->setToolTip(lname);
        i++;
    }
}

//----------modified: NormalizedOPF--------------
bool MainWindow::NormalizedOPF()
{
    m_ValidationResultsView->LoadResults(m_ValidationResultsView->correctOPF());
    return true;
}
//-----------------------------------------------

bool MainWindow::WellFormedCheckEpub()
{
    m_ValidationResultsView->ValidateCurrentBook();
    return true;
}


bool MainWindow::CharLessThan(const QChar &s1, const QChar &s2)
{
    return s1 < s2;
}


bool MainWindow::ValidateStylesheetsWithW3C()
{
    SaveTabData();
    QList<Resource *> css_resources = m_BookBrowser->AllCSSResources();

    if (css_resources.isEmpty()) {
        ShowMessageOnStatusBar(tr("This EPUB does not contain any CSS stylesheets to validate."));
        return true;
    }

    foreach(Resource * resource, css_resources) {
        CSSResource *css_resource = qobject_cast<CSSResource *>(resource);
        css_resource->ValidateStylesheetWithW3C();
    }
    return true;
}


bool MainWindow::RenameClassInHtml(const QString& oldname, const QString& newname)
{
    ContentTab *tab = GetCurrentContentTab();
    CSSResource* css_resource = NULL;
    if (tab != NULL) {
        css_resource = qobject_cast<CSSResource *>(tab->GetLoadedResource());
    }
    if (css_resource == NULL) return false;
    QString css_bookpath = css_resource->GetRelativePath();
    SaveTabData();
    return m_Book->RenameClassInHTML(css_bookpath, oldname, newname);
}

bool MainWindow::ReformatAllStylesheets(bool multiple_line_format)
{
    SaveTabData();
    QList<Resource *> css_resources = m_BookBrowser->AllCSSResources();

    if (css_resources.isEmpty()) {
        ShowMessageOnStatusBar(tr("This EPUB does not contain any CSS stylesheets to reformat."));
        return true;
    }

    foreach(Resource * resource, css_resources) {
        CSSResource *css_resource = qobject_cast<CSSResource *>(resource);
        css_resource->ReformatCSS(multiple_line_format);
    }
    return true;
}

void MainWindow::ChangeSignalsWhenTabChanges(ContentTab *old_tab, ContentTab *new_tab)
{
    // qDebug() << "in ChangesSignalWhenTabChanges " << old_tab << new_tab;
    if (old_tab == new_tab) return;
    BreakTabConnections(old_tab);
    MakeTabConnections(new_tab);
    // Clear selection if the tab changed.
    ClearMarkedText(old_tab);
}


void MainWindow::UpdateMWState(bool set_tab_state)
{
    ContentTab *tab = GetCurrentContentTab();

    if (tab == NULL || !tab->GetLoadedResource()) {
        m_LastPasteTarget = nullptr;
        DBG qDebug() << "UpdateMWState had current tab Null so reset m_LastPasteTarget";
        return;
    }

    Resource::ResourceType type = tab->GetLoadedResource()->Type();

    if (type == Resource::ImageResourceType ||
        type == Resource::VideoResourceType ||
        type == Resource::AudioResourceType ||
        type == Resource::PdfResourceType ||
        type == Resource::FontResourceType) {
        // change to non-text based tab which in no PasteTarget
        m_LastPasteTarget = nullptr;
        DBG qDebug() << "UpdateMWState, tab changed to non-text tab so reset m_LastPasteTarget: ";
    }

    if (type == Resource::HTMLResourceType) {
        if (set_tab_state) {
            FlowTab *ftab = qobject_cast<FlowTab *>(tab);

            if (ftab) {
                ftab->ReloadTabIfPending();
            }
            ClearMarkedText();
        }

        SetStateActionsCodeView();
    } else if (type == Resource::CSSResourceType) {
        SetStateActionsCSSView();
    } else if (type == Resource::XMLResourceType ||
               type == Resource::OPFResourceType ||
               type == Resource::NCXResourceType ||
               type == Resource::MiscTextResourceType ||
               type == Resource::SVGResourceType ||
               type == Resource::TextResourceType) {
        SetStateActionsRawView();
    } else {
        SetStateActionsStaticView();
    }
}


void MainWindow::UpdateUIOnTabChanges()
{
    ContentTab *tab = m_TabManager->GetCurrentContentTab();

    if (tab == NULL || !tab->GetLoadedResource()) {
        return;
    }

    // Set enabled state based on current tab capabilities.
    ui.actionUndo               ->setEnabled(tab->UndoEnabled());
    ui.actionRedo               ->setEnabled(tab->RedoEnabled());
    ui.actionCut                ->setEnabled(tab->CutEnabled());
    ui.actionCopy               ->setEnabled(tab->CopyEnabled());
    ui.actionPaste              ->setEnabled(tab->PasteEnabled());
    ui.actionPasteRichText      ->setEnabled(tab->PasteRichTextEnabled());// modified: AddPasteRichText
    ui.actionDeleteLine         ->setEnabled(tab->DeleteLineEnabled());
    ui.actionAddToIndex         ->setEnabled(tab->AddToIndexEnabled());
    ui.actionMarkForIndex       ->setEnabled(tab->MarkForIndexEnabled());
    ui.actionRemoveFormatting   ->setEnabled(tab->RemoveFormattingEnabled());
    ui.actionRemoveTagPair      ->setEnabled(tab->RemoveTagPairEnabled());
    // Set whether icons are checked
    ui.actionBold           ->setChecked(tab->BoldChecked());
    ui.actionItalic         ->setChecked(tab->ItalicChecked());
    ui.actionUnderline      ->setChecked(tab->UnderlineChecked());
    ui.actionStrikethrough  ->setChecked(tab->StrikethroughChecked());
    ui.actionSubscript      ->setChecked(tab->SubscriptChecked());
    ui.actionSuperscript    ->setChecked(tab->SuperscriptChecked());
    ui.actionAlignLeft      ->setChecked(tab->AlignLeftChecked());
    ui.actionAlignRight     ->setChecked(tab->AlignRightChecked());
    ui.actionAlignCenter    ->setChecked(tab->AlignCenterChecked());
    ui.actionAlignJustify   ->setChecked(tab->AlignJustifyChecked());
    ui.actionInsertBulletedList ->setChecked(tab->BulletListChecked());
    ui.actionInsertNumberedList ->setChecked(tab->NumberListChecked());
    // State of zoom controls depends on current tab/view
    float zoom_factor = GetZoomFactor();
    UpdateZoomLabel(zoom_factor);
    UpdateZoomSlider(zoom_factor);
    UpdateCursorPositionLabel(tab->GetCursorLine(), tab->GetCursorColumn(), tab->GetCursorCodepoint());
    SelectEntryOnHeadingToolbar(tab->GetCaretElementName());
}


void MainWindow::UpdateUIWhenTabsSwitch()
{
    ContentTab *tab = m_TabManager->GetCurrentContentTab();

    if (tab == NULL) {
        return;
    }

    tab->UpdateDisplay();
    UpdateMWState();
    ClearMarkedText();
}


void MainWindow::UpdateUIOnTabCountChange()
{
    ui.actionNextTab       ->setEnabled(m_TabManager->GetTabCount() > 1);
    ui.actionPreviousTab   ->setEnabled(m_TabManager->GetTabCount() > 1);
    ui.actionCloseTab      ->setEnabled(m_TabManager->GetTabCount() > 1);
    ui.actionCloseOtherTabs->setEnabled(m_TabManager->GetTabCount() > 1);
    if (m_SplitEditorDownAction) {
        m_SplitEditorDownAction->setEnabled(!m_TabManager->IsSplit());
    }
    if (m_JoinEditorGroupsAction) {
        m_JoinEditorGroupsAction->setEnabled(m_TabManager->IsSplit());
    }
    if (m_FocusLowerEditorGroupAction) {
        m_FocusLowerEditorGroupAction->setEnabled(m_TabManager->IsSplit());
    }
}


void MainWindow::SetStateActionsCodeView()
{
    bool editing_epub3 = m_Book->GetOPF()->GetEpubVersion().startsWith("3");
    ui.actionPrintPreview->setEnabled(true);
    ui.actionPrint->setEnabled(true);
    ui.actionSplitSection->setEnabled(true);
    ui.actionInsertSGFSectionMarker->setEnabled(true);
    ui.actionInsertFile->setEnabled(true);
    ui.actionInsertSpecialCharacter->setEnabled(true);
    ui.actionInsertId->setEnabled(true);
    ui.actionInsertClip->setEnabled(editing_epub3);
    ui.actionInsertRole->setEnabled(editing_epub3);
    ui.actionInsertHyperlink->setEnabled(true);
    ui.actionInsertClosingTag->setEnabled(true);
    ui.actionPasteClipboardHistory->setEnabled(true);
    ui.actionBold         ->setEnabled(true);
    ui.actionItalic       ->setEnabled(true);
    ui.actionUnderline    ->setEnabled(true);
    ui.actionStrikethrough->setEnabled(true);
    ui.actionSubscript    ->setEnabled(true);
    ui.actionSuperscript  ->setEnabled(true);
    ui.actionAlignLeft   ->setEnabled(true);
    ui.actionAlignCenter ->setEnabled(true);
    ui.actionAlignRight  ->setEnabled(true);
    ui.actionAlignJustify->setEnabled(true);
    ui.actionDecreaseIndent->setEnabled(true);
    ui.actionIncreaseIndent->setEnabled(true);
    ui.actionTextDirectionLTR    ->setEnabled(true);
    ui.actionTextDirectionRTL    ->setEnabled(true);
    ui.actionTextDirectionDefault->setEnabled(true);
    ui.actionInsertBulletedList->setEnabled(false);
    ui.actionInsertNumberedList->setEnabled(false);
    ui.actionRemoveFormatting->setEnabled(true);
    ui.actionRemoveTagPair->setEnabled(true);
    ui.menuHeadings->setEnabled(true);
    ui.actionHeading1->setEnabled(true);
    ui.actionHeading2->setEnabled(true);
    ui.actionHeading3->setEnabled(true);
    ui.actionHeading4->setEnabled(true);
    ui.actionHeading5->setEnabled(true);
    ui.actionHeading6->setEnabled(true);
    ui.actionHeadingNormal->setEnabled(true);
    ui.actionInsertBulletedList ->setEnabled(true);
    ui.actionInsertNumberedList ->setEnabled(true);
    ui.actionCasingLowercase  ->setEnabled(true);
    ui.actionCasingUppercase  ->setEnabled(true);
    ui.actionCasingTitlecase ->setEnabled(true);
    ui.actionCasingCapitalize ->setEnabled(true);
    ui.actionFind->setEnabled(true);
    ui.actionHideFind->setEnabled(true);
    ui.actionFindNext->setEnabled(true);
    ui.actionFindPrevious->setEnabled(true);
    ui.actionReplaceCurrent->setEnabled(true);
    ui.actionReplaceNext->setEnabled(true);
    ui.actionReplacePrevious->setEnabled(true);
    ui.actionReplaceAll->setEnabled(true);
    ui.actionCount->setEnabled(true);
    ui.actionDryRun->setEnabled(true);
    ui.actionFilterReplaceAll->setEnabled(true);
    ui.actionRestartSearch->setEnabled(true);
    ui.actionMarkSelection->setEnabled(true);
    ui.menuSearchCurrentFile->setEnabled(true);
    ui.actionFindNextInFile->setEnabled(true);
    ui.actionReplaceNextInFile->setEnabled(true);
    ui.actionReplaceAllInFile->setEnabled(true);
    ui.actionCountInFile->setEnabled(true);
    ui.actionGoToLine->setEnabled(true);
    ui.actionGoToLinkOrStyle->setEnabled(true);
    ui.actionAddMisspelledWord->setEnabled(true);
    ui.actionIgnoreMisspelledWord->setEnabled(true);
    ui.actionAutoSpellCheck->setEnabled(true);
    ui.actionHeadingDivision->setEnabled(true); //modified: actionHeadingDivision
    ui.actionSplitTagOrAddBreak->setEnabled(true);//modified: SplitTagOrAddBreak
    ui.actionMergeNextElement->setEnabled(true);//modified: MergeNextElement
    UpdateUIOnTabChanges();
    m_FindReplace->ShowHide();
    m_FindReplacePlus->ShowHide(); //modified: FindReplacePlus
}

void MainWindow::SetStateActionsCSSView()
{
    SetStateActionsRawView();
    ui.actionBold         ->setEnabled(true);
    ui.actionItalic       ->setEnabled(true);
    ui.actionUnderline    ->setEnabled(true);
    ui.actionStrikethrough->setEnabled(true);
    ui.actionAlignLeft   ->setEnabled(true);
    ui.actionAlignCenter ->setEnabled(true);
    ui.actionAlignRight  ->setEnabled(true);
    ui.actionAlignJustify->setEnabled(true);
    ui.actionTextDirectionLTR    ->setEnabled(true);
    ui.actionTextDirectionRTL    ->setEnabled(true);
    ui.actionTextDirectionDefault->setEnabled(true);
    UpdateUIOnTabChanges();
}

void MainWindow::SetStateActionsRawView()
{
    ui.actionPrintPreview->setEnabled(true);
    ui.actionPrint->setEnabled(true);
    ui.actionSplitSection->setEnabled(false);
    ui.actionInsertSGFSectionMarker->setEnabled(false);
    ui.actionInsertFile->setEnabled(false);
    ui.actionInsertSpecialCharacter->setEnabled(true);
    ui.actionInsertId->setEnabled(false);
    ui.actionInsertClip->setEnabled(false);
    ui.actionInsertRole->setEnabled(false);
    ui.actionInsertHyperlink->setEnabled(false);
    ui.actionInsertClosingTag->setEnabled(false);
    ui.actionPasteClipboardHistory->setEnabled(true);
    ui.actionBold         ->setEnabled(false);
    ui.actionItalic       ->setEnabled(false);
    ui.actionUnderline    ->setEnabled(false);
    ui.actionStrikethrough->setEnabled(false);
    ui.actionSubscript    ->setEnabled(false);
    ui.actionSuperscript  ->setEnabled(false);
    ui.actionAlignLeft   ->setEnabled(false);
    ui.actionAlignCenter ->setEnabled(false);
    ui.actionAlignRight  ->setEnabled(false);
    ui.actionAlignJustify->setEnabled(false);
    ui.actionDecreaseIndent->setEnabled(false);
    ui.actionIncreaseIndent->setEnabled(false);
    ui.actionTextDirectionLTR    ->setEnabled(false);
    ui.actionTextDirectionRTL    ->setEnabled(false);
    ui.actionTextDirectionDefault->setEnabled(false);
    ui.actionInsertBulletedList->setEnabled(false);
    ui.actionInsertNumberedList->setEnabled(false);
    ui.actionRemoveFormatting->setEnabled(false);
    ui.actionRemoveTagPair->setEnabled(false);
    ui.menuHeadings->setEnabled(false);
    ui.actionHeading1->setEnabled(false);
    ui.actionHeading2->setEnabled(false);
    ui.actionHeading3->setEnabled(false);
    ui.actionHeading4->setEnabled(false);
    ui.actionHeading5->setEnabled(false);
    ui.actionHeading6->setEnabled(false);
    ui.actionHeadingNormal->setEnabled(false);
    ui.actionCasingLowercase  ->setEnabled(true);
    ui.actionCasingUppercase  ->setEnabled(true);
    ui.actionCasingTitlecase ->setEnabled(true);
    ui.actionCasingCapitalize ->setEnabled(true);
    ui.actionFind->setEnabled(true);
    ui.actionHideFind->setEnabled(true);
    ui.actionFindNext->setEnabled(true);
    ui.actionFindPrevious->setEnabled(true);
    ui.actionReplaceCurrent->setEnabled(true);
    ui.actionReplaceNext->setEnabled(true);
    ui.actionReplacePrevious->setEnabled(true);
    ui.actionReplaceAll->setEnabled(true);
    ui.actionCount->setEnabled(true);
    ui.actionDryRun->setEnabled(true);
    ui.actionFilterReplaceAll->setEnabled(true);
    ui.actionRestartSearch->setEnabled(true);
    ui.actionMarkSelection->setEnabled(true);
    ui.menuSearchCurrentFile->setEnabled(true);
    ui.actionFindNextInFile->setEnabled(true);
    ui.actionReplaceNextInFile->setEnabled(true);
    ui.actionReplaceAllInFile->setEnabled(true);
    ui.actionCountInFile->setEnabled(true);
    ui.actionGoToLine->setEnabled(true);
    ui.actionGoToLinkOrStyle->setEnabled(false);
    ui.actionAddMisspelledWord->setEnabled(false);
    ui.actionIgnoreMisspelledWord->setEnabled(false);
    ui.actionAutoSpellCheck->setEnabled(false);
    ui.actionHeadingDivision->setEnabled(false); // modified: actionHeadingDivision
    UpdateUIOnTabChanges();
    m_FindReplace->ShowHide();
    m_FindReplacePlus->ShowHide(); //modified: FindReplacePlus
}

void MainWindow::SetStateActionsStaticView()
{
    ui.actionPrintPreview->setEnabled(true);
    ui.actionPrint->setEnabled(true);
    ui.actionSplitSection->setEnabled(false);
    ui.actionInsertSGFSectionMarker->setEnabled(false);
    ui.actionInsertFile->setEnabled(false);
    ui.actionInsertSpecialCharacter->setEnabled(false);
    ui.actionInsertId->setEnabled(false);
    ui.actionInsertClip->setEnabled(false);
    ui.actionInsertRole->setEnabled(false);
    ui.actionInsertHyperlink->setEnabled(false);
    ui.actionInsertClosingTag->setEnabled(false);
    ui.actionUndo->setEnabled(false);
    ui.actionRedo->setEnabled(false);
    ui.actionPasteClipboardHistory->setEnabled(false);
    ui.actionBold         ->setEnabled(false);
    ui.actionItalic       ->setEnabled(false);
    ui.actionUnderline    ->setEnabled(false);
    ui.actionStrikethrough->setEnabled(false);
    ui.actionSubscript    ->setEnabled(false);
    ui.actionSuperscript  ->setEnabled(false);
    ui.actionAlignLeft   ->setEnabled(false);
    ui.actionAlignCenter ->setEnabled(false);
    ui.actionAlignRight  ->setEnabled(false);
    ui.actionAlignJustify->setEnabled(false);
    ui.actionDecreaseIndent->setEnabled(false);
    ui.actionIncreaseIndent->setEnabled(false);
    ui.actionTextDirectionLTR    ->setEnabled(false);
    ui.actionTextDirectionRTL    ->setEnabled(false);
    ui.actionTextDirectionDefault->setEnabled(false);
    ui.actionInsertBulletedList->setEnabled(false);
    ui.actionInsertNumberedList->setEnabled(false);
    ui.actionRemoveFormatting->setEnabled(false);
    ui.actionRemoveTagPair->setEnabled(false);
    ui.menuHeadings->setEnabled(false);
    ui.actionHeading1->setEnabled(false);
    ui.actionHeading2->setEnabled(false);
    ui.actionHeading3->setEnabled(false);
    ui.actionHeading4->setEnabled(false);
    ui.actionHeading5->setEnabled(false);
    ui.actionHeading6->setEnabled(false);
    ui.actionHeadingNormal->setEnabled(false);
    ui.actionCasingLowercase  ->setEnabled(false);
    ui.actionCasingUppercase  ->setEnabled(false);
    ui.actionCasingTitlecase ->setEnabled(false);
    ui.actionCasingCapitalize ->setEnabled(false);
    ui.actionFind->setEnabled(false);
    ui.actionHideFind->setEnabled(false);
    ui.actionFindNext->setEnabled(false);
    ui.actionFindPrevious->setEnabled(false);
    ui.actionReplaceCurrent->setEnabled(false);
    ui.actionReplaceNext->setEnabled(false);
    ui.actionReplacePrevious->setEnabled(false);
    ui.actionReplaceAll->setEnabled(false);
    ui.actionCount->setEnabled(false);
    ui.actionDryRun->setEnabled(false);
    ui.actionFilterReplaceAll->setEnabled(false);
    ui.actionRestartSearch->setEnabled(false);
    ui.actionMarkSelection->setEnabled(false);
    ui.menuSearchCurrentFile->setEnabled(false);
    ui.actionFindNextInFile->setEnabled(false);
    ui.actionReplaceNextInFile->setEnabled(false);
    ui.actionReplaceAllInFile->setEnabled(false);
    ui.actionCountInFile->setEnabled(false);
    ui.actionGoToLine->setEnabled(false);
    ui.actionGoToLinkOrStyle->setEnabled(false);
    ui.actionAddMisspelledWord->setEnabled(false);
    ui.actionIgnoreMisspelledWord->setEnabled(false);
    ui.actionAutoSpellCheck->setEnabled(false);
    UpdateUIOnTabChanges();
    // Only hide window, don't save closed state since its temporary
    m_FindReplace->hide();
}

void MainWindow::SetupPreviewTimer()
{
    SettingsStore ss;
    int tv = ss.uiPreviewTimeout();
    m_PreviewTimer.setSingleShot(true);
    m_PreviewTimer.setInterval(tv);
    connect(&m_PreviewTimer, SIGNAL(timeout()), this, SLOT(UpdatePreview()));
    m_PreviewTimer.stop();
}

void MainWindow::UpdatePreviewRequest()
{
    DBG qDebug() << "UpdatePreviewRequest has started its timer";
    if (m_PreviewTimer.isActive()) {
        m_PreviewTimer.stop();
    }
    m_PreviewTimer.start();
}

void MainWindow::UpdatePreviewTabRequest()
{
    m_SaveTab = true;
    UpdatePreviewRequest();
}


void MainWindow::ScrollPreview(bool force)
{
    // A pending page refresh will read the latest caret from the edited source.
    if (m_IsClosing || (!force && m_PreviewTimer.isActive())) return;
    auto *tab = qobject_cast<FlowTab *>(GetCurrentContentTab());
    if (!tab || !tab->IsLoadingFinished() || !tab->GetLoadedResource()) return;

    const auto location = tab->GetCaretLocation();
    SelectEntryOnHeadingToolbar(tab->GetCaretElementName());
    m_PreviewWindow->ScrollTo(location, force);
}


void MainWindow::UpdatePreview()
{

    if (m_IsClosing) return;

    // Apply pending CSS to its own file before reloading the current chapter.
    // Stop the requests raised by these writes since this update handles them.
    SaveFloatingStylesheets();
    m_PreviewTimer.stop();

    DBG qDebug() << "MW: UpdatePreview()";

    QString text;
    QList<ElementIndex> location;
    HTMLResource *html_resource;

    ContentTab *tab = GetCurrentContentTab();
    if (tab != NULL) {

        // Save Tab if update requested from a TextTab tab like CSS or SVG tabs
        if (m_SaveTab) {
            m_SaveTab = false;
            tab->SaveTabContent();
            DBG qDebug() << "MW: UpdatePreview requested from CSS or SVG - saving tab content";
            m_PreviewWindow->setCacheClearNeeded();
        }

        html_resource = qobject_cast<HTMLResource *>(tab->GetLoadedResource());

        // handle any memory cache clearing inside Preview

        // handles all cases of non-html resource in front tab
        if (!html_resource) {
            DBG qDebug() << "MW: UpdatePreview to non-html resource, using Previous";
            // note: must handle case of m_PreviousHTMLResource being deleted by user
            // see RemoveResources()
            html_resource = m_PreviousHTMLResource;
        } else {
            m_PreviousHTMLResource = NULL;
        }

        if (html_resource) {
            FlowTab *flow_tab = qobject_cast<FlowTab *>(tab);
            if (flow_tab) {
                // Make sure the document is loaded.  As soon as the views are created
                // signals are sent that it has changed which requests Preview to update
                // so these need to be ignored.  Once the document is loaded it signals again.
                if (!flow_tab->IsLoadingFinished()) {
                    DBG qDebug() << "Flow Tab IsLoadingFinished returned false";
                    return;
                }
                text = flow_tab->GetText();
                location = flow_tab->GetCaretLocation();
                SelectEntryOnHeadingToolbar(flow_tab->GetCaretElementName());
                DBG qDebug() << "MW: UpdatePreview using flow_tab Caret Location";
            } else {
                text = m_PreviousHTMLText;
                location = m_PreviousHTMLLocation;
            }
            m_PreviousHTMLResource = html_resource;
            m_PreviousHTMLText = text;
            m_PreviousHTMLLocation = location;

            DBG qDebug() << "MW: Invoking UpdatePage with: " << html_resource->GetRelativePath();
            DBG { foreach(ElementIndex ei, location) qDebug()<< "     name: " << ei.name << " index: " << ei.index;}

            bool res = m_PreviewWindow->UpdatePage(html_resource->GetFullPath(), text, location, !flow_tab);
            if (!res) {
                DBG qDebug() << "UpdatePage returned false! - retry";
                m_PreviewTimer.start();
            }
        }
    }
}

void MainWindow::InspectHTML()
{
    ToggleDeveloperTools(true);
}

void MainWindow::ToggleDeveloperTools(bool show)
{
    if (!m_PreviewWindow) {
        return;
    }
    if (show) {
        m_PreviewWindow->show();
        m_PreviewWindow->raise();
        UpdatePreview();
    }
    m_PreviewWindow->SetDevToolsVisible(show);
}

void MainWindow::SplitEditorDown()
{
    if (m_TabManager) {
        m_TabManager->SplitEditorDown();
    }
}

void MainWindow::JoinEditorGroups()
{
    if (m_TabManager) {
        m_TabManager->JoinEditorGroups();
    }
}

void MainWindow::FocusUpperEditorGroup()
{
    if (m_TabManager) {
        m_TabManager->FocusUpperEditorGroup();
    }
}

void MainWindow::FocusLowerEditorGroup()
{
    if (m_TabManager) {
        m_TabManager->FocusLowerEditorGroup();
    }
}

void MainWindow::UpdateCursorPositionLabel(int line, int column, int codepoint)
{
    QString name = "";
    if (line > 0 && column > 0) {
        name = CodepointNames::instance().GetName(codepoint);
	QString cp = " (" + QString("U+%1").arg(codepoint, 4, 16, QLatin1Char('0')).toUpper() + ")";
        QString l = QString::number(line);
        QString c = QString::number(column);
        if (codepoint < 0) cp = "";
        m_lbCursorPosition->setText(tr("%1%2 - Line: %3, Col: %4").arg(name).arg(cp).arg(l).arg(c));
        m_lbCursorPosition->show();
    } else {
        m_lbCursorPosition->clear();
        m_lbCursorPosition->hide();
    }
}

void MainWindow::SliderZoom(int slider_value)
{
    ContentTab *tab = m_TabManager->GetCurrentContentTab();

    if (tab == NULL) {
        return;
    }

    float new_zoom_factor     = SliderRangeToZoomFactor(slider_value);
    float current_zoom_factor = GetZoomFactor();

    // We try to prevent infinite loops...
    if (!qFuzzyCompare(new_zoom_factor, current_zoom_factor)) {
        ZoomByFactor(new_zoom_factor);
    }
}


void MainWindow::UpdateZoomSlider(float new_zoom_factor)
{
    m_slZoomSlider->setValue(ZoomFactorToSliderRange(new_zoom_factor));
}


void MainWindow::UpdateZoomLabel(int slider_value)
{
    float zoom_factor = SliderRangeToZoomFactor(slider_value);
    UpdateZoomLabel(zoom_factor);
}


void MainWindow::SetAutoSpellCheck(bool new_state)
{
    SettingsStore settings;
    settings.setSpellCheck(new_state);
    emit SettingsChanged();
}

bool MainWindow::MendPrettifyHTML()
{
    m_Book->ReformatAllHTML(false);
    return true;
}

bool MainWindow::MendHTML()
{
    m_Book->ReformatAllHTML(true);
    return true;
}

void MainWindow::ClearIgnoredWords()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    SpellCheck::instance().clearIgnoredWords();
    // Need to reload any tabs to force spelling to be run again in CodeView
    RefreshSpellingHighlighting();
    QApplication::restoreOverrideCursor();
}

void MainWindow::RefreshSpellingHighlighting()
{
    QList<ContentTab *> content_tabs = m_TabManager->GetContentTabs();
    foreach(ContentTab *content_tab, content_tabs) {
        FlowTab *flow_tab = qobject_cast<FlowTab *>(content_tab);

        if (flow_tab) {
            flow_tab->RefreshSpellingHighlighting();
        }
    }
}

void MainWindow::UpdateZoomLabel(float new_zoom_factor)
{
    m_lbZoomLabel->setText(QString("%1% ").arg(qRound(new_zoom_factor * 100)));
}

void MainWindow::CreateSectionBreakOldTab(QString content, HTMLResource *originating_resource)
{
    if (content.isEmpty()) {
        Utility::warning(this, APP_DISPLAY_NAME, tr("File cannot be split at this position."));
        return;
    }

    // The test for nav is done in FlowTab::SplitSection via a signal OldTabRequest
    //  so it need not be repeated.
    // The xml file test can not be done here as it is already too late for the
    // originating tab. Since this comes from a FlowTab assume that it is
    // an xhtml file even if called .xml to avoid doing damage.

    HTMLResource *html_resource = m_Book->CreateSectionBreakOriginalResource(content, originating_resource);
    m_BookBrowser->Refresh();

    // Open the split off piece of content in a new tab preceding the current one.
    // * without grabbing focus
    OpenResource(html_resource, -1, -1, QString(), QUrl(), true);

    // scroll current tab (bottom of split) to split point which is now top of file
    FlowTab *flow_tab = GetCurrentFlowTab();
    if (flow_tab) {
        flow_tab->ScrollToTop();
    }

    ShowMessageOnStatusBar(tr("Split completed."));
}

bool MainWindow::SplitOnSGFSectionMarkers()
{
    QList<Resource *> html_resources = GetAllHTMLResources();
    Resource * nav_resource = m_Book->GetConstOPF()->GetNavResource();
    if (nav_resource) {
        html_resources.removeOne(nav_resource);
    }

    SaveTabData();

    bool done_checking_frags = false;
    bool ignore_frags = false;
    foreach(Resource * resource, html_resources) {
        HTMLResource *html_resource = qobject_cast<HTMLResource *>(resource);
        if (!html_resource) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("Cannot split since at least one file is not an HTML file."));
            return false;
        }

        // Check if data is well formed before splitting.
        if (!html_resource->FileIsWellFormed()) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("Cannot split: %1 XML is not well formed").arg(html_resource->ShortPathName()));
            return false;
        }

        // XXX: This should be using the mime type not the extension.
        if (!TEXT_EXTENSIONS.contains(QFileInfo(html_resource->Filename()).suffix().toLower())) {
            Utility::warning(this, APP_DISPLAY_NAME, tr("Cannot split since at least one file may not be an HTML file."));
            return false;
        }

        // Handle warning the user about undefined url fragments.
        if (!done_checking_frags) {
            done_checking_frags = true;
            ignore_frags = ProceedWithUndefinedUrlFragments();
            if (!ignore_frags) {
                break;
            }
        }
    }

    if (!ignore_frags) {
        return false;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QList<Resource *> changed_resources;
    foreach(Resource * resource, html_resources) {
        HTMLResource *html_resource = qobject_cast<HTMLResource *>(resource);
        QStringList new_sections = html_resource->SplitOnSGFSectionMarkers();

        if (!new_sections.isEmpty()) {
            m_Book->CreateNewSections(new_sections, html_resource);
            changed_resources.append(resource);
        }
    }

    if (changed_resources.count() > 0) {
        m_TabManager->ReloadTabDataForResources(changed_resources);
        m_BookBrowser->Refresh();
        ShowMessageOnStatusBar(tr("Split completed. You may need to update the Table of Contents."));
    } else {
        ShowMessageOnStatusBar(tr("No split file markers found. Use Insert->Split Marker."));
    }

    QApplication::restoreOverrideCursor();
    return true;
}

void MainWindow::ShowPasteClipboardHistoryDialog()
{
    // We only want to show the dialog if focus is in a control that can accept its content.
    if (m_LastPasteTarget == NULL) {
        return;
    }
    // make it non-modal
    m_ClipboardHistorySelector->show();
    m_ClipboardHistorySelector->raise();
    m_ClipboardHistorySelector->activateWindow();
}

// Change the selected/highlighted resource to match the current tab
void MainWindow::UpdateBrowserSelectionToTab()
{
    ContentTab *tab = m_TabManager->GetCurrentContentTab();

    if (tab != NULL) {
        m_BookBrowser->UpdateSelection(tab->GetLoadedResource());
    }
}


void MainWindow::ReadSettings()
{
    DWINGEO qDebug() << "------";
    DWINGEO qDebug() << "In ReadSettings";
    SettingsStore settings;
    ui.actionAutoSpellCheck->setChecked(settings.spellCheck());
    const bool remember_window_layout = settings.rememberWindowLayout();
    emit SettingsChanged();
    settings.beginGroup(SETTINGS_GROUP);
    // The positions of all the toolbars and dock widgets.
    // The dockwidgets  will only "restore" properly if the widget already
    // has the proper geometry to match what was saved and has been
    // properly resized (see QTBUG-46620 and QTBUG-16252)
    // Read now and restore after the first show, even if the window is inactive.
    m_LastState = remember_window_layout
        ? settings.value("toolbars", QByteArray()).toByteArray() : QByteArray();

#if 0
    // Work around saved state restore bug with Find and Replace
    m_FRVisible = settings.value("frvisible", false).toBool();
#endif

#ifdef Q_OS_WIN
    constexpr bool windows_startup = true;
#else
    constexpr bool windows_startup = false;
#endif
    bool restore_saved_state = false;
    if (remember_window_layout) {
        m_SavedLayoutWidth = settings.value("layoutWidth", 0).toInt();
        const QByteArray geometry = settings.value("geometry", QByteArray()).toByteArray();
        const bool restored_geometry = !geometry.isEmpty() && restoreGeometry(geometry);
        restore_saved_state = restored_geometry &&
            settings.value("windowStateVersion", 0).toInt() == WINDOW_STATE_VERSION;
    }
    const Qt::WindowStates startup_state = WindowStartupPolicy::Resolve(
        windows_startup, restore_saved_state, settings.value("fullscreen", false).toBool(),
        settings.value("maximized", false).toBool(),
        settings.value("windowsStartupVersion", 0).toInt() >= 1);
    // Set the state while hidden; show() will enter it after construction.
    // Reopening must never restore a minimized/invisible window.
    setWindowState(startup_state);

    DWINGEO qDebug() << "------";
    DWINGEO qDebug() << "In ReadSettings before restoreState";

    DWINGEO DebugCurrentWidgetSizes();


    // The last folder used for saving and opening files
    m_LastFolderOpen  = settings.value("lastfolderopen", QDir::homePath()).toString();
    // The list of recent files
    s_RecentFiles    = settings.value("recentfiles").toStringList();
    m_preserveHeadingAttributes = settings.value("preserveheadingattributes", true).toBool();
    SetPreserveHeadingAttributes(m_preserveHeadingAttributes);
    const QStringList clipboardHistory = settings.value("clipboardringhistory").toStringList();
    m_ClipboardHistorySelector->LoadClipboardHistory(clipboardHistory);
    settings.endGroup();
    m_ClipboardHistoryLimit = settings.clipboardHistoryLimit();

    // Check for existing custom Preview stylesheets in Prefs dir and tell Preview about them
    QStringList usercssurls;
    QFileInfo CustomPreviewStylesheetInfo(QDir(Utility::DefinePrefsDir()).filePath(CUSTOM_PREVIEW_STYLE_FILENAME));
    if (CustomPreviewStylesheetInfo.exists() && CustomPreviewStylesheetInfo.isFile() &&
        CustomPreviewStylesheetInfo.isReadable()) {
        QString acustom_css = QUrl::fromLocalFile(CustomPreviewStylesheetInfo.absoluteFilePath()).toString();
        if (acustom_css.startsWith("file:")) acustom_css = "sigil:" + acustom_css.mid(5,-1);
        usercssurls << acustom_css;
    }
    QFileInfo CustomPreviewAltStylesheetInfo(QDir(Utility::DefinePrefsDir()).filePath(CUSTOM_PREVIEW_STYLE_ALT_FILENAME));
    if (CustomPreviewAltStylesheetInfo.exists() && CustomPreviewAltStylesheetInfo.isFile() &&
        CustomPreviewAltStylesheetInfo.isReadable()) {
        QString acustom_css = QUrl::fromLocalFile(CustomPreviewAltStylesheetInfo.absoluteFilePath()).toString();
        if (acustom_css.startsWith("file:")) acustom_css = "sigil:" + acustom_css.mid(5,-1);
        usercssurls << acustom_css;
    }
    m_PreviewWindow->setUserCSSURLs(usercssurls);

    // Determine MathJax location (>= version 3.2.2)  and tell Preview about it
    // The path to our custom MathJax 3.2.2+ build is platform dependent
    QString mathjaxurl;
    QString mathjaxscript;
#ifdef Q_OS_MAC
    // On Mac OS X QCoreApplication::applicationDirPath() points to Sigil.app/Contents/MacOS/
    QDir execdir(QCoreApplication::applicationDirPath());
    execdir.cdUp();
    mathjaxurl = execdir.absolutePath() + "/polyfills/";
    mathjaxscript = "custom-mathjax.min.js";
#elif defined(Q_OS_WIN32)
    mathjaxurl = QCoreApplication::applicationDirPath() + "/polyfills/";
    mathjaxscript = "custom-mathjax.min.js";
#else
    // all flavours of linux / unix
    // First check if system MathJax was configured to be used at compile time
    if (!mathjax3_dir.isEmpty()) {
        mathjaxurl = mathjax3_dir;
        if (!mathjaxurl.endsWith('/')) {
            mathjaxurl.append('/');
        }
        mathjaxscript = "startup.js";
    } else {
        // otherwise user supplied environment variable to 'share/sigil'
        // takes precedence over Sigil's usual share location.
        mathjaxscript = "custom-mathjax.min.js";
        if (!sigil_extra_root.isEmpty()) {
            mathjaxurl = sigil_extra_root + "/polyfills/";
        } else {
            mathjaxurl = sigil_share_root + "/polyfills/";
        }
    }
#endif
    m_mathjaxfolder = mathjaxurl;
    mathjaxurl = mathjaxurl + mathjaxscript;
    mathjaxurl = QUrl::fromLocalFile(mathjaxurl).toString();
    if (mathjaxurl.startsWith("file:")) mathjaxurl = "sigil:" + mathjaxurl.mid(5,-1);
    m_PreviewWindow->setMathJaxURL(mathjaxurl);

    //----- modified: FindReplacePlus -------
    SettingsStoreExtend sse;
    if (sse.getFindReplaceEnhancedMode()) {
        m_findReplaceMode = FindReplaceMode::EnhancedMode;
    }
    else {
        m_findReplaceMode = FindReplaceMode::OriginalMode;
    }
    m_FindReplace->ShowHide();
    m_FindReplacePlus->ShowHide();
    //---------------------------------------
    if (m_TabManager) {
        m_TabManager->RestoreLayoutSettings();
    }
    // Restore runs before SplitChanged is connected; sync the menu state now.
    UpdateUIOnTabCountChange();
}


void MainWindow::WriteSettings()
{
    DWINGEO qDebug() << "------";
    DWINGEO qDebug() << "In WriteSettings";

    SettingsStore settings;
    const bool remember_window_layout = settings.rememberWindowLayout();
    settings.beginGroup(SETTINGS_GROUP);
    // The size of the window and it's full screen status
    // This is a workaround for this bug:
    // Maximizing Sigil and then closing will forget the previous window size
    // and open it maximized on the wrong screen.
    // https://bugreports.qt-project.org/browse/QTBUG-21371
    if (remember_window_layout) {
        settings.setValue("windowStateVersion", WINDOW_STATE_VERSION);
        settings.setValue("maximized", isMaximized());
        settings.setValue("fullscreen", isFullScreen());
#ifdef Q_OS_WIN
        settings.setValue("windowsStartupVersion", 1);
#endif
    }

#if 0
    // work around Find Replace saved state restore bug on macOS
    settings.setValue("frvisible",m_FindReplace->isVisible());
    if (m_FindReplace->isVisible()) {
        // can not use just hide() and FR keeps its own internal state
        m_FindReplace->HideFindReplace();
    }
#endif

    DBG DebugCurrentWidgetSizes();

    if (remember_window_layout) {
        settings.setValue("geometry", saveGeometry());
        // The positions, sizes and visibility of all toolbars and dock widgets.
        settings.setValue("layoutWidth", width());
        settings.setValue("toolbars", saveState());
    }

    // The last folders used for saving and opening files
    settings.setValue("lastfolderopen",  m_LastFolderOpen);
    // The list of recent files
    settings.setValue("recentfiles", s_RecentFiles);
    settings.setValue("preserveheadingattributes", m_preserveHeadingAttributes);
    settings.setValue("clipboardringhistory", m_ClipboardHistorySelector->GetClipboardHistory(m_ClipboardHistoryLimit));
    KeyboardShortcutManager::instance().writeSettings();
    settings.endGroup();
    settings.setClipboardHistoryLimit(m_ClipboardHistoryLimit);
    if (m_PreviewWindow) {
        m_PreviewWindow->SaveLayoutSettings();
    }
    if (m_TabManager) {
        m_TabManager->SaveLayoutSettings();
    }
}

bool MainWindow::MaybeSaveDialogSaysProceed()
{
    // Make sure that any tabs currently about to be drawn etc get a chance to do so.
    // or else the process of closing/creating a new book will crash with Qt object errors.
    // Particularly a problem if open a large tab in Preview prior to the action
    // due to QWebInspector, QTimer timeouts etc
    qApp->processEvents(QEventLoop::ExcludeUserInputEvents);

    if (isWindowModified()) {
        QMessageBox::StandardButton button_pressed;
        button_pressed = Utility::warning(this,
                                              APP_DISPLAY_NAME,
                                              tr("The document has been modified.\n"
                                                      "Do you want to save your changes?"),
                                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel
                                             );

        if (button_pressed == QMessageBox::Save) {
            return Save();
        } else if (button_pressed == QMessageBox::Cancel) {
            return false;
        }
    }
    return true;
}


bool MainWindow::ProceedToOverwrite(const QString& msg, const QString &filename)
{
    QMessageBox::StandardButton button_pressed;
    button_pressed = Utility::warning(this,
                                          APP_DISPLAY_NAME,
                                          msg + "\n" + filename + "\n\n" +
                                          tr("Should %1 overwrite this file?").arg(APP_DISPLAY_NAME),
                                          QMessageBox::Yes | QMessageBox::No);
    if (button_pressed == QMessageBox::Yes) return true;
    return false;
}

namespace
{

// Resolves Agent conversation links against the live book, including unsaved editor text.
class AgentBookLocationSource final : public SigilAgent::AgentLocationSource
{
public:
    AgentBookLocationSource(MainWindow *window, const SigilAgent::SigilBookWorkspace *workspace)
        : m_Window(window), m_Workspace(workspace)
    {
    }

    QString bookSessionId() const override
    {
        return m_Workspace ? m_Workspace->bookSessionId() : QString();
    }

    QList<SigilAgent::AgentLocationResource> textResources() const override
    {
        QList<SigilAgent::AgentLocationResource> resources;
        const QSharedPointer<Book> book = m_Window->GetCurrentBook();
        if (!book || !book->GetFolderKeeper()) return resources;
        for (Resource *resource : book->GetFolderKeeper()->GetResourceList()) {
            if (IsNavigableText(resource)) {
                resources.append({ resource->GetIdentifier(), resource->GetRelativePath() });
            }
        }
        return resources;
    }

    bool resourceText(const QString &resource_id, QString *book_path, QString *text) const override
    {
        const QSharedPointer<Book> book = m_Window->GetCurrentBook();
        if (!book || !book->GetFolderKeeper()) return false;
        Resource *resource = book->GetFolderKeeper()->GetResourceByIdentifier(resource_id);
        if (!IsNavigableText(resource)) return false;
        auto *text_resource = qobject_cast<TextResource *>(resource);
        if (!text_resource->IsLoaded()) text_resource->InitialLoad();
        if (book_path) *book_path = resource->GetRelativePath();
        if (text) *text = text_resource->GetText();
        return true;
    }

private:
    static bool IsNavigableText(Resource *resource)
    {
        if (!qobject_cast<TextResource *>(resource)) return false;
        switch (resource->Type()) {
            case Resource::HTMLResourceType:
            case Resource::CSSResourceType:
            case Resource::MiscTextResourceType:
            case Resource::OPFResourceType:
            case Resource::NCXResourceType:
                return true;
            default:
                return false;
        }
    }

    MainWindow *m_Window;
    const SigilAgent::SigilBookWorkspace *m_Workspace;
};

} // namespace

void MainWindow::ConfigureAgentProvider()
{
    if (!m_AgentController) return;
    if (m_AgentController->isRunning()) {
        m_AgentProviderReconfigurePending = true;
        return;
    }
    SigilAgent::AgentSettings settings;
    const SigilAgent::OpenAIProviderConfig config = settings.providerConfig();
    auto provider = std::make_unique<SigilAgent::OpenAICompatibleProvider>(config);
    if (!m_AgentController->setProvider(std::move(provider))) {
        m_AgentProviderReconfigurePending = true;
        return;
    }
    m_AgentProviderReconfigurePending = false;
    m_AgentController->setModel(settings.model());
    m_AgentController->setThinking(settings.thinkingEnabled(), settings.reasoningEffort());
    m_AgentController->setTokenUsage(settings.tokenUsageEnabled());
    m_AgentController->setHistoryPreviousTurnBudget(
        settings.historyPreviousTurnBudgetBytes());
    m_AgentController->setMaxModelSteps(settings.maxModelSteps());
    m_AgentController->setMaxToolCalls(settings.maxToolCalls());
    if (m_AgentDock) {
        m_AgentController->setMode(m_AgentDock->mode());
        SigilAgent::AgentProviderReadiness readiness = SigilAgent::providerReadiness(
            settings.providerKind(), config.baseUrl, !config.apiKey.isEmpty(), config.model);
        readiness.verifiedAtMs = settings.verifiedConnectionAtMs();
        m_AgentDock->setProviderConfiguration(readiness);
    }
}

void MainWindow::CreateAgentDock()
{
    m_AgentWorkspace = std::make_unique<SigilAgent::SigilBookWorkspace>();
    m_AgentWorkspace->setBook(m_Book);
    m_AgentWorkspace->setPluginSessionManager(m_PluginSessionManager);
    m_AgentWorkspace->setActiveEditorProvider([this]() -> QJsonObject {
        auto *tab = GetCurrentContentTab();
        if (!tab || tab->GetResourceWasDeleted()) return {};
        auto *resource = qobject_cast<TextResource *>(tab->GetLoadedResource());
        const int cursor = tab->GetCursorPosition();
        if (!resource || cursor < 0 || tab->GetCursorLine() < 1
            || m_Book->GetFolderKeeper()->GetResourceByIdentifier(resource->GetIdentifier()) != resource) return {};
        const QString text = resource->GetText();
        if (cursor > text.size()) return {};
        int start = cursor, end = cursor;
        for (int lines = 0; start > 0 && cursor - start < 400; --start)
            if (text.at(start - 1) == '\n' && ++lines > 10) break;
        for (int lines = 0; end < text.size() && end - cursor < 400; ++end)
            if (text.at(end) == '\n' && ++lines > 10) break;
        if (start < text.size() && text.at(start).isLowSurrogate()) ++start;
        if (end < text.size() && text.at(end).isLowSurrogate()) --end;
        return {{"active_resource_id", resource->GetIdentifier().left(256)},
                {"active_book_path", resource->GetRelativePath().left(256)},
                {"cursor_line", tab->GetCursorLine()}, {"excerpt", text.mid(start, end - start)}};
    });
    m_AgentController = std::make_unique<SigilAgent::AgentController>();
    m_AgentController->setWorkspace(m_AgentWorkspace.get());
    m_AgentController->setInteractiveToolsEnabled(true);
    m_AgentDock = new SigilAgent::AgentDock(this);
    m_AgentDock->setSessionId(m_AgentController->session()->id());
    m_AgentDock->setObjectName(QStringLiteral("agentDock"));
    m_AgentLocationSource = std::make_unique<AgentBookLocationSource>(this, m_AgentWorkspace.get());
    m_AgentDock->setLocationSource(m_AgentLocationSource.get());
    addDockWidget(Qt::RightDockWidgetArea, m_AgentDock);
    tabifyDockWidget(m_PreviewWindow, m_AgentDock);

    SigilAgent::AgentSettings settings;
    m_AgentDock->setMode(settings.defaultMode());
    m_AgentController->setMode(settings.defaultMode());
    ConfigureAgentProvider();

    m_AgentController->session()->setListener([this](const SigilAgent::AgentEvent &event) {
        if (m_AgentDock) {
            if (event.type == SigilAgent::AgentEventType::SessionCreated) {
                ResetAgentTranslationSession(event.payload.value(QStringLiteral("session_id")).toString());
                m_AgentDock->resetTranscript();
                m_AgentDock->setSessionId(
                    event.payload.value(QStringLiteral("session_id")).toString());
                m_AgentDock->setRunState(SigilAgent::AgentRunState::Idle);
            } else {
                m_AgentDock->appendEvent(event);
                if (event.type != SigilAgent::AgentEventType::AssistantDelta) {
                    m_AgentDock->setRunState(m_AgentController && m_AgentController->runner()
                                                 ? m_AgentController->runner()->state()
                                                 : SigilAgent::AgentRunState::Idle);
                }
            }
        }
        const bool applied_live = event.type == SigilAgent::AgentEventType::TransactionCommitted
            || event.type == SigilAgent::AgentEventType::TaskRestoreCompleted
            || (event.type == SigilAgent::AgentEventType::ToolCompleted
                && event.payload.value(QStringLiteral("applied")).toBool());
        if (applied_live && m_BookBrowser) {
            m_BookBrowser->Refresh();
            UpdateAgentContext();
        }
    });

    connect(m_AgentDock, &SigilAgent::AgentDock::interactionSampleRequested,
            this, &MainWindow::AgentSampleRequested);
    connect(m_AgentDock, &SigilAgent::AgentDock::interactionSubmitted,
            this, &MainWindow::AgentInteractionSubmitted, Qt::QueuedConnection);
    connect(m_AgentDock, &SigilAgent::AgentDock::sendRequested,
            this, &MainWindow::AgentSendRequested);
    connect(m_AgentDock, &SigilAgent::AgentDock::stopRequested,
            this, &MainWindow::AgentStopRequested);
    connect(m_AgentDock, &SigilAgent::AgentDock::newSessionRequested,
            this, &MainWindow::AgentNewSessionRequested);
    connect(m_AgentDock, &SigilAgent::AgentDock::exportConversationRequested,
            this, &MainWindow::AgentExportConversationRequested);
    connect(m_AgentDock, &SigilAgent::AgentDock::exportDebugLogRequested,
            this, &MainWindow::AgentExportDebugLogRequested);
    connect(m_AgentDock, &SigilAgent::AgentDock::modeChanged, this,
            [this](SigilAgent::AgentMode mode) {
                if (m_AgentController) m_AgentController->setMode(mode);
            });
    connect(m_AgentDock, &SigilAgent::AgentDock::approvalResponded, this,
            [this](const QString &id, bool ok,
                   const QJsonObject &argument_overrides) {
                if (m_AgentController) {
                    m_AgentController->resolveApproval(
                        id, ok, argument_overrides);
                }
            });
    connect(m_AgentDock, &SigilAgent::AgentDock::openPlanResourceRequested, this,
            [this](const QString &book_path, const QString &book_session_id) {
                if (!m_AgentWorkspace
                    || m_AgentWorkspace->bookSessionId() != book_session_id) {
                    return;
                }
                OpenFile(Utility::URLDecodePath(book_path));
            });
    connect(m_AgentDock, &SigilAgent::AgentDock::openLocationRequested, this,
            [this](const QString &book_session_id, const QString &resource_id, int line) {
                if (!m_AgentWorkspace || !m_Book
                    || m_AgentWorkspace->bookSessionId() != book_session_id) {
                    return;
                }
                Resource *resource = m_Book->GetFolderKeeper()->GetResourceByIdentifier(resource_id);
                if (!resource) return;
                OpenFile(resource->GetRelativePath(), line > 0 ? line : -1);
            });
    connect(m_AgentDock, &SigilAgent::AgentDock::taskRestoreRequested, this,
            [this](const QString &checkpoint_id, const QString &book_session_id) {
                if (m_AgentController) {
                    m_AgentController->restoreTask(checkpoint_id, book_session_id);
                }
            });
}

void MainWindow::UpdateAgentContext()
{
    if (!m_AgentDock) return;
    QString title;
    int resource_count = 0;
    bool modified = false;
    if (m_Book && m_Book->GetFolderKeeper() && m_Book->GetConstOPF()) {
        const QStringList titles = m_Book->GetMetadataValues(QStringLiteral("dc:title"));
        if (!titles.isEmpty()) title = titles.first();
        resource_count = m_Book->GetFolderKeeper()->GetResourceList().size();
        modified = m_Book->IsModified();
    }
    const quint64 revision = m_AgentWorkspace ? m_AgentWorkspace->revision() : 1;
    const QString book_session_id = m_AgentWorkspace
        ? m_AgentWorkspace->bookSessionId() : QString();
    m_AgentDock->setBookContext(title, m_CurrentFileName, resource_count, modified,
                                revision, book_session_id);
    UpdateAgentSelectedFilesContext();
    UpdateAgentEditorContext();
}

void MainWindow::UpdateAgentSelectedFilesContext()
{
    if (!m_AgentDock) return;
    QStringList paths;
    QStringList ids;
    if (m_BookBrowser) {
        const QList<Resource *> resources = m_BookBrowser->AllSelectedResources();
        for (Resource *resource : resources) {
            if (!resource) continue;
            paths.append(resource->GetRelativePath());
            ids.append(resource->GetIdentifier());
        }
    }
    m_AgentDock->setSelectedFiles(paths, ids);
}

void MainWindow::UpdateAgentEditorContext()
{
    if (!m_AgentDock) return;
    ContentTab *tab = GetCurrentContentTab();
    Resource *resource = tab ? tab->GetLoadedResource() : nullptr;
    if (resource) {
        m_AgentDock->setCurrentFile(resource->GetRelativePath(), resource->GetIdentifier());
        const int selection_start = qMax(0, tab->GetSelectionStart());
        const int selection_end = qMax(selection_start, tab->GetSelectionEnd());
        m_AgentDock->setSelection(resource->GetIdentifier(), selection_start, selection_end,
                                  QString());
    } else {
        m_AgentDock->setCurrentFile(QString(), QString());
        m_AgentDock->setSelection(QString(), 0, 0, QString());
    }
}

void MainWindow::AgentSendRequested(const QString &text, const QStringList &handles)
{
    if (!m_AgentController || !m_AgentDock) return;
    if (m_TranslationController) {
        const QString command = text.trimmed();
        QString action;
        if (command == QStringLiteral("停止翻译")) action = "stop";
        else if (command == QStringLiteral("暂停翻译")) action = "pause";
        else if (command == QStringLiteral("继续翻译")) action = "resume";
        if (!action.isEmpty()) {
            const auto result = m_TranslationController->control({{"action", action}});
            m_AgentController->session()->append(SigilAgent::AgentEventType::UserMessage, {{"text", text}});
            m_AgentController->session()->append(SigilAgent::AgentEventType::AssistantMessage,
                {{"content", result.ok ? QStringLiteral("翻译控制已执行：%1。").arg(command) : result.message}, {"is_final", true}});
            return;
        }
    }
    ConfigureAgentProvider();
    m_AgentDock->setRunState(SigilAgent::AgentRunState::RequestingModel);
    m_AgentController->send(text, handles);
    FinishAgentUiAction();
}

void MainWindow::FinishAgentUiAction()
{
    if (m_AgentController->runner()) {
        m_AgentDock->setRunState(m_AgentController->runner()->state());
    }
    if (m_CloseAfterAgentRun) {
        m_CloseAfterAgentRun = false;
        QTimer::singleShot(0, this, [this]() { close(); });
        return;
    }
    if (m_AgentProviderReconfigurePending && !m_AgentController->isRunning()) {
        ConfigureAgentProvider();
    }
}

void MainWindow::AgentStopRequested()
{
    if (m_TranslationController && m_TranslationController->running()) m_TranslationController->control({{"action", "stop"}});
    m_TranslationAgentNotice = {};
    m_TranslationAgentSession.clear();
    if (m_AgentController) m_AgentController->stop();
}

void MainWindow::AgentNewSessionRequested()
{
    // Cancel immediately even if the Agent defers its session reset until the
    // active model turn unwinds. SessionCreated binds the new owner afterward.
    ResetAgentTranslationSession(QString());
    if (m_AgentController) m_AgentController->newSession();
}

namespace
{

SigilAgent::SessionExportContext MakeAgentExportContext(SigilAgent::AgentController *controller,
                                                        SigilAgent::AgentDock *dock)
{
    SigilAgent::AgentSettings settings;
    SigilAgent::SessionExportContext context;
    context.sessionId = controller ? controller->session()->id() : QString();
    context.provider = settings.provider();
    context.chatUrl = settings.providerConfig().baseUrl;
    context.modelsUrl = SigilAgent::modelsUrl(settings.providerKind(), settings.baseUrl());
    context.model = settings.model();
    context.thinking = settings.thinkingEnabled();
    context.reasoningEffort = settings.reasoningEffort();
    context.apiKeyPresent = !settings.apiKey().isEmpty();
    if (!settings.apiKey().isEmpty()) context.secrets.append(settings.apiKey());
    context.mode = SigilAgent::modeName(dock ? dock->mode() : settings.defaultMode());
    if (controller && controller->runner()) {
        context.runState = SigilAgent::runStateName(controller->runner()->state());
    } else {
        context.runState = QStringLiteral("idle");
    }
    if (controller) context.httpTraces = controller->debugTraces();
    return context;
}

QString AgentExportSuggestedPath(const QString &folder, const QString &session_id, const QString &suffix)
{
    const QString id = session_id.isEmpty() ? QStringLiteral("session") : session_id.left(8);
    const QString directory = folder.isEmpty() ? QDir::homePath() : folder;
    return QDir(directory).filePath(QStringLiteral("agent-%1.%2").arg(id, suffix));
}

bool WriteAgentExportFile(QWidget *parent, const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        Utility::critical(parent, QObject::tr("Export failed"), file.errorString());
        return false;
    }
    if (file.write(bytes) != bytes.size()) {
        Utility::critical(parent, QObject::tr("Export failed"), file.errorString());
        return false;
    }
    return true;
}

} // namespace

void MainWindow::AgentExportConversationRequested()
{
    if (!m_AgentController) return;
    const SigilAgent::SessionExportContext context = MakeAgentExportContext(m_AgentController.get(), m_AgentDock);
    QString filter = tr("Markdown (*.md);;All files (*)");
    const QString path = QFileDialog::getSaveFileName(
        this,
        tr("Export conversation"),
        AgentExportSuggestedPath(m_LastFolderOpen, context.sessionId, QStringLiteral("md")),
        filter,
        nullptr,
        Utility::DlgOptions());
    if (path.isEmpty()) return;
    const QString markdown = SigilAgent::exportConversationMarkdown(*m_AgentController->session(), context);
    WriteAgentExportFile(this, path, markdown.toUtf8());
}

void MainWindow::AgentExportDebugLogRequested()
{
    if (!m_AgentController) return;
    SigilAgent::SessionExportContext context = MakeAgentExportContext(m_AgentController.get(), m_AgentDock);
    if (m_TranslationController && !m_TranslationController->contextId().isEmpty()) context.backgroundTasks.append(m_TranslationController->diagnostics());
    QString filter = tr("JSON (*.json);;All files (*)");
    const QString path = QFileDialog::getSaveFileName(
        this,
        tr("Export debug log"),
        AgentExportSuggestedPath(m_LastFolderOpen, context.sessionId, QStringLiteral("json")),
        filter,
        nullptr,
        Utility::DlgOptions());
    if (path.isEmpty()) return;
    WriteAgentExportFile(this, path, SigilAgent::exportDebugJson(*m_AgentController->session(), context));
}

void MainWindow::SetNewBook(QSharedPointer<Book> new_book)
{
    m_TranslationAgentNotice = {}; m_TranslationAgentSession.clear();
    if (m_TranslationController) m_TranslationController->reset();
    if (m_AgentController && m_AgentController->isRunning()) {
        m_AgentController->stop(SigilAgent::AgentCancellationReason::BookChanged);
    }
    m_RecoveryCheckpointBookId.clear();
    if (m_RegexWorkbenchDialog) {
        ui.actionOpenRegexWorkbench->setEnabled(false);
        m_RegexWorkbenchDialog->CloseForBookChange();
    }
    m_PluginSessionManager->StopAll();
    CloseFloatingStylesheetWindows();
    m_TabManager->CloseOtherTabs();
    m_TabManager->CloseAllTabs(true);
#ifndef Q_OS_MAC
    // close out any open minimized non-modal dialogs that relate to old book
    if (m_SpellcheckEditor && m_SpellcheckEditor->isVisible()) {
        m_SpellcheckEditor->ForceClose();
    }
    if (m_Reports && m_Reports->isVisible()) {
        m_Reports->accept();
    }
#endif
    if (m_Book && m_PreviewWindow) m_PreviewWindow->ClearBook();
    m_Book = new_book;
    if (m_AgentWorkspace) {
        m_AgentWorkspace->setBook(m_Book);
    }
    m_BookBrowser->SetBook(m_Book);
    if (m_TranslationController) m_TranslationController->setMiscFolder(m_Book->GetFolderKeeper()->GetDefaultFolderForGroup("Misc"));
    m_TableOfContents->SetBook(m_Book);
    m_ValidationResultsView->SetBook(m_Book);
    m_IndexEditor->SetBook(m_Book);
    m_ClipEditor->SetBook(m_Book);
    m_SpellcheckEditor->SetBook(m_Book);
    SpellCheck::instance().clearIgnoredWords();
    ResetLinkOrStyleBookmark();
    SettingsStore settings;
    settings.setRenameTemplate("");
    connect(m_Book.data(),     SIGNAL(ModifiedStateChanged(bool)), this, SLOT(setWindowModified(bool)));
    connect(m_Book.data(), &Book::ModifiedStateChanged, this,
            [this](bool) {
                QMetaObject::invokeMethod(this, [this]() { UpdateAgentContext(); },
                                          Qt::QueuedConnection);
            });
    connect(m_Book.data(),     SIGNAL(ResourceUpdatedFromDiskRequest(Resource *)), this, SLOT(ResourceUpdatedFromDisk(Resource *)));
    connect(m_BookBrowser,     SIGNAL(ShowStatusMessageRequest(const QString &, int)), this, SLOT(ShowMessageOnStatusBar(const QString &, int)));
    connect(m_BookBrowser,     SIGNAL(ResourcesDeleted()), this, SLOT(ResourcesAddedOrDeletedOrMoved()));
    connect(m_BookBrowser,     SIGNAL(ResourcesAdded()), this, SLOT(ResourcesAddedOrDeletedOrMoved()));
    connect(m_BookBrowser,     SIGNAL(ResourcesMoved()), this, SLOT(ResourcesAddedOrDeletedOrMoved()));
    UpdateAgentContext();
}

void MainWindow::ResourcesAddedOrDeletedOrMoved()
{
    // MainWindow::clearMemoryCaches();
    m_Book->GetFolderKeeper()->RefreshGroupFolders();

    // Make sure currently visible tab is updated immediately
    FlowTab *flow_tab = GetCurrentFlowTab();
    if (flow_tab) {
        flow_tab->LoadTabContent();
    }

    // Update the titlebar
    QString epubversion = m_Book->GetConstOPF()->GetEpubVersion();
    if (m_Book->GetFolderKeeper()->EpubInSigilStandardForm()) {
        setWindowTitle(tr("%1[*] - epub%2 - %3").arg(m_CurrentFileName).arg(epubversion).arg(APP_STD_DISPLAY_NAME));
    } else {
        setWindowTitle(tr("%1[*] - epub%2 - %3").arg(m_CurrentFileName).arg(epubversion).arg(APP_DISPLAY_NAME));
    }
    UpdateEpub3ToolsEnabled(epubversion);
    UpdateAgentContext();

}


void MainWindow::CreateNewBook(const QString version, const QStringList &book_paths)
{
    ClearTransientSource();
    m_SourceEpubSnapshot.clear();
    QString epubversion = version;
    if (epubversion.isEmpty()) {
        SettingsStore ss;
        epubversion = ss.defaultVersion();
    }

    QStringList bookpaths(book_paths);

    if (bookpaths.isEmpty()) {
        // Check to see if a default empty epub layout already exists
        // and if so use that in place of the standard one
        QString empty_epub_ini_path = Utility::DefinePrefsDir() + "/" + "sigil_empty_epub.ini";
        if (QFile::exists(empty_epub_ini_path)) {
            SettingsStore ss(empty_epub_ini_path);
            const QString SETTINGS_GROUP = "bookpaths";
            const QString KEY_BOOKPATHS = SETTINGS_GROUP + "/" + "empty_epub_bookpaths";
            while (!ss.group().isEmpty()) {
                ss.endGroup();
            }
            bookpaths = ss.value(KEY_BOOKPATHS,QStringList()).toStringList();
        }
    }

    bool is_valid = false;

    if (!bookpaths.isEmpty()) {

        // Check if minimally valid
        bool hasOPF = false;   bool hasNCX = false;
        bool hasNAV = false;   bool hasTEXT = false;
        bool hasSTYLE = false;
        foreach(QString bkpath, bookpaths) {
            if (bkpath.endsWith(".opf")) hasOPF = true;
            if (bkpath.endsWith(".ncx")) hasNCX = true;
            if (bkpath.endsWith("marker.css")) hasSTYLE = true;
            if (bkpath.endsWith("marker.xhtml")) hasTEXT = true;
            if (bkpath.endsWith(".xhtml") && !bkpath.endsWith("marker.xhtml")) hasNAV = true;
        }
        if (epubversion.startsWith('3')) {
            is_valid = hasOPF && hasNAV && hasTEXT && hasSTYLE;
        } else {
            is_valid = hasOPF && hasNCX && hasTEXT;
        }
    }

    if (bookpaths.isEmpty() || !is_valid) {
        // these define the layout of a standard sigil epub
        bookpaths.clear();
        bookpaths << "OEBPS/content.opf"      << "OEBPS/Text/marker.xhtml" << "OEBPS/Styles/marker.css"
                  << "OEBPS/Fonts/marker.otf" << "OEBPS/Images/marker.jpg" << "OEBPS/Audio/marker.mp3"
                  << "OEBPS/Video/marker.mp4" << "OEBPS/Misc/marker.xml" << "OEBPS/toc.ncx";
        if (epubversion.startsWith('3')) {
            bookpaths << "OEBPS/Text/nav.xhtml" << "OEBPS/Misc/marker.js";
        }
    }

    // extract the information we need from the bookpaths
    QString opfbookpath;
    QString ncxbookpath;
    QString navfile;
    QString navdir;
    QStringList textdirs;
    QStringList mtypes;
    QStringList finalpaths;
    foreach(QString bkpath, bookpaths) {
        QString filename = bkpath.split("/").last();
        QString extension = filename.split(".").last();
        QString folder = Utility::startingDir(bkpath);
        QString mt = MediaTypes::instance().GetMediaTypeFromExtension(extension);
        if (filename.endsWith(".opf")) opfbookpath = bkpath;
        if (filename.endsWith(".ncx")) ncxbookpath = bkpath;
        if (filename.endsWith("marker.xhtml")) textdirs << folder;
        if (filename.endsWith(".xhtml") && !filename.endsWith("marker.xhtml")) {
            navdir = folder;
            navfile = filename;
            continue;
        }
        mtypes << mt;
        finalpaths << bkpath;
    }
    QString first_textdir = textdirs.first();

    QSharedPointer<Book> new_book = QSharedPointer<Book>(new Book());
    // immediately after creating a new book, you must
    // add a proper OPF to it *before* doing anything else
    new_book->GetFolderKeeper()->AddOPFToFolder(epubversion, opfbookpath);

    // Set Group Folders from bookpaths
    new_book->GetFolderKeeper()->SetGroupFolders(finalpaths, mtypes);

    // create a single text file in each location
    foreach(QString textfolder, textdirs) {
        new_book->CreateEmptyHTMLFile(textfolder);
    }

    // handle nav / ncx
    if (epubversion.startsWith('3')) {
        HTMLResource * nav_resource = new_book->CreateEmptyNavFile(true, navdir, navfile, first_textdir);
        new_book->GetOPF()->SetNavResource(nav_resource);
        new_book->GetOPF()->SetItemRefLinear(nav_resource, false);
        // ncx is optional in epub3 so wait until user asks for it to be generated before creating it
        // if (!ncxbookpath.isEmpty()) {
        //     new_book->GetFolderKeeper()->AddNCXToFolder(version, ncxbookpath, first_textdir);
        //     NCXResource * ncxresource = new_book->GetNCX();
        //     QString NCXId = new_book->GetOPF()->AddNCXItem(ncxresource->GetFullPath(),"ncx");
        //     new_book->GetOPF()->UpdateNCXOnSpine(NCXId);
        // }
    } else {
        new_book->GetFolderKeeper()->AddNCXToFolder(epubversion, ncxbookpath, first_textdir);
        NCXResource * ncxresource = new_book->GetNCX();
        QString NCXId = new_book->GetOPF()->AddNCXItem(ncxresource->GetFullPath(),"ncx");
        new_book->GetOPF()->UpdateNCXOnSpine(NCXId);
    }
    SetNewBook(new_book);
    new_book->SetModified(false);
    m_SaveACopyFilename = "";
    UpdateUiWithCurrentFile("");
}


bool MainWindow::LoadFile(const QString &fullfilepath, bool is_internal,
                          bool preserve_current_on_error)
{
    if (!Utility::IsFileReadable(fullfilepath)) {
        return false;
    }

    try {
        ImporterFactory importerFactory;
        // Create the new book, clean up the old one
        // (destructors take care of that)
        Importer *importer = importerFactory.GetImporter(fullfilepath);
        if (!importer) {
            throw tr("No importer for file type: %1").arg(QFileInfo(fullfilepath).suffix().toLower());
        }

        XhtmlDoc::WellFormedError error = importer->CheckValidToLoad();

        if (error.line != -1) {
            // Warn the user their content is invalid.
            ReportOpenFileError(tr("The following file was not loaded due to invalid content or not well formed XML:\n\n%1 (line %2: %3)\n\nTry setting the Clean Source preference to Mend XHTML Source Code on Open and reloading the file.")
                                           .arg(QDir::toNativeSeparators(fullfilepath))
                                           .arg(error.line)
                                           .arg(error.message));
        } else {
            ShowMessageOnStatusBar(tr("Loading file..."), 0);
            QSharedPointer<Book> imported_book = importer->GetBook();
            m_Book->SetModified(false);
            ClearTransientSource();
            SetNewBook(imported_book);

            // The m_IsModified state variable is set in GetBook() to indicate whether the OPF
            // file was invalid and had to be recreated.
            // Since this happens before the connections have been established, it needs to be
            // tested and retoggled if true in order to indicate the actual state.
            if (m_Book->IsModified()) {
                m_Book->SetModified(false);
                m_Book->SetModified(true);
            }

            m_SaveACopyFilename = "";
            ShowMessageOnStatusBar(tr("File loaded."));

            // Get any warnings - if our main window is not currently visible they will be
            // shown when the window is displayed.
            m_LastOpenFileWarnings.append(importer->GetLoadWarnings());
            if (!is_internal) {
                // Store the folder the user opened from
                m_LastFolderOpen = QFileInfo(fullfilepath).absolutePath();
                // Clear the last inserted file
                m_LastInsertedFile = "";
                UpdateUiWithCurrentFile(fullfilepath);
                if (QFileInfo(fullfilepath).suffix().compare(QStringLiteral("epub"), Qt::CaseInsensitive) == 0
                    && !m_Book->IsModified()) {
                    m_SourceEpubSnapshot = EpubFileSnapshot::capture(fullfilepath);
                } else {
                    m_SourceEpubSnapshot.clear();
                }
            } else {
                m_SourceEpubSnapshot.clear();
                UpdateUiWithCurrentFile(QFileInfo(fullfilepath).fileName(), true);
                m_Book->SetModified();
            }

            if (!m_IsInitialLoad) ShowLastOpenFileWarnings();
            return true;
        }
   } catch (FileEncryptedWithDrm&) {
       ShowMessageOnStatusBar();
       QApplication::restoreOverrideCursor();
       if (!preserve_current_on_error) CreateNewBook();
       ReportOpenFileError(
           tr("The creator of this file has encrypted it with DRM. "
              "%1 cannot open such files.").arg(APP_DISPLAY_NAME));
   } catch (EPUBLoadParseError& epub_load_error) {
       ShowMessageOnStatusBar();
       QApplication::restoreOverrideCursor();
       if (!preserve_current_on_error) CreateNewBook();
       const QString errors = QString(epub_load_error.what());
       ReportOpenFileError(
           tr("Cannot load EPUB: %1").arg(QDir::toNativeSeparators(fullfilepath)), errors);
   } catch (const std::runtime_error &e) {
       ShowMessageOnStatusBar();
       QApplication::restoreOverrideCursor();
       if (!preserve_current_on_error) CreateNewBook();
       ReportOpenFileError(tr("Cannot load file %1: %2")
                                             .arg(QDir::toNativeSeparators(fullfilepath))
                                             .arg(e.what()));
   } catch (QString& err) {
       ShowMessageOnStatusBar();
       QApplication::restoreOverrideCursor();
       if (!preserve_current_on_error) CreateNewBook();
       ReportOpenFileError(err);
    }
    // If we got to here some sort of error occurred while loading the file
    // and potentially has left the GUI in a nasty state (like on initial startup)
    // Fallback to displaying a new book instead so GUI integrity is maintained.
    return false;
}

bool MainWindow::LoadConvertedEpub(const QString& temporaryEpub,
                                   const QString& displayName,
                                   const QStringList& conversionWarnings)
{
    if (!LoadFile(temporaryEpub, true, true)) {
        return false;
    }

    m_Book->SetModified(false);
    m_SourceEpubSnapshot = EpubFileSnapshot::capture(temporaryEpub);
    if (!m_SourceEpubSnapshot.isValid()) {
        return false;
    }
    m_TransientSourcePath = temporaryEpub;
    m_LastOpenFileWarnings.append(conversionWarnings);
    UpdateUiWithCurrentFile(displayName, true);
    setWindowModified(true);
    ShowMessageOnStatusBar(tr("Converted KFX loaded. Use Save to choose an EPUB filename."));
    return true;
}

void MainWindow::ClearTransientSource()
{
    if (m_TransientSourcePath.isEmpty()) {
        return;
    }
    const QString path = m_TransientSourcePath;
    m_TransientSourcePath.clear();
    QFile::remove(path);
}


bool MainWindow::ExportCurrentBookCopy(const QString &fullfilepath)
{
    return SaveFile(fullfilepath, false);
}


bool MainWindow::SaveCurrentBook()
{
    return Save();
}


void MainWindow::SetValidationResults(const QList<ValidationResult> &results)
{
    m_ValidationResultsView->LoadResults(results);
}


bool MainWindow::SaveFile(const QString &fullfilepath, bool update_current_filename)
{
    SettingsStore ss;

    try {
        ShowMessageOnStatusBar(tr("Saving EPUB..."), 0);
        SaveTabData();
        QString extension = QFileInfo(fullfilepath).suffix().toLower();

        // TODO: Move to ExporterFactory and throw exception
        // when the user tries to save an unsupported type
        if (!SUPPORTED_SAVE_TYPE.contains(extension)) {
            ShowMessageOnStatusBar();
            Utility::DisplayStdErrorDialog(
                tr("%1 cannot save files of type \"%2\".\n"
                   "Please choose a different format.")
                .arg(APP_DISPLAY_NAME, extension)
            );
            return false;
        }

        if (m_SourceEpubSnapshot.isValid()) {
            QString snapshot_error;
            if (!m_Book->IsModified()) {
                if (!m_SourceEpubSnapshot.copyTo(fullfilepath, &snapshot_error)) {
                    ShowMessageOnStatusBar();
                    Utility::DisplayStdErrorDialog(
                        tr("Cannot preserve the unchanged EPUB."), snapshot_error);
                    return false;
                }
                if (update_current_filename) {
                    m_SourceEpubSnapshot = EpubFileSnapshot::capture(fullfilepath);
                    m_Book->SetModified(false);
                    UpdateUiWithCurrentFile(fullfilepath);
                    ClearTransientSource();
                    setWindowModified(false);
                }
                ShowMessageOnStatusBar(tr("No changes to save."));
                return true;
            }

            if (!m_SourceEpubSnapshot.matchesSource(&snapshot_error)) {
                ShowMessageOnStatusBar();
                Utility::DisplayStdErrorDialog(
                    tr("The source EPUB changed outside Sigil-Enhanced. The file was not overwritten."),
                    snapshot_error);
                return false;
            }
        }

        QApplication::setOverrideCursor(Qt::WaitCursor);

        QList <HTMLResource *> broken_resources;
        bool not_well_formed = false;
        Q_FOREACH(Resource * r, GetAllHTMLResources()) {
            HTMLResource *t = qobject_cast<HTMLResource *>(r);
            if (t) {
                if (!XhtmlDoc::IsDataWellFormed(t->GetText())) {
                    not_well_formed = true;
                    broken_resources.append(t);
                }
            }
        }
        if (ss.cleanOn() & CLEANON_SAVE) {
            if (not_well_formed) {
                QApplication::restoreOverrideCursor();
                QMessageBox::StandardButton button_pressed = Utility::warning(this, APP_DISPLAY_NAME,
                            tr("This EPUB has HTML files that are not well formed and "
                               "your current Clean Source preferences are set to mend on Save.\n\n"
                               "Do you want to automatically mend the files before saving? Or cancel the Save?"),
                               QMessageBox::Yes|QMessageBox::No|QMessageBox::Cancel);
                if (button_pressed == QMessageBox::Cancel) {
                    ShowMessageOnStatusBar(tr("Saving EPUB... cancelled"), 0);
                    return false;
                }
                QApplication::setOverrideCursor(Qt::WaitCursor);
                if (button_pressed == QMessageBox::Yes) {
                    CleanSource::ReformatMendAll(broken_resources);
                    not_well_formed = false;
                }
            }
        }

        ExporterFactory().GetExporter(fullfilepath, m_Book)->WriteBook();

        // Return the focus back to the current tab
        ContentTab *tab = GetCurrentContentTab();

        if (tab != NULL) {
            tab->setFocus();
        }

        if (update_current_filename) {
            m_Book->SetModified(false);
            UpdateUiWithCurrentFile(fullfilepath);
            m_SourceEpubSnapshot = EpubFileSnapshot::capture(fullfilepath);
            ClearTransientSource();
        }

        if (not_well_formed) {
            ShowMessageOnStatusBar(tr("EPUB saved, but not all HTML files are well formed."));
        } else {
            ShowMessageOnStatusBar(tr("EPUB saved."));
        }
        QApplication::restoreOverrideCursor();
    } catch (std::runtime_error &e) {
        ShowMessageOnStatusBar();
        QApplication::restoreOverrideCursor();
        Utility::DisplayExceptionErrorDialog(tr("Cannot save file %1: %2").arg(fullfilepath).arg(e.what()));
        return false;
    }

    return true;
}


void MainWindow::ZoomByStep(bool zoom_in)
{
    ContentTab *tab = m_TabManager->GetCurrentContentTab();

    if (tab == NULL) {
        return;
    }

    // We use a negative zoom stepping if we are zooming *out*
    float zoom_stepping       = zoom_in ? ZOOM_STEP : - ZOOM_STEP;
    // If we are zooming in, we round UP;
    // on zoom out, we round DOWN.
    float rounding_helper     = zoom_in ? 0.05f : - 0.05f;
    float current_zoom_factor = GetZoomFactor();
    float rounded_zoom_factor = Utility::RoundToOneDecimal(current_zoom_factor + rounding_helper);

    // If the rounded value is nearly the same as the original value,
    // then the original was rounded to begin with and so we
    // add the zoom increment
    if (qAbs(current_zoom_factor - rounded_zoom_factor) < 0.01f) {
        ZoomByFactor(Utility::RoundToOneDecimal(current_zoom_factor + zoom_stepping));
    }
    // ...otherwise we first zoom to the rounded value
    else {
        ZoomByFactor(rounded_zoom_factor);
    }
}


void MainWindow::ZoomByFactor(float new_zoom_factor)
{
    ContentTab *tab = m_TabManager->GetCurrentContentTab();

    if (tab == NULL) {
        return;
    }

    if (new_zoom_factor > ZOOM_MAX || new_zoom_factor < ZOOM_MIN) {
        return;
    }

    if (m_ZoomPreview && m_PreviewWindow->IsVisible()) {
        m_PreviewWindow->SetZoomFactor(new_zoom_factor);
    } else {
        tab->SetZoomFactor(new_zoom_factor);
    }
}

float MainWindow::GetZoomFactor()
{
    if (m_ZoomPreview && m_PreviewWindow->IsVisible()) {
        return m_PreviewWindow->GetZoomFactor();
    } else {
        ContentTab *tab = m_TabManager->GetCurrentContentTab();

        if (tab != NULL) {
            return tab->GetZoomFactor();
        }
    }

    return 1;
}


int MainWindow::ZoomFactorToSliderRange(float zoom_factor)
{
    // We want a precise value for the 100% zoom,
    // so we pick up all float values near it.
    if (qFuzzyCompare(zoom_factor, ZOOM_NORMAL)) {
        return ZOOM_SLIDER_MIDDLE;
    }

    // We actually use two ranges: one for the below 100% zoom,
    // and one for the above 100%. This is so that the 100% mark
    // rests in the middle of the slider.
    if (zoom_factor < ZOOM_NORMAL) {
        double range            = ZOOM_NORMAL - ZOOM_MIN;
        double normalized_value = zoom_factor - ZOOM_MIN;
        double range_proportion = normalized_value / range;
        return ZOOM_SLIDER_MIN + qRound(range_proportion * (ZOOM_SLIDER_MIDDLE - ZOOM_SLIDER_MIN));
    } else {
        double range            = ZOOM_MAX - ZOOM_NORMAL;
        double normalized_value = zoom_factor - ZOOM_NORMAL;
        double range_proportion = normalized_value / range;
        return ZOOM_SLIDER_MIDDLE + qRound(range_proportion * ZOOM_SLIDER_MIDDLE);
    }
}


float MainWindow::SliderRangeToZoomFactor(int slider_range_value)
{
    // We want a precise value for the 100% zoom
    if (slider_range_value == ZOOM_SLIDER_MIDDLE) {
        return ZOOM_NORMAL;
    }

    // We actually use two ranges: one for the below 100% zoom,
    // and one for the above 100%. This is so that the 100% mark
    // rests in the middle of the slider.
    if (slider_range_value < ZOOM_SLIDER_MIDDLE) {
        double range            = ZOOM_SLIDER_MIDDLE - ZOOM_SLIDER_MIN;
        double normalized_value = slider_range_value - ZOOM_SLIDER_MIN;
        double range_proportion = normalized_value / range;
        return ZOOM_MIN + range_proportion * (ZOOM_NORMAL - ZOOM_MIN);
    } else {
        double range            = ZOOM_SLIDER_MAX - ZOOM_SLIDER_MIDDLE;
        double normalized_value = slider_range_value - ZOOM_SLIDER_MIDDLE;
        double range_proportion = normalized_value / range;
        return ZOOM_NORMAL + range_proportion * (ZOOM_MAX - ZOOM_NORMAL);
    }
}

void MainWindow::SetInsertedFileWatchResourceFile(const QString &bookpath)
{
    try {
        Resource *resource = m_Book->GetFolderKeeper()->GetResourceByBookPath(bookpath);
        m_Book->GetFolderKeeper()->WatchResourceFile(resource);
    } catch (ResourceDoesNotExist&) {
        // nothing
    }
}

const QMap<QString, QString> MainWindow::GetLoadFiltersMap()
{
    QMap<QString, QString> file_filters;
    file_filters[ "epub"  ] = tr("EPUB files (*.epub)");
    file_filters[ "htm"   ] = tr("HTML files (*.htm *.html *.xhtml)");
    file_filters[ "html"  ] = tr("HTML files (*.htm *.html *.xhtml)");
    file_filters[ "xhtml" ] = tr("HTML files (*.htm *.html *.xhtml)");
    file_filters[ "txt"   ] = tr("Text files (*.txt)");
    file_filters[ "*"     ] = tr("All files (*.*)");
    return file_filters;
}


const QMap<QString, QString> MainWindow::GetSaveFiltersMap()
{
    QMap<QString, QString> file_filters;
    file_filters[ "epub" ] = tr("EPUB file (*.epub)");
    return file_filters;
}


void MainWindow::UpdateEpub3ToolsEnabled(const QString &epubversion)
{
    const bool is_epub3 = epubversion.startsWith("3");
    const bool is_epub2 = epubversion.startsWith("2");

    // Keep the menu reachable on EPUB2 so "Epub2 to Epub3" remains usable.
    ui.menuEPUB3Tools->setEnabled(true);

    ui.actionUpdateManifestProperties->setEnabled(is_epub3);
    ui.actionNCXGuideFromNav->setEnabled(is_epub3);
    ui.actionRemoveNCXGuide->setEnabled(is_epub3);
    ui.actionRemoveNavFromSpine->setEnabled(is_epub3);
    ui.actionAddNavToSpine->setEnabled(is_epub3);
    ui.actionAddNavToSpineNonLinear->setEnabled(is_epub3);
    ui.actionEpub3To2->setEnabled(is_epub3);
    ui.actionEpub2To3->setEnabled(is_epub2);
}


void MainWindow::UpdateUiWithCurrentFile(const QString &fullfilepath, bool just_name)
{
    if (just_name) {
        m_CurrentFilePath = "";
        m_CurrentFileName = fullfilepath;
    } else {
        m_CurrentFilePath = fullfilepath;
        m_CurrentFileName = m_CurrentFilePath.isEmpty() ? DEFAULT_FILENAME : QFileInfo(m_CurrentFilePath).fileName();
    }
    QString epubversion = m_Book->GetConstOPF()->GetEpubVersion();

    // Update the titlebar
    if (m_Book->GetFolderKeeper()->EpubInSigilStandardForm()) {
        setWindowTitle(tr("%1[*] - epub%2 - %3").arg(m_CurrentFileName).arg(epubversion).arg(APP_STD_DISPLAY_NAME));
    } else {
        setWindowTitle(tr("%1[*] - epub%2 - %3").arg(m_CurrentFileName).arg(epubversion).arg(APP_DISPLAY_NAME));
    }

    UpdateEpub3ToolsEnabled(epubversion);
    UpdateAgentContext();

    if (m_CurrentFilePath.isEmpty()) {
        return;
    }

    // Update recent files actions
    const QString nativeFilePath = QDir::toNativeSeparators(m_CurrentFilePath);
    s_RecentFiles.removeAll(nativeFilePath);
    s_RecentFiles.prepend(nativeFilePath);
#ifdef Q_OS_MAC  // allow MacOS to build its own recent files menu in dock
    addFileToRecentDocs(nativeFilePath);
#endif
    while (s_RecentFiles.size() > MAX_RECENT_FILES) {
        s_RecentFiles.removeLast();
    }

    // Update the recent files actions on
    // ALL the main windows
    foreach(QWidget * window, QApplication::topLevelWidgets()) {
        if (MainWindow *mainWin = qobject_cast<MainWindow *>(window)) {
            mainWin->UpdateRecentFileActions();
        }
    }
}

void MainWindow::SelectEntryOnHeadingToolbar(const QString &element_name)
{
    ui.actionHeading1->setChecked(false);
    ui.actionHeading2->setChecked(false);
    ui.actionHeading3->setChecked(false);
    ui.actionHeading4->setChecked(false);
    ui.actionHeading5->setChecked(false);
    ui.actionHeading6->setChecked(false);
    ui.actionHeadingNormal->setChecked(false);
    ui.actionHeadingDivision->setChecked(false); // modified: actionHeadingDivision

    if (!element_name.isEmpty()) {
        if ((element_name[ 0 ].toLower() == QChar('h')) && (element_name[ 1 ].isDigit())) {
            QString heading_name = QString(element_name[ 1 ]);

            if (heading_name == "1") {
                ui.actionHeading1->setChecked(true);
            } else if (heading_name == "2") {
                ui.actionHeading2->setChecked(true);
            } else if (heading_name == "3") {
                ui.actionHeading3->setChecked(true);
            } else if (heading_name == "4") {
                ui.actionHeading4->setChecked(true);
            } else if (heading_name == "5") {
                ui.actionHeading5->setChecked(true);
            } else if (heading_name == "6") {
                ui.actionHeading6->setChecked(true);
            }
        } else {
            ui.actionHeadingNormal->setChecked(true);
            ui.actionHeadingDivision->setChecked(true); // modified: actionHeadingDivision
        }
    }
}

void MainWindow::ApplyHeadingStyleToTab(QAction* act)
{
    FlowTab *flow_tab = GetCurrentFlowTab();

    QString heading_type;
    QString name = act->objectName();
    if (name == "actionHeadingNormal") {
        heading_type = "Normal";
    } else {
        heading_type = name[ name.length() - 1 ];
    }

    if (flow_tab) {
        flow_tab->HeadingStyle(heading_type, m_preserveHeadingAttributes);
    }
}

void MainWindow::SetPreserveHeadingAttributes(bool new_state)
{
    m_preserveHeadingAttributes = new_state;
    ui.actionHeadingPreserveAttributes->setChecked(m_preserveHeadingAttributes);
    ShowMessageOnStatusBar(tr("Preserve existing heading attributes is now:") % " " %
                           (m_preserveHeadingAttributes ? tr("ON") : tr("OFF")));
}


void MainWindow::CreateRecentFilesActions()
{
    for (int i = 0; i < MAX_RECENT_FILES; ++i) {
        m_RecentFileActions[ i ] = new QAction(this);
        // The actions are not visible until we put a filename in them
        m_RecentFileActions[ i ]->setVisible(false);
        QList<QAction *> actlist = ui.menuFile->actions();
        // Add the new action just above the Quit action
        // and the separator behind it
        ui.menuFile->insertAction(actlist[ actlist.size() - 3 ], m_RecentFileActions[ i ]);
        connect(m_RecentFileActions[ i ], SIGNAL(triggered()), this, SLOT(OpenRecentFile()));
    }
}


void MainWindow::UpdateRecentFileActions()
{
    int num_recent_files = qMin(s_RecentFiles.size(), MAX_RECENT_FILES);

    // Store the filenames to the actions and display those actions
    for (int i = 0; i < num_recent_files; ++i) {
        QString text = tr("&%1 %2").arg(i + 1).arg(QFileInfo(s_RecentFiles[ i ]).fileName());
        m_RecentFileActions[ i ]->setText(fontMetrics().elidedText(text, Qt::ElideRight, TEXT_ELIDE_WIDTH));
        m_RecentFileActions[ i ]->setData(s_RecentFiles[ i ]);
        m_RecentFileActions[ i ]->setVisible(true);
    }

    // If we have fewer files than actions, hide the other actions
    for (int j = num_recent_files; j < MAX_RECENT_FILES; ++j) {
        m_RecentFileActions[ j ]->setVisible(false);
    }

    QAction *separator = ui.menuFile->actions()[ ui.menuFile->actions().size() - 3 ];

    // If we have any actions with files shown,
    // display the separator; otherwise, don't
    if (num_recent_files > 0) {
        separator->setVisible(true);
    } else {
        separator->setVisible(false);
    }
}

void MainWindow::sizeMenuIcons() {
    // Size icons based on Qfont line-spacing and a
    // user-preference tweakable scale-factor.
    SettingsStore settings;
    double iconscalefactor = settings.mainMenuIconSize();
    int iconsize = QFontMetrics(QFont()).lineSpacing() * iconscalefactor;
    if (iconsize < 12) iconsize = 12;
    if (iconsize > 48) iconsize = 48;

    QList<QToolBar *> all_toolbars = findChildren<QToolBar *>();
    foreach(QToolBar * toolbar, all_toolbars) {
        toolbar->setIconSize(QSize(iconsize,iconsize));
        // Kvantum themes on Linux will only show QToolBar "handles" when the movable
        // property is explicitly set to true (even though true is the Qt default).
        toolbar->setMovable(true);
    }
}

void MainWindow::PlatformSpecificTweaks()
{
    // We use the "close" action only on Macs,
    // because they need it for the multi-document interface
#ifndef Q_OS_MAC
    ui.actionClose->setEnabled(false);
    ui.actionClose->setVisible(false);
#else
    // Macs also use bigger icons but scale them automatically for high dpi displays
    //QList<QToolBar *> all_toolbars = findChildren<QToolBar *>();
    //foreach(QToolBar * toolbar, all_toolbars) {
    //    toolbar->setIconSize(QSize(32, 32));
    //}
    // Set the action because they are not automatically put in the right place as of Qt 5.1.
    // These can now be specified in the main.ui file
    // ui.actionAbout->setMenuRole(QAction::AboutRole);
    // ui.actionPreferences->setMenuRole(QAction::PreferencesRole);
#endif
    sizeMenuIcons();
}

void MainWindow::ExtendUI()
{
    // initialize list of quick launch plugin actions
    m_qlactions.append(ui.actionPlugin1);
    m_qlactions.append(ui.actionPlugin2);
    m_qlactions.append(ui.actionPlugin3);
    m_qlactions.append(ui.actionPlugin4);
    m_qlactions.append(ui.actionPlugin5);
    m_qlactions.append(ui.actionPlugin6);
    m_qlactions.append(ui.actionPlugin7);
    m_qlactions.append(ui.actionPlugin8);
    m_qlactions.append(ui.actionPlugin9);
    m_qlactions.append(ui.actionPlugin10);

    // initialize list of quick launch automation actions
    m_auactions.append(ui.actionAutomate1);
    m_auactions.append(ui.actionAutomate2);
    m_auactions.append(ui.actionAutomate3);

    // initialize the first set of clip actions
    foreach(QAction * clipaction, ui.toolBarClips->actions()) {
        if (!clipaction->isSeparator()) {
            QString strIndex = clipaction->objectName();
            strIndex.replace(QString("actionClip"), QString(""));
            clipaction->setData(strIndex.toInt());
            m_clactions.append(clipaction);
        }
    }

    // initialize the second set of clip actions
    foreach(QAction * clipaction, ui.toolBarClips2->actions()) {
        if (!clipaction->isSeparator()) {
            QString strIndex = clipaction->objectName();
            strIndex.replace(QString("actionClip"), QString(""));
            clipaction->setData(strIndex.toInt());
            m_clactions.append(clipaction);
        }
    }

    // initialize action group from tbHeadings QToolButton actions
    foreach(QAction* ha, ui.tbHeadings->actions()) {
        if (!ha->isSeparator()) {
            m_headingActionGroup->addAction(ha);
        }
    }

    // initialize action group from tbCase QToolButton actions
    foreach(QAction* ca, ui.tbCase->actions()) {
        if (!ca->isSeparator()) {
            m_casingChangeGroup->addAction(ca);
        }
    }

    m_FindReplace->hide();
    m_FindReplacePlus->hide();
    // We want a nice frame around the tab manager
    QFrame *frame = new QFrame(this);
    auto* layout = new QVBoxLayout(frame);
    m_TabManager->setObjectName(TAB_MANAGER_NAME);
    m_FindReplace->setObjectName(FIND_REPLACE_NAME);
    layout->addWidget(m_TabManager, 1);
    layout->addWidget(m_FindReplace);
    layout->addWidget(m_FindReplacePlus);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    // Search's button row is wider than a narrow editor column. Do not let that
    // minimum push the window out of maximized mode or couple the side docks.
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    frame->setObjectName(FRAME_NAME);
    setCentralWidget(frame);
    new SideDockResizeLimiter(this);
    m_BookBrowser = new BookBrowser(this);
    m_BookBrowser->setObjectName(BOOK_BROWSER_NAME);
    addDockWidget(Qt::LeftDockWidgetArea, m_BookBrowser);
    m_TableOfContents = new TableOfContents(this);
    m_TableOfContents->setObjectName(TABLE_OF_CONTENTS_NAME);
    addDockWidget(Qt::RightDockWidgetArea, m_TableOfContents);
    m_ValidationResultsView = new ValidationResultsView(this);
    m_ValidationResultsView->SetBookBrowser(m_BookBrowser);
    m_ValidationResultsView->setObjectName(VALIDATION_RESULTS_VIEW_NAME);
    addDockWidget(Qt::BottomDockWidgetArea, m_ValidationResultsView);
    // By default, we want the validation results view to be hidden
    // *for first-time users*. That is, when a new user installs and opens Sigil,
    // the val. results view is hidden, but if he leaves it open before exiting,
    // then it will be open when he opens Sigil the next time.
    // Basically, restoreGeometry() in ReadSettings() overrules this command.
    m_ValidationResultsView->hide();

    m_PreviewWindow = new PreviewWindow(this);
    m_PreviewWindow->setObjectName(PREVIEW_WINDOW_NAME);
    addDockWidget(Qt::RightDockWidgetArea, m_PreviewWindow);
    // Now that Book View is gone, show Preview by default on new installations
    // tabified with the TOC widget in the RightDockWidgetArea
    tabifyDockWidget(m_TableOfContents, m_PreviewWindow);

    CreateAgentDock();
    CreateAgentTranslation();

    m_Clips = new ClipsWindow(this);
    m_Clips->setObjectName(CLIPS_WINDOW_NAME);
    addDockWidget(Qt::LeftDockWidgetArea, m_Clips);
    m_Clips->hide();

    ui.menuView->addSeparator();
    ui.menuView->addAction(m_BookBrowser->toggleViewAction());
    m_BookBrowser->toggleViewAction()->setShortcut(QKeySequence(Qt::ALT | Qt::Key_F1));
    ui.menuView->addAction(m_Clips->toggleViewAction());
    ui.menuView->addAction(m_PreviewWindow->toggleViewAction());
    m_PreviewWindow->toggleViewAction()->setShortcut(QKeySequence(Qt::Key_F10));
    if (m_AgentDock) {
        ui.menuView->addAction(m_AgentDock->toggleViewAction());
        m_AgentDock->toggleViewAction()->setShortcut(QKeySequence(Qt::ALT | Qt::Key_A));
    }
    m_DeveloperToolsAction = new QAction(tr("Developer Tools"), this);
    m_DeveloperToolsAction->setObjectName(QStringLiteral("actionDeveloperTools"));
    m_DeveloperToolsAction->setCheckable(true);
    m_DeveloperToolsAction->setChecked(m_PreviewWindow->IsDevToolsVisible());
    ui.menuView->addAction(m_DeveloperToolsAction);
    if (m_PreviewWindow && m_PreviewWindow->DetachAction()) {
        ui.menuView->addAction(m_PreviewWindow->DetachAction());
    }
    if (m_PreviewWindow && m_PreviewWindow->VisualTypesettingMenu()) {
        ui.menuEnhancement->addSeparator();
        ui.menuEnhancement->addMenu(m_PreviewWindow->VisualTypesettingMenu());
    }
    QMenu *editor_layout = ui.menuView->addMenu(tr("Editor Layout"));
    m_SplitEditorDownAction = new QAction(tr("Split Editor Down"), this);
    m_SplitEditorDownAction->setObjectName(QStringLiteral("actionSplitEditorDown"));
    m_JoinEditorGroupsAction = new QAction(tr("Join Editor Groups"), this);
    m_JoinEditorGroupsAction->setObjectName(QStringLiteral("actionJoinEditorGroups"));
    editor_layout->addAction(m_SplitEditorDownAction);
    editor_layout->addAction(m_JoinEditorGroupsAction);
    m_FocusUpperEditorGroupAction = new QAction(tr("Focus Upper Editor Group"), this);
    m_FocusUpperEditorGroupAction->setObjectName(QStringLiteral("actionFocusUpperEditorGroup"));
    m_FocusLowerEditorGroupAction = new QAction(tr("Focus Lower Editor Group"), this);
    m_FocusLowerEditorGroupAction->setObjectName(QStringLiteral("actionFocusLowerEditorGroup"));
    editor_layout->addSeparator();
    editor_layout->addAction(m_FocusUpperEditorGroupAction);
    editor_layout->addAction(m_FocusLowerEditorGroupAction);
    m_JoinEditorGroupsAction->setEnabled(m_TabManager->IsSplit());
    m_SplitEditorDownAction->setEnabled(!m_TabManager->IsSplit());
    m_FocusLowerEditorGroupAction->setEnabled(m_TabManager->IsSplit());
    ui.menuView->addAction(m_TableOfContents->toggleViewAction());
    m_TableOfContents->toggleViewAction()->setShortcut(QKeySequence(Qt::ALT | Qt::Key_F3));
    ui.menuView->addAction(m_ValidationResultsView->toggleViewAction());
    m_ValidationResultsView->toggleViewAction()->setShortcut(QKeySequence(Qt::ALT | Qt::Key_F2));
    ui.menuView->addAction(ui.actionFocusBookBrowser);
    ui.menuView->addAction(ui.actionFocusCodeView);
    ui.menuView->addAction(ui.actionFocusPreview);
    ui.menuView->addAction(ui.actionFocusTOC);
    ui.menuView->addAction(ui.actionFocusClips);

    // Create the view menu to hide and show toolbars.
    ui.menuToolbars->addAction(ui.toolBarNewActions->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarFileActions->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarAddExisting->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarRepoActions->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarUndoRedo->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarTextManip->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarXEditor->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarFind->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarInsertions->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarBack->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarDonate->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarTools->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarPlugins->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarPlugins2->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarHeadings->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarTextFormats->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarTextAlign->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarLists->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarIndents->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarChangeCase->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarTextDirection->toggleViewAction());
    ui.toolBarTextDirection->setVisible(false);
    ui.menuToolbars->addAction(ui.toolBarClips->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarClips2->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarIndexActions->toggleViewAction());
    ui.menuToolbars->addAction(ui.toolBarAutomate->toggleViewAction());
    ui.toolBarClips->setVisible(false);
    m_lbLayoutMetrics = new QLabel(QString(), statusBar());
    m_lbLayoutMetrics->setObjectName(QStringLiteral("layoutMetricsStatus"));
    m_lbLayoutMetrics->setAccessibleName(tr("Current layout metrics"));
    m_lbLayoutMetrics->setToolTip(
        tr("Computed Preview values. MBS/MBE are block margins; PBS/PBE are block padding."));
    m_lbLayoutMetrics->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_lbLayoutMetrics->hide();
    statusBar()->addPermanentWidget(m_lbLayoutMetrics, 1);
    m_lbCursorPosition = new QLabel(QString(""), statusBar());
    statusBar()->addPermanentWidget(m_lbCursorPosition);
    UpdateCursorPositionLabel(0, 0, -1);
    QWidget* spacer1 = new QWidget(this);
    spacer1->setFixedWidth(2);
    statusBar()->addPermanentWidget(spacer1);
    m_lbDropZone = new FileDropZone(statusBar());
    statusBar()->addPermanentWidget(m_lbDropZone);
    SettingsStore ss;
    if (!ss.fileDropZoneEnabled()) m_lbDropZone->hide();
    QWidget* spacer2 = new QWidget(this);
    spacer2->setFixedWidth(2);
    statusBar()->addPermanentWidget(spacer2);
    // Creating the zoom controls in the status bar
    m_slZoomSlider = new QSlider(Qt::Horizontal, statusBar());
    m_slZoomSlider->setTracking(false);
    m_slZoomSlider->setTickInterval(ZOOM_SLIDER_MIDDLE);
    m_slZoomSlider->setTickPosition(QSlider::TicksBelow);
    m_slZoomSlider->setFixedWidth(ZOOM_SLIDER_WIDTH);
    m_slZoomSlider->setMinimum(ZOOM_SLIDER_MIN);
    m_slZoomSlider->setMaximum(ZOOM_SLIDER_MAX);
    m_slZoomSlider->setValue(ZOOM_SLIDER_MIDDLE);
    QToolButton *zoom_out = new QToolButton(statusBar());
    zoom_out->setDefaultAction(ui.actionZoomOut);
    QToolButton *zoom_in = new QToolButton(statusBar());
    zoom_in->setDefaultAction(ui.actionZoomIn);
    m_lbZoomLabel = new QLabel(QString("100% "), statusBar());
    statusBar()->addPermanentWidget(m_lbZoomLabel);
    statusBar()->addPermanentWidget(zoom_out);
    statusBar()->addPermanentWidget(m_slZoomSlider);
    statusBar()->addPermanentWidget(zoom_in);
    // Setup userdefined keyboard shortcuts for actions.
    // Note: shortcut action Ids should not be translated.
    // File
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNew, "MainWindow.NewDefault");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNewEpub2, "MainWindow.NewEpub2");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNewEpub3, "MainWindow.NewEpub3");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNewHTMLFile, "MainWindow.NewHTMLFile");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNewCSSFile, "MainWindow.NewCSSFile");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNewJSFile, "MainWindow.NewJSFile");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNewSVGFile, "MainWindow.NewSVGFile");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAddExistingFile, "MainWindow.AddExistingFile");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionStandardize, "MainWindow.StandardizeEpub");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionStdFileExts, "MainWindow.UseStandardFileExtensions");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionRebaseManifestIDs, "MainWindow.RebaseManifestIDs");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCustomLayout, "MainWindow.CustomLayout");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionOpen, "MainWindow.Open");
#ifndef Q_OS_MAC
    KeyboardShortcutManager::instance().registerAction(this, ui.actionClose, "MainWindow.Close");
#endif
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSave, "MainWindow.Save");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSaveAs, "MainWindow.SaveAs");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSaveACopy, "MainWindow.SaveACopy");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPrintPreview, "MainWindow.PrintPreview");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPrint, "MainWindow.Print");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionExit, "MainWindow.Exit");
    // Edit
    KeyboardShortcutManager::instance().registerAction(this, ui.actionXEditor, "MainWindow.LaunchExternalXEditor");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionUndo, "MainWindow.Undo");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionRedo, "MainWindow.Redo");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCut, "MainWindow.Cut");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCopy, "MainWindow.Copy");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPaste, "MainWindow.Paste");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPasteClipboardHistory, "MainWindow.PasteClipboardHistory");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionInsertId, "MainWindow.InsertId");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionInsertClip, "MainWindow.InsertClip");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionInsertRole, "MainWindow.InsertRole");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionDeleteLine, "MainWindow.DeleteLine");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionInsertFile, "MainWindow.InsertFile");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionInsertSpecialCharacter, "MainWindow.InsertSpecialCharacter");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionInsertHyperlink, "MainWindow.InsertHyperlink");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionMarkForIndex, "MainWindow.MarkForIndex");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSplitSection, "MainWindow.SplitSection");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionInsertSGFSectionMarker, "MainWindow.InsertSGFSectionMarker");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSplitOnSGFSectionMarkers, "MainWindow.SplitOnSGFSectionMarkers");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionInsertClosingTag, "MainWindow.InsertClosingTag");
#ifndef Q_OS_MAC
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPreferences, "MainWindow.Preferences");
#endif
    //Search
    KeyboardShortcutManager::instance().registerAction(this, ui.actionFind, "MainWindow.Find");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionHideFind, "MainWindow.HideFind");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionFindNext, "MainWindow.FindNext");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionFindPrevious, "MainWindow.FindPrevious");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionReplaceCurrent, "MainWindow.ReplaceCurrent");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionReplaceNext, "MainWindow.ReplaceNext");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionReplacePrevious, "MainWindow.ReplacePrevious");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionReplaceAll, "MainWindow.ReplaceAll");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCount, "MainWindow.Count");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionDryRun, "MainWindow.DryRunReplaceAll");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionFilterReplaceAll, "MainWindow.FilterReplaceAll");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionRestartSearch, "MainWindow.RestartSearch");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionMarkSelection, "MainWindow.MarkSelection");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionFindNextInFile, "MainWindow.FindNextInFile");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionReplaceNextInFile, "MainWindow.ReplaceNextInFile");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionReplaceAllInFile, "MainWindow.ReplaceAllInFile");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCountInFile, "MainWindow.CountInFile");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionGoToLine, "MainWindow.GoToLine");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionBookmarkLocation, "MainWindow.BookmarkLocation");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionGoToLinkOrStyle, "MainWindow.GoToLinkOrStyle");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionGoBackFromLinkOrStyle, "MainWindow.GoBackFromLinkOrStyle");
    // Format
    KeyboardShortcutManager::instance().registerAction(this, ui.actionBold, "MainWindow.Bold");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionItalic, "MainWindow.Italic");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionUnderline, "MainWindow.Underline");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionStrikethrough, "MainWindow.Strikethrough");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSubscript, "MainWindow.Subscript");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSuperscript, "MainWindow.Superscript");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAlignLeft, "MainWindow.AlignLeft");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAlignCenter, "MainWindow.AlignCenter");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAlignRight, "MainWindow.AlignRight");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAlignJustify, "MainWindow.AlignJustify");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionInsertNumberedList, "MainWindow.InsertNumberedList");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionInsertBulletedList, "MainWindow.InsertBulletedList");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionIncreaseIndent, "MainWindow.IncreaseIndent");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionDecreaseIndent, "MainWindow.DecreaseIndent");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionTextDirectionLTR, "MainWindow.TextDirectionLTR");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionTextDirectionRTL, "MainWindow.TextDirectionRTL");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionTextDirectionDefault, "MainWindow.TextDirectionDefault");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionRemoveFormatting, "MainWindow.RemoveFormatting");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionRemoveTagPair, "MainWindow.RemoveTagPair");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionHeading1, "MainWindow.Heading1");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionHeading2, "MainWindow.Heading2");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionHeading3, "MainWindow.Heading3");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionHeading4, "MainWindow.Heading4");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionHeading5, "MainWindow.Heading5");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionHeading6, "MainWindow.Heading6");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionHeadingNormal, "MainWindow.HeadingNormal");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionHeadingPreserveAttributes, "MainWindow.HeadingPreserveAttributes");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCasingLowercase, "MainWindow.CasingLowercase");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCasingUppercase, "MainWindow.CasingUppercase");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCasingTitlecase, "MainWindow.CasingTitlecase");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCasingCapitalize, "MainWindow.CasingCapitalize");
    // Tools
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAddCover, "MainWindow.AddCover");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionMetaEditor, "MainWindow.MetaEditor");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionEditTOC, "MainWindow.EditTOC");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionGenerateTOC, "MainWindow.GenerateTOC");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCreateHTMLTOC, "MainWindow.CreateHTMLTOC");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionWellFormedCheckEpub, "MainWindow.WellFormedCheckEpub");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionValidateStylesheetsWithW3C, "MainWindow.ValidateStylesheetsWithW3C");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAutoSpellCheck, "MainWindow.AutoSpellCheck");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionMendPrettifyHTML, "MainWindow.MendPrettifyHTML");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionMendHTML, "MainWindow.MendHTML");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionUpdateManifestMediaTypes, "MainWindow.UpdateManifestMediaTypes");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionUpdateManifestProperties, "MainWindow.UpdateManifestProperties");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNCXGuideFromNav, "MainWindow.NCXGuideFromNav");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionRemoveNCXGuide, "MainWindow.RemoveNCXGuide");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionRemoveNavFromSpine, "MainWindow.RemoveNavFromGuide");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAddNavToSpine, "MainWindow.AddNavToSpine");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAddNavToSpineNonLinear, "MainWindow.AddNavToSpineNonLinear");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSpellcheckEditor, "MainWindow.SpellcheckEditor");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSpellcheck, "MainWindow.Spellcheck");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAddMisspelledWord, "MainWindow.AddMispelledWord");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionIgnoreMisspelledWord, "MainWindow.IgnoreMispelledWord");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionClearIgnoredWords, "MainWindow.ClearIgnoredWords");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionReports, "MainWindow.Reports");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSearchEditor, "MainWindow.SearchEditor");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionClipEditor, "MainWindow.ClipEditor");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAddToIndex, "MainWindow.AddToIndex");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionMarkForIndex, "MainWindow.MarkForIndex");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCreateIndex, "MainWindow.CreateIndex");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionDeleteUnusedMedia, "MainWindow.DeleteUnusedMedia");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionDeleteUnusedStyles, "MainWindow.DeleteUnusedStyles");
    // View
    KeyboardShortcutManager::instance().registerAction(this, ui.actionZoomIn, "MainWindow.ZoomIn");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionZoomOut, "MainWindow.ZoomOut");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionZoomReset, "MainWindow.ZoomReset");
    KeyboardShortcutManager::instance().registerAction(this, m_BookBrowser->toggleViewAction(), "MainWindow.BookBrowser");
    KeyboardShortcutManager::instance().registerAction(this, m_Clips->toggleViewAction(), "MainWindow.ClipsWindow");
    KeyboardShortcutManager::instance().registerAction(this, m_PreviewWindow->toggleViewAction(), "MainWindow.PreviewWindow");
    KeyboardShortcutManager::instance().registerAction(this, m_DeveloperToolsAction, "MainWindow.DeveloperTools");
    KeyboardShortcutManager::instance().registerAction(
        this, m_PreviewWindow->ShowBaselineGridAction(), "MainWindow.ShowBaselineGrid");
    KeyboardShortcutManager::instance().registerAction(
        this, m_PreviewWindow->BaselineGridSettingsAction(), "MainWindow.BaselineGridSettings");
    if (m_PreviewWindow && m_PreviewWindow->DetachAction()) {
        KeyboardShortcutManager::instance().registerAction(this, m_PreviewWindow->DetachAction(), "MainWindow.DetachDeveloperTools");
    }
    KeyboardShortcutManager::instance().registerAction(this, m_SplitEditorDownAction, "MainWindow.SplitEditorDown");
    KeyboardShortcutManager::instance().registerAction(this, m_JoinEditorGroupsAction, "MainWindow.JoinEditorGroups");
    KeyboardShortcutManager::instance().registerAction(this, m_FocusUpperEditorGroupAction, "MainWindow.FocusUpperEditorGroup");
    KeyboardShortcutManager::instance().registerAction(this, m_FocusLowerEditorGroupAction, "MainWindow.FocusLowerEditorGroup");
    KeyboardShortcutManager::instance().registerAction(this, m_TableOfContents->toggleViewAction(), "MainWindow.TableOfContents");
    KeyboardShortcutManager::instance().registerAction(this, m_ValidationResultsView->toggleViewAction(), "MainWindow.ValidationResults");
    // Window
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNextTab, "MainWindow.NextTab");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPreviousTab, "MainWindow.PreviousTab");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCloseTab, "MainWindow.CloseTab");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCloseOtherTabs, "MainWindow.CloseOtherTabs");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPreviousResource, "MainWindow.PreviousResource");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNextResource, "MainWindow.NextResource");
    // Checkpoints
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCommit,             "MainWindow.CreateCheckpoint");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionCheckout,           "MainWindow.RestoreFromCheckpoint");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionDiff,               "MainWindow.CompareToCheckpoint");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionManageRepo,         "MainWindow.ManageCheckpointRepository");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionEditCheckpointDesc, "MainWindow.EditCheckpointDescription");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionLog,                "MainWindow.ShowCheckpointLog");
    // Automation Lists
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAutomate1,   "MainWindow.RunAutomate1");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAutomate2,   "MainWindow.RunAutomate2");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAutomate3,   "MainWindow.RunAutomate3");
    // Help
    KeyboardShortcutManager::instance().registerAction(this, ui.actionUserGuide, "MainWindow.UserGuide");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionFAQ, "MainWindow.FAQ");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionTutorials, "MainWindow.FAQ");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionDonate, "MainWindow.Donate");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSigilWebsite, "MainWindow.SigilWebsite");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAbout, "MainWindow.About");

    // Clips
    foreach(QAction * clipaction, m_clactions) {
        QString clip_number = clipaction->data().toString();
        KeyboardShortcutManager::instance().registerAction(this, clipaction, "MainWindow.Clip" + clip_number);
    }

    // for plugins
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPlugin1,  "MainWindow.Plugins.RunPlugin1");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPlugin2,  "MainWindow.Plugins.RunPlugin2");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPlugin3,  "MainWindow.Plugins.RunPlugin3");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPlugin4,  "MainWindow.Plugins.RunPlugin4");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPlugin5,  "MainWindow.Plugins.RunPlugin5");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPlugin6,  "MainWindow.Plugins.RunPlugin6");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPlugin7,  "MainWindow.Plugins.RunPlugin7");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPlugin8,  "MainWindow.Plugins.RunPlugin8");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPlugin9,  "MainWindow.Plugins.RunPlugin9");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPlugin10, "MainWindow.Plugins.RunPlugin10");

    // for keyboard focus navigation
    KeyboardShortcutManager::instance().registerAction(this, ui.actionFocusCodeView,    "MainWindow.FocusOnCodeView");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionFocusBookBrowser, "MainWindow.FocusOnBookBrowser");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionFocusPreview,     "MainWindow.FocusOnPreview");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionFocusTOC,         "MainWindow.FocusOnTOC");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionFocusClips,       "MainWindow.FocusOnClips");

    //---------------------------------- modified: MainWindowExt ---------------------------------------
    KeyboardShortcutManager::instance().registerAction(this, ui.actionEpub3To2, "MainWindow.Epub3To2"); // modified: Epub3ToEpub2
    KeyboardShortcutManager::instance().registerAction(this, ui.actionEpub2To3, "MainWindow.Epub2To3"); // modified: Epub2ToEpub3
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNormalizedOPF, "MainWindow.NormalizedOPF"); // modified: NormalizedOPF
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNormalizeEpubStructure, "MainWindow.NormalizeEpubStructure"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionEnhanceSourceFormatting, "MainWindow.EnhanceSourceFormatting"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionConvertKfx, "MainWindow.ConvertKfx"); // modified: Builtin KFX import plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionExportPlainText, "MainWindow.ExportPlainText");
    KeyboardShortcutManager::instance().registerAction(this, ui.actionChineseConversion, "MainWindow.ConvertChineseText"); // modified: Chinese conversion
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSubsetEmbeddedFonts, "MainWindow.SubsetEmbeddedFonts"); // modified: font subsetting
    KeyboardShortcutManager::instance().registerAction(this, ui.actionOpenRegexWorkbench, "MainWindow.OpenRegexWorkbench"); // modified: Advanced Regex Workbench
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAnalyzeBrParagraphs, "MainWindow.AnalyzeBrParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNormalizeCurrentBrParagraphs, "MainWindow.NormalizeCurrentBrParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNormalizeBrParagraphs, "MainWindow.NormalizeBrParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAnalyzeKfxParagraphs, "MainWindow.AnalyzeKfxParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNormalizeCurrentKfxParagraphs, "MainWindow.NormalizeCurrentKfxParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNormalizeKfxParagraphs, "MainWindow.NormalizeKfxParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAnalyzeBookLiveParagraphs, "MainWindow.AnalyzeBookLiveParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNormalizeCurrentBookLiveParagraphs, "MainWindow.NormalizeCurrentBookLiveParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNormalizeBookLiveParagraphs, "MainWindow.NormalizeBookLiveParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAnalyzeCmoaParagraphs, "MainWindow.AnalyzeCmoaParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNormalizeCurrentCmoaParagraphs, "MainWindow.NormalizeCurrentCmoaParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionNormalizeCmoaParagraphs, "MainWindow.NormalizeCmoaParagraphs"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionAnalyzeVerticalLayout, "MainWindow.AnalyzeVerticalLayout"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionConvertVerticalToHorizontal, "MainWindow.ConvertVerticalToHorizontal"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionConvertHorizontalToVertical, "MainWindow.ConvertHorizontalToVertical"); // modified: Builtin native plugin
    KeyboardShortcutManager::instance().registerAction(this, ui.actionHeadingDivision, "MainWindow.actionHeadingDivision"); // modified: actionHeadingDivision
    KeyboardShortcutManager::instance().registerAction(this, ui.actionPasteRichText, "MainWindow.PasteRichText"); // modified: AddPasteRichText
    KeyboardShortcutManager::instance().registerAction(this, ui.actionSplitTagOrAddBreak, "MainWindow.SplitTagOrAddBreak"); // modified: SplitTagOrAddBreak
    KeyboardShortcutManager::instance().registerAction(this, ui.actionMergeNextElement, "MainWindow.MergeNextElement");//modified: MergeNextElement
    //--------------------------------------------------------------------------------------------------
    // Headings QToolButton
    ui.tbHeadings->setPopupMode(QToolButton::MenuButtonPopup);

    // Change Case QToolButton
    ui.tbCase->setPopupMode(QToolButton::MenuButtonPopup);

    // use this code to disable any QToolButtons with pull down menus
    // from inadvertantly being on the tab to shift focus chain
    ui.tbHeadings->setFocusPolicy(Qt::NoFocus);
    ui.tbCase->setFocusPolicy(Qt::NoFocus);

}

QToolButton *MainWindow::ClipToolButton(QAction *ui_action) const
{
    QToolButton *button = qobject_cast<QToolButton *>(
        ui.toolBarClips->widgetForAction(ui_action));
    if (!button) {
        button = qobject_cast<QToolButton *>(
            ui.toolBarClips2->widgetForAction(ui_action));
    }
    return button;
}

ActionShortcutBadge *MainWindow::EnsureClipShortcutBadge(QAction *ui_action)
{
    const int clip_number = ui_action->data().toInt();
    if (clip_number < 1 || clip_number > 10) return nullptr;
    QToolButton *button = ClipToolButton(ui_action);
    if (!button) return nullptr;
    // QToolBar creates action buttons with NoFocus. Keep the visible Clip
    // action itself in the tab order; the badge remains a non-focusable layer.
    button->setFocusPolicy(Qt::StrongFocus);

    ActionShortcutBadge *badge = button->findChild<ActionShortcutBadge *>(
        QStringLiteral("actionShortcutBadge"), Qt::FindDirectChildrenOnly);
    const QString shortcut_id = QStringLiteral("MainWindow.Clip%1").arg(clip_number);
    const QKeySequence default_shortcut = KeyboardShortcutManager::instance()
        .keyboardShortcut(shortcut_id).defaultKeySequence();
    if (!badge) {
        badge = new ActionShortcutBadge(button, ui_action, default_shortcut);
        badge->setShortcutChangedCallback([this, ui_action]() {
            SettingsStore settings;
            UpdateClipButton(ui_action, settings.showClipShortcutBadges());
        });
    } else {
        badge->setDefaultShortcut(default_shortcut);
    }
    return badge;
}

void MainWindow::UpdateClipButton(QAction *ui_action, bool show_shortcut_badges)
{
    // clipEntry is a simple struct created by GetEntry with new,
    // no reference counting or smart pointers so they must be cleaned up appropriately
    int clip_number = ui_action->data().toInt();
    ClipEditorModel::clipEntry *clip_entry = ClipEditorModel::instance().GetEntryFromNumber(clip_number);

    if (clip_entry) {
        ui_action->setText(clip_entry->name);
        const ClipShortcutText text = ShortcutBadgeModel::FormatClipText(
            clip_entry->name, clip_number, clip_entry->text, ui_action->shortcut());
        ui_action->setToolTip(text.tooltip);
        ui_action->setVisible(true);
        QToolButton *button = ClipToolButton(ui_action);
        if (button) button->setAccessibleName(text.accessibleName);
        // prevent memory leak
        delete clip_entry;
    } else {
        ui_action->setText("");
        ui_action->setToolTip("");
        ui_action->setVisible(false);
        QToolButton *button = ClipToolButton(ui_action);
        if (button) button->setAccessibleName(QString());
    }
    if (ActionShortcutBadge *badge = EnsureClipShortcutBadge(ui_action)) {
        badge->setBadgesVisible(show_shortcut_badges);
    }
}

void MainWindow::UpdateClipsUI()
{
    SettingsStore settings;
    const bool show_shortcut_badges = settings.showClipShortcutBadges();
    foreach(QAction * clipaction, m_clactions) {
        UpdateClipButton(clipaction, show_shortcut_badges);
    }
}


void MainWindow::LoadInitialFile(const QString &openfilepath, const QString version, bool is_internal)
{
    if (!openfilepath.isEmpty()) {
        LoadFile(QFileInfo(openfilepath).absoluteFilePath(), is_internal);
    } else {
        CreateNewBook(version);
    }
}

void MainWindow::changeEvent(QEvent *e)
{
    DWINGEO qDebug() << "------";
    DWINGEO qDebug() << "In ChangeEvent: " << e;
    if(e->type() == QEvent::WindowStateChange) {
        const QWindowStateChangeEvent* wsevent = static_cast<QWindowStateChangeEvent*>(e);
        DWINGEO qDebug() << "old state" << wsevent->oldState();

        DWINGEO DebugCurrentWidgetSizes();

        if(isMinimized()) {
            // MINIMIZED
            DWINGEO qDebug() << "Main Window new state: minimized";
        } else if (isMaximized()) {
            DWINGEO qDebug() << "Main Window new state: maximized";
        } else if (isFullScreen()) {
            DWINGEO qDebug() << "Main Window new state: fullscreen";
        } else {
            // NORMAL
            DWINGEO qDebug() << "Main Window new state: normal";
        }
    }
    if (e->type() == QEvent::ActivationChange) {
        if(isActiveWindow()) {
            DWINGEO qDebug() << "Main Window is transitioning from inactive to active: ";

            if (m_FirstTime) {
#if 0
                if (m_FRVisible) {
                     QTimer::singleShot(30, this, SLOT(Find()));
                }
#endif

                DWINGEO {
                    QScreen * srn = qApp->primaryScreen();
                    qDebug() << "Primary Screen: " << srn->name() << srn->manufacturer() << srn->serialNumber();
                    qDebug() << "    geo        : " << srn->geometry();
                    qDebug() << "    avail   geo: " << srn->availableGeometry();
                    qDebug() << "    devideRatio: " << srn->devicePixelRatio();
                    qDebug() << "    logical dpi: " << srn->logicalDotsPerInchX() << srn->logicalDotsPerInchY();
                    qDebug() << "    physic  dpi: " << srn->physicalDotsPerInchX() << srn->physicalDotsPerInchY();

                    qDebug() << "\n\nAll Screens";
                    QList<QScreen*>screenlist = QGuiApplication::screens();
                    int numscreens = screenlist.count();
                    for (int i = 0; i < numscreens; i++) {
                        QScreen *asrn = screenlist.at(i);
                        qDebug() << "Screen: " << i << asrn->name() << asrn->manufacturer() << asrn->serialNumber();
                        qDebug() << "    geo        : " << asrn->geometry();
                        qDebug() << "    avail   geo: " << asrn->availableGeometry();
                        qDebug() << "    devideRatio: " << asrn->devicePixelRatio();
                        qDebug() << "    logical dpi: " << asrn->logicalDotsPerInchX() << srn->logicalDotsPerInchY();
                        qDebug() << "    physic  dpi: " << asrn->physicalDotsPerInchX() << srn->physicalDotsPerInchY();
                    }
                }

            }
            m_FirstTime = false;

            DBG DebugCurrentWidgetSizes();

        } else {
            DWINGEO qDebug() << "Main Window is transitioning from active to inactive";
        }
    }

    QMainWindow::changeEvent(e);
    // e->accept();
}

void MainWindow::ConnectSignalsToSlots()
{
    connect(m_SplitEditorDownAction, SIGNAL(triggered()), this, SLOT(SplitEditorDown()));
    connect(m_JoinEditorGroupsAction, SIGNAL(triggered()), this, SLOT(JoinEditorGroups()));
    connect(m_FocusUpperEditorGroupAction, SIGNAL(triggered()), this, SLOT(FocusUpperEditorGroup()));
    connect(m_FocusLowerEditorGroupAction, SIGNAL(triggered()), this, SLOT(FocusLowerEditorGroup()));
    connect(m_TabManager, SIGNAL(SplitChanged()), this, SLOT(UpdateUIOnTabCountChange()));
    connect(m_DeveloperToolsAction, SIGNAL(toggled(bool)), this, SLOT(ToggleDeveloperTools(bool)));
    connect(m_PreviewWindow, SIGNAL(DevToolsVisibilityChanged(bool)),
            m_DeveloperToolsAction, SLOT(setChecked(bool)));
    connect(m_PreviewWindow, SIGNAL(Shown()), this, SLOT(UpdatePreview()));
    connect(m_PreviewWindow, SIGNAL(ZoomFactorChanged(float)),     this, SLOT(UpdateZoomLabel(float)));
    connect(m_PreviewWindow, SIGNAL(ZoomFactorChanged(float)),     this, SLOT(UpdateZoomSlider(float)));
    connect(m_PreviewWindow, SIGNAL(GoToPreviewLocationRequest()), this, SLOT(GoToPreviewLocation()));
    connect(m_PreviewWindow, SIGNAL(RequestPreviewReload()),       this, SLOT(UpdatePreview()));
    connect(m_PreviewWindow, SIGNAL(OpenUrlRequest(const QUrl &)), this, SLOT(OpenUrl(const QUrl &)));
    connect(m_PreviewWindow, SIGNAL(ScrollToFragmentRequest(const QString &)), this, SLOT(ScrollCVToFragment(const QString &)));
    connect(m_PreviewWindow, SIGNAL(LayoutMetricsTextChanged(const QString &)),
            this, SLOT(UpdateLayoutMetricsLabel(const QString &)));
    connect(m_PreviewWindow, SIGNAL(ShowStatusMessageRequest(const QString &)),
            this, SLOT(ShowMessageOnStatusBar(const QString &)));
    connect(qApp, SIGNAL(focusChanged(QWidget *, QWidget *)), this, SLOT(ApplicationFocusChanged(QWidget *, QWidget *)));
    MainApplication *mainApplication = qobject_cast<MainApplication *>(qApp);
    connect(mainApplication, SIGNAL(applicationPaletteChanged()), this, SLOT(ApplicationPaletteChanged()));

    // File
    connect(ui.actionNew,           SIGNAL(triggered()), this, SLOT(NewDefault()));
    connect(ui.actionNewEpub2,      SIGNAL(triggered()), this, SLOT(NewEpub2()));
    connect(ui.actionNewEpub3,      SIGNAL(triggered()), this, SLOT(NewEpub3()));
    connect(ui.actionOpen,          SIGNAL(triggered()), this, SLOT(Open()));
    connect(ui.actionNewHTMLFile,   SIGNAL(triggered()), m_BookBrowser, SLOT(AddNewHTML()));
    connect(ui.actionNewCSSFile,    SIGNAL(triggered()), m_BookBrowser, SLOT(AddNewCSS()));
    connect(ui.actionNewJSFile,     SIGNAL(triggered()), m_BookBrowser, SLOT(AddNewJS()));
    connect(ui.actionNewSVGFile,    SIGNAL(triggered()), m_BookBrowser, SLOT(AddNewSVG()));
    connect(ui.actionAddExistingFile,   SIGNAL(triggered()), m_BookBrowser, SLOT(AddExisting()));
    connect(ui.actionSave,          SIGNAL(triggered()), this, SLOT(Save()));
    connect(ui.actionSaveAs,        SIGNAL(triggered()), this, SLOT(SaveAs()));
    connect(ui.actionSaveACopy,     SIGNAL(triggered()), this, SLOT(SaveACopy()));
    connect(ui.actionClose,         SIGNAL(triggered()), this, SLOT(close()));
    connect(ui.actionExit,          SIGNAL(triggered()), this, SLOT(Exit()));

    // Checkpoint Repo functions
    connect(ui.actionCommit,              SIGNAL(triggered()), this, SLOT(RepoCommit()));
    connect(ui.actionCheckout,            SIGNAL(triggered()), this, SLOT(RepoCheckout()));
    connect(ui.actionDiff,                SIGNAL(triggered()), this, SLOT(RepoDiff()));
    connect(ui.actionManageRepo,          SIGNAL(triggered()), this, SLOT(RepoManage()));
    connect(ui.actionEditCheckpointDesc,  SIGNAL(triggered()), this, SLOT(RepoEditTagDescription()));
    connect(ui.actionLog,                 SIGNAL(triggered()), this, SLOT(RepoShowLog()));

    // Edit
    connect(ui.actionXEditor,         SIGNAL(triggered()), this, SLOT(launchExternalXEditor()));
    connect(ui.actionInsertFile,      SIGNAL(triggered()), this, SLOT(InsertFileDialog()));
    connect(ui.actionInsertSpecialCharacter, SIGNAL(triggered()), this, SLOT(InsertSpecialCharacter()));
    connect(ui.actionInsertId,        SIGNAL(triggered()),  this,   SLOT(InsertId()));
    connect(ui.actionInsertClip,      SIGNAL(triggered()),  this,   SLOT(InsertClip()));
    connect(ui.actionInsertRole,      SIGNAL(triggered()),  this,   SLOT(InsertRole()));
    connect(ui.actionInsertHyperlink, SIGNAL(triggered()),  this,   SLOT(InsertHyperlink()));
    connect(ui.actionPreferences,     SIGNAL(triggered()), this, SLOT(PreferencesDialog()));
    // Search
#if(0) //modified: FindReplacePlus
    connect(ui.actionFind,              SIGNAL(triggered()), this, SLOT(Find()));
    connect(ui.actionHideFind,          SIGNAL(triggered()), m_FindReplace, SLOT(HideFindReplace()));
    connect(ui.actionFindNext,          SIGNAL(triggered()), m_FindReplace, SLOT(DoFindNext()));
    connect(ui.actionFindPrevious,      SIGNAL(triggered()), m_FindReplace, SLOT(DoFindPrevious()));
    connect(ui.actionReplaceNext,       SIGNAL(triggered()), m_FindReplace, SLOT(DoReplaceNext()));
    connect(ui.actionReplacePrevious,   SIGNAL(triggered()), m_FindReplace, SLOT(DoReplacePrevious()));
    connect(ui.actionReplaceCurrent,    SIGNAL(triggered()), m_FindReplace, SLOT(ReplaceCurrent()));
    connect(ui.actionReplaceAll,        SIGNAL(triggered()), m_FindReplace, SLOT(ReplaceAll()));
    connect(ui.actionCount,             SIGNAL(triggered()), m_FindReplace, SLOT(Count()));
    connect(ui.actionDryRun,            SIGNAL(triggered()), m_FindReplace, SLOT(PerformDryRunReplace()));
    connect(ui.actionFilterReplaceAll,  SIGNAL(triggered()), m_FindReplace, SLOT(ChooseReplacements()));
    connect(ui.actionRestartSearch,     SIGNAL(triggered()), m_FindReplace, SLOT(DoRestart()));
    connect(ui.actionFindNextInFile,    SIGNAL(triggered()), m_FindReplace, SLOT(FindNextInFile()));
    connect(ui.actionReplaceNextInFile, SIGNAL(triggered()), m_FindReplace, SLOT(ReplaceNextInFile()));
    connect(ui.actionReplaceAllInFile,  SIGNAL(triggered()), m_FindReplace, SLOT(ReplaceAllInFile()));
    connect(ui.actionCountInFile,       SIGNAL(triggered()), m_FindReplace, SLOT(CountInFile()));
#endif

    connect(ui.actionMarkSelection,    SIGNAL(triggered()), this, SLOT(MarkSelection()));
    connect(ui.actionGoToLine,         SIGNAL(triggered()), this, SLOT(GoToLine()));

    // About
    connect(ui.actionUserGuide,     SIGNAL(triggered()), this, SLOT(UserGuide()));
    connect(ui.actionDonate,        SIGNAL(triggered()), this, SLOT(Donate()));
    connect(ui.actionSigilWebsite,  SIGNAL(triggered()), this, SLOT(SigilWebsite()));
    connect(ui.actionAbout,         SIGNAL(triggered()), this, SLOT(AboutDialog()));
    // Tools
    connect(ui.actionStandardize,                SIGNAL(triggered()), this, SLOT(StandardizeEpub()));
    connect(ui.actionStdFileExts,                SIGNAL(triggered()), this, SLOT(UseStandardFileExtensions()));
    connect(ui.actionRebaseManifestIDs,          SIGNAL(triggered()), this, SLOT(RebaseManifestIDs()));
    connect(ui.actionUpdateManifestMediaTypes,   SIGNAL(triggered()), this, SLOT(UpdateManifestMediaTypes()));
    connect(ui.actionCustomLayout,               SIGNAL(triggered()), this, SLOT(CreateEpubLayout()));
    connect(ui.actionAddCover,                   SIGNAL(triggered()), this, SLOT(AddCover()));
    connect(ui.actionMetaEditor,                 SIGNAL(triggered()), this, SLOT(MetaEditorDialog()));
    connect(ui.actionWellFormedCheckEpub,        SIGNAL(triggered()), this, SLOT(WellFormedCheckEpub()));
    connect(ui.actionValidateStylesheetsWithW3C, SIGNAL(triggered()), this, SLOT(ValidateStylesheetsWithW3C()));
    connect(ui.actionSpellcheckEditor,           SIGNAL(triggered()), this, SLOT(SpellcheckEditorDialog()));
    connect(ui.actionAutoSpellCheck,             SIGNAL(triggered(bool)), this, SLOT(SetAutoSpellCheck(bool)));
    connect(ui.actionSpellcheck,                 SIGNAL(triggered()), m_FindReplace, SLOT(FindMisspelledWord()));
    connect(ui.actionMendPrettifyHTML,           SIGNAL(triggered()),     this, SLOT(MendPrettifyHTML()));
    connect(ui.actionMendHTML,                   SIGNAL(triggered()),     this, SLOT(MendHTML()));
    connect(ui.actionUpdateManifestProperties,   SIGNAL(triggered()),     this, SLOT(UpdateManifestProperties()));
    connect(ui.actionNCXGuideFromNav,            SIGNAL(triggered()),     this, SLOT(GenerateNCXGuideFromNav()));
    connect(ui.actionRemoveNCXGuide,             SIGNAL(triggered()),     this, SLOT(RemoveNCXGuideFromEpub3()));
    connect(ui.actionRemoveNavFromSpine,         SIGNAL(triggered()),     this, SLOT(RemoveNavFromSpine()));
    connect(ui.actionAddNavToSpine,              SIGNAL(triggered()),     this, SLOT(AddNavToSpine()));
    connect(ui.actionAddNavToSpineNonLinear,     SIGNAL(triggered()),     this, SLOT(AddNavToSpineNonLinear()));
    connect(ui.actionClearIgnoredWords,          SIGNAL(triggered()),     this, SLOT(ClearIgnoredWords()));
    connect(ui.actionGenerateTOC,   SIGNAL(triggered()), this, SLOT(GenerateTOC()));
    connect(ui.actionEditTOC,       SIGNAL(triggered()), this, SLOT(EditTOCDialog()));
    connect(ui.actionCreateHTMLTOC, SIGNAL(triggered()), this, SLOT(CreateHTMLTOC()));
    connect(ui.actionReports,       SIGNAL(triggered()), this, SLOT(ReportsDialog()));
    connect(ui.actionClipEditor,    SIGNAL(triggered()), this, SLOT(ClipEditorDialog()));
    connect(ui.actionSearchEditor,  SIGNAL(triggered()), this, SLOT(SearchEditorDialog()));
    connect(ui.actionIndexEditor,   SIGNAL(triggered()), this, SLOT(IndexEditorDialog()));
    connect(ui.actionMarkForIndex,  SIGNAL(triggered()), this, SLOT(MarkForIndex()));
    connect(ui.actionCreateIndex,   SIGNAL(triggered()), this, SLOT(CreateIndex()));
    connect(ui.actionDeleteUnusedMedia,    SIGNAL(triggered()), this, SLOT(DeleteUnusedMedia()));
    connect(ui.actionDeleteUnusedStyles,    SIGNAL(triggered()), this, SLOT(DeleteUnusedStyles()));
    // Change case
    connect(ui.tbCase, &QToolButton::triggered, ui.tbCase, &QToolButton::setDefaultAction);
    connect(m_casingChangeGroup,    SIGNAL(triggered(QAction*)), this, SLOT(ChangeCasing(QAction*)));
    // View
    connect(ui.actionZoomIn,        SIGNAL(triggered()), this, SLOT(ZoomIn()));
    connect(ui.actionZoomOut,       SIGNAL(triggered()), this, SLOT(ZoomOut()));
    connect(ui.actionZoomReset,     SIGNAL(triggered()), this, SLOT(ZoomReset()));
    connect(ui.actionHeadingPreserveAttributes, SIGNAL(triggered(bool)), this, SLOT(SetPreserveHeadingAttributes(bool)));
    connect(ui.tbHeadings, &QToolButton::triggered, ui.tbHeadings, &QToolButton::setDefaultAction);
    connect(m_headingActionGroup,   SIGNAL(triggered(QAction*)), this, SLOT(ApplyHeadingStyleToTab_Plus(QAction*))); // modified: Add Lables On Multiple Lines
    // Window
    connect(ui.actionNextTab,       SIGNAL(triggered()), m_TabManager, SLOT(NextTab()));
    connect(ui.actionPreviousTab,   SIGNAL(triggered()), m_TabManager, SLOT(PreviousTab()));
    connect(ui.actionCloseTab,      SIGNAL(triggered()), m_TabManager, SLOT(CloseTab()));
    connect(ui.actionCloseOtherTabs, SIGNAL(triggered()), m_TabManager, SLOT(CloseOtherTabs()));
    connect(ui.actionPreviousResource, SIGNAL(triggered()), m_BookBrowser, SLOT(PreviousResource()));
    connect(ui.actionNextResource,     SIGNAL(triggered()), m_BookBrowser, SLOT(NextResource()));
    connect(ui.actionBookmarkLocation,  SIGNAL(triggered()), this,   SLOT(BookmarkLocation()));
    connect(ui.actionGoBackFromLinkOrStyle,  SIGNAL(triggered()), this,   SLOT(GoBackFromLinkOrStyle()));
    connect(ui.actionSplitOnSGFSectionMarkers, SIGNAL(triggered()),  this,   SLOT(SplitOnSGFSectionMarkers()));
    connect(ui.actionPasteClipboardHistory,    SIGNAL(triggered()),  this,   SLOT(ShowPasteClipboardHistoryDialog()));
    // Keyboard Focus Navigation
    connect(ui.actionFocusCodeView,    SIGNAL(triggered()), this, SLOT(FocusOnCodeView()));
    connect(ui.actionFocusBookBrowser, SIGNAL(triggered()), this, SLOT(FocusOnBookBrowser()));
    connect(ui.actionFocusPreview,     SIGNAL(triggered()), this, SLOT(FocusOnPreview()));
    connect(ui.actionFocusTOC,         SIGNAL(triggered()), this, SLOT(FocusOnTOC()));
    connect(ui.actionFocusClips,       SIGNAL(triggered()), this, SLOT(FocusOnClips()));

    // Clips
    foreach(QAction* clipaction, m_clactions) {
        // Use the new signal/slot syntax and use a lambda to
        // eliminate the need for the obsoleted QSignalMapper.
        // [captured variables]() {...anonymous processing to do...;}
        int i = clipaction->data().toInt();
        connect(clipaction, &QAction::triggered, this, [this,i]() {
                MainWindow::PasteClipIntoCurrentTarget(i);
        });
    }
    // Drop zone
    connect(m_lbDropZone, SIGNAL(AddDroppedToEpub(const QStringList&)), this, SLOT(AddDroppedFiles(const QStringList&)));

    // Slider
    connect(m_slZoomSlider,         SIGNAL(valueChanged(int)), this, SLOT(SliderZoom(int)));
    // We also update the label when the slider moves... this is to show
    // the zoom value the slider will land on while it is being moved.
    connect(m_slZoomSlider,         SIGNAL(sliderMoved(int)),  this, SLOT(UpdateZoomLabel(int)));
    connect(m_TabManager,          SIGNAL(TabCountChanged()),
            this,                   SLOT(UpdateUIOnTabCountChange()));
    connect(m_TabManager,          SIGNAL(TabChanged(ContentTab *, ContentTab *)),
            this,                   SLOT(ChangeSignalsWhenTabChanges(ContentTab *, ContentTab *)));
    connect(m_TabManager,          SIGNAL(TabChanged(ContentTab *, ContentTab *)),
            this,                   SLOT(UpdateUIWhenTabsSwitch()));
    connect(m_TabManager,          SIGNAL(TabChanged(ContentTab *, ContentTab *)),
            this,                    SLOT(UpdateBrowserSelectionToTab()));
    connect(m_TabManager, &TabManager::TabChanged, this,
            [this](ContentTab *, ContentTab *) { UpdateAgentContext(); });
    connect(m_TabManager,          SIGNAL(UpdatePreviewAfterExistingTabSwitch()),
            this,                    SLOT(UpdatePreview()));
    connect(m_BookBrowser,          SIGNAL(UpdateBrowserSelection()),
            this,                    SLOT(UpdateBrowserSelectionToTab()));
    connect(m_BookBrowser, &BookBrowser::SelectedResourcesChanged,
            this, &MainWindow::UpdateAgentSelectedFilesContext);
    connect(m_BookBrowser, SIGNAL(RenumberTOCContentsRequest()),
            m_TableOfContents,     SLOT(RenumberTOCContents()));
    connect(m_BookBrowser, SIGNAL(RemoveTabRequest()),
            m_TabManager, SLOT(RemoveTab()));
    connect(m_BookBrowser, SIGNAL(ResourceActivated(Resource *)),
            this, SLOT(OpenResource(Resource *)));
    connect(m_BookBrowser, SIGNAL(OpenInOtherEditorGroupRequest(Resource *)),
            this, SLOT(OpenResourceInOtherGroup(Resource *)));
    connect(m_BookBrowser, &BookBrowser::OpenStylesheetInFloatingWindowRequest,
            this, &MainWindow::OpenStylesheetInFloatingWindow);
    connect(m_BookBrowser, SIGNAL(MergeResourcesRequest(QList<Resource *>)), this, SLOT(MergeResources(QList<Resource *>)));
    connect(m_BookBrowser, SIGNAL(LinkStylesheetsToResourcesRequest(QList<Resource *>)), this, SLOT(LinkStylesheetsToResources(QList<Resource *>)));
    connect(m_BookBrowser, SIGNAL(LinkJavascriptsToResourcesRequest(QList<Resource *>)), this, SLOT(LinkJavascriptsToResources(QList<Resource *>)));
    connect(m_BookBrowser, SIGNAL(RemoveResourcesRequest()), this, SLOT(RemoveResources()));
    connect(m_BookBrowser, SIGNAL(OpenFileRequest(QString, int, int)), this, SLOT(OpenFile(QString, int, int)));
    connect(m_BookBrowser, SIGNAL(ViewImageRequest(const QUrl&)), this, SLOT(ViewImageDialog(const QUrl&)));
    connect(m_TableOfContents, &TableOfContents::NavigationRepairRequested, this, &MainWindow::RepairMissingNavigation);
    connect(m_TableOfContents, SIGNAL(OpenResourceRequest(Resource *, int, int, const QString &, const QUrl &)),
            this,     SLOT(OpenResource(Resource *, int, int, const QString &, const QUrl &)));
    connect(m_ValidationResultsView, SIGNAL(OpenResourceRequest(Resource *, int, int, const QString &)),
            this,     SLOT(OpenResource(Resource *, int, int, const QString &)));
    connect(m_ValidationResultsView, SIGNAL(ShowMessageRequest(const QString &)),
            this,     SLOT(ShowMessageOnStatusBar(const QString &)));
    connect(m_TabManager, SIGNAL(OpenUrlRequest(const QUrl &)),
            this, SLOT(OpenUrl(const QUrl &)));
    connect(m_TabManager, SIGNAL(OldTabRequest(QString, HTMLResource *)),
            this,          SLOT(CreateSectionBreakOldTab(QString, HTMLResource *)));
#if(0) //modified: FindReplacePlus
    connect(m_FindReplace, SIGNAL(OpenSearchEditorRequest(SearchEditorModel::searchEntry *)),
            this,          SLOT(SearchEditorDialog(SearchEditorModel::searchEntry *)));
    connect(m_FindReplace, SIGNAL(FROpenFileRequest(QString, int, int)), this, SLOT(OpenFile(QString, int, int)));
    connect(m_TabManager, SIGNAL(ShowStatusMessageRequest(const QString &, int)), this, SLOT(ShowMessageOnStatusBar(const QString &, int)));
    connect(m_FindReplace, SIGNAL(ShowMessageRequest(const QString &)),
            m_SearchEditor, SLOT(ShowMessage(const QString &)));
    connect(m_FindReplace,   SIGNAL(ClipboardSaveRequest()),     m_ClipboardHistorySelector,  SLOT(SaveClipboardState()));
    connect(m_FindReplace,   SIGNAL(ClipboardRestoreRequest()),  m_ClipboardHistorySelector,  SLOT(RestoreClipboardState()));
    connect(m_SearchEditor, SIGNAL(FindSelectedSearchRequest()), m_FindReplace,   SLOT(FindSearch()));
    connect(m_SearchEditor, SIGNAL(ReplaceCurrentSelectedSearchRequest()), m_FindReplace,   SLOT(ReplaceCurrentSearch()));
    connect(m_SearchEditor, SIGNAL(ReplaceSelectedSearchRequest()), m_FindReplace,   SLOT(ReplaceSearch()));
    connect(m_SearchEditor, SIGNAL(CountAllSelectedSearchRequest()), m_FindReplace,   SLOT(CountAllSearch()));
    connect(m_SearchEditor, SIGNAL(ReplaceAllSelectedSearchRequest()), m_FindReplace,   SLOT(ReplaceAllSearch()));
    connect(m_SearchEditor, SIGNAL(LoadSelectedSearchRequest(SearchEditorModel::searchEntry *)),
            m_FindReplace,   SLOT(LoadSearch(SearchEditorModel::searchEntry *)));
    connect(m_SearchEditor, SIGNAL(RestartSearch()), m_FindReplace, SLOT(DoRestart()));
    connect(m_SearchEditor, SIGNAL(CountsReportCountRequest(SearchEditorModel::searchEntry*, int&)),
            m_FindReplace, SLOT(CountsReportCount(SearchEditorModel::searchEntry*, int&)));
#endif
    connect(m_ClipboardHistorySelector, SIGNAL(PasteRequest(const QString &)), this, SLOT(PasteTextIntoCurrentTarget(const QString &)));
    connect(m_SelectCharacter, SIGNAL(SelectedCharacter(const QString &)), this, SLOT(PasteTextIntoCurrentTarget(const QString &)));
    connect(m_ClipEditor, SIGNAL(PasteSelectedClipRequest(QList<ClipEditorModel::clipEntry *>)),
            this,           SLOT(PasteClipEntriesIntoCurrentTarget(QList<ClipEditorModel::clipEntry *>)));
    connect(m_Clips,        SIGNAL(PasteClips(QList<ClipEditorModel::clipEntry *>)),
            this,            SLOT(PasteClipEntriesIntoPreviousTarget(QList<ClipEditorModel::clipEntry *>)));
    connect(m_ClipEditor,   SIGNAL(ShowStatusMessageRequest(const QString &)),
            this,            SLOT(ShowMessageOnStatusBar(const QString &)));
    connect(m_ClipEditor,   SIGNAL(ClipsUpdated()),
            this,            SLOT(UpdateClipsUI()));
    connect(m_IndexEditor,  SIGNAL(ShowStatusMessageRequest(const QString &)),
            this,            SLOT(ShowMessageOnStatusBar(const QString &)));
    // connect(m_MetaEditor,  SIGNAL(ShowStatusMessageRequest(const QString &)),
    //         this,            SLOT(ShowMessageOnStatusBar(const QString &)));
    connect(m_SpellcheckEditor,  SIGNAL(ShowStatusMessageRequest(const QString &)),
            this,            SLOT(ShowMessageOnStatusBar(const QString &)));
    connect(m_SpellcheckEditor,   SIGNAL(SpellingHighlightRefreshRequest()), this,  SLOT(RefreshSpellingHighlighting()));
    connect(m_SpellcheckEditor,   SIGNAL(FindWordRequest(QString)), this,  SLOT(FindWord(QString)));
    connect(m_SpellcheckEditor,   SIGNAL(UpdateWordRequest(QString, QString)), this,  SLOT(UpdateWord(QString, QString)));
    connect(m_SpellcheckEditor,   SIGNAL(ShowStatusMessageRequest(const QString &)),
            this,  SLOT(ShowMessageOnStatusBar(const QString &)));
    connect(m_Reports,       SIGNAL(Refresh()), this, SLOT(ReportsDialog()));
    connect(m_Reports,       SIGNAL(OpenFileRequest(QString, int, int)), this, SLOT(OpenFile(QString, int, int)));
    connect(m_Reports,       SIGNAL(DeleteFilesRequest(QStringList)), this, SLOT(DeleteFilenames(QStringList)));
    connect(m_Reports,       SIGNAL(DeleteStylesRequest(QList<BookReports::StyleData *>)), this, SLOT(DeleteReportsStyles(QList<BookReports::StyleData *>)));
    connect(m_Reports,       SIGNAL(RPFindText(QString)), m_FindReplace, SLOT(FindAnyText(QString)));
    connect(m_Reports,       SIGNAL(RPFindTextInTags(QString)), m_FindReplace, SLOT(FindAnyTextInTags(QString)));

    //------------------------------------ modified: MainWindowExt --------------------------------
    connect(m_TabManager, SIGNAL(ShowStatusMessageRequest(const QString&, int)), this, SLOT(ShowMessageOnStatusBar(const QString&, int)));
    connect(ui.actionEpub3To2, SIGNAL(triggered()), this, SLOT(Epub3ToEpub2())); // modified: Epub3ToEpub2
    connect(ui.actionEpub2To3, SIGNAL(triggered()), this, SLOT(Epub2ToEpub3())); // modified: Epub2ToEpub3
    connect(ui.actionNormalizedOPF, SIGNAL(triggered()), this, SLOT(NormalizedOPF())); // modified: NormalizedOPF
    connect(ui.actionNormalizeEpubStructure, SIGNAL(triggered()), this, SLOT(NormalizeEpubStructure())); // modified: Builtin native plugin
    connect(ui.actionEnhanceSourceFormatting, SIGNAL(triggered()), this, SLOT(EnhanceSourceFormatting())); // modified: Builtin native plugin
    connect(ui.actionConvertKfx, SIGNAL(triggered()), this, SLOT(ConvertKfx())); // modified: Builtin KFX import plugin
    connect(ui.actionExportPlainText, SIGNAL(triggered()), this, SLOT(ExportPlainText()));
    connect(ui.actionChineseConversion, SIGNAL(triggered()), this, SLOT(ConvertChineseText())); // modified: Chinese conversion
    connect(ui.actionSubsetEmbeddedFonts, SIGNAL(triggered()), this, SLOT(SubsetEmbeddedFonts())); // modified: font subsetting
    connect(ui.actionOpenRegexWorkbench, SIGNAL(triggered()), this, SLOT(OpenRegexWorkbench())); // modified: Advanced Regex Workbench
    connect(ui.actionAnalyzeBrParagraphs, SIGNAL(triggered()), this, SLOT(AnalyzeBrParagraphs())); // modified: Builtin native plugin
    connect(ui.actionNormalizeCurrentBrParagraphs, SIGNAL(triggered()), this, SLOT(NormalizeCurrentBrParagraphs())); // modified: Builtin native plugin
    connect(ui.actionNormalizeBrParagraphs, SIGNAL(triggered()), this, SLOT(NormalizeAllBrParagraphs())); // modified: Builtin native plugin
    connect(ui.actionAnalyzeKfxParagraphs, SIGNAL(triggered()), this, SLOT(AnalyzeKfxParagraphs())); // modified: Builtin native plugin
    connect(ui.actionNormalizeCurrentKfxParagraphs, SIGNAL(triggered()), this, SLOT(NormalizeCurrentKfxParagraphs())); // modified: Builtin native plugin
    connect(ui.actionNormalizeKfxParagraphs, SIGNAL(triggered()), this, SLOT(NormalizeAllKfxParagraphs())); // modified: Builtin native plugin
    connect(ui.actionAnalyzeBookLiveParagraphs, SIGNAL(triggered()), this, SLOT(AnalyzeBookLiveParagraphs())); // modified: Builtin native plugin
    connect(ui.actionNormalizeCurrentBookLiveParagraphs, SIGNAL(triggered()), this, SLOT(NormalizeCurrentBookLiveParagraphs())); // modified: Builtin native plugin
    connect(ui.actionNormalizeBookLiveParagraphs, SIGNAL(triggered()), this, SLOT(NormalizeAllBookLiveParagraphs())); // modified: Builtin native plugin
    connect(ui.actionAnalyzeCmoaParagraphs, SIGNAL(triggered()), this, SLOT(AnalyzeCmoaParagraphs())); // modified: Builtin native plugin
    connect(ui.actionNormalizeCurrentCmoaParagraphs, SIGNAL(triggered()), this, SLOT(NormalizeCurrentCmoaParagraphs())); // modified: Builtin native plugin
    connect(ui.actionNormalizeCmoaParagraphs, SIGNAL(triggered()), this, SLOT(NormalizeAllCmoaParagraphs())); // modified: Builtin native plugin
    connect(ui.actionAnalyzeVerticalLayout, SIGNAL(triggered()), this, SLOT(AnalyzeVerticalLayout())); // modified: Builtin native plugin
    connect(ui.actionConvertVerticalToHorizontal, SIGNAL(triggered()), this, SLOT(ConvertVerticalToHorizontal())); // modified: Builtin native plugin
    connect(ui.actionConvertHorizontalToVertical, SIGNAL(triggered()), this, SLOT(ConvertHorizontalToVertical())); // modified: Builtin native plugin
    connect(m_BookBrowser, SIGNAL(InsertFileRequest()), this, SLOT(InsertFileFromBookBrowser())); // modified: insertFileToEditor
    //modified: FindReplacePlus
    ConnectSignalsToSearchEditor();
    ConnectSignalsToFindReplace();
    //---------------------------------------------------------------------------------------------

    // Plugins
    connect(&PluginDB::instance(), SIGNAL(plugins_changed()), this, SLOT(loadPluginsMenu()));

}

void MainWindow::MakeTabConnections(ContentTab *tab)
{
    Resource::ResourceType rType;

    if (tab == NULL) {
        return;
    }

    rType = tab->GetLoadedResource()->Type();

    if (FlowTab *flow_tab = qobject_cast<FlowTab *>(tab)) {
        connect(flow_tab, &FlowTab::SelectionChanged,
                this, &MainWindow::UpdateAgentEditorContext);
    } else if (TextTab *text_tab = qobject_cast<TextTab *>(tab)) {
        connect(text_tab, &TextTab::SelectionChanged,
                this, &MainWindow::UpdateAgentEditorContext);
    }

    connect(tab, SIGNAL(UndoRedoStateChanged()), this, SLOT(UpdateUIOnTabChanges()));

    // Triggered connections should be disconnected in BreakTabConnections
    if (rType != Resource::AudioResourceType &&
        rType != Resource::VideoResourceType &&
        rType != Resource::PdfResourceType &&
        rType != Resource::FontResourceType) {
        connect(ui.actionUndo,                     SIGNAL(triggered()),  tab,   SLOT(Undo()));
        connect(ui.actionRedo,                     SIGNAL(triggered()),  tab,   SLOT(Redo()));
    }

    if (rType != Resource::ImageResourceType &&
        rType != Resource::AudioResourceType &&
        rType != Resource::VideoResourceType &&
        rType != Resource::PdfResourceType &&
        rType != Resource::FontResourceType) {
        connect(ui.actionCut,                      SIGNAL(triggered()),  tab,   SLOT(Cut()));
        connect(ui.actionCopy,                     SIGNAL(triggered()),  tab,   SLOT(Copy()));
        connect(ui.actionPaste,                    SIGNAL(triggered()),  tab,   SLOT(Paste()));
        connect(ui.actionDeleteLine,               SIGNAL(triggered()),  tab,   SLOT(DeleteLine()));
        connect(tab,   SIGNAL(OpenClipEditorRequest(ClipEditorModel::clipEntry *)),
                this,  SLOT(ClipEditorDialog(ClipEditorModel::clipEntry *)));
    }

    // Allow Cut, Copy, Paste to work in other TextTabs to enable basic edit icons
    if (rType == Resource::MiscTextResourceType ||
        rType == Resource::OPFResourceType ||
        rType == Resource::NCXResourceType ||
        rType == Resource::SVGResourceType ||
        rType == Resource::TextResourceType ||
        rType == Resource::XMLResourceType) {
        connect(tab,   SIGNAL(SelectionChanged()),           this,          SLOT(UpdateUIOnTabChanges()));
    }


    if (rType == Resource::HTMLResourceType ||
        rType == Resource::ImageResourceType ||
        rType == Resource::SVGResourceType) {
        connect(tab, SIGNAL(InsertedFileOpenedExternally(const QString &)), this, SLOT(SetInsertedFileWatchResourceFile(const QString &)));
        connect(tab, SIGNAL(InsertedFileSaveAs(const QUrl &)), m_BookBrowser, SLOT(SaveAsUrl(const QUrl &)));
    }

    if (rType == Resource::CSSResourceType) {
        connect(tab,   SIGNAL(TabUpdated()), this, SLOT(UpdatePreviewTabRequest()));
    }

    if (rType == Resource::ImageResourceType) {
        connect(tab,   SIGNAL(ImageContentChanged(Resource*)), this, SLOT(HandleImageContentChanged(Resource *)));
    }

    if (rType == Resource::SVGResourceType) {
        connect(tab,   SIGNAL(ViewImageRequest(const QUrl &)),
                this,  SLOT(ViewImageDialog(const QUrl &)));
        connect(tab,   SIGNAL(TabUpdated()), this, SLOT(UpdatePreviewTabRequest()));
    }

    if (rType == Resource::HTMLResourceType ||
        rType == Resource::CSSResourceType) {
        connect(ui.actionBold,                     SIGNAL(triggered()),  tab,   SLOT(Bold()));
        connect(ui.actionItalic,                   SIGNAL(triggered()),  tab,   SLOT(Italic()));
        connect(ui.actionUnderline,                SIGNAL(triggered()),  tab,   SLOT(Underline()));
        connect(ui.actionStrikethrough,            SIGNAL(triggered()),  tab,   SLOT(Strikethrough()));
        connect(ui.actionAlignLeft,                SIGNAL(triggered()),  tab,   SLOT(AlignLeft()));
        connect(ui.actionAlignCenter,              SIGNAL(triggered()),  tab,   SLOT(AlignCenter()));
        connect(ui.actionAlignRight,               SIGNAL(triggered()),  tab,   SLOT(AlignRight()));
        connect(ui.actionAlignJustify,             SIGNAL(triggered()),  tab,   SLOT(AlignJustify()));
        connect(ui.actionTextDirectionLTR,         SIGNAL(triggered()),  tab,   SLOT(TextDirectionLeftToRight()));
        connect(ui.actionTextDirectionRTL,         SIGNAL(triggered()),  tab,   SLOT(TextDirectionRightToLeft()));
        connect(ui.actionTextDirectionDefault,     SIGNAL(triggered()),  tab,   SLOT(TextDirectionDefault()));
        connect(tab,   SIGNAL(SelectionChanged()),           this,          SLOT(UpdateUIOnTabChanges()));
    }

    if (rType == Resource::HTMLResourceType) {
        connect(ui.actionSubscript,                SIGNAL(triggered()),  tab,   SLOT(Subscript()));
        connect(ui.actionSuperscript,              SIGNAL(triggered()),  tab,   SLOT(Superscript()));
        connect(ui.actionInsertBulletedList,       SIGNAL(triggered()),  tab,   SLOT(InsertBulletedList()));
        connect(ui.actionInsertNumberedList,       SIGNAL(triggered()),  tab,   SLOT(InsertNumberedList()));
        connect(ui.actionDecreaseIndent,           SIGNAL(triggered()),  tab,   SLOT(DecreaseIndent()));
        connect(ui.actionIncreaseIndent,           SIGNAL(triggered()),  tab,   SLOT(IncreaseIndent()));
        connect(ui.actionRemoveFormatting,         SIGNAL(triggered()),  tab,   SLOT(RemoveFormatting()));
        connect(ui.actionRemoveTagPair,            SIGNAL(triggered()),  tab,   SLOT(RemoveTagPair()));
        connect(ui.actionSplitSection,             SIGNAL(triggered()),  tab,   SLOT(SplitSection()));
        connect(ui.actionInsertSGFSectionMarker,   SIGNAL(triggered()),  tab,   SLOT(InsertSGFSectionMarker()));
        connect(ui.actionInsertClosingTag,         SIGNAL(triggered()),  tab,   SLOT(InsertClosingTag()));
        connect(ui.actionGoToLinkOrStyle,          SIGNAL(triggered()),  tab,   SLOT(GoToLinkOrStyle()));
        connect(ui.actionAddToIndex,               SIGNAL(triggered()),  tab,   SLOT(AddToIndex()));
        connect(ui.actionAddMisspelledWord,        SIGNAL(triggered()),  tab,   SLOT(AddMisspelledWord()));
        connect(ui.actionIgnoreMisspelledWord,     SIGNAL(triggered()),  tab,   SLOT(IgnoreMisspelledWord()));
        connect(this,                              SIGNAL(SettingsChanged()), tab, SLOT(LoadSettings()));
        connect(ui.actionSplitTagOrAddBreak,       SIGNAL(triggered()),  tab,   SLOT(SplitTagOrAddBreak())); // modified: SplitTagOrAddBreak
        connect(ui.actionMergeNextElement,         SIGNAL(triggered()),  tab,   SLOT(MergeNextElement())); // modified: MergeNextElement
        connect(ui.actionPasteRichText,            SIGNAL(triggered()),  tab,   SLOT(PasteRichText())); //modified: PasteRichText
        connect(tab,   SIGNAL(OpenIndexEditorRequest(IndexEditorModel::indexEntry *)),
                this,  SLOT(IndexEditorDialog(IndexEditorModel::indexEntry *)));
        connect(tab,   SIGNAL(ViewImageRequest(const QUrl &)),
                this,  SLOT(ViewImageDialog(const QUrl &)));
        connect(tab,   SIGNAL(GoToLinkedStyleDefinitionRequest(const QString &, const QString &)),
                this,  SLOT(GoToLinkedStyleDefinition(const QString &, const QString &)));
        connect(tab,   SIGNAL(BookmarkLinkOrStyleLocationRequest()),
                this,  SLOT(BookmarkLinkOrStyleLocation()));
        connect(tab,   SIGNAL(ClipboardSaveRequest()),     m_ClipboardHistorySelector,  SLOT(SaveClipboardState()));
        connect(tab,   SIGNAL(ClipboardRestoreRequest()),  m_ClipboardHistorySelector,  SLOT(RestoreClipboardState()));
        connect(tab,   SIGNAL(SpellingHighlightRefreshRequest()), this,  SLOT(RefreshSpellingHighlighting()));
        connect(tab,   SIGNAL(InsertFileRequest()), this,  SLOT(InsertFileDialog()));
        connect(tab,   SIGNAL(UpdatePreview()), this, SLOT(UpdatePreviewRequest()));
        connect(tab,   SIGNAL(UpdatePreviewImmediately()), this, SLOT(UpdatePreview()));
        connect(tab,   SIGNAL(ScrollPreviewRequested(bool)), this, SLOT(ScrollPreview(bool)));
    }

    if (rType != Resource::AudioResourceType &&
        rType != Resource::VideoResourceType &&
        rType != Resource::PdfResourceType &&
        rType != Resource::FontResourceType) {
        connect(ui.actionPrintPreview,             SIGNAL(triggered()),  tab,   SLOT(PrintPreview()));
        connect(ui.actionPrint,                    SIGNAL(triggered()),  tab,   SLOT(Print()));
        connect(tab,   SIGNAL(ContentChanged()),                    m_Book.data(), SLOT(RefreshModifiedFromTextDocuments()));
        connect(tab,   SIGNAL(UpdateCursorPosition(int, int, int)), this, SLOT(UpdateCursorPositionLabel(int, int, int)));
        connect(tab,   SIGNAL(ZoomFactorChanged(float)),   this,          SLOT(UpdateZoomLabel(float)));
        connect(tab,   SIGNAL(ZoomFactorChanged(float)),   this,          SLOT(UpdateZoomSlider(float)));
        connect(tab,   SIGNAL(ShowStatusMessageRequest(const QString &)), this, SLOT(ShowMessageOnStatusBar(const QString &)));
        connect(tab,   SIGNAL(MarkSelectionRequest()),             this, SLOT(MarkSelection()));
        connect(tab,   SIGNAL(ClearMarkedTextRequest()),           this, SLOT(ClearMarkedText()));
    }
}


void MainWindow::BreakTabConnections(ContentTab *tab)
{
    if (tab == NULL) {
        return;
    }

    // first disconnect tab from us
    disconnect(this, 0, tab, 0);
    if (tab) disconnect(tab, 0, this, 0);
    if (tab) disconnect(tab, 0, m_Book.data(), 0);
    if (tab) disconnect(tab, 0, m_BookBrowser, 0);
    if (tab) disconnect(tab, 0, m_ClipboardHistorySelector, 0);

    // next disconnect it from ui.actions
    disconnect(ui.actionUndo,                      0, tab, 0);
    disconnect(ui.actionRedo,                      0, tab, 0);
    disconnect(ui.actionCut,                       0, tab, 0);
    disconnect(ui.actionCopy,                      0, tab, 0);
    disconnect(ui.actionPaste,                     0, tab, 0);
    disconnect(ui.actionDeleteLine,                0, tab, 0);
    disconnect(ui.actionBold,                      0, tab, 0);
    disconnect(ui.actionItalic,                    0, tab, 0);
    disconnect(ui.actionUnderline,                 0, tab, 0);
    disconnect(ui.actionStrikethrough,             0, tab, 0);
    disconnect(ui.actionSubscript,                 0, tab, 0);
    disconnect(ui.actionSuperscript,               0, tab, 0);
    disconnect(ui.actionAlignLeft,                 0, tab, 0);
    disconnect(ui.actionAlignCenter,               0, tab, 0);
    disconnect(ui.actionAlignRight,                0, tab, 0);
    disconnect(ui.actionAlignJustify,              0, tab, 0);
    disconnect(ui.actionInsertBulletedList,        0, tab, 0);
    disconnect(ui.actionInsertNumberedList,        0, tab, 0);
    disconnect(ui.actionDecreaseIndent,            0, tab, 0);
    disconnect(ui.actionIncreaseIndent,            0, tab, 0);
    disconnect(ui.actionTextDirectionLTR,          0, tab, 0);
    disconnect(ui.actionTextDirectionRTL,          0, tab, 0);
    disconnect(ui.actionTextDirectionDefault,      0, tab, 0);
    disconnect(ui.actionRemoveFormatting,          0, tab, 0);
    disconnect(ui.actionRemoveTagPair,             0, tab, 0);
    disconnect(ui.actionSplitSection,              0, tab, 0);
    disconnect(ui.actionInsertSGFSectionMarker,    0, tab, 0);
    disconnect(ui.actionInsertClosingTag,          0, tab, 0);
    disconnect(ui.actionGoToLinkOrStyle,           0, tab, 0);
    disconnect(ui.actionAddMisspelledWord,         0, tab, 0);
    disconnect(ui.actionIgnoreMisspelledWord,      0, tab, 0);
    disconnect(ui.actionPrintPreview,              0, tab, 0);
    disconnect(ui.actionPrint,                     0, tab, 0);
    disconnect(ui.actionAddToIndex,                0, tab, 0);
    disconnect(ui.actionMarkForIndex,              0, tab, 0);
    disconnect(ui.actionSplitTagOrAddBreak,        0, tab, 0);//modified: SplitTagOrAddBreak
    disconnect(ui.actionMergeNextElement,          0, tab, 0);//modified: MergeNextElement
    disconnect(ui.actionPasteRichText,             0, tab, 0);//modified: AddPasteRichText
}


// Utility routines to help Find and Replace exchange info with the SearchEditor

QList<SearchEditorModel::searchEntry*> MainWindow::SearchEditorGetCurrentEntries()
{
    return m_SearchEditor->GetCurrentEntries();
}

void MainWindow::SearchEditorRecordEntryAsCompleted(SearchEditorModel::searchEntry* entry)
{
    m_SearchEditor->RecordEntryAsCompleted(entry);
}

void MainWindow::FocusOnCodeView()
{
    if (!m_TabManager) return;
    FocusOn(m_TabManager);
    ContentTab * tab = GetCurrentContentTab();
    if (tab) {
        tab->raise();
        tab->setFocus();
    }
    ShowMessageOnStatusBar(tr("Focus changed to CodeView window."));
}

void MainWindow::FocusOnBookBrowser()
{
    if (!m_BookBrowser) return;
    FocusOn(m_BookBrowser);
    m_BookBrowser->raise();
    m_BookBrowser->FocusOnBookBrowser();
    ShowMessageOnStatusBar(tr("Focus changed to BookBrowser window."));
}

void MainWindow::FocusOnPreview()
{
    if (!m_PreviewWindow) return;
    FocusOn(m_PreviewWindow);
    m_PreviewWindow->raise();
    m_PreviewWindow->SetFocusOnPreview();
    ShowMessageOnStatusBar(tr("Focus changed to Preview window."));
}

void MainWindow::FocusOnTOC()
{
    if (!m_TableOfContents) return;
    FocusOn(m_TableOfContents);
    m_TableOfContents->raise();
    m_TableOfContents->SetFocusOnTOC();
    ShowMessageOnStatusBar(tr("Focus changed to Table Of Contents window."));
}

void MainWindow::FocusOnClips()
{
    if (!m_Clips) return;
    FocusOn(m_Clips);
    m_Clips->raise();
    m_Clips->SetFocusOnClips();
    ShowMessageOnStatusBar(tr("Focus changed to Clips window."));
}

void MainWindow::FocusOn(QWidget* dw)
{
    if (dw) {
        dw->show();
        dw->activateWindow();
        dw->setFocus(Qt::ShortcutFocusReason);
    }
}

void MainWindow::HandleImageContentChanged(Resource* resource)
{
    ImageResource* image_resource =  qobject_cast<ImageResource *>(resource);
    if (!image_resource) {
        return;
    }
    if (image_resource->hasPendingPayload()) {
        // The edited bytes are held in memory because the live file could not
        // be replaced. Reloading from disk here would drop that payload, so
        // only mark the book modified and let the editor keep showing its image.
        if (m_Book) {
            m_Book->SetModified(true);
        }
        UpdatePreview();
        return;
    }
    // do the sequence as if file was being watched
    image_resource->FileChangedOnDisk();
    m_Book->ResourceUpdatedFromDisk(image_resource);
    UpdatePreview();
}
