#include "EmbedPython/EmbeddedPython.h" // Python must precede Qt's slots macro.

#include <QDebug>
#include <QElapsedTimer>
#include <QPlainTextDocumentLayout>
#include <QWebEngineUrlScheme>
#include <algorithm>

#include "MainUI/MainApplication.h"
#include "Misc/SettingsStore.h"
#include "Misc/XHTMLHighlighter2.h"
#include "ViewEditors/CodeViewEditor.h"
#include "Widgets/TextDocument.h"

template<typename Operation>
static void measure(const char *label, int count, Operation operation)
{
    QList<qint64> samples;
    for (int i = 0; i < 5; ++i) {
        QElapsedTimer clock;
        clock.start();
        for (int j = 0; j < count; ++j) operation(j);
        samples.append(clock.nsecsElapsed());
    }
    std::sort(samples.begin(), samples.end());
    qInfo() << label << "median ms" << samples.at(2) / 1000000.0;
}

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("SIGIL_PREFS_DIR")) {
        qCritical("Run this benchmark with a disposable preferences directory");
        return 1;
    }
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);
    QWebEngineUrlScheme scheme("sigil");
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Path);
    scheme.setFlags(QWebEngineUrlScheme::SecureScheme | QWebEngineUrlScheme::LocalScheme
                    | QWebEngineUrlScheme::LocalAccessAllowed
                    | QWebEngineUrlScheme::ContentSecurityPolicyIgnored
                    | QWebEngineUrlScheme::FetchApiAllowed);
    QWebEngineUrlScheme::registerScheme(scheme);
    MainApplication app(argc, argv);
    SettingsStore settings;
    settings.setHighlightOpenCloseTags(true);
    settings.setSpellCheck(false);
    const QString line = QStringLiteral("<p><ruby>字<rt>zi</rt></ruby><span class='x'>段落正文text</span></p>");
    const QString chapter = QStringLiteral("<!DOCTYPE html><html><head><title>t</title></head><body>\n")
        + QString(line + "\n").repeated(5000) + "</body></html>";
    {
        QTextDocument document;
        XHTMLHighlighter2 highlighter(false);
        highlighter.setDocument(&document);
        document.setPlainText(line.repeated(1000));
        highlighter.rehighlight();
        measure("Highlight 1000 paragraphs in one block", 1, [&](int) { highlighter.rehighlight(); });
        document.setPlainText(chapter);
        highlighter.rehighlight();
        measure("Highlight 5000 separate paragraphs", 1, [&](int) { highlighter.rehighlight(); });
    }

    TextDocument document;
    document.setDocumentLayout(new QPlainTextDocumentLayout(&document));
    CodeViewEditor editor(CodeViewEditor::Highlight_XHTML);
    editor.CustomSetDocument(document);
    editor.setPlainText(chapter);
    auto move = [&](int pos) {
        QTextCursor cursor(&document);
        cursor.setPosition(pos);
        editor.setTextCursor(cursor);
    };
    const int text = chapter.lastIndexOf("text");
    const int tag = chapter.lastIndexOf("<span");
    move(text);
    // Warm up the index and verify that we are measuring a real element path.
    if (editor.GetCaretLocation().size() != 4) return 1;
    measure("100 warm caret paths", 100, [&](int) {
        if (editor.GetCaretLocation().size() != 4) qFatal("Unexpected preview path");
    });
    measure("100 moves in text", 100, [&](int i) { move(text + i % 2); });
    measure("100 moves in a tag", 100, [&](int i) { move(tag + 1 + i % 2); });
    return 0;
}
