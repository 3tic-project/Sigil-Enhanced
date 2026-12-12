#include "MainUI/ValidationResultsView.h"

#include <exception>

#include <QScopeGuard>

#include "BookManipulation/Book.h"
#include "BookManipulation/FolderKeeper.h"
#include "BookManipulation/XhtmlDoc.h"
#include "BuiltinPlugins/EpubStructureNormalizer.h"
#include "MainUI/BookBrowser.h"
#include "MainUI/BookTaskProgress.h"
#include "Misc/Utility.h"
#include "ResourceObjects/Resource.h"

//------------------------modified: well formed check----------------

void ValidationResultsView::ValidateCurrentBook()
{
    ClearResults();
    QList<ValidationResult> results;
    QString savingPath;
    {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const auto restoreCursor = qScopeGuard([] { QApplication::restoreOverrideCursor(); });
        try {
            // Save open documents on the GUI thread so a queued cache update
            // cannot overwrite the OPF repair.
            {
                FolderKeeper *keeper = m_Book->GetFolderKeeper();
                keeper->SuspendWatchingResources();
                const auto resumeWatching = qScopeGuard([keeper] { keeper->ResumeWatchingResources(); });
                for (Resource *resource : keeper->GetResourceList()) {
                    if (!resource) continue;
                    savingPath = resource->GetRelativePath();
                    resource->SaveToDisk(true);
                }
            }
            savingPath.clear();
            results = validateXhtml();
            results += correctOPF();
        } catch (const std::exception &error) {
            results.append(ValidationResult(ValidationResult::ResType_Error, savingPath, -1, -1,
                                            QString::fromUtf8(error.what())));
        }
    }
    DisplayResults(results);
    show();
    raise();
}
//-------------------------------------------------------------------

//------------------------modified: validateXhtml--------------------------
QList<ValidationResult> ValidationResultsView::validateXhtml()
{
    QList<ValidationResult> results;
    QList<Resource*> resources = m_Book->GetFolderKeeper()->GetResourceList();
    foreach(Resource * resource, resources) {
        if (resource->Type() == Resource::HTMLResourceType) {
            QString bookpath = resource->GetRelativePath();
            try {
                QString source = Utility::ReadUnicodeTextFile(resource->GetFullPath());
                XhtmlDoc::WellFormedError error = XhtmlDoc::WellFormedErrorForSource(source);
                if (error.line != -1) {
                    results.append(ValidationResult(ValidationResult::ResType_Error, bookpath,
                                                    error.line, error.column, error.message));
                }
            } catch (const std::exception &error) {
                results.append(ValidationResult(ValidationResult::ResType_Error, bookpath, -1, -1,
                                                QString::fromUtf8(error.what())));
            }
        }
    }
    return results;
}
//-------------------------------------------------------------------------

//------------------------modified: correctOPF-------------------------
void ValidationResultsView::SetBookBrowser(BookBrowser* bookbrowser)
{
    m_BookBrowser = bookbrowser;
    ClearResults();
}
//---------------------------------------------------------------------

//----------------------------------------------------modified: correctOPF-------------------------------------------------
QList<ValidationResult> ValidationResultsView::correctOPF()
{
    const auto book = m_Book;
    const auto dispatch = BookTaskProgress::forWindow(this, tr("Checking the OPF manifest"));
    BuiltinPlugins::EpubStructureNormalizer normalizer(book.data(),
        [&](const BuiltinPlugins::BookTask::Work &work) {
            return book == m_Book && dispatch(work) && book == m_Book;
        });
    BuiltinPlugins::EpubStructureNormalizer::Result result = normalizer.normalizeOpfManifest();

    if (result.bookBrowserRefreshRequired && m_BookBrowser) {
        m_BookBrowser->Refresh();
    }
    if (result.modified) {
        m_Book->SetModified(true);
    }

    return result.validationResults;
}
//-------------------------------------------------------------------------------------------------------------------------
