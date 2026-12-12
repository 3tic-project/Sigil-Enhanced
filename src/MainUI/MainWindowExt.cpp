#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QMessageBox>
#include <QObject>
#include "MainUI/BookTaskProgress.h"
#include <QPointer>
#include <QReadLocker>
#include <QSet>
#include <QTemporaryFile>
#include <QWriteLocker>

#include "MainUI/MainWindow.h"
#include "MainUI/BookBrowser.h"
#include "MainUI/TableOfContents.h"
#include "MainUI/ValidationResultsView.h"
#include "BuiltinPlugins/EpubStructureNormalizer.h"
#include "BuiltinPlugins/FormatterEnhancer.h"
#include "BuiltinPlugins/BookLiveParagraphNormalizer.h"
#include "BuiltinPlugins/DivParagraphNormalizationPlan.h"
#include "BuiltinPlugins/DivParagraphStylesheetResolver.h"
#include "BuiltinPlugins/BrParagraphNormalizer.h"
#include "BuiltinPlugins/KfxParagraphNormalizer.h"
#include "BuiltinPlugins/KfxImportController.h"
#include "BuiltinPlugins/KfxImportProtocol.h"
#include "BuiltinPlugins/PlainTextExporter.h"
#include "BuiltinPlugins/VerticalToHorizontalConverter.h"
#include "BookManipulation/FolderKeeper.h"
#include "ResourceObjects/HTMLResource.h"
#include "ResourceObjects/OPFResource.h"
#include "ResourceObjects/Resource.h"
#include "ResourceObjects/SVGResource.h"
#include "ResourceObjects/TextResource.h"
#include "Tabs/ContentTab.h"
#include "Tabs/FlowTab.h"
#include "Tabs/CSSTab.h"
#include "BookManipulation/EpubVersionConv.h" // modified: Epub3ToEpub2 Epub2ToEpub3
#include "Misc/ResourceInsertion.h"
#include "Misc/SettingsStore.h"
#include "Misc/SettingsStoreExtend.h"
#include "Misc/Utility.h"
#include "ChineseConversion/ChineseConversionData.h"
#include "ChineseConversion/ChineseConversionProfile.h"
#include "ChineseConversion/ChineseConversionSettings.h"
#include "ChineseConversion/ChineseTextConversionPlan.h"
#include "ChineseConversion/OpenCCConverter.h"
#include "Dialogs/ChineseConversionDialog.h"
#include "Dialogs/ChineseConversionPreviewDialog.h"
#include "Dialogs/DivParagraphNormalizationDialog.h"
#include "Dialogs/DivParagraphNormalizationPreviewDialog.h"
#include "Tabs/SVGTab.h"
#include "Tabs/TextTab.h"
#include "BookManipulation/FontSubset/FontSubsetController.h"
#include "Dialogs/FontSubsetDialog.h"
#include "Dialogs/RegexWorkbenchDialog.h"
#include "MainUI/RegexWorkbenchBatchCommitter.h"
#include "ResourceObjects/CSSResource.h"
#include "ResourceObjects/FontResource.h"

#include <algorithm>

namespace
{

QHash<Resource*, QString> CaptureResourcePaths(Book* book)
{
    QHash<Resource*, QString> paths;
    if (!book || !book->GetFolderKeeper()) {
        return paths;
    }

    foreach(Resource* resource, book->GetFolderKeeper()->GetResourceList()) {
        if (resource) {
            paths.insert(resource, resource->GetRelativePath());
        }
    }
    return paths;
}

QHash<QString, QString> BuildResourcePathMap(Book* book, const QHash<Resource*, QString>& old_paths)
{
    QHash<QString, QString> path_map;
    if (!book || !book->GetFolderKeeper()) {
        return path_map;
    }

    foreach(Resource* resource, book->GetFolderKeeper()->GetResourceList()) {
        if (!resource || !old_paths.contains(resource)) {
            continue;
        }
        const QString old_path = old_paths.value(resource);
        const QString new_path = resource->GetRelativePath();
        if (old_path != new_path) {
            path_map.insert(old_path, new_path);
        }
    }
    return path_map;
}

QList<ValidationResult> RebaseValidationResultPaths(const QList<ValidationResult>& results,
                                                    const QHash<QString, QString>& path_map)
{
    if (path_map.isEmpty()) {
        return results;
    }

    QList<ValidationResult> rebased;
    foreach(ValidationResult result, results) {
        QString bookpath = result.BookPath();
        if (path_map.contains(bookpath)) {
            bookpath = path_map.value(bookpath);
        }
        rebased << ValidationResult(result.Type(), bookpath, result.LineNumber(),
                                    result.CharOffset(), result.Message());
    }
    return rebased;
}

void ApplyKfxPostFormat(HTMLResource* resource,
                        QString& text,
                        QList<ValidationResult>& results,
                        const QString& bookpath)
{
    if (!resource) {
        return;
    }

    SettingsStoreExtend settings;
    const BuiltinPlugins::FormatterEnhancer::FormatResult format_result =
        BuiltinPlugins::FormatterEnhancer::formatXhtmlText(text, resource->GetEpubVersion(), settings.getXhtmlFormat());

    if (!format_result.ok) {
        results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1,
                                    QObject::tr("KFX paragraph normalization: automatic XHTML formatting failed; writing the normalized XHTML without formatter changes. %1")
                                        .arg(format_result.messages.join(QStringLiteral("; "))));
        return;
    }

    if (format_result.changed) {
        text = format_result.text;
        results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1,
                                    QObject::tr("KFX paragraph normalization: automatic XHTML formatting was applied."));
    } else {
        results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1,
                                    QObject::tr("KFX paragraph normalization: automatic XHTML formatting found no further changes."));
    }
}

void ApplyBookLivePostFormat(HTMLResource* resource,
                             QString& text,
                             QList<ValidationResult>& results,
                             const QString& bookpath)
{
    if (!resource) {
        return;
    }

    SettingsStoreExtend settings;
    const BuiltinPlugins::FormatterEnhancer::FormatResult format_result =
        BuiltinPlugins::FormatterEnhancer::formatXhtmlText(
            text, resource->GetEpubVersion(), settings.getXhtmlFormat());

    if (!format_result.ok) {
        results << ValidationResult(
            ValidationResult::ResType_Warn, bookpath, -1, -1,
            QObject::tr("BookLive paragraph normalization: automatic XHTML formatting failed; "
                        "writing the normalized XHTML without formatter changes. %1")
                .arg(format_result.messages.join(QStringLiteral("; "))));
        return;
    }

    if (format_result.changed) {
        text = format_result.text;
        results << ValidationResult(
            ValidationResult::ResType_Info, bookpath, -1, -1,
            QObject::tr("BookLive paragraph normalization: automatic XHTML formatting was applied."));
    } else {
        results << ValidationResult(
            ValidationResult::ResType_Info, bookpath, -1, -1,
            QObject::tr("BookLive paragraph normalization: automatic XHTML formatting found no further changes."));
    }
}


using DivPlan = BuiltinPlugins::DivParagraphNormalizationPlan;
using DivOptions = BuiltinPlugins::BookLiveParagraphNormalizer::Options;
using CssSource = BuiltinPlugins::DivParagraphCssAnalyzer::Source;


QHash<QString, QString> CaptureCssTexts(Book* book)
{
    QHash<QString, QString> css_by_path;
    if (!book || !book->GetFolderKeeper()) {
        return css_by_path;
    }
    const QList<CSSResource*> resources =
        book->GetFolderKeeper()->GetResourceTypeList<CSSResource>(true);
    for (CSSResource* resource : resources) {
        if (!resource) {
            continue;
        }
        resource->InitialLoad();
        QReadLocker locker(&resource->GetLock());
        css_by_path.insert(QDir::cleanPath(resource->GetRelativePath()), resource->GetText());
    }
    return css_by_path;
}

QVector<DivPlan::Input> CaptureDivInputs(const QList<HTMLResource*>& resources,
                                         const QHash<QString, QString>& css_by_path)
{
    QVector<DivPlan::Input> inputs;
    inputs.reserve(resources.count());
    for (HTMLResource* resource : resources) {
        if (!resource) {
            continue;
        }
        resource->InitialLoad();
        QReadLocker locker(&resource->GetLock());
        const QString text = resource->GetText();
        const QString path = QDir::cleanPath(resource->GetRelativePath());
        inputs << DivPlan::Input {
            path,
            text,
            DivPlan::hashText(text),
            BuiltinPlugins::DivParagraphStylesheetResolver::resolve(
                text, path, css_by_path)
        };
    }
    return inputs;
}

DivOptions LoadDivOptions()
{
    SettingsStoreExtend settings;
    DivOptions options = DivOptions::conservative();
    options.convertSpacerBr = settings.getDivParagraphConvertBlankLines();
    options.convertSceneBreaks = settings.getDivParagraphConvertSceneBreaks();
    options.convertImageWrappers = settings.getDivParagraphConvertImageWrappers();
    options.convertSingleBlockWrappers =
        settings.getDivParagraphConvertSingleBlockWrappers();
    return options;
}

void SaveDivOptions(const DivOptions& options, bool format_source)
{
    SettingsStoreExtend settings;
    settings.setDivParagraphConvertBlankLines(options.convertSpacerBr);
    settings.setDivParagraphConvertSceneBreaks(options.convertSceneBreaks);
    settings.setDivParagraphConvertImageWrappers(options.convertImageWrappers);
    settings.setDivParagraphConvertSingleBlockWrappers(
        options.convertSingleBlockWrappers);
    settings.setDivParagraphFormatSource(format_source);
}

DivPlan::Result BuildCmoaPlanWithProgress(
    QWidget* parent,
    const QVector<DivPlan::Input>& inputs,
    const DivOptions& options,
    const QString& label)
{
    DivPlan::Result plan;
    const auto dispatch = BookTaskProgress::forWindow(parent, label);
    if (!dispatch([&](const BuiltinPlugins::BookTask::Progress &progress) {
            plan = DivPlan::buildCmoa(inputs, options, progress);
        })) {
        plan = {};
        plan.cancelled = true;
    }
    return plan;
}

struct ParagraphSource {
    QPointer<HTMLResource> resource;
    QString bookpath;
    QString text;
};

bool ParagraphSourcesMatch(FolderKeeper *keeper, const QList<ParagraphSource> &sources)
{
    for (const auto &source : sources) {
        if (!source.resource || keeper->GetResourceByBookPathNoThrow(source.bookpath) != source.resource
            || source.resource->GetText() != source.text) return false;
    }
    return true;
}

template<class Normalizer>
struct ParagraphBatch {
    QList<ParagraphSource> sources;
    QList<typename Normalizer::Analysis> analyses;
    QList<typename Normalizer::NormalizeResult> outputs;

    bool prepare(QWidget *parent, const QList<HTMLResource *> &resources, bool normalize)
    {
        QStringList texts;
        for (auto *resource : resources) {
            if (!resource) continue;
            resource->InitialLoad();
            QReadLocker locker(&resource->GetLock());
            sources.append({resource, resource->GetRelativePath(), resource->GetText()});
            texts.append(sources.last().text);
        }
        const auto dispatch = BookTaskProgress::forWindow(parent, QObject::tr("Analyzing paragraphs"));
        const bool completed = dispatch([&](const BuiltinPlugins::BookTask::Progress &progress) {
            for (int i = 0; i < texts.size(); ++i) {
                if (!progress(i, texts.size())) return;
                const auto &text = texts.at(i);
                analyses.append(Normalizer::analyzeXhtmlText(text));
                if (normalize && analyses.last().safeToNormalize) {
                    if (!progress(i, texts.size())) return;
                    outputs.append(Normalizer::normalizeXhtmlText(text));
                }
            }
        });
        return completed;
    }
};

bool FormatDivPlan(DivPlan::Result& plan,
                   const QHash<QString, HTMLResource*>& resources,
                   QList<ValidationResult>& results)
{
    SettingsStoreExtend settings;
    for (DivPlan::Entry& entry : plan.entries) {
        if (entry.status != DivPlan::Status::Apply) {
            continue;
        }
        HTMLResource* resource = resources.value(entry.resourceId, nullptr);
        if (!resource) {
            plan.ok = false;
            plan.errors << QObject::tr("Formatting target is no longer available: %1")
                               .arg(entry.resourceId);
            return false;
        }
        const BuiltinPlugins::FormatterEnhancer::FormatResult formatted =
            BuiltinPlugins::FormatterEnhancer::formatXhtmlText(
                entry.output, resource->GetEpubVersion(), settings.getXhtmlFormat());
        if (!formatted.ok) {
            plan.ok = false;
            plan.errors << QObject::tr("XHTML formatting failed for %1: %2")
                               .arg(entry.resourceId,
                                    formatted.messages.join(QStringLiteral("; ")));
            return false;
        }
        if (formatted.changed) {
            entry.output = formatted.text;
            entry.afterHash = DivPlan::hashText(entry.output);
            results << ValidationResult(
                ValidationResult::ResType_Info, entry.resourceId, -1, -1,
                QObject::tr("DIV paragraph normalization: optional XHTML formatting was applied."));
        }
    }
    DivPlan::refreshIdentity(plan);
    return true;
}

void AppendDivPlanResults(const DivPlan::Result& plan,
                          QList<ValidationResult>& results)
{
    for (const DivPlan::Entry& entry : plan.entries) {
        ValidationResult::ResType type = ValidationResult::ResType_Info;
        if (entry.status == DivPlan::Status::Apply || entry.status == DivPlan::Status::Review) {
            type = ValidationResult::ResType_Warn;
        } else if (entry.status == DivPlan::Status::Error) {
            type = ValidationResult::ResType_Error;
        }
        results << ValidationResult(type, entry.resourceId, -1, -1,
                                    entry.analysis.message);
        for (const BuiltinPlugins::DivParagraphCssAnalyzer::Dependency& dependency :
             entry.analysis.cssDependencies) {
            results << ValidationResult(
                ValidationResult::ResType_Warn, entry.resourceId, -1, -1,
                QObject::tr("CSS review: %1 · %2 · %3")
                    .arg(dependency.sourceId,
                         dependency.selector.isEmpty() ? QObject::tr("unresolved stylesheet")
                                                       : dependency.selector,
                         dependency.reason));
        }
    }
    results << ValidationResult(
        plan.errorFiles > 0 ? ValidationResult::ResType_Warn
                            : ValidationResult::ResType_Info,
        QString(), -1, -1,
        QObject::tr("DIV paragraph plan %1: %2 ready file(s), %3 review-only, %4 skipped, "
                    "%5 error(s), %6 conversion(s), %7 protected block(s).")
            .arg(plan.planId.left(12))
            .arg(plan.applyFiles)
            .arg(plan.reviewFiles)
            .arg(plan.skippedFiles)
            .arg(plan.errorFiles)
            .arg(plan.conversionCount)
            .arg(plan.protectedCount));
}

}

bool MainWindow::ExportCurrentBookText(const QString& fullfilepath, QString* error)
{
    if (!m_Book || !m_Book->GetFolderKeeper()) {
        if (error) *error = tr("No book is open.");
        return false;
    }
    const QFileInfo destination(fullfilepath);
    const QFileInfo source(m_CurrentFilePath);
    if (!m_CurrentFilePath.isEmpty() &&
        (destination.absoluteFilePath() == source.absoluteFilePath() ||
         (!destination.canonicalFilePath().isEmpty() &&
          destination.canonicalFilePath() == source.canonicalFilePath()))) {
        if (error) *error = tr("Choose a TXT filename different from the source book.");
        return false;
    }

    FolderKeeper* keeper = m_Book->GetFolderKeeper();
    QList<Resource*> ordered;
    QSet<Resource*> seen;
    // Follow the live OPF, rather than filenames or the original EPUB on disk.
    for (const QString& path : keeper->GetOPF()->GetSpineOrderBookPaths()) {
        Resource* resource = keeper->GetResourceByBookPathNoThrow(path);
        if (resource && !seen.contains(resource) &&
            (resource->Type() == Resource::HTMLResourceType || resource->Type() == Resource::SVGResourceType)) {
            ordered.append(resource);
            seen.insert(resource);
        }
    }
    // Keep supplementary XHTML (including notes and navigation) as well.
    auto supplementary = keeper->GetResourceTypeList<HTMLResource>();
    std::sort(supplementary.begin(), supplementary.end(), [](HTMLResource* a, HTMLResource* b) {
        return a->GetRelativePath() < b->GetRelativePath();
    });
    for (HTMLResource* resource : supplementary) {
        if (!seen.contains(resource)) ordered.append(resource);
    }

    QList<BuiltinPlugins::PlainTextExporter::Document> documents;
    for (Resource* resource : ordered) {
        auto* text = qobject_cast<TextResource*>(resource);
        text->InitialLoad();
        QReadLocker locker(&resource->GetLock());
        documents.append({resource->GetRelativePath(), text->GetText()});
    }
    SettingsStoreExtend extended;
    return BuiltinPlugins::PlainTextExporter::exportToFile(
        documents, fullfilepath, error, extended.exportPlainTextImageAlt());
}

bool MainWindow::ExportPlainText()
{
    if (!m_Book) return false;
    SettingsStore settings;
    QString folder = settings.value(QStringLiteral("plain_text_export/last_folder")).toString();
    if (folder.isEmpty()) {
        folder = m_CurrentFilePath.isEmpty() ? QDir::homePath() : QFileInfo(m_CurrentFilePath).absolutePath();
    }
    QString basename = QFileInfo(m_CurrentFileName).completeBaseName();
    if (basename.isEmpty()) basename = QStringLiteral("book");
    QFileDialog dialog(this, tr("Export TXT File"), QDir(folder).filePath(basename + QStringLiteral(".txt")),
                       tr("Text files (*.txt)"));
    dialog.setOptions(Utility::DlgOptions());
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(QStringLiteral("txt"));
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty()) return false;
    const QString destination = dialog.selectedFiles().first();
    QString error;
    if (!ExportCurrentBookText(destination, &error)) {
        Utility::warning(this, tr("Export TXT File"), error);
        return false;
    }
    settings.setValue(QStringLiteral("plain_text_export/last_folder"), QFileInfo(destination).absolutePath());
    ShowMessageOnStatusBar(tr("TXT exported to %1.").arg(destination));
    return true;
}

bool MainWindow::ConvertKfx()
{
    const QString source = QFileDialog::getOpenFileName(
        this,
        tr("Select KFX File"),
        m_LastFolderOpen,
        tr("KFX files (*.kfx *.kfx-zip);;All files (*.*)"),
        nullptr,
        Utility::DlgOptions());
    if (source.isEmpty()) {
        return false;
    }
    m_LastFolderOpen = QFileInfo(source).absolutePath();

    QMessageBox choice(this);
    choice.setIcon(QMessageBox::Question);
    choice.setWindowTitle(tr("Convert KFX to EPUB"));
    choice.setText(tr("How would you like to use the converted EPUB?"));
    choice.setInformativeText(
        tr("Only DRM-free KFX files can be converted. DRM-protected files are rejected."));
    QCheckBox* normalize_checkbox = new QCheckBox(
        tr("Also normalize EPUB structure after conversion"), &choice);
    normalize_checkbox->setToolTip(
        tr("Repair OPF and link-case issues, then move resources to Sigil's standard folders."));
    normalize_checkbox->setChecked(false);
    choice.setCheckBox(normalize_checkbox);
    QPushButton* save_button = choice.addButton(tr("Save EPUB As..."), QMessageBox::AcceptRole);
    QPushButton* open_button = choice.addButton(tr("Open in New Window"), QMessageBox::ActionRole);
    choice.addButton(QMessageBox::Cancel);
    choice.setDefaultButton(open_button);
    choice.setMinimumSize(680, 220);
    choice.exec();
    const bool normalize_structure = normalize_checkbox->isChecked();
    if (choice.clickedButton() == save_button) {
        return ConvertKfxFile(source, false, normalize_structure);
    }
    if (choice.clickedButton() == open_button) {
        return ConvertKfxFile(source, true, normalize_structure);
    }
    return false;
}

bool MainWindow::ConvertKfxFile(const QString& sourcePath,
                                bool openInNewWindow,
                                bool normalizeStructure)
{
    using BuiltinPlugins::KfxImportController;
    using BuiltinPlugins::KfxImportProtocol;

    if (!KfxImportProtocol::isKfxPath(sourcePath)) {
        Utility::DisplayStdErrorDialog(
            tr("Cannot convert KFX"),
            tr("Please select a file whose name ends in .kfx or .kfx-zip."));
        return false;
    }

    QString destination;
    const QString suggested_name = KfxImportProtocol::suggestedEpubName(sourcePath);
    if (!openInNewWindow) {
        destination = QFileDialog::getSaveFileName(
            this,
            tr("Save Converted EPUB As"),
            QDir(QFileInfo(sourcePath).absolutePath()).filePath(suggested_name),
            tr("EPUB file (*.epub)"),
            nullptr,
            Utility::DlgOptions());
        if (destination.isEmpty()) {
            return false;
        }
        if (QFileInfo(destination).suffix().isEmpty()) {
            destination += QStringLiteral(".epub");
        }
    }

    const KfxImportController::Result result = KfxImportController::convert(sourcePath, this);
    if (result.cancelled) {
        ShowMessageOnStatusBar(tr("KFX conversion cancelled."));
        return false;
    }
    if (!result.succeeded) {
        QMessageBox message(QMessageBox::Critical,
                            tr("KFX Conversion Failed"),
                            result.errorMessage,
                            QMessageBox::Ok,
                            this);
        message.setInformativeText(result.errorCode);
        if (!result.diagnosticDetails.isEmpty()) {
            message.setDetailedText(result.diagnosticDetails);
        }
        message.exec();
        return false;
    }

    if (openInNewWindow) {
        MainWindow* new_window = new MainWindow();
        if (!new_window->LoadConvertedEpub(result.outputPath, suggested_name, result.warnings)) {
            delete new_window;
            QFile::remove(result.outputPath);
            return false;
        }
        if (normalizeStructure && !new_window->RunEpubStructureNormalization()) {
            delete new_window;
            QFile::remove(result.outputPath);
            return false;
        }
        new_window->show();
        new_window->raise();
        new_window->activateWindow();
        ShowMessageOnStatusBar(normalizeStructure ?
                               tr("KFX converted, normalized, and opened in a new window.") :
                               tr("KFX converted and opened in a new window."));
        return true;
    }

    QString copy_error;
    bool copied = false;
    if (normalizeStructure) {
        QTemporaryFile normalized_output(
            QDir::tempPath() + QStringLiteral("/sigil-kfx-normalized-XXXXXX.epub"));
        if (!normalized_output.open()) {
            QFile::remove(result.outputPath);
            Utility::DisplayStdErrorDialog(
                tr("Cannot save converted EPUB: %1")
                    .arg(QDir::toNativeSeparators(destination)),
                normalized_output.errorString());
            return false;
        }
        const QString normalized_path = normalized_output.fileName();
        normalized_output.close();

        MainWindow* staging_window = new MainWindow();
        const bool loaded = staging_window->LoadConvertedEpub(
            result.outputPath, suggested_name);
        const bool normalized = loaded && staging_window->RunEpubStructureNormalization();
        const bool exported = normalized && staging_window->ExportCurrentBookCopy(normalized_path);
        delete staging_window;
        QFile::remove(result.outputPath);
        if (!exported) {
            return false;
        }

        const EpubFileSnapshot normalized_epub = EpubFileSnapshot::capture(
            normalized_path, &copy_error);
        copied = normalized_epub.isValid() && normalized_epub.copyTo(destination, &copy_error);
    } else {
        const EpubFileSnapshot converted = EpubFileSnapshot::capture(
            result.outputPath, &copy_error);
        copied = converted.isValid() && converted.copyTo(destination, &copy_error);
        QFile::remove(result.outputPath);
    }
    if (!copied) {
        Utility::DisplayStdErrorDialog(
            tr("Cannot save converted EPUB: %1").arg(QDir::toNativeSeparators(destination)),
            copy_error);
        return false;
    }

    ShowMessageOnStatusBar(normalizeStructure ?
                           tr("KFX converted and normalized to %1.")
                               .arg(QDir::toNativeSeparators(destination)) :
                           tr("KFX converted to %1.").arg(QDir::toNativeSeparators(destination)));
    if (!result.warnings.isEmpty()) {
        QMessageBox warning(QMessageBox::Warning,
                            tr("KFX Conversion Completed with Warnings"),
                            tr("The EPUB was saved, but the converter reported %1 warning(s).")
                                .arg(result.warnings.size()),
                            QMessageBox::Ok,
                            this);
        warning.setDetailedText(result.warnings.join(QLatin1Char('\n')));
        warning.exec();
    }
    return true;
}

//-----modified: Epub3ToEpub2------
void MainWindow::Epub3ToEpub2()
{
    QString epubversion = m_Book->GetConstOPF()->GetEpubVersion();
    if (epubversion.startsWith("2")) {
        QMessageBox::warning(this, tr("Sigil"),
            tr("This Epub is already the version 2.0 !"), QMessageBox::Ok);
        return;
    }
    if (!StandardizeEpub()) return;
    GenerateNCXGuideFromNav();
    EpubVersionConv* evc = new EpubVersionConv(m_Book);
    evc->convert_to_epub2();
    m_TableOfContents->SetBook(m_Book); // set the TOCModel's m_EpubVersion to 2.0
    ResourcesAddedOrDeletedOrMoved(); // Change the main window's title to show 2.0 version
    m_BookBrowser->Refresh();
}

//-----modified: Epub2ToEpub3------
void MainWindow::Epub2ToEpub3()
{
    QString epubversion = m_Book->GetConstOPF()->GetEpubVersion();
    if (epubversion.startsWith("3")) {
        QMessageBox::warning(this, tr("Sigil"),
            tr("This Epub is already the version 3.0 !"), QMessageBox::Ok);
        return;
    }
    if (!StandardizeEpub()) return;
    EpubVersionConv* evc = new EpubVersionConv(m_Book);
    evc->convert_to_epub3();
    RemoveNCXGuideFromEpub3();
    m_TableOfContents->SetBook(m_Book); // set the TOCModel's m_EpubVersion to 3.0
    ResourcesAddedOrDeletedOrMoved(); // Change the main window's title to show 3.0 version
    m_BookBrowser->Refresh();
}

bool MainWindow::NormalizeEpubStructure()
{
    SaveTabData();

    QMessageBox::StandardButton button_pressed;
    button_pressed = Utility::warning(
        this,
        tr("Sigil-Enhanced"),
        tr("Normalize this EPUB structure?\n\n"
           "This will repair OPF manifest issues, correct internal link path casing, "
           "and move resources to Sigil's standard folder layout."),
        QMessageBox::Ok | QMessageBox::Cancel);
    if (button_pressed != QMessageBox::Ok) {
        return false;
    }

    return RunEpubStructureNormalization();
}

bool MainWindow::RunEpubStructureNormalization()
{
    if (!CanStandardizeEpubLayout(tr("Normalize EPUB structure"))) return false;
    const auto book = m_Book;
    const auto dispatch = BookTaskProgress::forWindow(this, tr("Checking EPUB structure"));
    BuiltinPlugins::EpubStructureNormalizer normalizer(book.data(),
        [&](const BuiltinPlugins::BookTask::Work &work) {
            return book == m_Book && dispatch(work) && book == m_Book;
        });
    BuiltinPlugins::EpubStructureNormalizer::Result result = normalizer.normalize();
    if (result.cancelled) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QHash<Resource*, QString> paths_before_layout = CaptureResourcePaths(m_Book.data());
    QList<ValidationResult> layout_results;
    bool layout_modified = ApplyStandardEpubLayout(&layout_results);
    result.validationResults = RebaseValidationResultPaths(
        result.validationResults,
        BuildResourcePathMap(m_Book.data(), paths_before_layout));
    foreach(const ValidationResult& validation_result, layout_results) {
        result.validationResults.append(validation_result);
    }
    QApplication::restoreOverrideCursor();

    if (result.bookBrowserRefreshRequired && !layout_modified) {
        m_BookBrowser->Refresh();
    }
    if (result.modified && !layout_modified) {
        m_Book->SetModified();
    }

    bool modified = result.modified || layout_modified;
    m_ValidationResultsView->LoadResults(result.validationResults);
    ShowMessageOnStatusBar(modified ?
                           tr("EPUB structure normalization completed.") :
                           tr("No EPUB structure changes needed."));
    return true;
}

bool MainWindow::EnhanceSourceFormatting()
{
    SaveTabData();

    QMessageBox::StandardButton button_pressed;
    button_pressed = Utility::warning(
        this,
        tr("Sigil-Enhanced"),
        tr("Enhance source formatting for all XHTML and CSS resources?\n\n"
           "This uses the built-in EPUB-safe formatter backend. XHTML files that are not well-formed "
           "and CSS files with parser errors will be skipped and reported in Validation Results."),
        QMessageBox::Ok | QMessageBox::Cancel);
    if (button_pressed != QMessageBox::Ok) {
        return false;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    BuiltinPlugins::FormatterEnhancer formatter(m_Book.data());
    BuiltinPlugins::FormatterEnhancer::Options options;
    BuiltinPlugins::FormatterEnhancer::Result result = formatter.format(options);
    QApplication::restoreOverrideCursor();

    if (result.modified) {
        m_Book->SetModified();
    }

    m_ValidationResultsView->LoadResults(result.validationResults);
    ShowMessageOnStatusBar(result.modified ?
                           tr("Source formatting enhancement completed.") :
                           tr("No source formatting changes needed."));
    return true;
}

bool MainWindow::ConvertChineseText()
{
    const QSharedPointer<Book> conversionBook = m_Book;
    QPointer<ContentTab> contentTab = GetCurrentContentTab();
    QPointer<FlowTab> flowTab = qobject_cast<FlowTab *>(contentTab.data());
    QPointer<SVGTab> svgTab = qobject_cast<SVGTab *>(contentTab.data());
    QPointer<TextTab> textTab = svgTab.data();
    QPointer<Resource> resource = contentTab ? contentTab->GetLoadedResource() : nullptr;
    const bool currentFileAvailable = (flowTab || svgTab) && resource;
    auto editorAvailable = [&]() {
        return m_Book == conversionBook && contentTab && resource
            && !contentTab->GetResourceWasDeleted() && (flowTab || textTab)
            && contentTab == GetCurrentContentTab() && contentTab->GetLoadedResource() == resource;
    };

    QList<QPointer<Resource>> selectedResources;
    if (m_BookBrowser) {
        const QList<Resource *> browserSelection = m_BookBrowser->AllSelectedResources();
        for (Resource *selected : browserSelection) {
            if (selected && (selected->Type() == Resource::HTMLResourceType
                             || selected->Type() == Resource::SVGResourceType)) {
                selectedResources.append(selected);
            }
        }
    }

    const QString sourceText = flowTab ? flowTab->GetText()
        : (textTab ? textTab->GetText() : QString());
    const int selectionStart = flowTab ? flowTab->GetSelectionStart()
        : (textTab ? textTab->GetSelectionStart() : 0);
    const int selectionEnd = flowTab ? flowTab->GetSelectionEnd()
        : (textTab ? textTab->GetSelectionEnd() : 0);
    const bool selectionAvailable = selectionEnd > selectionStart;
    const QString resourcePath = resource ? resource->GetRelativePath() : tr("Current book");

    ChineseConversionOptions savedOptions = ChineseConversionSettings::Load();
    if (savedOptions.scope == ChineseConversionScope::WholeBookWithMetadata) {
        savedOptions.scope = ChineseConversionScope::AllTextResources;
    }
    ChineseConversionDialog dialog(savedOptions, selectionAvailable, currentFileAvailable,
                                   selectedResources.size(), resourcePath, this);
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }

    ChineseConversionOptions options = dialog.Options();
    if (m_Book != conversionBook) return false;
    if ((options.scope == ChineseConversionScope::CurrentSelection
         || options.scope == ChineseConversionScope::CurrentFile) && !editorAvailable()) return false;
    ChineseConversionSettings::Save(options);
    const QString dataDirectory = ChineseConversionData::FindDataDirectory();
    if (dataDirectory.isEmpty()) {
        Utility::warning(
            this, tr("Chinese Conversion"),
            tr("OpenCC conversion data was not found. Checked:\n%1")
                .arg(ChineseConversionData::CandidateDirectories().join(QLatin1Char('\n'))));
        return false;
    }

    OpenCCConverter converter(ChineseConversionProfile::ForMode(options.mode), dataDirectory);
    if (!converter.IsValid()) {
        Utility::warning(this, tr("Chinese Conversion"), converter.ErrorString());
        return false;
    }

    if (options.scope == ChineseConversionScope::SelectedResources
        || options.scope == ChineseConversionScope::AllTextResources) {
        if (!m_Book || !m_Book->GetFolderKeeper()) {
            Utility::warning(this, tr("Chinese Conversion"), tr("No EPUB is currently loaded."));
            return false;
        }

        SaveTabData();
        QList<Resource *> targets;
        if (options.scope == ChineseConversionScope::SelectedResources) {
            for (const auto& selected : selectedResources) {
                if (!selected) return false;
                targets.append(selected.data());
            }
        }
        if (options.scope == ChineseConversionScope::AllTextResources) {
            targets.clear();
            const QList<HTMLResource *> htmlResources =
                m_Book->GetFolderKeeper()->GetResourceTypeList<HTMLResource>(true);
            for (HTMLResource *htmlResource : htmlResources) {
                targets.append(htmlResource);
            }
            const QList<SVGResource *> svgResources =
                m_Book->GetFolderKeeper()->GetResourceTypeList<SVGResource>(true);
            for (SVGResource *svgResource : svgResources) {
                targets.append(svgResource);
            }
        }

        struct BatchEntry {
            QPointer<TextResource> resource;
            QString resourcePath;
            QString source;
            ChineseTextConversionPlan plan;
        };
        QList<BatchEntry> batch;
        int skippedJapanese = 0;
        int skippedProtected = 0;
        QString analysisError;

        QApplication::setOverrideCursor(Qt::WaitCursor);
        for (Resource *target : targets) {
            TextResource *targetText = qobject_cast<TextResource *>(target);
            if (!targetText) {
                continue;
            }
            targetText->InitialLoad();
            const QString targetSource = targetText->GetText();
            const ChineseTextConversionPlan targetPlan = ChineseTextConversionPlan::Build(
                targetSource,
                target->Type() == Resource::SVGResourceType
                    ? ChineseDocumentKind::Svg : ChineseDocumentKind::Xhtml,
                options,
                converter);
            if (!targetPlan.IsValid()) {
                analysisError = tr("%1: %2")
                    .arg(target->GetRelativePath(), targetPlan.ErrorString());
                break;
            }
            skippedJapanese += targetPlan.SkippedJapaneseSegments();
            skippedProtected += targetPlan.SkippedProtectedSegments();
            if (targetPlan.HasChanges()) {
                batch.append(BatchEntry {
                    targetText, target->GetRelativePath(), targetSource, targetPlan
                });
            }
        }
        QApplication::restoreOverrideCursor();

        if (!analysisError.isEmpty()) {
            Utility::warning(this, tr("Chinese Conversion"),
                             tr("Batch analysis failed. No files were changed.\n%1")
                                 .arg(analysisError));
            return false;
        }
        if (batch.isEmpty()) {
            ShowMessageOnStatusBar(tr("No Chinese conversion changes were found in the selected scope."));
            return true;
        }

        QList<ChineseConversionPreviewResource> previewResources;
        QList<QPair<int, int>> previewRows;
        for (int resourceIndex = 0; resourceIndex < batch.size(); ++resourceIndex) {
            const QList<ChineseTextChange> changes = batch.at(resourceIndex).plan.Changes();
            previewResources.append(ChineseConversionPreviewResource {
                batch.at(resourceIndex).resourcePath, changes
            });
            for (int changeIndex = 0; changeIndex < changes.size(); ++changeIndex) {
                previewRows.append(qMakePair(resourceIndex, changeIndex));
            }
        }

        ChineseConversionPreviewDialog preview(
            previewResources, skippedJapanese, skippedProtected, this);
        if (preview.exec() != QDialog::Accepted) {
            return false;
        }
        if (m_Book != conversionBook) return false;
        const QSet<int> enabledRows = preview.EnabledChanges();
        QList<QSet<int>> enabledByResource;
        enabledByResource.resize(batch.size());
        for (int row : enabledRows) {
            if (row >= 0 && row < previewRows.size()) {
                const QPair<int, int>& mapping = previewRows.at(row);
                enabledByResource[mapping.first].insert(mapping.second);
            }
        }

        QList<QString> convertedTexts;
        convertedTexts.reserve(batch.size());
        for (int resourceIndex = 0; resourceIndex < batch.size(); ++resourceIndex) {
            const BatchEntry& entry = batch.at(resourceIndex);
            if (enabledByResource.at(resourceIndex).isEmpty()) {
                convertedTexts.append(entry.source);
                continue;
            }
            QString applyError;
            convertedTexts.append(entry.plan.Apply(
                enabledByResource.at(resourceIndex), &applyError));
            if (!applyError.isEmpty()) {
                Utility::warning(this, tr("Chinese Conversion"), applyError);
                return false;
            }
        }

        for (const BatchEntry& entry : batch) {
            if (!entry.resource || entry.resource->GetText() != entry.source) {
                Utility::warning(this, tr("Chinese Conversion"),
                                 tr("%1 changed after analysis. No files were changed.")
                                     .arg(entry.resourcePath));
                return false;
            }
        }

        ShowMessageOnStatusBar(tr("Creating checkpoint before Chinese conversion..."));
        OPFResource *opf = m_Book->GetOPF();
        opf->InitialLoad();
        const QString opfBeforeCheckpoint = opf->GetText();
        const bool bookWasModified = m_Book->IsModified();
        const bool checkpointCreated = RepoCommit();
        if (m_Book != conversionBook) return false;
        if (!checkpointCreated) {
            opf->SetText(opfBeforeCheckpoint);
            opf->SaveToDisk(true);
            m_Book->SetModified(bookWasModified);
            Utility::warning(this, tr("Chinese Conversion"),
                             tr("Checkpoint creation failed. No files were changed."));
            return false;
        }
        for (const BatchEntry& entry : batch) {
            if (!entry.resource || entry.resource->GetText() != entry.source) {
                Utility::warning(this, tr("Chinese Conversion"),
                                 tr("%1 changed while creating the checkpoint. No conversion was applied.")
                                     .arg(entry.resourcePath));
                return false;
            }
        }

        int changedResources = 0;
        int appliedChanges = 0;
        Resource *currentResource = contentTab ? contentTab->GetLoadedResource() : nullptr;
        for (int resourceIndex = 0; resourceIndex < batch.size(); ++resourceIndex) {
            if (enabledByResource.at(resourceIndex).isEmpty()) {
                continue;
            }
            const BatchEntry& entry = batch.at(resourceIndex);
            {
                QWriteLocker locker(&entry.resource->GetLock());
                entry.resource->SetText(convertedTexts.at(resourceIndex));
            }
            if (currentResource == entry.resource && contentTab) {
                contentTab->ContentChangedExternally();
            }
            ++changedResources;
            appliedChanges += enabledByResource.at(resourceIndex).size();
        }
        if (changedResources > 0) {
            m_Book->SetModified();
        }
        ShowMessageOnStatusBar(
            tr("Chinese conversion applied: %1 changes in %2 files. A checkpoint was created.")
                .arg(appliedChanges)
                .arg(changedResources));
        return true;
    }

    if (options.scope == ChineseConversionScope::CurrentSelection) {
        const QString selectedText = flowTab ? flowTab->GetSelectedText() : textTab->GetSelectedText();
        if (selectedText.contains(QLatin1Char('<')) || selectedText.contains(QLatin1Char('&'))) {
            const QMessageBox::StandardButton choice = Utility::warning(
                this, tr("Chinese Conversion"),
                tr("The selection contains markup or an entity reference. Convert the current file with structure-aware rules instead?"),
                QMessageBox::Ok | QMessageBox::Cancel);
            if (choice != QMessageBox::Ok) {
                return false;
            }
            options.scope = ChineseConversionScope::CurrentFile;
            ChineseConversionSettings::Save(options);
            if (!editorAvailable()) return false;
        } else {
            QString conversionError;
            const QString convertedText = converter.Convert(selectedText, &conversionError);
            if (!conversionError.isEmpty()) {
                Utility::warning(this, tr("Chinese Conversion"), conversionError);
                return false;
            }
            if (convertedText == selectedText) {
                ShowMessageOnStatusBar(tr("No Chinese conversion changes were found in the selection."));
                return true;
            }

            ChineseTextChange selectionChange;
            selectionChange.byteStart = 0;
            selectionChange.byteLength = selectedText.toUtf8().size();
            selectionChange.before = selectedText;
            selectionChange.after = convertedText;
            selectionChange.nodePath = tr("Current selection");
            QList<ChineseTextChange> changes { selectionChange };
            QSet<int> enabledChanges { 0 };
            const bool showPreview = dialog.Action() == ChineseConversionDialog::RequestedAction::Preview
                || options.previewBeforeApply;
            if (showPreview) {
                ChineseConversionPreviewDialog preview(resourcePath, changes, 0, 0, this);
                if (preview.exec() != QDialog::Accepted) {
                    return false;
                }
                enabledChanges = preview.EnabledChanges();
            }
            if (!enabledChanges.contains(0)) {
                return false;
            }

            if (!editorAvailable()) return false;
            const QString currentText = flowTab ? flowTab->GetText() : textTab->GetText();
            const int currentStart = flowTab ? flowTab->GetSelectionStart() : textTab->GetSelectionStart();
            const int currentEnd = flowTab ? flowTab->GetSelectionEnd() : textTab->GetSelectionEnd();
            const QString currentSelection = flowTab ? flowTab->GetSelectedText() : textTab->GetSelectedText();
            if (currentText != sourceText || currentStart != selectionStart
                || currentEnd != selectionEnd || currentSelection != selectedText) {
                Utility::warning(this, tr("Chinese Conversion"),
                                 tr("The editor changed after analysis. No text was replaced."));
                return false;
            }

            const bool replaced = flowTab
                ? flowTab->ReplaceSelectedText(convertedText, false)
                : textTab->ReplaceSelectedText(convertedText, false);
            if (!replaced) {
                Utility::warning(this, tr("Chinese Conversion"),
                                 tr("The selected text could not be replaced."));
                return false;
            }
            if (m_Book) {
                m_Book->SetModified();
            }
            ShowMessageOnStatusBar(tr("Chinese conversion applied to the current selection."));
            return true;
        }
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const ChineseTextConversionPlan plan = ChineseTextConversionPlan::Build(
        sourceText,
        svgTab ? ChineseDocumentKind::Svg : ChineseDocumentKind::Xhtml,
        options,
        converter);
    QApplication::restoreOverrideCursor();
    if (!plan.IsValid()) {
        Utility::warning(this, tr("Chinese Conversion"),
                         tr("The current file could not be analyzed:\n%1").arg(plan.ErrorString()));
        return false;
    }
    if (!plan.HasChanges()) {
        ShowMessageOnStatusBar(tr("No Chinese conversion changes were found in the current file."));
        return true;
    }

    QSet<int> enabledChanges;
    for (int index = 0; index < plan.Changes().size(); ++index) {
        enabledChanges.insert(index);
    }
    const bool showPreview = dialog.Action() == ChineseConversionDialog::RequestedAction::Preview
        || options.previewBeforeApply;
    if (showPreview) {
        ChineseConversionPreviewDialog preview(
            resourcePath, plan.Changes(), plan.SkippedJapaneseSegments(),
            plan.SkippedProtectedSegments(), this);
        if (preview.exec() != QDialog::Accepted) {
            return false;
        }
        enabledChanges = preview.EnabledChanges();
    }

    QString applyError;
    const QString convertedText = plan.Apply(enabledChanges, &applyError);
    if (!applyError.isEmpty()) {
        Utility::warning(this, tr("Chinese Conversion"), applyError);
        return false;
    }
    if (!editorAvailable()) return false;
    const QString currentText = flowTab ? flowTab->GetText() : textTab->GetText();
    if (currentText != sourceText) {
        Utility::warning(this, tr("Chinese Conversion"),
                         tr("The editor changed after analysis. No text was replaced."));
        return false;
    }

    const int cursorPosition = flowTab ? flowTab->GetCursorPosition() : textTab->GetCursorPosition();
    if (flowTab) {
        flowTab->ReplaceDocumentText(convertedText, false);
        flowTab->ScrollToPosition(qMin(cursorPosition, convertedText.length()));
    } else {
        textTab->ReplaceDocumentText(convertedText, false);
        textTab->ScrollToPosition(qMin(cursorPosition, convertedText.length()));
    }
    if (m_Book) {
        m_Book->SetModified();
    }
    ShowMessageOnStatusBar(
        tr("Chinese conversion applied: %1 changes in the current file.")
            .arg(enabledChanges.size()));
    return true;
}

bool MainWindow::SubsetEmbeddedFonts()
{
    if (!m_Book || !m_Book->GetFolderKeeper()) {
        Utility::warning(this, tr("Font Subsetting"),
                         tr("No EPUB is currently loaded."));
        return false;
    }

    SaveTabData();
    QSet<QString> selectedFontIdentifiers;
    const QList<Resource*> selectedResources = m_BookBrowser
        ? m_BookBrowser->AllSelectedResources() : QList<Resource*>();
    for (Resource* resource : selectedResources) {
        if (qobject_cast<FontResource*>(resource)) {
            selectedFontIdentifiers.insert(resource->GetIdentifier());
        }
    }

    const FontSubset::BookSnapshot snapshot =
        FontSubset::FontSubsetController::CreateSnapshot(m_Book.data());
    if (snapshot.fonts.isEmpty()) {
        Utility::warning(this, tr("Font Subsetting"),
                         tr("The current EPUB has no readable embedded fonts."));
        return false;
    }

    FontSubsetDialog dialog(snapshot, selectedFontIdentifiers, this);
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }

    OPFResource* opf = m_Book->GetOPF();
    opf->InitialLoad();
    const QString opfBeforeCheckpoint = opf->GetText();
    const bool bookWasModified = m_Book->IsModified();
    if (!RepoCommit()) {
        opf->SetText(opfBeforeCheckpoint);
        opf->SaveToDisk(true);
        m_Book->SetModified(bookWasModified);
        Utility::warning(
            this, tr("Font Subsetting"),
            tr("A recovery checkpoint could not be created. No fonts were changed."));
        return false;
    }

    const FontSubset::CommitResult result =
        FontSubset::FontSubsetController::Commit(
            m_Book.data(), dialog.Analysis(), dialog.SelectedFontIdentifiers());
    if (!result.success) {
        opf->SetText(opfBeforeCheckpoint);
        opf->SaveToDisk(true);
        m_Book->SetModified(bookWasModified);
        Utility::warning(this, tr("Font Subsetting"), result.error);
        return false;
    }

    m_BookBrowser->Refresh();
    const qsizetype saved = result.oldSize - result.newSize;
    ShowMessageOnStatusBar(
        tr("Subset %n font(s); saved %1.", "", result.fontCount)
            .arg(QLocale().formattedDataSize(saved)));
    return true;
}

bool MainWindow::OpenRegexWorkbench()
{
    if (m_RegexWorkbenchDialog) {
        if (m_RegexWorkbenchDialog->isMinimized()) {
            m_RegexWorkbenchDialog->showNormal();
        } else {
            m_RegexWorkbenchDialog->show();
        }
        m_RegexWorkbenchDialog->raise();
        m_RegexWorkbenchDialog->activateWindow();
        return true;
    }
    if (!m_Book || !m_Book->GetFolderKeeper()) {
        Utility::warning(this, tr("Advanced Regex Workbench"),
                         tr("No EPUB is currently loaded."));
        return false;
    }

    const RegexWorkbenchDialog::TargetSet targets =
        RegexWorkbenchDialog::CollectTargets(this);

    if (targets.allTextPaths.isEmpty()) {
        Utility::warning(this, tr("Advanced Regex Workbench"),
                         tr("The current EPUB has no text resources."));
        return false;
    }

    auto* dialog = new RegexWorkbenchDialog(this, targets, nullptr);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    m_RegexWorkbenchDialog = dialog;
    connect(dialog, &QObject::destroyed, this, [this]() {
        m_RegexWorkbenchDialog = nullptr;
        ui.actionOpenRegexWorkbench->setEnabled(true);
    });
    connect(dialog, &RegexWorkbenchDialog::OpenFileRequest,
            this, &MainWindow::OpenFileAndSelect);
    const auto syncTitle = [this, dialog]() {
        dialog->SyncHostWindowTitle(windowTitle(), isWindowModified());
    };
    connect(this, &QWidget::windowTitleChanged, dialog,
            [syncTitle](const QString&) { syncTitle(); });
    connect(m_Book.data(), &Book::ModifiedStateChanged, dialog,
            [syncTitle](bool) { syncTitle(); });
    syncTitle();
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
    return true;
}

bool MainWindow::RunRegexWorkbenchRecipe(const QString& identifier)
{
    using namespace BuiltinPlugins::RegexWorkbench;

    if (!m_Book || !m_Book->GetFolderKeeper()) {
        ShowMessageOnStatusBar(tr("Regex recipe failed: no EPUB is currently loaded."));
        return false;
    }

    RegexRecipe recipe;
    QString error;
    if (!RegexRecipeStore::LoadNamed(identifier, recipe, nullptr, &error)) {
        ShowMessageOnStatusBar(tr("Regex recipe failed: %1").arg(error));
        return false;
    }

    const RegexWorkbenchDialog::TargetSet targets =
        RegexWorkbenchDialog::CollectTargets(this);
    if (targets.allTextPaths.isEmpty()) {
        ShowMessageOnStatusBar(
            tr("Regex recipe failed: the current EPUB has no text resources."));
        return false;
    }

    SearchBatchCoordinator::Snapshot snapshot;
    if (!SearchBatchCoordinator::CaptureSnapshot(
            this, targets.allTextPaths, targets.resources, snapshot, &error)) {
        ShowMessageOnStatusBar(tr("Regex recipe failed: %1").arg(error));
        return false;
    }

    SearchVariableStore store;
    const RegexWorkbenchBatchResult batch = RegexWorkbenchBatchRunner::Run(
        recipe, targets.allTextPaths, snapshot.originalTexts,
        snapshot.mediaTypes, store);
    if (!batch.staged.success) {
        const QString detail = batch.report.fatalMessage.isEmpty()
                                   ? batch.staged.error
                                   : batch.report.fatalMessage;
        ShowMessageOnStatusBar(tr("Regex recipe failed: %1").arg(detail));
        return false;
    }

    const SearchBatch::Result commit = RegexWorkbenchBatchCommitter::Commit(
        this, targets.resources, snapshot, batch, store, true);
    if (!commit.success) {
        ShowMessageOnStatusBar(tr("Regex recipe failed: %1").arg(commit.error));
        return false;
    }

    ShowMessageOnStatusBar(
        tr("Regex recipe %1 processed %2 match(es), applied %3 replacement(s) to %4 resource(s).")
            .arg(recipe.name)
            .arg(batch.report.totalMatches)
            .arg(batch.report.totalReplacements)
            .arg(batch.report.changedResourceCount));
    return true;
}

bool MainWindow::AnalyzeBrParagraphs()
{
    SaveTabData();

    QList<ValidationResult> results;
    int checked = 0;
    int auto_candidates = 0;
    int manual_candidates = 0;
    int skipped = 0;
    int total_paragraphs = 0;

    if (!m_Book || !m_Book->GetFolderKeeper()) {
        results << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                    tr("BR paragraph analysis: no EPUB is currently loaded."));
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    const auto book = m_Book;
    ParagraphBatch<BuiltinPlugins::BrParagraphNormalizer> batch;
    if (!batch.prepare(this, book->GetFolderKeeper()->GetResourceTypeList<HTMLResource>(true), false)
        || m_Book != book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    for (int i = 0; i < batch.sources.size(); ++i) {
        ++checked;
        const QString &bookpath = batch.sources.at(i).bookpath;
        const auto &analysis = batch.analyses.at(i);

        if (analysis.safeToNormalize) {
            auto_candidates++;
            total_paragraphs += analysis.candidateParagraphs;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1, analysis.message);
        } else if (analysis.candidate) {
            manual_candidates++;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1, analysis.message);
        } else {
            skipped++;
            results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1, analysis.message);
        }
    }

    results << ValidationResult(ValidationResult::ResType_Info, QString(), -1, -1,
                                tr("BR paragraph analysis completed. Checked %1 XHTML files, found %2 auto-safe candidate files, %3 manual-review candidate files, skipped %4 files, estimated %5 auto-safe paragraphs.")
                                    .arg(checked)
                                    .arg(auto_candidates)
                                    .arg(manual_candidates)
                                    .arg(skipped)
                                    .arg(total_paragraphs));

    m_ValidationResultsView->LoadResults(results);
    ShowMessageOnStatusBar((auto_candidates + manual_candidates) > 0 ?
                           tr("BR paragraph candidates found. See Validation Results.") :
                           tr("No BR paragraph candidates found."));
    return true;
}

bool MainWindow::NormalizeCurrentBrParagraphs()
{
    SaveTabData();

    ContentTab* tab = GetCurrentContentTab();
    HTMLResource* resource = tab ? qobject_cast<HTMLResource*>(tab->GetLoadedResource()) : nullptr;
    QList<ValidationResult> results;

    if (!resource) {
        results << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                    tr("BR paragraph normalization: current tab is not an XHTML resource."));
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"), tr("The current tab is not an XHTML file."));
        return false;
    }

    resource->InitialLoad();
    const QString bookpath = resource->GetRelativePath();
    const BuiltinPlugins::BrParagraphNormalizer::NormalizeResult normalize_result =
        BuiltinPlugins::BrParagraphNormalizer::normalizeXhtmlText(resource->GetText(), true);

    results << ValidationResult((normalize_result.before.candidate || normalize_result.before.safeToNormalize) ?
                                    ValidationResult::ResType_Warn :
                                    ValidationResult::ResType_Info,
                                bookpath, -1, -1, normalize_result.before.message);
    foreach(const QString& message, normalize_result.messages) {
        results << ValidationResult(normalize_result.ok ?
                                        ValidationResult::ResType_Info :
                                        ValidationResult::ResType_Error,
                                    bookpath, -1, -1, message);
    }

    if (!normalize_result.before.candidate) {
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("The current XHTML file is not a BR paragraph candidate. See Validation Results."));
        return false;
    }

    if (!normalize_result.ok) {
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("BR paragraph normalization failed safety checks. See Validation Results."));
        return false;
    }

    if (!normalize_result.changed) {
        results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1,
                                    tr("BR paragraph normalization: no changes needed."));
        m_ValidationResultsView->LoadResults(results);
        ShowMessageOnStatusBar(tr("No BR paragraph changes needed."));
        return true;
    }

    const QString review_note = normalize_result.before.safeToNormalize ?
        tr("This file is an auto-safe BR paragraph candidate.") :
        tr("This file requires manual review and is skipped by full-book normalization. Continue only if you inspected it.");

    QMessageBox::StandardButton button_pressed;
    button_pressed = Utility::warning(
        this,
        tr("Sigil-Enhanced"),
        tr("Normalize BR paragraphs in the current XHTML file?\n\n"
           "%1\n\n"
           "This will convert body-level BR-separated text into p elements. "
           "Safety checks have confirmed visible text, id/name, and href/src values are preserved.\n\n"
           "Estimated paragraphs: %2")
            .arg(review_note)
            .arg(normalize_result.before.candidateParagraphs),
        QMessageBox::Ok | QMessageBox::Cancel);
    if (button_pressed != QMessageBox::Ok) {
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    FlowTab* flowtab = qobject_cast<FlowTab*>(tab);
    if (flowtab) {
        const int cursor_position = flowtab->GetCursorPosition();
        flowtab->ReplaceDocumentText(normalize_result.text);
        flowtab->ScrollToPosition(qMin(cursor_position, normalize_result.text.length()));
    } else {
        QWriteLocker locker(&resource->GetLock());
        resource->SetText(normalize_result.text);
        if (tab) {
            tab->ContentChangedExternally();
        }
    }
    if (m_Book) {
        m_Book->SetModified();
    }

    results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1,
                                tr("BR paragraph normalization: current XHTML file was updated."));
    m_ValidationResultsView->LoadResults(results);
    ShowMessageOnStatusBar(tr("Current XHTML BR paragraphs normalized."));
    return true;
}

bool MainWindow::NormalizeAllBrParagraphs()
{
    SaveTabData();

    QList<ValidationResult> results;
    if (!m_Book || !m_Book->GetFolderKeeper()) {
        results << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                    tr("BR paragraph normalization: no EPUB is currently loaded."));
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    struct PlanEntry {
        QPointer<HTMLResource> resource;
        QString bookpath;
    };

    QList<PlanEntry> plan;
    int checked = 0;
    int manual_candidates = 0;
    int skipped = 0;
    int total_paragraphs = 0;

    const auto book = m_Book;
    ParagraphBatch<BuiltinPlugins::BrParagraphNormalizer> batch;
    if (!batch.prepare(this, book->GetFolderKeeper()->GetResourceTypeList<HTMLResource>(true), true)
        || m_Book != book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    for (int i = 0; i < batch.sources.size(); ++i) {
        ++checked;
        HTMLResource *resource = batch.sources.at(i).resource;
        const QString &bookpath = batch.sources.at(i).bookpath;
        const auto &analysis = batch.analyses.at(i);

        if (analysis.safeToNormalize) {
            plan << PlanEntry{resource, bookpath};
            total_paragraphs += analysis.candidateParagraphs;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1, analysis.message);
        } else if (analysis.candidate) {
            manual_candidates++;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1, analysis.message);
        } else {
            skipped++;
            results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1, analysis.message);
        }
    }

    results << ValidationResult(ValidationResult::ResType_Info, QString(), -1, -1,
                                tr("BR paragraph normalization dry-run completed. Checked %1 XHTML files, %2 files are auto-safe, %3 files require manual review, %4 files were skipped, estimated %5 auto-safe paragraphs.")
                                    .arg(checked)
                                    .arg(plan.count())
                                    .arg(manual_candidates)
                                    .arg(skipped)
                                    .arg(total_paragraphs));

    if (plan.isEmpty()) {
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("No auto-safe BR paragraph files were found. See Validation Results."));
        return false;
    }

    QMessageBox::StandardButton button_pressed;
    button_pressed = Utility::warning(
        this,
        tr("Sigil-Enhanced"),
        tr("Normalize BR paragraphs in %1 auto-safe XHTML files?\n\n"
           "%2 files require manual review and will be skipped. %3 non-candidate files will be skipped.\n\n"
           "Visible text, id/name, and href/src safety checks will be run for every changed file.\n\n"
           "Estimated paragraphs: %4")
            .arg(plan.count())
            .arg(manual_candidates)
            .arg(skipped)
            .arg(total_paragraphs),
        QMessageBox::Ok | QMessageBox::Cancel);
    if (button_pressed != QMessageBox::Ok) {
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    ShowMessageOnStatusBar(tr("Creating checkpoint before BR paragraph normalization..."));
    if (book != m_Book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    if (!RepoCommit()) {
        results << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                    tr("BR paragraph normalization cancelled: checkpoint failed. No XHTML files were changed."));
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("Checkpoint creation failed. BR paragraph normalization was cancelled."));
        return false;
    }
    results << ValidationResult(ValidationResult::ResType_Info, QString(), -1, -1,
                                tr("BR paragraph normalization: checkpoint saved before batch changes. Use Checkpoints to restore; batch resource writes are not available in Code View undo."));

    if (book != m_Book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    int changed = 0;
    int unchanged = 0;
    int failed = 0;
    ContentTab* current_tab = GetCurrentContentTab();
    Resource* current_resource = current_tab ? current_tab->GetLoadedResource() : nullptr;

    for (int i = 0; i < plan.size(); ++i) {
        const PlanEntry &entry = plan.at(i);
        HTMLResource *resource = entry.resource;
        if (!resource) return false;
        const auto &normalize_result = batch.outputs.at(i);
        foreach(const QString& message, normalize_result.messages) {
            results << ValidationResult(normalize_result.ok ?
                                            ValidationResult::ResType_Info :
                                            ValidationResult::ResType_Error,
                                        entry.bookpath, -1, -1, message);
        }

        if (!normalize_result.ok) {
            failed++;
            continue;
        }

        if (!normalize_result.changed) {
            unchanged++;
            results << ValidationResult(ValidationResult::ResType_Info, entry.bookpath, -1, -1,
                                        tr("BR paragraph normalization: no changes needed."));
            continue;
        }

        {
            QWriteLocker locker(&resource->GetLock());
            resource->SetText(normalize_result.text);
        }
        if (current_resource == resource && current_tab) {
            current_tab->ContentChangedExternally();
        }

        changed++;
        results << ValidationResult(ValidationResult::ResType_Info, entry.bookpath, -1, -1,
                                    tr("BR paragraph normalization: XHTML file was updated."));
    }

    if (changed > 0 && m_Book) {
        m_Book->SetModified();
    }

    results << ValidationResult(failed > 0 ? ValidationResult::ResType_Warn : ValidationResult::ResType_Info,
                                QString(), -1, -1,
                                tr("BR paragraph normalization completed. Updated %1 files, left %2 unchanged, failed %3 files, skipped %4 manual-review candidates.")
                                    .arg(changed)
                                    .arg(unchanged)
                                    .arg(failed)
                                    .arg(manual_candidates));
    m_ValidationResultsView->LoadResults(results);
    ShowMessageOnStatusBar(changed > 0 ?
                           tr("BR paragraph normalization completed.") :
                           tr("No BR paragraph files were changed."));
    return failed == 0;
}

bool MainWindow::AnalyzeKfxParagraphs()
{
    SaveTabData();

    QList<ValidationResult> results;
    int checked = 0;
    int auto_candidates = 0;
    int manual_candidates = 0;
    int skipped = 0;
    int total_paragraphs = 0;

    if (!m_Book || !m_Book->GetFolderKeeper()) {
        results << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                    tr("KFX paragraph analysis: no EPUB is currently loaded."));
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    const auto book = m_Book;
    ParagraphBatch<BuiltinPlugins::KfxParagraphNormalizer> batch;
    if (!batch.prepare(this, book->GetFolderKeeper()->GetResourceTypeList<HTMLResource>(true), false)
        || m_Book != book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    for (int i = 0; i < batch.sources.size(); ++i) {
        ++checked;
        const QString &bookpath = batch.sources.at(i).bookpath;
        const auto &analysis = batch.analyses.at(i);

        if (analysis.safeToNormalize) {
            auto_candidates++;
            total_paragraphs += analysis.candidateParagraphs;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1, analysis.message);
        } else if (analysis.candidate) {
            manual_candidates++;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1, analysis.message);
        } else {
            skipped++;
            results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1, analysis.message);
        }
    }

    results << ValidationResult(ValidationResult::ResType_Info, QString(), -1, -1,
                                tr("KFX paragraph analysis completed. Checked %1 XHTML files, found %2 auto-safe candidate files, %3 manual-review candidate files, skipped %4 files, estimated %5 auto-safe paragraphs.")
                                    .arg(checked)
                                    .arg(auto_candidates)
                                    .arg(manual_candidates)
                                    .arg(skipped)
                                    .arg(total_paragraphs));

    m_ValidationResultsView->LoadResults(results);
    ShowMessageOnStatusBar((auto_candidates + manual_candidates) > 0 ?
                           tr("KFX paragraph candidates found. See Validation Results.") :
                           tr("No KFX paragraph candidates found."));
    return true;
}

bool MainWindow::NormalizeCurrentKfxParagraphs()
{
    SaveTabData();

    ContentTab* tab = GetCurrentContentTab();
    HTMLResource* resource = tab ? qobject_cast<HTMLResource*>(tab->GetLoadedResource()) : nullptr;
    QList<ValidationResult> results;

    if (!resource) {
        results << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                    tr("KFX paragraph normalization: current tab is not an XHTML resource."));
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"), tr("The current tab is not an XHTML file."));
        return false;
    }

    resource->InitialLoad();
    const QString bookpath = resource->GetRelativePath();
    const BuiltinPlugins::KfxParagraphNormalizer::NormalizeResult normalize_result =
        BuiltinPlugins::KfxParagraphNormalizer::normalizeXhtmlText(resource->GetText(), true);

    results << ValidationResult((normalize_result.before.candidate || normalize_result.before.safeToNormalize) ?
                                    ValidationResult::ResType_Warn :
                                    ValidationResult::ResType_Info,
                                bookpath, -1, -1, normalize_result.before.message);
    foreach(const QString& message, normalize_result.messages) {
        results << ValidationResult(normalize_result.ok ?
                                        ValidationResult::ResType_Info :
                                        ValidationResult::ResType_Error,
                                    bookpath, -1, -1, message);
    }

    if (!normalize_result.before.candidate) {
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("The current XHTML file is not a KFX paragraph candidate. See Validation Results."));
        return false;
    }

    if (!normalize_result.ok) {
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("KFX paragraph normalization failed safety checks. See Validation Results."));
        return false;
    }

    if (!normalize_result.changed) {
        results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1,
                                    tr("KFX paragraph normalization: no changes needed."));
        m_ValidationResultsView->LoadResults(results);
        ShowMessageOnStatusBar(tr("No KFX paragraph changes needed."));
        return true;
    }

    const QString review_note = normalize_result.before.safeToNormalize ?
        tr("This file is an auto-safe KFX paragraph candidate.") :
        tr("This file requires manual review and is skipped by full-book normalization. Continue only if you inspected it.");

    QMessageBox::StandardButton button_pressed;
    button_pressed = Utility::warning(
        this,
        tr("Sigil-Enhanced"),
        tr("Normalize KFX paragraphs in the current XHTML file?\n\n"
           "%1\n\n"
           "This will wrap body-level raw text and inline/media runs into p elements, remove 0-height spacer p elements, "
           "and preserve non-zero spacer p elements for visual spacing. "
           "The result will be formatted once before writing. "
           "Safety checks have confirmed visible text, id/name, and href/src values are preserved.\n\n"
           "Estimated paragraphs: %2")
            .arg(review_note)
            .arg(normalize_result.before.candidateParagraphs),
        QMessageBox::Ok | QMessageBox::Cancel);
    if (button_pressed != QMessageBox::Ok) {
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    QString text_to_write = normalize_result.text;
    ApplyKfxPostFormat(resource, text_to_write, results, bookpath);

    FlowTab* flowtab = qobject_cast<FlowTab*>(tab);
    if (flowtab) {
        const int cursor_position = flowtab->GetCursorPosition();
        flowtab->ReplaceDocumentText(text_to_write);
        flowtab->ScrollToPosition(qMin(cursor_position, text_to_write.length()));
    } else {
        QWriteLocker locker(&resource->GetLock());
        resource->SetText(text_to_write);
        if (tab) {
            tab->ContentChangedExternally();
        }
    }
    if (m_Book) {
        m_Book->SetModified();
    }

    results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1,
                                tr("KFX paragraph normalization: current XHTML file was updated."));
    m_ValidationResultsView->LoadResults(results);
    ShowMessageOnStatusBar(tr("Current XHTML KFX paragraphs normalized."));
    return true;
}

bool MainWindow::NormalizeAllKfxParagraphs()
{
    SaveTabData();

    QList<ValidationResult> results;
    if (!m_Book || !m_Book->GetFolderKeeper()) {
        results << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                    tr("KFX paragraph normalization: no EPUB is currently loaded."));
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    struct PlanEntry {
        QPointer<HTMLResource> resource;
        QString bookpath;
    };

    QList<PlanEntry> plan;
    int checked = 0;
    int manual_candidates = 0;
    int skipped = 0;
    int total_paragraphs = 0;
    int total_zero_spacers = 0;
    int total_gap_spacers = 0;

    const auto book = m_Book;
    ParagraphBatch<BuiltinPlugins::KfxParagraphNormalizer> batch;
    if (!batch.prepare(this, book->GetFolderKeeper()->GetResourceTypeList<HTMLResource>(true), true)
        || m_Book != book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    for (int i = 0; i < batch.sources.size(); ++i) {
        ++checked;
        HTMLResource *resource = batch.sources.at(i).resource;
        const QString &bookpath = batch.sources.at(i).bookpath;
        const auto &analysis = batch.analyses.at(i);

        if (analysis.safeToNormalize) {
            plan << PlanEntry{resource, bookpath};
            total_paragraphs += analysis.candidateParagraphs;
            total_zero_spacers += analysis.zeroHeightSpacers;
            total_gap_spacers += analysis.gapSpacers;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1, analysis.message);
        } else if (analysis.candidate) {
            manual_candidates++;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1, analysis.message);
        } else {
            skipped++;
            results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1, analysis.message);
        }
    }

    results << ValidationResult(ValidationResult::ResType_Info, QString(), -1, -1,
                                tr("KFX paragraph normalization dry-run completed. Checked %1 XHTML files, %2 files are auto-safe, %3 files require manual review, %4 files were skipped, estimated %5 auto-safe paragraphs. Will remove %6 0-height spacer p elements and preserve %7 spacing p elements.")
                                    .arg(checked)
                                    .arg(plan.count())
                                    .arg(manual_candidates)
                                    .arg(skipped)
                                    .arg(total_paragraphs)
                                    .arg(total_zero_spacers)
                                    .arg(total_gap_spacers));

    if (plan.isEmpty()) {
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("No auto-safe KFX paragraph files were found. See Validation Results."));
        return false;
    }

    QMessageBox::StandardButton button_pressed;
    button_pressed = Utility::warning(
        this,
        tr("Sigil-Enhanced"),
        tr("Normalize KFX paragraphs in %1 auto-safe XHTML files?\n\n"
           "%2 files require manual review and will be skipped. %3 non-candidate files will be skipped.\n\n"
           "The operation wraps body-level raw text into p elements, removes 0-height spacer p elements, "
           "preserves non-zero spacing p elements, formats each changed XHTML once, and runs safety checks for every changed file.\n\n"
           "Estimated paragraphs: %4\n"
           "0-height spacer p elements to remove: %5\n"
           "Spacing p elements to preserve: %6")
            .arg(plan.count())
            .arg(manual_candidates)
            .arg(skipped)
            .arg(total_paragraphs)
            .arg(total_zero_spacers)
            .arg(total_gap_spacers),
        QMessageBox::Ok | QMessageBox::Cancel);
    if (button_pressed != QMessageBox::Ok) {
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    ShowMessageOnStatusBar(tr("Creating checkpoint before KFX paragraph normalization..."));
    if (book != m_Book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    if (!RepoCommit()) {
        results << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                    tr("KFX paragraph normalization cancelled: checkpoint failed. No XHTML files were changed."));
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("Checkpoint creation failed. KFX paragraph normalization was cancelled."));
        return false;
    }
    results << ValidationResult(ValidationResult::ResType_Info, QString(), -1, -1,
                                tr("KFX paragraph normalization: checkpoint saved before batch changes. Use Checkpoints to restore; batch resource writes are not available in Code View undo."));

    if (book != m_Book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    int changed = 0;
    int unchanged = 0;
    int failed = 0;
    ContentTab* current_tab = GetCurrentContentTab();
    Resource* current_resource = current_tab ? current_tab->GetLoadedResource() : nullptr;

    for (int i = 0; i < plan.size(); ++i) {
        const PlanEntry &entry = plan.at(i);
        HTMLResource *resource = entry.resource;
        if (!resource) return false;
        const auto &normalize_result = batch.outputs.at(i);
        foreach(const QString& message, normalize_result.messages) {
            results << ValidationResult(normalize_result.ok ?
                                            ValidationResult::ResType_Info :
                                            ValidationResult::ResType_Error,
                                        entry.bookpath, -1, -1, message);
        }

        if (!normalize_result.ok) {
            failed++;
            continue;
        }

        if (!normalize_result.changed) {
            unchanged++;
            results << ValidationResult(ValidationResult::ResType_Info, entry.bookpath, -1, -1,
                                        tr("KFX paragraph normalization: no changes needed."));
            continue;
        }

        QString text_to_write = normalize_result.text;
        ApplyKfxPostFormat(resource, text_to_write, results, entry.bookpath);

        {
            QWriteLocker locker(&resource->GetLock());
            resource->SetText(text_to_write);
        }
        if (current_resource == resource && current_tab) {
            current_tab->ContentChangedExternally();
        }

        changed++;
        results << ValidationResult(ValidationResult::ResType_Info, entry.bookpath, -1, -1,
                                    tr("KFX paragraph normalization: XHTML file was updated."));
    }

    if (changed > 0 && m_Book) {
        m_Book->SetModified();
    }

    results << ValidationResult(failed > 0 ? ValidationResult::ResType_Warn : ValidationResult::ResType_Info,
                                QString(), -1, -1,
                                tr("KFX paragraph normalization completed. Updated %1 files, left %2 unchanged, failed %3 files, skipped %4 manual-review candidates.")
                                    .arg(changed)
                                    .arg(unchanged)
                                    .arg(failed)
                                    .arg(manual_candidates));
    m_ValidationResultsView->LoadResults(results);
    ShowMessageOnStatusBar(changed > 0 ?
                           tr("KFX paragraph normalization completed.") :
                           tr("No KFX paragraph files were changed."));
    return failed == 0;
}

bool MainWindow::AnalyzeBookLiveParagraphs()
{
    SaveTabData();

    QList<ValidationResult> results;
    int checked = 0;
    int auto_candidates = 0;
    int manual_candidates = 0;
    int skipped = 0;
    int total_leaves = 0;

    if (!m_Book || !m_Book->GetFolderKeeper()) {
        results << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                    tr("BookLive paragraph analysis: no EPUB is currently loaded."));
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    const auto book = m_Book;
    ParagraphBatch<BuiltinPlugins::BookLiveParagraphNormalizer> batch;
    if (!batch.prepare(this, book->GetFolderKeeper()->GetResourceTypeList<HTMLResource>(true), false)
        || m_Book != book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    for (int i = 0; i < batch.sources.size(); ++i) {
        ++checked;
        const QString &bookpath = batch.sources.at(i).bookpath;
        const auto &analysis = batch.analyses.at(i);
        if (analysis.safeToNormalize) {
            auto_candidates++;
            total_leaves += analysis.convertibleLeaves;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1,
                                        analysis.message);
        } else if (analysis.candidate) {
            manual_candidates++;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1,
                                        analysis.message);
        } else {
            skipped++;
            results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1,
                                        analysis.message);
        }
    }

    results << ValidationResult(
        ValidationResult::ResType_Info, QString(), -1, -1,
        tr("BookLive paragraph analysis completed. Checked %1 XHTML files, found %2 auto-safe "
           "candidate files, %3 manual-review candidate files, skipped %4 files, and estimated "
           "%5 auto-safe div-to-p conversions.")
            .arg(checked)
            .arg(auto_candidates)
            .arg(manual_candidates)
            .arg(skipped)
            .arg(total_leaves));
    m_ValidationResultsView->LoadResults(results);
    ShowMessageOnStatusBar((auto_candidates + manual_candidates) > 0
        ? tr("BookLive paragraph candidates found. See Validation Results.")
        : tr("No BookLive paragraph candidates found."));
    return true;
}

bool MainWindow::NormalizeCurrentBookLiveParagraphs()
{
    SaveTabData();

    ContentTab* tab = GetCurrentContentTab();
    HTMLResource* resource = tab
        ? qobject_cast<HTMLResource*>(tab->GetLoadedResource()) : nullptr;
    QList<ValidationResult> results;
    if (!resource) {
        results << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                    tr("BookLive paragraph normalization: current tab is not an XHTML resource."));
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("The current tab is not an XHTML file."));
        return false;
    }

    resource->InitialLoad();
    const QString bookpath = resource->GetRelativePath();
    const BuiltinPlugins::BookLiveParagraphNormalizer::NormalizeResult normalize_result =
        BuiltinPlugins::BookLiveParagraphNormalizer::normalizeXhtmlText(
            resource->GetText(), true);
    results << ValidationResult(
        (normalize_result.before.candidate || normalize_result.before.safeToNormalize)
            ? ValidationResult::ResType_Warn : ValidationResult::ResType_Info,
        bookpath, -1, -1, normalize_result.before.message);
    foreach(const QString& message, normalize_result.messages) {
        results << ValidationResult(normalize_result.ok
                                        ? ValidationResult::ResType_Info
                                        : ValidationResult::ResType_Error,
                                    bookpath, -1, -1, message);
    }

    if (normalize_result.before.pageKind ==
        BuiltinPlugins::BookLiveParagraphNormalizer::PageKind::AlreadyNormalized) {
        m_ValidationResultsView->LoadResults(results);
        ShowMessageOnStatusBar(tr("No BookLive paragraph changes needed."));
        return true;
    }
    if (!normalize_result.before.candidate) {
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(
            this, tr("Sigil-Enhanced"),
            tr("The current XHTML file is not a BookLive div-paragraph candidate. See Validation Results."));
        return false;
    }
    if (!normalize_result.ok) {
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("BookLive paragraph normalization failed safety checks. See Validation Results."));
        return false;
    }
    if (!normalize_result.changed) {
        m_ValidationResultsView->LoadResults(results);
        ShowMessageOnStatusBar(tr("No BookLive paragraph changes needed."));
        return true;
    }

    const QString review_note = normalize_result.before.safeToNormalize
        ? tr("This file is an auto-safe BookLive div-paragraph candidate.")
        : tr("This file requires manual review and is skipped by full-book normalization. "
             "Continue only if you inspected it.");
    const QMessageBox::StandardButton button_pressed = Utility::warning(
        this, tr("Sigil-Enhanced"),
        tr("Normalize BookLive div paragraphs in the current XHTML file?\n\n"
           "%1\n\n"
           "This converts only proven pseudo-paragraph div leaves into p elements in place. "
           "Layout wrappers, blank lines, source classes, inline styles, images, ruby, anchors, "
           "and links are preserved. A single nested visual block is represented by a block "
           "span without guessing whether it is a title, credit, or scene break. The result "
           "will be formatted once before writing.\n\nEstimated div-to-p conversions: %2")
            .arg(review_note)
            .arg(normalize_result.before.convertibleLeaves),
        QMessageBox::Ok | QMessageBox::Cancel);
    if (button_pressed != QMessageBox::Ok) {
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    QString text_to_write = normalize_result.text;
    ApplyBookLivePostFormat(resource, text_to_write, results, bookpath);
    FlowTab* flowtab = qobject_cast<FlowTab*>(tab);
    if (flowtab) {
        const int cursor_position = flowtab->GetCursorPosition();
        flowtab->ReplaceDocumentText(text_to_write);
        flowtab->ScrollToPosition(qMin(cursor_position, text_to_write.length()));
    } else {
        QWriteLocker locker(&resource->GetLock());
        resource->SetText(text_to_write);
        tab->ContentChangedExternally();
    }
    if (m_Book) {
        m_Book->SetModified();
    }
    results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1,
                                tr("BookLive paragraph normalization: current XHTML file was updated."));
    m_ValidationResultsView->LoadResults(results);
    ShowMessageOnStatusBar(tr("Current XHTML BookLive div paragraphs normalized."));
    return true;
}

bool MainWindow::NormalizeAllBookLiveParagraphs()
{
    SaveTabData();

    QList<ValidationResult> results;
    if (!m_Book || !m_Book->GetFolderKeeper()) {
        results << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                    tr("BookLive paragraph normalization: no EPUB is currently loaded."));
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    struct PlanEntry {
        QPointer<HTMLResource> resource;
        QString bookpath;
    };
    QList<PlanEntry> plan;
    int checked = 0;
    int manual_candidates = 0;
    int skipped = 0;
    int total_leaves = 0;
    int total_spacers = 0;
    int total_wrapped = 0;

    const auto book = m_Book;
    ParagraphBatch<BuiltinPlugins::BookLiveParagraphNormalizer> batch;
    if (!batch.prepare(this, book->GetFolderKeeper()->GetResourceTypeList<HTMLResource>(true), true)
        || m_Book != book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    for (int i = 0; i < batch.sources.size(); ++i) {
        ++checked;
        HTMLResource *resource = batch.sources.at(i).resource;
        const QString &bookpath = batch.sources.at(i).bookpath;
        const auto &analysis = batch.analyses.at(i);
        if (analysis.safeToNormalize) {
            plan << PlanEntry{resource, bookpath};
            total_leaves += analysis.convertibleLeaves;
            total_spacers += analysis.spacerBrLeaves;
            total_wrapped += analysis.wrappedBlockLeaves;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1,
                                        analysis.message);
        } else if (analysis.candidate) {
            manual_candidates++;
            results << ValidationResult(ValidationResult::ResType_Warn, bookpath, -1, -1,
                                        analysis.message);
        } else {
            skipped++;
            results << ValidationResult(ValidationResult::ResType_Info, bookpath, -1, -1,
                                        analysis.message);
        }
    }

    results << ValidationResult(
        ValidationResult::ResType_Info, QString(), -1, -1,
        tr("BookLive paragraph normalization dry-run completed. Checked %1 XHTML files, %2 files "
           "are auto-safe, %3 files require manual review, %4 files were skipped, and %5 div leaves "
           "will become p elements. All %6 blank-line leaves and %7 single nested visual blocks will "
           "be preserved.")
            .arg(checked)
            .arg(plan.count())
            .arg(manual_candidates)
            .arg(skipped)
            .arg(total_leaves)
            .arg(total_spacers)
            .arg(total_wrapped));
    if (plan.isEmpty()) {
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("No auto-safe BookLive div-paragraph files were found. See Validation Results."));
        return false;
    }

    const QMessageBox::StandardButton button_pressed = Utility::warning(
        this, tr("Sigil-Enhanced"),
        tr("Normalize BookLive div paragraphs in %1 auto-safe XHTML files?\n\n"
           "%2 files require manual review and will be skipped. %3 non-candidate files will be "
           "skipped.\n\nOnly proven pseudo-paragraph div leaves are changed to p elements. Layout "
           "wrappers, blank lines, all source classes and inline styles, images, ruby, anchors, and "
           "links remain in place. Every changed file is formatted once and checked before writing."
           "\n\nEstimated div-to-p conversions: %4\nBlank-line leaves preserved: %5\n"
           "Single nested visual blocks preserved: %6")
            .arg(plan.count())
            .arg(manual_candidates)
            .arg(skipped)
            .arg(total_leaves)
            .arg(total_spacers)
            .arg(total_wrapped),
        QMessageBox::Ok | QMessageBox::Cancel);
    if (button_pressed != QMessageBox::Ok) {
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    ShowMessageOnStatusBar(tr("Creating checkpoint before BookLive paragraph normalization..."));
    if (book != m_Book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    if (!RepoCommit()) {
        results << ValidationResult(
            ValidationResult::ResType_Error, QString(), -1, -1,
            tr("BookLive paragraph normalization cancelled: checkpoint failed. No XHTML files were changed."));
        m_ValidationResultsView->LoadResults(results);
        Utility::warning(this, tr("Sigil-Enhanced"),
                         tr("Checkpoint creation failed. BookLive paragraph normalization was cancelled."));
        return false;
    }
    results << ValidationResult(
        ValidationResult::ResType_Info, QString(), -1, -1,
        tr("BookLive paragraph normalization: checkpoint saved before batch changes. Use Checkpoints "
           "to restore; batch resource writes are not available in Code View undo."));

    if (book != m_Book || !ParagraphSourcesMatch(book->GetFolderKeeper(), batch.sources)) {
        ShowMessageOnStatusBar(QObject::tr("The task was cancelled or the book changed. No files were updated."));
        return false;
    }
    int changed = 0;
    int unchanged = 0;
    int failed = 0;
    ContentTab* current_tab = GetCurrentContentTab();
    Resource* current_resource = current_tab ? current_tab->GetLoadedResource() : nullptr;
    for (int i = 0; i < plan.size(); ++i) {
        const PlanEntry &entry = plan.at(i);
        HTMLResource *resource = entry.resource;
        if (!resource) return false;
        const auto &normalize_result = batch.outputs.at(i);
        foreach(const QString& message, normalize_result.messages) {
            results << ValidationResult(normalize_result.ok
                                            ? ValidationResult::ResType_Info
                                            : ValidationResult::ResType_Error,
                                        entry.bookpath, -1, -1, message);
        }
        if (!normalize_result.ok) {
            failed++;
            continue;
        }
        if (!normalize_result.changed) {
            unchanged++;
            results << ValidationResult(ValidationResult::ResType_Info, entry.bookpath, -1, -1,
                                        tr("BookLive paragraph normalization: no changes needed."));
            continue;
        }
        QString text_to_write = normalize_result.text;
        ApplyBookLivePostFormat(resource, text_to_write, results, entry.bookpath);
        {
            QWriteLocker locker(&resource->GetLock());
            resource->SetText(text_to_write);
        }
        if (current_resource == resource && current_tab) {
            current_tab->ContentChangedExternally();
        }
        changed++;
        results << ValidationResult(ValidationResult::ResType_Info, entry.bookpath, -1, -1,
                                    tr("BookLive paragraph normalization: XHTML file was updated."));
    }
    if (changed > 0 && m_Book) {
        m_Book->SetModified();
    }
    results << ValidationResult(
        failed > 0 ? ValidationResult::ResType_Warn : ValidationResult::ResType_Info,
        QString(), -1, -1,
        tr("BookLive paragraph normalization completed. Updated %1 files, left %2 unchanged, "
           "failed %3 files, skipped %4 manual-review candidates.")
            .arg(changed)
            .arg(unchanged)
            .arg(failed)
            .arg(manual_candidates));
    m_ValidationResultsView->LoadResults(results);
    ShowMessageOnStatusBar(changed > 0
        ? tr("BookLive paragraph normalization completed.")
        : tr("No BookLive paragraph files were changed."));
    return failed == 0;
}

bool MainWindow::AnalyzeCmoaParagraphs()
{
    return RunCmoaParagraphNormalization(false, true);
}

bool MainWindow::NormalizeCurrentCmoaParagraphs()
{
    return RunCmoaParagraphNormalization(true, false);
}

bool MainWindow::NormalizeAllCmoaParagraphs()
{
    return RunCmoaParagraphNormalization(false, false);
}

bool MainWindow::RunCmoaParagraphNormalization(bool prefer_current, bool analysis_only)
{
    if (!m_Book || !m_Book->GetFolderKeeper()) {
        Utility::warning(this, tr("Cmoa Paragraph Normalization"),
                         tr("No EPUB is currently loaded."));
        return false;
    }

    const auto book = m_Book;
    SaveTabData();
    ContentTab* current_tab = GetCurrentContentTab();
    HTMLResource* current_resource = current_tab
        ? qobject_cast<HTMLResource*>(current_tab->GetLoadedResource()) : nullptr;
    QList<HTMLResource*> selected_resources;
    if (m_BookBrowser) {
        for (Resource* selected : m_BookBrowser->AllSelectedResources()) {
            if (HTMLResource* html = qobject_cast<HTMLResource*>(selected)) {
                if (!selected_resources.contains(html)) {
                    selected_resources << html;
                }
            }
        }
    }

    DivParagraphNormalizationDialog::Scope initial_scope =
        DivParagraphNormalizationDialog::Scope::WholeBook;
    if (prefer_current && current_resource) {
        initial_scope = DivParagraphNormalizationDialog::Scope::CurrentFile;
    } else if (!selected_resources.isEmpty()) {
        initial_scope = DivParagraphNormalizationDialog::Scope::SelectedFiles;
    }
    SettingsStoreExtend settings;
    DivParagraphNormalizationDialog options_dialog(
        initial_scope, current_resource != nullptr, selected_resources.count(),
        LoadDivOptions(), settings.getDivParagraphFormatSource(), this);
    if (options_dialog.exec() != QDialog::Accepted) {
        return false;
    }
    const DivOptions options = options_dialog.NormalizerOptions();
    const bool format_source = options_dialog.FormatSource();
    SaveDivOptions(options, format_source);

    QList<HTMLResource*> targets;
    switch (options_dialog.SelectedScope()) {
    case DivParagraphNormalizationDialog::Scope::CurrentFile:
        if (current_resource) {
            targets << current_resource;
        }
        break;
    case DivParagraphNormalizationDialog::Scope::SelectedFiles:
        targets = selected_resources;
        break;
    case DivParagraphNormalizationDialog::Scope::WholeBook:
        targets = m_Book->GetFolderKeeper()->GetResourceTypeList<HTMLResource>(true);
        break;
    }
    if (targets.isEmpty()) {
        Utility::warning(this, tr("Cmoa Paragraph Normalization"),
                         tr("The selected scope contains no XHTML files."));
        return false;
    }

    QHash<QString, HTMLResource*> resources_by_path;
    for (HTMLResource* target : targets) {
        if (target) {
            resources_by_path.insert(QDir::cleanPath(target->GetRelativePath()), target);
        }
    }
    const QVector<DivPlan::Input> inputs = CaptureDivInputs(
        targets, CaptureCssTexts(m_Book.data()));
    // The preview, selection dialog and validation can each run an event loop.
    // Resolve by book path before reusing any captured raw pointer.
    const auto targetsMatch = [&] {
        if (book != m_Book) return false;
        for (const auto &input : inputs) {
            auto *current = book->GetFolderKeeper()->GetResourceByBookPathNoThrow(input.resourceId);
            auto *target = resources_by_path.value(input.resourceId);
            if (!target || current != target || target->GetText() != input.text) return false;
        }
        return true;
    };
    DivPlan::Result preview_plan = BuildCmoaPlanWithProgress(
        this, inputs, options, tr("Analyzing Cmoa paragraph structure..."));
    if (preview_plan.cancelled || !targetsMatch()) {
        ShowMessageOnStatusBar(tr("Cmoa paragraph analysis cancelled. No files were changed."));
        return false;
    }
    QList<ValidationResult> results;
    if (format_source && !FormatDivPlan(preview_plan, resources_by_path, results)) {
        Utility::warning(this, tr("Cmoa Paragraph Normalization"),
                         preview_plan.errors.join(QLatin1Char('\n')));
        return false;
    }
    AppendDivPlanResults(preview_plan, results);
    m_ValidationResultsView->LoadResults(results);

    const bool preview_only = analysis_only || preview_plan.applyFiles == 0 || !preview_plan.ok;
    DivParagraphNormalizationPreviewDialog preview(preview_plan, preview_only, this);
    const int preview_result = preview.exec();
    if (preview_only) {
        ShowMessageOnStatusBar(preview_plan.applyFiles > 0
            ? tr("Cmoa paragraph analysis completed. No files were changed.")
            : tr("No auto-safe Cmoa paragraph changes were found."));
        return preview_plan.ok;
    }
    if (preview_result != QDialog::Accepted || !targetsMatch()) {
        ShowMessageOnStatusBar(tr("Cmoa paragraph normalization cancelled. No files were changed."));
        return false;
    }

    const QSet<QString> selected_ids = preview.SelectedResourceIds();
    QList<HTMLResource*> selected_targets;
    for (HTMLResource* target : targets) {
        if (target && selected_ids.contains(QDir::cleanPath(target->GetRelativePath()))) {
            selected_targets << target;
        }
    }
    if (selected_targets.isEmpty()) {
        return false;
    }

    // A checked subset is regenerated as an independent plan.
    SaveTabData();
    const QVector<DivPlan::Input> selected_inputs = CaptureDivInputs(
        selected_targets, CaptureCssTexts(m_Book.data()));
    DivPlan::Result commit_plan = BuildCmoaPlanWithProgress(
        this, selected_inputs, options, tr("Validating selected Cmoa paragraph changes..."));
    if (commit_plan.cancelled || !targetsMatch()) {
        ShowMessageOnStatusBar(tr("Cmoa paragraph validation cancelled. No files were changed."));
        return false;
    }
    if (!commit_plan.ok || commit_plan.applyFiles != selected_targets.count()) {
        Utility::warning(
            this, tr("Cmoa Paragraph Normalization"),
            tr("The selected content changed or is no longer auto-safe. Re-run analysis. "
               "No files were changed."));
        return false;
    }
    if (format_source && !FormatDivPlan(commit_plan, resources_by_path, results)) {
        Utility::warning(this, tr("Cmoa Paragraph Normalization"),
                         commit_plan.errors.join(QLatin1Char('\n')));
        return false;
    }

    QHash<QString, TextResource*> text_resources;
    QStringList ordered_paths;
    for (HTMLResource* target : selected_targets) {
        const QString path = QDir::cleanPath(target->GetRelativePath());
        text_resources.insert(path, target);
        ordered_paths << path;
    }
    SearchBatchCoordinator::Snapshot snapshot;
    QString snapshot_error;
    if (!SearchBatchCoordinator::CaptureSnapshot(
            this, ordered_paths, text_resources, snapshot, &snapshot_error)) {
        Utility::warning(this, tr("Cmoa Paragraph Normalization"), snapshot_error);
        return false;
    }
    const QVector<DivPlan::Input> current_inputs = CaptureDivInputs(
        selected_targets, CaptureCssTexts(m_Book.data()));
    const QStringList conflicts = DivPlan::revisionConflicts(commit_plan, current_inputs);
    if (!conflicts.isEmpty()) {
        Utility::warning(
            this, tr("Cmoa Paragraph Normalization"),
            tr("Content changed after analysis. Re-run analysis. No files were changed.\n%1")
                .arg(conflicts.join(QLatin1Char('\n'))));
        return false;
    }

    SearchBatch::Result staged;
    staged.success = true;
    staged.replacementCount = commit_plan.conversionCount;
    for (const DivPlan::Entry& entry : commit_plan.entries) {
        if (entry.status != DivPlan::Status::Apply) {
            continue;
        }
        if (snapshot.originalTexts.value(entry.resourceId) != entry.source) {
            Utility::warning(
                this, tr("Cmoa Paragraph Normalization"),
                tr("%1 changed after analysis. No files were changed.").arg(entry.resourceId));
            return false;
        }
        staged.changedTexts.insert(entry.resourceId, entry.output);
    }
    const SearchBatch::Result committed = SearchBatchCoordinator::CommitStagedResult(
        this, text_resources, snapshot, staged, true);
    if (!committed.success) {
        Utility::warning(this, tr("Cmoa Paragraph Normalization"), committed.error);
        return false;
    }

    AppendDivPlanResults(commit_plan, results);
    results << ValidationResult(
        ValidationResult::ResType_Info, QString(), -1, -1,
        tr("Cmoa paragraph normalization applied atomically: %1 paragraph(s) in %2 file(s). "
           "A recovery checkpoint and per-resource undo steps were created.")
            .arg(commit_plan.conversionCount)
            .arg(commit_plan.applyFiles));
    m_ValidationResultsView->LoadResults(results);
    ShowMessageOnStatusBar(
        tr("Cmoa paragraph normalization applied: %1 changes in %2 files.")
            .arg(commit_plan.conversionCount)
            .arg(commit_plan.applyFiles));
    return true;
}

bool MainWindow::RunBookLiveCompatibilityAutomation()
{
    if (!m_Book || !m_Book->GetFolderKeeper()) {
        return false;
    }
    SaveTabData();
    const QList<HTMLResource*> targets =
        m_Book->GetFolderKeeper()->GetResourceTypeList<HTMLResource>(true);
    QHash<QString, HTMLResource*> html_resources;
    QHash<QString, TextResource*> text_resources;
    QStringList ordered_paths;
    for (HTMLResource* target : targets) {
        if (!target) {
            continue;
        }
        const QString path = QDir::cleanPath(target->GetRelativePath());
        html_resources.insert(path, target);
        text_resources.insert(path, target);
        ordered_paths << path;
    }

    const QVector<DivPlan::Input> inputs = CaptureDivInputs(
        targets, QHash<QString, QString>());
    const auto book = m_Book;
    const auto dispatch = BookTaskProgress::forWindow(this, QObject::tr("Analyzing paragraphs"));
    DivPlan::Result plan;
    if (!dispatch([&](const BuiltinPlugins::BookTask::Progress &progress) {
            plan = DivPlan::build(inputs, DivOptions::bookLiveCompatibility(), progress);
        }) || plan.cancelled || book != m_Book) return false;
    for (const auto &input : inputs) {
        auto *current = book->GetFolderKeeper()->GetResourceByBookPathNoThrow(input.resourceId);
        auto *target = html_resources.value(input.resourceId);
        if (!target || current != target || target->GetText() != input.text) return false;
    }
    QList<ValidationResult> results;
    AppendDivPlanResults(plan, results);
    if (!plan.ok || plan.applyFiles == 0) {
        m_ValidationResultsView->LoadResults(results);
        return plan.ok;
    }
    if (!FormatDivPlan(plan, html_resources, results)) {
        m_ValidationResultsView->LoadResults(results);
        return false;
    }

    SearchBatchCoordinator::Snapshot snapshot;
    QString error;
    if (!SearchBatchCoordinator::CaptureSnapshot(
            this, ordered_paths, text_resources, snapshot, &error)) {
        results << ValidationResult(ValidationResult::ResType_Error,
                                    QString(), -1, -1, error);
        m_ValidationResultsView->LoadResults(results);
        return false;
    }
    SearchBatch::Result staged;
    staged.success = true;
    staged.replacementCount = plan.conversionCount;
    for (const DivPlan::Entry& entry : plan.entries) {
        if (entry.status == DivPlan::Status::Apply) {
            staged.changedTexts.insert(entry.resourceId, entry.output);
        }
    }
    const SearchBatch::Result committed = SearchBatchCoordinator::CommitStagedResult(
        this, text_resources, snapshot, staged, true);
    if (!committed.success) {
        results << ValidationResult(ValidationResult::ResType_Error,
                                    QString(), -1, -1, committed.error);
    }
    m_ValidationResultsView->LoadResults(results);
    return committed.success;
}

bool MainWindow::AnalyzeVerticalLayout()
{
    SaveTabData();

    if (!m_Book || !m_Book->GetFolderKeeper()) {
        m_ValidationResultsView->LoadResults(QList<ValidationResult>()
            << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                tr("Vertical layout analysis: no EPUB is currently loaded.")));
        return false;
    }

    const auto book = m_Book;
    const auto dispatch = BookTaskProgress::forWindow(this, tr("Analyzing layout"));
    BuiltinPlugins::VerticalToHorizontalConverter converter(book.data(),
        [&](const BuiltinPlugins::BookTask::Work &work) {
            return book == m_Book && dispatch(work) && book == m_Book;
        });
    const BuiltinPlugins::VerticalToHorizontalConverter::Analysis analysis =
        converter.analyze(BuiltinPlugins::VerticalCssTransformer::Options());

    if (!analysis.ok) {
        ShowMessageOnStatusBar(analysis.reasons.join(QStringLiteral(" ")));
        return false;
    }
    QList<ValidationResult> results;
    results << ValidationResult(ValidationResult::ResType_Info, QString(), -1, -1,
                                tr("Vertical layout analysis: EPUB %1 / languages [%2] / page-progression %3 / "
                                   "writing mode %4 / profile %5 (%6%% confidence).")
                                    .arg(analysis.epubVersion.isEmpty() ? QStringLiteral("?") : analysis.epubVersion)
                                    .arg(analysis.languages.join(QStringLiteral(", ")))
                                    .arg(analysis.pageProgression)
                                    .arg(analysis.detectedWritingMode)
                                    .arg(analysis.profileName.isEmpty() ? tr("none") : analysis.profileName)
                                    .arg(qRound(analysis.profileConfidence * 100)));
    for (const BuiltinPlugins::VerticalToHorizontalConverter::FileAnalysis& file : analysis.files) {
        const ValidationResult::ResType type =
            (file.riskScore >= 50) ? ValidationResult::ResType_Warn : ValidationResult::ResType_Info;
        results << ValidationResult(type, file.bookpath, -1, -1,
                                    tr("kind %1 / risk %2 (%3) / %4")
                                        .arg(BuiltinPlugins::VerticalLayoutAnalyzer::pageKindName(file.kind))
                                        .arg(file.riskScore)
                                        .arg(BuiltinPlugins::VerticalLayoutAnalyzer::riskLevelName(file.riskScore))
                                        .arg(file.reasons.join(QStringLiteral("; "))));
    }
    results << ValidationResult(ValidationResult::ResType_Info, QString(), -1, -1,
                                tr("Vertical layout analysis completed: %1 vertical, %2 horizontal, %3 auto-safe, %4 review, %5 skipped.")
                                    .arg(analysis.verticalCount)
                                    .arg(analysis.horizontalCount)
                                    .arg(analysis.safeCount)
                                    .arg(analysis.reviewCount)
                                    .arg(analysis.skippedCount));
    m_ValidationResultsView->LoadResults(results);
    ShowMessageOnStatusBar(analysis.verticalCount > 0
                           ? tr("Vertical layout candidates found. See Validation Results.")
                           : tr("No vertical layout found; the book appears horizontal."));
    return true;
}

bool MainWindow::ConvertVerticalToHorizontal()
{
    return ConvertVerticalLayoutDirection(true);
}

bool MainWindow::ConvertHorizontalToVertical()
{
    return ConvertVerticalLayoutDirection(false);
}

bool MainWindow::ConvertVerticalLayoutDirection(bool to_horizontal)
{
    SaveTabData();

    if (!m_Book || !m_Book->GetFolderKeeper()) {
        m_ValidationResultsView->LoadResults(QList<ValidationResult>()
            << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                tr("Layout direction conversion: no EPUB is currently loaded.")));
        return false;
    }

    const QString op_name = to_horizontal
        ? tr("Convert Vertical to Horizontal") : tr("Convert Horizontal to Vertical");

    BuiltinPlugins::VerticalCssTransformer::Options options;
    options.direction = to_horizontal
        ? BuiltinPlugins::VerticalCssTransformer::ConversionDirection::VerticalToHorizontal
        : BuiltinPlugins::VerticalCssTransformer::ConversionDirection::HorizontalToVertical;

    const auto book = m_Book;
    const auto dispatch = BookTaskProgress::forWindow(this, tr("Analyzing layout"));
    BuiltinPlugins::VerticalToHorizontalConverter converter(book.data(),
        [&](const BuiltinPlugins::BookTask::Work &work) {
            return book == m_Book && dispatch(work) && book == m_Book;
        });
    const BuiltinPlugins::VerticalToHorizontalConverter::Analysis analysis = converter.analyze(options);

    if (!analysis.ok) {
        m_ValidationResultsView->LoadResults(QList<ValidationResult>()
            << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                tr("%1: EPUB layout analysis failed. No files were changed.").arg(op_name)));
        return false;
    }

    const bool already_target = to_horizontal
        ? (analysis.verticalCount == 0 && analysis.reviewCount == 0)
        : (analysis.horizontalCount == 0 && analysis.reviewCount == 0);
    if (already_target) {
        ShowMessageOnStatusBar(tr("%1: the book is already in the target direction.").arg(op_name));
        m_ValidationResultsView->LoadResults(QList<ValidationResult>()
            << ValidationResult(ValidationResult::ResType_Info, QString(), -1, -1,
                                tr("%1: the book is already in the target direction; no conversion needed.").arg(op_name)));
        return true;
    }
    if (analysis.fixedLayoutBook) {
        m_ValidationResultsView->LoadResults(QList<ValidationResult>()
            << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                tr("%1: the book is fixed-layout (pre-paginated) and cannot be auto-reflowed.").arg(op_name)));
        return false;
    }
    if (analysis.safeCount == 0) {
        m_ValidationResultsView->LoadResults(QList<ValidationResult>()
            << ValidationResult(ValidationResult::ResType_Warn, QString(), -1, -1,
                                tr("%1: no auto-safe pages were found. See Validation Results for review items.").arg(op_name)));
        return false;
    }

    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(tr("Sigil-Enhanced"));
    box.setText(tr("%1\n\n"
                   "EPUB %2 / languages [%3] / page-progression %4\n"
                   "Profile: %5 (%6%% confidence)\n"
                   "Vertical pages: %7, Horizontal pages: %8\n"
                   "Auto-safe: %9, Review: %10, Skipped: %11\n\n"
                   "A checkpoint will be created before batch changes.")
                    .arg(op_name)
                    .arg(analysis.epubVersion.isEmpty() ? QStringLiteral("?") : analysis.epubVersion)
                    .arg(analysis.languages.join(QStringLiteral(", ")))
                    .arg(analysis.pageProgression)
                    .arg(analysis.profileName.isEmpty() ? tr("none") : analysis.profileName)
                    .arg(qRound(analysis.profileConfidence * 100))
                    .arg(analysis.verticalCount)
                    .arg(analysis.horizontalCount)
                    .arg(analysis.safeCount)
                    .arg(analysis.reviewCount)
                    .arg(analysis.skippedCount));
    QCheckBox *structured_box = new QCheckBox(
        tr("Profile-aware structured conversion (switch .vrtl/.hltr where available)"), &box);
    structured_box->setEnabled(analysis.canSwitchHltr);
    if (!analysis.canSwitchHltr) {
        structured_box->setToolTip(
            tr("No verified .vrtl/.hltr profile was found; compatibility override will be used."));
    }
    box.setCheckBox(structured_box);
    box.addButton(QMessageBox::Ok);
    box.addButton(QMessageBox::Cancel);
    if (box.exec() != QMessageBox::Ok) {
        return false;
    }
    options.mode = structured_box->isChecked()
        ? BuiltinPlugins::VerticalCssTransformer::ConversionMode::ProfileAwareRewrite
        : BuiltinPlugins::VerticalCssTransformer::ConversionMode::CompatibilityOverride;

    // Run the exact selected mode through the full planning and invariant
    // pipeline before creating a checkpoint. This avoids empty checkpoints
    // (and UUID-only OPF edits) when XML/CSS/OPF preflight fails.
    options.dryRun = true;
    const BuiltinPlugins::VerticalToHorizontalConverter::Result preflight =
        converter.convert(options);
    if (!preflight.ok) {
        m_ValidationResultsView->LoadResults(preflight.validationResults);
        ShowMessageOnStatusBar(tr("%1 preflight failed. No files were changed.").arg(op_name));
        return false;
    }
    if (preflight.changedBookPaths.isEmpty()) {
        m_ValidationResultsView->LoadResults(preflight.validationResults);
        ShowMessageOnStatusBar(tr("%1 produced no changes.").arg(op_name));
        return true;
    }

    // 使用隔离式恢复 Checkpoint，避免保存/规范化资源时清空各文本资源的撤销栈。
    ShowMessageOnStatusBar(tr("Creating checkpoint before %1...").arg(op_name));
    if (!CreateRecoveryCheckpoint()) {
        m_ValidationResultsView->LoadResults(QList<ValidationResult>()
            << ValidationResult(ValidationResult::ResType_Error, QString(), -1, -1,
                                tr("%1: checkpoint creation failed. No files were changed.").arg(op_name)));
        return false;
    }

    options.dryRun = false;
    const BuiltinPlugins::VerticalToHorizontalConverter::Result result = converter.convert(options);
    if (!result.ok) {
        m_ValidationResultsView->LoadResults(result.validationResults);
        return false;
    }

    if (result.modified) {
        if (m_BookBrowser) {
            m_BookBrowser->Refresh();
        }
        ShowMessageOnStatusBar(tr("%1 completed. See Validation Results. A checkpoint was created before batch changes.").arg(op_name));
    } else {
        ShowMessageOnStatusBar(tr("%1 produced no changes.").arg(op_name));
    }
    m_ValidationResultsView->LoadResults(result.validationResults);
    return true;
}

//modified: insertFileToEditor
void MainWindow::InsertFileFromBookBrowser()
{
    Resource* res = m_BookBrowser->GetCurrentResource();

    ContentTab* tab = GetCurrentContentTab();
    if (!res || !tab) {
        QMessageBox::warning(this, tr("Sigil"), tr("You cannot insert a file at this position."));
        return;
    }

    Resource* tab_res = tab->GetLoadedResource();
    ResourceInsertion::Context context;
    if (!ResourceInsertion::ContextFromTargetResource(tab_res, context) ||
        !ResourceInsertion::CanInsertResource(res, context)) {
        QMessageBox::warning(this, tr("Sigil"), tr("You cannot insert a file at this position."));
        return;
    }

    QString insert_text = ResourceInsertion::TextForResource(res, tab_res, context);
    if (insert_text.isEmpty()) {
        QMessageBox::warning(this, tr("Sigil"), tr("You cannot insert a file at this position."));
        return;
    }

    if (context == ResourceInsertion::Context::CSS) {
        CSSTab* csstab = qobject_cast<CSSTab*>(tab);
        if (csstab) {
            csstab->InsertFile(insert_text);
            return;
        }
    } else {
        FlowTab* flowtab = qobject_cast<FlowTab*>(tab);
        if (flowtab && flowtab->InsertFileEnabled()) {
            flowtab->InsertFile(insert_text);
            return;
        }
    }

    QMessageBox::warning(this, tr("Sigil"), tr("You cannot insert a file at this position."));
}

//modified: Add Lables On Multiple Lines
void MainWindow::ApplyHeadingStyleToTab_Plus(QAction* act)
{
    FlowTab* flow_tab = GetCurrentFlowTab();

    QString heading_type;
    QString name = act->objectName();
    if (name == "actionHeadingNormal") {
        heading_type = "Normal";
    }
    else if (name == "actionHeadingDivision") {
        heading_type = "Division";
    }
    else {
        heading_type = name[name.length() - 1];
    }

    if (flow_tab) {
        flow_tab->HeadingStylePlus(heading_type, m_preserveHeadingAttributes);
    }
}

//modified: FindReplacePlus
MainWindow::FindReplaceMode MainWindow::GetFindReplaceMode()
{
    return m_findReplaceMode;
}

//modified: FindReplacePlus
QList<SearchEditorModelPlus::searchEntry*> MainWindow::SearchEditorGetCurrentEntriesPlus()
{
    return m_SearchEditorPlus->GetCurrentEntries();
}

//modified: FindReplacePlus
void MainWindow::SearchEditorRecordEntryAsCompletedPlus(SearchEditorModelPlus::searchEntry* entry)
{
    m_SearchEditorPlus->RecordEntryAsCompleted(entry);
}

//modified: FindReplacePlus
void MainWindow::changeFindReplaceMode()
{
    m_findReplaceMode = m_findReplaceMode == EnhancedMode ? OriginalMode : EnhancedMode;

    if (m_findReplaceMode == FindReplaceMode::EnhancedMode) {
        bool isShowed = m_FindReplace->isVisible();
        m_FindReplace->HideFindReplace();
        if (isShowed)
            m_FindReplacePlus->show();
        delete m_SearchEditor;
        m_SearchEditor = nullptr;
        m_SearchEditorPlus = new SearchEditorPlus(this);
        ConnectSignalsToSearchEditor();
        ConnectSignalsToFindReplace();
    }
    else if (m_findReplaceMode == FindReplaceMode::OriginalMode) {
        bool isShowed = m_FindReplacePlus->isVisible();
        m_FindReplacePlus->HideFindReplace();
        if (isShowed)
            m_FindReplace->show();
        delete m_SearchEditorPlus;
        m_SearchEditorPlus = nullptr;
        m_SearchEditor = new SearchEditor(this);
        ConnectSignalsToSearchEditor();
        ConnectSignalsToFindReplace();
    }
}

//modified: SavedSearchPlus
void MainWindow::SearchEditorDialogPlus(SearchEditorModelPlus::searchEntry* search_entry)
{
    // non-modal dialog
    m_SearchEditorPlus->show();
    m_SearchEditorPlus->raise();
    m_SearchEditorPlus->activateWindow();

    if (search_entry) {
        m_SearchEditorPlus->AddEntry(search_entry->is_group, search_entry, false);
    }
}

void MainWindow::ConnectSignalsToSearchEditor()
{
    QObject* findReplace;
    QObject* searchEditor;
    if (m_findReplaceMode == FindReplaceMode::EnhancedMode) {
        findReplace = qobject_cast<QObject*>(m_FindReplacePlus);
        searchEditor = qobject_cast<QObject*>(m_SearchEditorPlus);
        connect(findReplace,SIGNAL(AskWhyGetEmptyEntries()), m_SearchEditorPlus,SLOT(WhyEntriesEmpty()));
        disconnect(ui.actionSearchEditor, SIGNAL(triggered()), this, SLOT(SearchEditorDialog()));
        connect(ui.actionSearchEditor, SIGNAL(triggered()), this, SLOT(SearchEditorDialogPlus()));
        connect(m_SearchEditorPlus, SIGNAL(LoadSelectedSearchRequest(SearchEditorModelPlus::searchEntry*)),
                m_FindReplacePlus, SLOT(LoadSearch(SearchEditorModelPlus::searchEntry*)));
    } else {
        findReplace = qobject_cast<QObject*>(m_FindReplace);
        searchEditor = qobject_cast<QObject*>(m_SearchEditor);
        connect(m_SearchEditor, SIGNAL(CountsReportCountRequest(SearchEditorModel::searchEntry*, int&)),
                findReplace, SLOT(CountsReportCount(SearchEditorModel::searchEntry*, int&)));
        disconnect(ui.actionSearchEditor, SIGNAL(triggered()), this, SLOT(SearchEditorDialogPlus()));
        connect(ui.actionSearchEditor, SIGNAL(triggered()), this, SLOT(SearchEditorDialog()));
        connect(m_SearchEditor, SIGNAL(LoadSelectedSearchRequest(SearchEditorModel::searchEntry*)),
                m_FindReplace, SLOT(LoadSearch(SearchEditorModel::searchEntry*)));
    }
    connect(findReplace, SIGNAL(ShowMessageRequest(const QString&)), searchEditor, SLOT(ShowMessage(const QString&)));
    connect(searchEditor, SIGNAL(ShowStatusMessageRequest(const QString&)), this, SLOT(ShowMessageOnStatusBar(const QString&)));
    connect(searchEditor, SIGNAL(FindSelectedSearchRequest()), findReplace, SLOT(FindSearch()));
    connect(searchEditor, SIGNAL(ReplaceCurrentSelectedSearchRequest()), findReplace, SLOT(ReplaceCurrentSearch()));
    connect(searchEditor, SIGNAL(ReplaceSelectedSearchRequest()), findReplace, SLOT(ReplaceSearch()));
    connect(searchEditor, SIGNAL(CountAllSelectedSearchRequest()), findReplace, SLOT(CountAllSearch()));
    connect(searchEditor, SIGNAL(ReplaceAllSelectedSearchRequest()), findReplace, SLOT(ReplaceAllSearch()));
    connect(searchEditor, SIGNAL(RestartSearch()), findReplace, SLOT(RestartClicked()));

}

void MainWindow::ConnectSignalsToFindReplace()
{
    QObject* findReplace;
    QObject* hiddenFindReplace;
    if (m_findReplaceMode == FindReplaceMode::EnhancedMode) {
        findReplace = qobject_cast<QObject*>(m_FindReplacePlus);
        hiddenFindReplace = qobject_cast<QObject*>(m_FindReplace);
        connect(this, SIGNAL(UpdateSearchStateRequest()), m_FindReplacePlus, SLOT(DoRestart()));
        connect(m_FindReplacePlus, SIGNAL(OpenSearchEditorRequest(SearchEditorModelPlus::searchEntry*)),
                this, SLOT(SearchEditorDialogPlus(SearchEditorModelPlus::searchEntry*)));
        disconnect(m_FindReplace, SIGNAL(OpenSearchEditorRequest(SearchEditorModel::searchEntry*)),
                this, SLOT(SearchEditorDialog(SearchEditorModel::searchEntry*)));
    }
    else {
        findReplace = qobject_cast<QObject*>(m_FindReplace);
        hiddenFindReplace = qobject_cast<QObject*>(m_FindReplacePlus);
        disconnect(this, SIGNAL(UpdateSearchStateRequest()), m_FindReplacePlus, SLOT(DoRestart()));
        disconnect(m_FindReplacePlus, SIGNAL(OpenSearchEditorRequest(SearchEditorModelPlus::searchEntry*)),
                   this, SLOT(SearchEditorDialogPlus(SearchEditorModelPlus::searchEntry*)));
        connect(m_FindReplace, SIGNAL(OpenSearchEditorRequest(SearchEditorModel::searchEntry*)),
                   this, SLOT(SearchEditorDialog(SearchEditorModel::searchEntry*)));
    }

    disconnect(ui.actionFind, SIGNAL(triggered()), this, SLOT(Find()));
    disconnect(ui.actionFindNext, SIGNAL(triggered()), hiddenFindReplace, SLOT(DoFindNext()));
    disconnect(ui.actionFindPrevious, SIGNAL(triggered()), hiddenFindReplace, SLOT(DoFindPrevious()));
    disconnect(ui.actionRestartSearch, SIGNAL(triggered()), hiddenFindReplace, SLOT(RestartClicked()));
    disconnect(ui.actionReplaceNext, SIGNAL(triggered()), hiddenFindReplace, SLOT(DoReplaceNext()));
    disconnect(ui.actionReplacePrevious, SIGNAL(triggered()), hiddenFindReplace, SLOT(DoReplacePrevious()));
    disconnect(ui.actionReplaceCurrent, SIGNAL(triggered()), hiddenFindReplace, SLOT(ReplaceCurrent()));
    disconnect(ui.actionReplaceAll, SIGNAL(triggered()), hiddenFindReplace, SLOT(ReplaceAll()));
    disconnect(ui.actionCount, SIGNAL(triggered()), hiddenFindReplace, SLOT(Count()));
    disconnect(ui.actionDryRun, SIGNAL(triggered()), hiddenFindReplace, SLOT(PerformDryRunReplace()));
    disconnect(ui.actionFilterReplaceAll, SIGNAL(triggered()), hiddenFindReplace, SLOT(ChooseReplacements()));
    disconnect(ui.actionFindNextInFile, SIGNAL(triggered()), hiddenFindReplace, SLOT(FindNextInFile()));
    disconnect(ui.actionReplaceNextInFile, SIGNAL(triggered()), hiddenFindReplace, SLOT(ReplaceNextInFile()));
    disconnect(ui.actionReplaceAllInFile, SIGNAL(triggered()), hiddenFindReplace, SLOT(ReplaceAllInFile()));
    disconnect(ui.actionCountInFile, SIGNAL(triggered()), hiddenFindReplace, SLOT(CountInFile()));
    disconnect(hiddenFindReplace, SIGNAL(FROpenFileRequest(QString, int, int)), this, SLOT(OpenFile(QString, int, int)));
    disconnect(hiddenFindReplace, SIGNAL(ClipboardSaveRequest()), m_ClipboardHistorySelector, SLOT(SaveClipboardState()));
    disconnect(hiddenFindReplace, SIGNAL(ClipboardRestoreRequest()), m_ClipboardHistorySelector, SLOT(RestoreClipboardState()));

    connect(ui.actionFind, SIGNAL(triggered()), this, SLOT(Find()));
    connect(ui.actionFindNext, SIGNAL(triggered()), findReplace, SLOT(DoFindNext()));
    connect(ui.actionFindPrevious, SIGNAL(triggered()), findReplace, SLOT(DoFindPrevious()));
    connect(ui.actionRestartSearch, SIGNAL(triggered()), findReplace, SLOT(RestartClicked()), Qt::UniqueConnection);
    connect(ui.actionReplaceNext, SIGNAL(triggered()), findReplace, SLOT(DoReplaceNext()));
    connect(ui.actionReplacePrevious, SIGNAL(triggered()), findReplace, SLOT(DoReplacePrevious()));
    connect(ui.actionReplaceCurrent, SIGNAL(triggered()), findReplace, SLOT(ReplaceCurrent()));
    connect(ui.actionReplaceAll, SIGNAL(triggered()), findReplace, SLOT(ReplaceAll()));
    connect(ui.actionCount, SIGNAL(triggered()), findReplace, SLOT(Count()));
    connect(ui.actionDryRun, SIGNAL(triggered()), findReplace, SLOT(PerformDryRunReplace()));
    connect(ui.actionFilterReplaceAll, SIGNAL(triggered()), findReplace, SLOT(ChooseReplacements()));
    connect(ui.actionFindNextInFile, SIGNAL(triggered()), findReplace, SLOT(FindNextInFile()));
    connect(ui.actionReplaceNextInFile, SIGNAL(triggered()), findReplace, SLOT(ReplaceNextInFile()));
    connect(ui.actionReplaceAllInFile, SIGNAL(triggered()), findReplace, SLOT(ReplaceAllInFile()));
    connect(ui.actionCountInFile, SIGNAL(triggered()), findReplace, SLOT(CountInFile()));
    connect(findReplace, SIGNAL(FROpenFileRequest(QString, int, int)), this, SLOT(OpenFile(QString, int, int)));
    connect(findReplace, SIGNAL(ClipboardSaveRequest()), m_ClipboardHistorySelector, SLOT(SaveClipboardState()));
    connect(findReplace, SIGNAL(ClipboardRestoreRequest()), m_ClipboardHistorySelector, SLOT(RestoreClipboardState()));
}
