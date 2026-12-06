#include "EmbedPython/EmbeddedPython.h"

#include <QDeadlineTimer>
#include <QFileDialog>
#include <QItemSelectionModel>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QResource>
#include <QThread>
#include <QTreeView>
#include <QWebEngineUrlScheme>

#include "Agent/Persistence/AgentSettings.h"
#include "Agent/UI/AgentDock.h"
#include "BookManipulation/Book.h"
#include "BookManipulation/FolderKeeper.h"
#include "MainUI/BookBrowser.h"
#include "MainUI/MainApplication.h"
#include "MainUI/MainWindow.h"
#include "ResourceObjects/TextResource.h"
#include "Tabs/FlowTab.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace SigilAgent;

namespace {

void require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

template<typename Predicate>
bool waitFor(Predicate done)
{
    const QDeadlineTimer deadline(5000);
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (done()) return true;
        QThread::msleep(2);
    } while (!deadline.hasExpired());
    return false;
}

void select(FlowTab *tab, const QString &text)
{
    require(tab, "The fixture did not open in Code View");
    const int offset = tab->GetText().indexOf(text);
    require(offset >= 0 && tab->SetSelectionRange(offset, offset + text.size()), "Could not select fixture range");
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);
    QWebEngineUrlScheme scheme("sigil");
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Path);
    scheme.setFlags(QWebEngineUrlScheme::SecureScheme | QWebEngineUrlScheme::LocalScheme
                    | QWebEngineUrlScheme::LocalAccessAllowed
                    | QWebEngineUrlScheme::ContentSecurityPolicyIgnored
                    | QWebEngineUrlScheme::FetchApiAllowed);
    QWebEngineUrlScheme::registerScheme(scheme);
    MainApplication app(argc, argv);
    QResource::registerResource(QCoreApplication::applicationDirPath() + "/../Resources/main.rcc");
    try {
        require(argc == 3, "Expected a source root and a disposable EPUB fixture");
        AgentSettings settings;
        settings.setProvider(QStringLiteral("custom"));
        settings.setBaseUrl(qEnvironmentVariable("SIGIL_INTERACTION_TEST_ENDPOINT"));
        settings.setModel(QStringLiteral("interaction-test"));
        settings.setApiKey(QStringLiteral("fixture-token"));
        settings.setModelSupportsTools(true);
        settings.setThinkingEnabled(false);

        const QString input = QString::fromLocal8Bit(argv[2]);
        MainWindow window(input);
        window.show();
        auto *dock = window.findChild<AgentDock *>(QStringLiteral("agentDock"));
        require(dock, "No Agent dock in the native window");
        dock->show();
        dock->raise();
        QList<AgentEvent> events;
        QObject::connect(dock, &AgentDock::eventObserved, &window,
                         [&events](const AgentEvent &event) { events.append(event); });
        const auto prompt = [&](const QString &text) {
            dock->sendRequested(text, {QStringLiteral("book")});
            QWidget *card = nullptr;
            const bool visible = waitFor([&]() {
                card = dock->findChild<QWidget *>(QStringLiteral("agentInteractionCard"));
                return card && card->isVisible();
            });
            if (!visible) {
                for (const auto &event : events) {
                    std::cerr << eventTypeName(event.type).toStdString() << ' '
                              << QJsonDocument(event.payload).toJson(QJsonDocument::Compact).constData() << '\n';
                }
            }
            require(visible, "Model did not open a nonmodal interaction card");
            return card;
        };
        const auto completedCount = [&events]() {
            return std::count_if(events.cbegin(), events.cend(), [](const AgentEvent &event) {
                return event.type == AgentEventType::AssistantMessage && event.payload.value("is_final").toBool();
            });
        };
        const auto requestCount = [&events]() {
            return std::count_if(events.cbegin(), events.cend(), [](const AgentEvent &event) {
                return event.type == AgentEventType::ModelRequestStarted;
            });
        };
        auto *book = window.GetCurrentBook()->GetFolderKeeper();
        auto *chapter = qobject_cast<TextResource *>(book->GetResourceByBookPathNoThrow("OEBPS/a.xhtml"));
        auto *nav = book->GetResourceByBookPathNoThrow("OEBPS/nav.xhtml");
        require(chapter && nav, "Missing fixture resources");
        window.OpenResourceAndWaitUntilLoaded(chapter);
        auto *chapterTab = qobject_cast<FlowTab *>(window.GetCurrentContentTab());
        const QString original = chapter->GetText();
        QString edited = original;
        edited.replace(QStringLiteral("Original paragraph"), QStringLiteral("𠮷 &amp; confirmed"));
        chapter->SetText(edited);
        QWidget *card = prompt(QStringLiteral("Collect two XHTML samples"));
        require(requestCount() == 1, "The provider was called again during the wait");
        auto *add = card->findChild<QPushButton *>(QStringLiteral("agentInteractionAdd"));
        auto *confirm = card->findChild<QPushButton *>(QStringLiteral("agentInteractionConfirm"));
        auto *list = card->findChild<QListWidget *>(QStringLiteral("agentInteractionSamples"));
        require(add && confirm && list && !confirm->isEnabled(), "Sample count is not enforced");
        select(chapterTab, QStringLiteral("𠮷 &amp; confirmed"));
        add->click();
        window.OpenResourceAndWaitUntilLoaded(nav);
        select(qobject_cast<FlowTab *>(window.GetCurrentContentTab()), QStringLiteral("Contents"));
        add->click();
        require(list->count() == 2 && confirm->isEnabled(), "Could not collect two cross-resource ranges");
        chapter->SetText(original);
        confirm->click();
        auto *status = card->findChild<QLabel *>(QStringLiteral("agentInteractionStatus"));
        require(waitFor([&]() { return status->text().contains(QStringLiteral("changed")); })
                    && requestCount() == 1,
                "A changed range was sent to the provider");

        list->setCurrentRow(0);
        for (auto *button : card->findChildren<QPushButton *>()) {
            if (button->text() == QStringLiteral("Remove sample")) button->click();
        }
        chapter->SetText(edited);
        window.OpenResourceAndWaitUntilLoaded(chapter);
        select(qobject_cast<FlowTab *>(window.GetCurrentContentTab()), QStringLiteral("𠮷 &amp; confirmed"));
        add->click();
        confirm->click();
        require(waitFor([&]() { return completedCount() == 1; }) && requestCount() == 3,
                "Confirm did not finish the original model turn");

        QWidget *pathCard = prompt(QStringLiteral("Choose an input file"));
        pathCard->findChild<QPushButton *>(QStringLiteral("agentInteractionConfirm"))->click();
        auto *picker = dock->findChild<QFileDialog *>(QStringLiteral("agentInteractionPathPicker"));
        require(picker && picker->isVisible(), "The path picker was not shown");
        picker->selectFile(input);
        require(QMetaObject::invokeMethod(picker, "accept", Qt::DirectConnection), "Could not confirm the selected file");
        require(waitFor([&]() { return completedCount() == 2; }) && requestCount() == 6,
                "The file selection did not complete its model turn");

        QWidget *groupCard = prompt(QStringLiteral("Select a Book Browser group"));
        auto *browserTree = window.GetBookBrowser()->findChild<QTreeView *>();
        require(browserTree, "No Book Browser tree");
        const QModelIndex group = browserTree->model()->index(0, 0);
        require(group.isValid() && browserTree->model()->rowCount(group) == 2, "Fixture Text group is missing");
        browserTree->selectionModel()->select(group, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        groupCard->findChild<QPushButton *>(QStringLiteral("agentInteractionConfirm"))->click();
        require(waitFor([&]() { return completedCount() == 3; }) && requestCount() == 9,
                "Book Browser group selection did not complete its model turn");

        QWidget *cancelCard = prompt(QStringLiteral("Ask me a question"));
        cancelCard->findChild<QPushButton *>(QStringLiteral("agentInteractionCancel"))->click();
        require(waitFor([&]() { return completedCount() == 4; }) && requestCount() == 11,
                "Cancelling a request did not return control to the model");
        window.GetCurrentBook()->SetModified(false);
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
