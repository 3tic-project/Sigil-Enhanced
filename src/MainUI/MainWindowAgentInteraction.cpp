/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#include "MainUI/MainWindow.h"

#include "Agent/Core/AgentController.h"
#include "Agent/Execution/SigilBookWorkspace.h"
#include "Agent/UI/AgentDock.h"
#include "BookManipulation/Book.h"
#include "BookManipulation/FolderKeeper.h"
#include "MainUI/BookBrowser.h"
#include "ResourceObjects/Resource.h"
#include "Tabs/FlowTab.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QTextDocumentFragment>

namespace {

constexpr int MaxSampleUnits = 4096;

bool isBoundary(const QString &text, qsizetype offset)
{
    return offset >= 0 && offset <= text.size()
        && (offset == text.size() || !text.at(offset).isLowSurrogate());
}

QString textDigest(const QString &text)
{
    return QStringLiteral("sha256:") + QString::fromLatin1(
        QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex());
}

} // namespace

void MainWindow::AgentSampleRequested(const QString &requestId, const QString &label)
{
    if (!m_AgentController || !m_AgentWorkspace || !m_AgentDock) return;
    const auto request = m_AgentController->runner()->pendingInteraction();
    if (request.value("request_id") != requestId || request.value("kind") != QLatin1String("text_ranges")
        || request.value("book_session_id") != m_AgentWorkspace->bookSessionId()) return;

    // FlowTab selection indices come from the Code View QTextCursor.
    auto *tab = qobject_cast<FlowTab *>(GetCurrentContentTab());
    Resource *resource = tab ? tab->GetLoadedResource() : nullptr;
    if (!resource || tab->GetResourceWasDeleted()) {
        m_AgentDock->setInteractionHint(requestId, tr("Select XHTML in the current Code View tab."));
        return;
    }
    const int start = tab->GetSelectionStart();
    const int end = tab->GetSelectionEnd();
    const QString id = resource->GetIdentifier();
    const QString text = m_AgentWorkspace->resourceText(id);
    if (end <= start || !isBoundary(text, start) || !isBoundary(text, end)) {
        m_AgentDock->setInteractionHint(requestId, tr("Select a nonempty text range in Code View."));
        return;
    }
    if (end - start > MaxSampleUnits) {
        m_AgentDock->setInteractionHint(requestId, tr("Choose a smaller sample (up to %1 UTF-16 units).").arg(MaxSampleUnits));
        return;
    }
    const QString raw = text.mid(start, end - start);
    const QString visible = QTextDocumentFragment::fromHtml(raw).toPlainText();
    qsizetype previewEnd = qMin<qsizetype>(256, visible.size());
    if (!isBoundary(visible, previewEnd)) --previewEnd;
    m_AgentDock->recordInteractionSample(requestId, {
        {"kind", "text_range"}, {"resource_id", id}, {"book_path", resource->GetRelativePath()},
        {"start_utf16", start}, {"end_utf16", end}, {"text_digest", textDigest(raw)},
        {"resource_revision", static_cast<qint64>(m_AgentWorkspace->resourceRevision(id))},
        {"book_revision", static_cast<qint64>(m_AgentWorkspace->revision())},
        {"label", label}, {"raw_xhtml", raw},
        {"visible_text_preview", visible.left(previewEnd)},
        {"visible_text_truncated", previewEnd < visible.size()}
    });
}

void MainWindow::AgentInteractionSubmitted(const QString &requestId, const QJsonObject &response)
{
    using SigilAgent::ToolResult;
    if (!m_AgentDock || !m_AgentController || !m_AgentWorkspace) return;
    const QJsonObject request = m_AgentController->runner()->pendingInteraction();
    if (request.value("request_id") != requestId) return;
    const auto resolve = [&](const ToolResult &result) {
        m_AgentController->resolveInteraction(requestId, result);
        FinishAgentUiAction();
    };
    if (response.value("cancelled").toBool()) {
        resolve(ToolResult::failure(QStringLiteral("INTERACTION_CANCELLED"),
                                    QStringLiteral("The user cancelled this request.")));
        return;
    }
    if (request.value("book_session_id") != m_AgentWorkspace->bookSessionId()) {
        resolve(ToolResult::failure(QStringLiteral("TARGET_CLOSED"), QStringLiteral("The open book changed.")));
        return;
    }
    const auto hint = [&](const QString &message) { m_AgentDock->setInteractionHint(requestId, message); };
    const QString kind = request.value("kind").toString();
    ToolResult result = ToolResult::success({{"kind", kind}});
    if (kind == QLatin1String("input")) {
        const QString answer = response.value("answer").toString().trimmed();
        const auto choices = request.value("choices").toArray();
        if (answer.isEmpty() || answer.size() > 1024 || (!choices.isEmpty() && !choices.contains(answer))) {
            hint(tr("Enter an answer or cancel the request."));
            return;
        }
        result.data.insert("answer", answer);
    } else if (kind == QLatin1String("text_ranges")) {
        const QJsonArray items = response.value("items").toArray();
        if (items.size() < request.value("min_items").toInt() || items.size() > request.value("max_items").toInt()) {
            hint(tr("Add the requested number of samples."));
            return;
        }
        for (const QJsonValue &value : items) {
            const QJsonObject sample = value.toObject();
            const QString id = sample.value("resource_id").toString();
            const Resource *resource = m_Book->GetFolderKeeper()->GetResourceByIdentifier(id);
            const quint64 revision = m_AgentWorkspace->resourceRevision(id);
            if (!resource || resource->GetRelativePath() != sample.value("book_path").toString()
                || revision != static_cast<quint64>(sample.value("resource_revision").toInteger())) {
                hint(tr("A sampled resource changed. Remove that sample and select it again."));
                return;
            }
            const int start = sample.value("start_utf16").toInt(-1);
            const int end = sample.value("end_utf16").toInt(-1);
            const QString current = m_AgentWorkspace->resourceText(id);
            if (end <= start || !isBoundary(current, start) || !isBoundary(current, end)
                || current.mid(start, end - start) != sample.value("raw_xhtml").toString()) {
                hint(tr("A sampled range changed. Remove that sample and select it again."));
                return;
            }
        }
        result.interactionItems = items;
    } else if (kind == QLatin1String("book_files")) {
        const auto rows = m_BookBrowser->AgentSelectedResources();
        const int minimum = request.value("min_items").toInt();
        const int maximum = request.value("max_items").toInt();
        if (rows.size() < minimum || rows.size() > maximum) {
            hint(tr("Choose %1–%2 resources in Book Browser. The current selection contains %3.")
                     .arg(minimum).arg(maximum).arg(rows.size()));
            return;
        }
        for (const auto &row : rows) {
            Resource *resource = row.first;
            const QString id = resource->GetIdentifier();
            QJsonObject item{
                {"kind", "book_file"}, {"resource_id", id},
                {"book_path", resource->GetRelativePath()}, {"media_type", resource->GetMediaType()},
                {"book_revision", static_cast<qint64>(m_AgentWorkspace->revision())}
            };
            if (!row.second.isEmpty()) item.insert("logical_group", row.second);
            result.interactionItems.append(item);
        }
    } else if (kind == QLatin1String("paths")) {
        const auto paths = response.value("paths").toArray();
        const QString mode = request.value("mode").toString();
        if (paths.isEmpty() || paths.size() > (mode == QLatin1String("files") ? 16 : 1)) {
            hint(tr("Choose a path or select up to 16 input files."));
            return;
        }
        for (const QJsonValue &path : paths) {
            const QFileInfo info(path.toString());
            const bool valid = info.isAbsolute() && (mode == QLatin1String("directory") ? info.isDir()
                : mode == QLatin1String("save_file") ? (!info.exists() || info.isFile()) : info.isFile());
            if (!valid) {
                hint(tr("One of the paths is unavailable. Choose the paths again."));
                return;
            }
            QJsonObject item{
                {"kind", mode == QLatin1String("directory") ? "directory" : "file"},
                {"path", info.absoluteFilePath()}, {"name", info.fileName()}, {"exists", info.exists()}
            };
            if (info.exists()) {
                if (info.isFile()) item.insert("size", info.size());
                item.insert("modified_utc", info.lastModified().toUTC().toString(Qt::ISODateWithMs));
            }
            result.interactionItems.append(item);
        }
    }
    resolve(result);
}
