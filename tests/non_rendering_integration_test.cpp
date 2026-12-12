// Linked against the application objects so these exercise the actual INI,
// resource, Hunspell and PCRE2 implementations.
#include "EmbedPython/EmbeddedPython.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <algorithm>
#include <QFile>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QThreadPool>
#include <future>
#include <stdexcept>

#include "BookManipulation/FolderKeeper.h"
#include "BuiltinPlugins/BrParagraphNormalizer.h"
#include "BuiltinPlugins/EpubStructureNormalizer.h"
#include "BuiltinPlugins/VerticalToHorizontalConverter.h"
#include "Importers/ImportEPUB.h"
#include "MainUI/BookTaskProgress.h"
#include "MainUI/MainApplication.h"
#include "Misc/SearchOperations.h"
#include "Misc/SettingsStore.h"
#include "Misc/SpellCheck.h"
#include "Misc/URLSchemeHandler.h"
#include "Misc/Utility.h"
#include "Misc/WatchedFile.h"
#include "PCRE2/PCRECache.h"
#include "ResourceObjects/HTMLResource.h"
#include "ResourceObjects/OPFResource.h"
#include "ResourceObjects/TextResource.h"

namespace {
void require(bool ok, const char *message)
{
    if (!ok) throw std::runtime_error(message);
}

// Same-process comparisons with result checks. Timings are informational,
// never pass/fail thresholds for slower or busier CI machines.
void benchmark(const QString &root)
{
    auto measure = [](const char *label, int expected, auto work) {
        QList<double> times;
        for (int i = 0; i < 5; ++i) {
            QElapsedTimer timer;
            timer.start();
            const auto actual = work();
            times.append(timer.nsecsElapsed() / 1000000.0);
            require(actual == expected, "Benchmark produced incorrect results");
        }
        std::sort(times.begin(), times.end());
        qInfo() << label << "median ms" << times.at(2);
    };
    SettingsStore().setValue("perf", 42);
    const QString basename = QFileInfo(SettingsStore().backend().fileName()).fileName();
    measure("10000 QSettings reads", 420000, [&] {
        int total = 0;
        for (int i = 0; i < 10000; ++i) {
            QSettings ini(Utility::DefinePrefsDir() + "/" + basename, QSettings::IniFormat);
            total += ini.value("perf").toInt();
        }
        return total;
    });
    measure("10000 SettingsStore reads", 420000, [] {
        int total = 0;
        for (int i = 0; i < 10000; ++i) total += SettingsStore().value("perf").toInt();
        return total;
    });

    const QString sample = QStringLiteral("First line of text: Cat321 \U0001f431 \n").repeated(10000);
    SPCRE regular("(Cat)([0-9]+)");
    SPCRE interpreter("(*NO_JIT)(Cat)([0-9]+)");
    PCRE2_SIZE size = 0;
    pcre2_pattern_info_16(regular.getCompiledPattern(), PCRE2_INFO_JITSIZE, &size);
    qInfo() << "JIT code bytes" << size;
    for (auto *regex : {&interpreter, &regular}) {
        measure(regex == &regular ? "200000 default matches" : "200000 interpreter matches", 200000, [&] {
            int count = 0;
            for (int i = 0; i < 20; ++i) count += regex->countMatches(sample);
            return count;
        });
    }

    const QString source = sample.left(4096);
    for (bool open : {false, true}) {
        measure(open ? "500 chapters materialized" : "500 chapters lazy", open ? 500 : 0, [&] {
            QObject book;
            for (int i = 0; i < 500; ++i) {
                auto *item = new TextResource(root, root + "/" + QString::number(i), &book);
                item->SetText(source);
                if (open) item->GetTextDocumentForWriting();
                require(item->GetText() == source, "Materialization changed the chapter");
            }
            return book.findChildren<TextDocument *>().size();
        });
    }
}

void settingsScopes(const QString &root)
{
    {
        SettingsStore outer;
        outer.beginGroup("outer");
        outer.setValue("item", 12);
        SettingsStore nested;
        require(nested.group().isEmpty() && nested.value("outer/item") == 12, "Nested settings leaked groups");
        nested.beginGroup("inner");
        nested.setValue("item", 23);
        require(outer.value("item") == 12, "Nested settings changed the outer cursor");
    }
    SettingsStore next;
    require(next.group().isEmpty() && next.value("inner/item") == 23, "Idle cursor was not reset");
    auto *idle = &next.backend();
    {
        SettingsStore other(root + "/independent.ini");
        require(!other.contains("outer/item"), "Custom file leaked preferences");
        other.setValue("outer/item", 99);
    }
    require(next.value("outer/item") == 12, "Custom settings modified defaults");
    auto write = std::async(std::launch::async, [idle] {
        SettingsStore worker;
        require(&worker.backend() != idle, "Worker borrowed GUI settings");
        worker.beginWriteArray("entries");
        worker.setArrayIndex(0);
        worker.setValue("value", 123);
        worker.endArray();
    });
    write.get();
    next.sync();
    require(next.beginReadArray("entries") == 1, "Worker array was not saved");
    next.setArrayIndex(0);
    require(next.value("value") == 123, "Worker value corrupted");
    next.endArray();
    QSettings *previous = nullptr;
    for (int i = 0; i < 1000; ++i) {
        SettingsStore settings;
        require(!previous || previous == &settings.backend(), "Repeated reads did not reuse the backend");
        previous = &settings.backend();
        require(settings.value("outer/item") == 12, "Repeated read failed");
    }
}

void lazyText(const QString &root)
{
    QObject book;
    for (int i = 0; i < 500; ++i) {
        auto *resource = new TextResource(root, root + "/" + QString::number(i), &book);
        resource->SetText(QStringLiteral("first\r\nsecond\u00a0\u2028last"));
        require(resource->GetText() == QStringLiteral("first\nsecond\u00a0\nlast"), "Lazy text normalization");
        require(!resource->HasChangesSinceBookSave(), "Loaded text marked dirty");
    }
    require(book.findChildren<TextDocument *>().isEmpty(), "Read-only chapters allocated editor documents");
    TextResource resource(root, root + "/lazy.txt");
    auto load = std::async(std::launch::async, [&] { resource.SetText("pending"); });
    load.get();
    require(resource.IsLoaded() && resource.GetText() == "pending", "Lost pending import");
    resource.SetTextAsUndoableEdit("edited");
    QCoreApplication::sendPostedEvents(&resource);
    auto &doc = resource.GetTextDocumentForWriting();
    require(resource.GetText() == "edited" && doc.isUndoAvailable(), "Delayed import erased edit");
    doc.undo();
    require(resource.GetText() == "pending" && !resource.HasChangesSinceBookSave(), "Undo lost baseline");
    resource.SaveToDisk(true);
    resource.SetText("");
    resource.InitialLoad();
    require(resource.GetText().isEmpty(), "Reload resurrected cleared content");
    TextResource saved(root, root + "/lazy.txt");
    saved.InitialLoad();
    require(saved.GetText() == "pending" && !saved.findChild<TextDocument *>(), "Lazy disk load failed");
    saved.SetText("updated");
    saved.SaveToDisk(true);
    TextResource reopened(root, root + "/lazy.txt");
    reopened.InitialLoad();
    require(reopened.GetText() == "updated", "Unopened edit not saved");
}

void previewIsolation()
{
    URLSchemeHandler first, second;
    const QUrl old("sigil:///book/previous.xhtml");
    const QUrl current("sigil:///book/current.xhtml");
    first.setPreviewDocument(old, "previous");
    second.setPreviewDocument(old, "other");
    const QString large(14 * 1024 * 1024, 'x');
    first.setPreviewDocument(current, large);
    require(first.previewDocument(old).isEmpty() && first.previewDocument(current) == large,
            "Stale chapter retained or large preview dropped");
    first.setPreviewDocument({}, {});
    require(first.previewDocument(current).isEmpty() && second.previewDocument(old) == "other",
            "Clearing preview affected another profile");
}

void spelling()
{
    const QString dir = SpellCheck::dictionaryDirectory();
    require(QDir().mkpath(dir), "Cannot prepare dictionary");
    for (const QString &extension : {QString(".aff"), QString(".dic")}) {
        QFile out(dir + "/zz_ZZ" + extension);
        require(out.open(QIODevice::WriteOnly), "Cannot write test dictionary");
        out.write(extension == ".aff" ? "SET UTF-8\n" : "1\nknown\n");
    }
    SettingsStore().setDictionary("zz_ZZ");
    auto &spell = SpellCheck::instance();
    require(spell.spellPS("known") && !spell.spellPS("typo") && !spell.spell("zz-ZZ: typo"),
            "Wrong dictionary or language cache");
    std::promise<void> primed, ignored;
    auto worker = std::async(std::launch::async, [&] {
        const bool miss = !spell.spellPS("typo") && !spell.spell("zz-ZZ: typo");
        primed.set_value();
        ignored.get_future().wait();
        return miss && spell.spellPS("typo") && spell.spell("zz-ZZ: typo");
    });
    primed.get_future().wait();
    spell.ignoreWord("typo");
    ignored.set_value();
    require(worker.get(), "Stale negative in worker cache");
    require(spell.spellPS("typo") && spell.spell("zz-ZZ: typo"), "Ignore did not invalidate");
    spell.clearIgnoredWords();
    require(!spell.spellPS("typo") && !spell.spell("zz-ZZ: typo"), "Stale ignored word");
    spell.addWordToDictionary("typo", "zz_ZZ");
    require(spell.spellPS("typo") && spell.spell("zz-ZZ: typo"), "Added word remained invalid");
    spell.setDictionary("zz_ZZ", true);
    require(!spell.spellPS("typo"), "Reload did not discard old dictionary answers");
}

void searches(const QString &root)
{
    auto *regex = PCRECache::instance().getObject("(cat)");
    auto worker = std::async(std::launch::async, [regex] {
        auto *other = PCRECache::instance().getObject("(cat)");
        return other != regex && other->countMatches("cat cat") == 2;
    });
    require(worker.get(), "Regex match data shared across threads");
    const QString astral = QString::fromUcs4(U"\U0001f431");
    require(SPCRE(".").countMatches(astral.repeated(20)) == 20, "Split an astral character");
    require(SPCRE("\\C").countMatches(astral) == 1, "Restarted on an invalid surrogate boundary");
    require(SPCRE(".").countMatches("abc" + QString(QChar(0xd800))) == 0, "Skipped initial UTF validation");
    SPCRE interpreted("(*NO_JIT)(cat)");
    require(interpreted.countMatches("cat cat") == 2 && !SPCRE("(").countMatches("invalid"),
            "Interpreter fallback or invalid pattern failed");
    QObject owner;
    QList<Resource *> files;
    for (int i = 0; i < 128; ++i) {
        auto *item = new TextResource(root, root + "/" + QString::number(i), &owner);
        item->SetText("cat <p>cat</p>");
        files << item;
    }
    const QList<SearchOperations::SearchGroup> groups = {
        {"cat", files.mid(0, 64)}, {"<p>", files.mid(64)}
    };
    require(SearchOperations::CountInFilesPlus({}, groups) == 192, "Mixed selection lost its patterns");
    // Hold the pool until a queued edit has changed the second group. No
    // result in the first group may have been written when validation fails.
    QThreadPool *pool = QThreadPool::globalInstance();
    const int limit = pool->maxThreadCount();
    pool->setMaxThreadCount(1);
    QSemaphore entered, release;
    pool->start([&] { entered.release(); release.acquire(); });
    entered.acquire();
    auto *last = static_cast<TextResource *>(files.last());
    QTimer::singleShot(0, last, [&] { last->SetText("concurrent"); release.release(); });
    const int status = SearchOperations::ReplaceInAllFIlesPlus({}, groups, "changed");
    pool->setMaxThreadCount(limit);
    require(status < 0 && last->GetText() == "concurrent"
            && static_cast<TextResource *>(files.first())->GetText() == "cat <p>cat</p>",
            "Stale mixed selection partially committed");
    last->SetText("cat <p>cat</p>");
    require(SearchOperations::CountInFiles("cat", files, false) == 256, "Parallel count failed");
    require(SearchOperations::CountInFilesPlus("<p>(.*?)</p>", "cat", files) == 128, "Plus count failed");
    require(owner.findChildren<TextDocument *>().isEmpty(), "Counting created editor layouts");
    TextResource native(root, root + "/native.txt");
    native.SetText("cat <p>cat</p>");
    require(SearchOperations::ReplaceInAllFIlesPlus("<p>(.*?)</p>", "(cat)", "\\F<uppercase>", {&native}) == 1
            && native.GetText() == "cat <p>CAT</p>", "Native replacement ignored Plus scope");
    require(SearchOperations::ReplaceInAllFIles("cat", "\\F<uppercase>", {&native}) == 1
            && native.GetText() == "CAT <p>CAT</p>", "Native replacement failed");
    require(SearchOperations::ReplaceInAllFIlesPlus("<p>(.*?)</p>", "(cat)", "big \\1", files) == 128,
            "Plus replacement failed");
    require(SearchOperations::ReplaceInAllFIles("cat", "dog", files) == 256, "Parallel replacement failed");
    for (auto *item : files) {
        auto *text = static_cast<TextResource *>(item);
        require(text->GetText() == "dog <p>big dog</p>", "Wrong capture substitution");
        auto &doc = text->GetTextDocumentForWriting();
        doc.undo();
        require(text->GetText() == "cat <p>big cat</p>", "Lost first undo level");
        doc.undo();
        require(!text->HasChangesSinceBookSave(), "Lost original after second undo");
    }
}

void watchedFiles(const QString &root)
{
    const QString path = root + "/atomic.ini";
    QObject owner;
    QEventLoop loop;
    bool delivered = false;
    bool stale = false;
    {
        QObject closing;
        WatchedFile::whenAvailable(&closing, path, [&] { stale = true; });
    }
    WatchedFile::whenAvailable(&owner, path, [&] { delivered = true; loop.quit(); });
    require(!delivered, "Watcher blocked on an absent file");
    QFile file(path);
    require(file.open(QIODevice::WriteOnly), "Cannot emulate atomic rename");
    file.close();
    QTimer::singleShot(1500, &loop, &QEventLoop::quit);
    loop.exec();
    require(delivered && !stale, "Watcher failed or called back after owner destruction");
}

void taskCancellation()
{
    auto dispatch = BookTaskProgress::forWindow(nullptr, "Test job");
    QThread *gui = QThread::currentThread();
    bool background = false;
    int staged = 0;
    bool rejected = false;
    QTimer closer;
    QObject::connect(&closer, &QTimer::timeout, [&] {
        if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            rejected = true;
            dialog->reject();
        }
    });
    closer.start(25);
    bool completed = dispatch([&](const BuiltinPlugins::BookTask::Progress &progress) {
        background = QThread::currentThread() != gui;
        for (int i = 0; i < 400; ++i) {
            if (!progress(i, 400)) return;
            BuiltinPlugins::BrParagraphNormalizer::analyzeXhtmlText("<html><body>x<br/>y</body></html>");
            ++staged;
            QThread::msleep(5);
        }
    });
    closer.stop();
    require(background && rejected && !completed && staged > 0 && staged < 400, "Background cancel failed");
    require(dispatch([&](const BuiltinPlugins::BookTask::Progress &progress) {
        if (progress(0, 1)) staged = 400;
    }) && staged == 400, "A cancelled job contaminated the next run");
}

void layoutConversion(Book *book)
{
    using Converter = BuiltinPlugins::VerticalToHorizontalConverter;
    auto *page = qobject_cast<HTMLResource *>(book->GetFolderKeeper()->GetResourceByBookPath("OEBPS/a.xhtml"));
    require(page, "Missing EPUB chapter");
    const QString source = QStringLiteral(
        "<html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>Chapter</title>"
        "<style>html { writing-mode: vertical-rl; }</style></head><body><p>")
        + QString("Original paragraph ").repeated(100) + "</p></body></html>";
    page->SetText(source);
    const auto dispatch = BookTaskProgress::forWindow(nullptr, "Layout");
    Converter converter(book, dispatch);
    Converter::Options options;
    options.selectedBookPaths << "OEBPS/a.xhtml";
    options.updatePageProgression = false;
    options.dryRun = true;
    const auto preview = converter.convert(options);
    require(preview.ok && !preview.changedBookPaths.isEmpty() && page->GetText() == source,
            "Layout preflight failed or wrote to the book");
    options.dryRun = false;
    int stage = 0;
    Converter cancel(book, [&](const BuiltinPlugins::BookTask::Work &work) {
        return dispatch(work) && ++stage < 2;
    });
    require(!cancel.convert(options).ok && page->GetText() == source, "Cancelled layout changed text");
    Converter stale(book, [&](const BuiltinPlugins::BookTask::Work &work) {
        const bool done = dispatch(work);
        page->SetText(source + " ");
        return done;
    });
    require(!stale.convert(options).ok && page->GetText() == source + " ", "Stale layout overwrote text");
    page->SetText(source);
    const auto result = converter.convert(options);
    require(result.ok && result.modified && page->GetText() != source, "Layout conversion did not apply");
    page->GetTextDocumentForWriting().undo();
    require(page->GetText() == source, "Layout conversion lost undo history");
}

void structureRepair(Book *book)
{
    using Normalizer = BuiltinPlugins::EpubStructureNormalizer;
    auto *opf = book->GetOPF();
    const QString original = opf->GetText();
    const QString invalid = QString(original).replace("href='a.xhtml' media-type='application/xhtml+xml'",
                                                       "href='a.xhtml' media-type='text/plain'");
    require(invalid != original, "Missing manifest item");
    opf->SetText(invalid);
    const auto dispatch = BookTaskProgress::forWindow(nullptr, "Structure");
    Normalizer cancel(book, [&](const BuiltinPlugins::BookTask::Work &work) {
        dispatch(work);
        return false;
    });
    const auto cancelled = cancel.normalize();
    require(cancelled.cancelled && !cancelled.modified && opf->GetText() == invalid,
            "Cancelled manifest repair wrote to the book");
    Normalizer conflict(book, [&](const BuiltinPlugins::BookTask::Work &work) {
        const bool done = dispatch(work);
        opf->SetText(invalid + " ");
        return done;
    });
    require(conflict.normalize().cancelled && opf->GetText() == invalid + " ", "Stale manifest applied");
    opf->SetText(invalid);
    Normalizer normalizer(book, dispatch);
    Normalizer::Options preview;
    preview.dryRun = true;
    require(normalizer.normalize(preview).modified && opf->GetText() == invalid, "Manifest dry-run wrote changes");
    const auto repaired = normalizer.normalize();
    require(!repaired.cancelled && repaired.modified && opf->GetText() == original, "OPF repair corrupted source");
    opf->GetTextDocumentForWriting().undo();
    require(opf->GetText() == invalid, "OPF repair did not preserve undo");
}
}

int main(int argc, char **argv)
{
    QTemporaryDir scratch;
    if (!scratch.isValid() || qEnvironmentVariableIsEmpty("SIGIL_PREFS_DIR")) return 2;
    MainApplication app(argc, argv);
    try {
        if (qEnvironmentVariableIsSet("SIGIL_TEST_NON_RENDERING_BENCHMARK")) benchmark(scratch.path());
        settingsScopes(scratch.path());
        lazyText(scratch.path());
        previewIsolation();
        spelling();
        searches(scratch.path());
        watchedFiles(scratch.path());
        taskCancellation();
        require(argc == 3, "Expected root and disposable fixture");
        const QString root = QString::fromLocal8Bit(argv[1]);
        auto &python = EmbeddedPython::instance();
        python.addToPythonSysPath(qEnvironmentVariable("SIGIL_TEST_PYTHON_ROOT"));
        python.addToPythonSysPath(root + "/src/Resource_Files/plugin_launchers/python");
        python.addToPythonSysPath(root + "/src/Resource_Files/python3lib");
        SettingsStore().setCleanOn(0);
        ImportEPUB importer(QString::fromLocal8Bit(argv[2]));
        const auto book = importer.GetBook();
        layoutConversion(book.data());
        structureRepair(book.data());
    } catch (const std::exception &error) {
        qCritical("%s", error.what());
        return 1;
    }
    return 0;
}
