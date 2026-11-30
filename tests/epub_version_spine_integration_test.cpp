#include "EmbedPython/EmbeddedPython.h"

#include <QAction>
#include <QAbstractButton>
#include <QMessageBox>
#include <QResource>
#include <QTimer>
#include <QWebEngineUrlScheme>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#include "Exporters/ExportEPUB.h"
#include "MainUI/MainApplication.h"
#include "MainUI/MainWindow.h"
#include "Misc/SettingsStore.h"
#include "ResourceObjects/OPFResource.h"

namespace {
void Require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

void ConvertAndSave(const QString &input, const QString &output, bool upgrade)
{
    MainWindow window(input);
    window.showNormal();
    auto book = window.GetCurrentBook();
    Require(book->GetOPF()->GetEpubVersion() == (upgrade ? "2.0" : "3.0"), "Wrong input EPUB version");

    auto *action = window.findChild<QAction *>(upgrade ? "actionEpub2To3" : "actionEpub3To2");
    Require(action, "Cannot find EPUB conversion action");
    QTimer confirm;
    int confirmations = 0;
    QObject::connect(&confirm, &QTimer::timeout, [&]() {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box) return;
        if (!box->text().contains("restructure this epub") || !box->button(QMessageBox::Ok)) {
            std::cerr << "Unexpected message: " << box->text().toStdString() << '\n';
            box->reject();
            return;
        }
        ++confirmations;
        box->button(QMessageBox::Ok)->click();
    });
    confirm.start(20);
    action->trigger();
    confirm.stop();
    Require(confirmations == 1, "The EPUB conversion did not run through the normal menu action");
    Require(book->GetOPF()->GetEpubVersion() == (upgrade ? "3.0" : "2.0"), "EPUB conversion failed");
    ExportEPUB(output, book).WriteBook();
}
}

int main(int argc, char **argv)
{
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);
    QWebEngineUrlScheme scheme("sigil");
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Path);
    scheme.setFlags(QWebEngineUrlScheme::SecureScheme | QWebEngineUrlScheme::LocalScheme |
                    QWebEngineUrlScheme::LocalAccessAllowed | QWebEngineUrlScheme::ContentSecurityPolicyIgnored |
                    QWebEngineUrlScheme::FetchApiAllowed);
    QWebEngineUrlScheme::registerScheme(scheme);
    MainApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    QResource::registerResource(QCoreApplication::applicationDirPath() + "/../Resources/main.rcc");
    try {
        Require(argc == 3, "Expected source root and EPUB fixture");
        const QString root = QString::fromLocal8Bit(argv[1]);
        const QString fixture = QString::fromLocal8Bit(argv[2]);
        auto &python = EmbeddedPython::instance();
        python.addToPythonSysPath(qEnvironmentVariable("SIGIL_TEST_PYTHON_ROOT"));
        python.addToPythonSysPath(root + "/src/Resource_Files/plugin_launchers/python");
        python.addToPythonSysPath(root + "/src/Resource_Files/python3lib");
        SettingsStore().setCleanOn(0);
        SettingsStore().setPreserveOPFSource(true);

        const QString downgraded = fixture + ".epub2.epub";
        ConvertAndSave(fixture, downgraded, false);
        ConvertAndSave(downgraded, fixture + ".roundtrip.epub", true);
        return EXIT_SUCCESS;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
