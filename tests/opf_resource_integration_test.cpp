#include "EmbedPython/EmbeddedPython.h"

#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QRegularExpression>
#include <QLabel>
#include <QTableWidget>
#include <QTextEdit>
#include <QTimer>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#include "Misc/SettingsStore.h"
#include "BookManipulation/CleanSource.h"
#include "BookManipulation/FolderKeeper.h"
#include "ResourceObjects/OPFResource.h"
#include "ResourceObjects/OPFSourceBytes.h"
#include "MainUI/MainApplication.h"
#include "MainUI/ValidationResultsView.h"
#include "Tabs/OPFTab.h"
#include "Widgets/TextDocument.h"
#include "Importers/ImportEPUB.h"
#include "Exporters/ExportEPUB.h"
#include "ResourceObjects/HTMLResource.h"

static void Require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

static QByteArray Utf16LE(const QString &text)
{
    QByteArray bytes = QByteArray::fromHex("fffe");
    for (const QChar character : text) {
        const ushort value = character.unicode();
        bytes.append(char(value & 0xff));
        bytes.append(char(value >> 8));
    }
    return bytes;
}

static QByteArray ReadBytes(const QString &path)
{
    QFile file(path);
    Require(file.open(QIODevice::ReadOnly), "Cannot read test file");
    return file.readAll();
}

int main(int argc, char **argv)
{
    MainApplication app(argc, argv);
    QTimer dialog_guard;
    QObject::connect(&dialog_guard, &QTimer::timeout, [&]() {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (widget->isVisible()) {
                std::cerr << "Unexpected modal dialog: " << widget->metaObject()->className() << '\n';
                for (QLabel *label : widget->findChildren<QLabel *>())
                    std::cerr << label->text().toStdString() << '\n';
                for (QTextEdit *details : widget->findChildren<QTextEdit *>())
                    std::cerr << details->toPlainText().toStdString() << '\n';
                // Do not run Python singleton destructors while a Python error
                // handler is itself displaying the dialog with the GIL held.
                std::_Exit(EXIT_FAILURE);
            }
        }
    });
    dialog_guard.start(100);
    try {
        Require(argc == 3, "Expected the source root and EPUB fixture");
        const QString root = QString::fromLocal8Bit(argv[1]);
        auto &python = EmbeddedPython::instance();
        python.addToPythonSysPath(qEnvironmentVariable("SIGIL_TEST_PYTHON_ROOT"));
        python.addToPythonSysPath(root + "/src/Resource_Files/plugin_launchers/python");
        python.addToPythonSysPath(root + "/src/Resource_Files/python3lib");
        SettingsStore settings;
        Require(settings.preserveOPFSource(), "An absent preference must enable preservation");
        QTemporaryDir scratch;
        Require(scratch.isValid(), "Cannot create temporary resource directory");
        const QString existing_path = scratch.path() + "/extracted.opf";
        const QByteArray extracted_bytes = "<?xml version='1.0'?><package>Extracted OPF</package>";
        {
            QFile existing(existing_path);
            Require(existing.open(QIODevice::WriteOnly), "Cannot create extracted OPF fixture");
            Require(existing.write(extracted_bytes) == extracted_bytes.size(), "Cannot write extracted OPF fixture");
        }
        QFile existing_reader(existing_path);
        Require(existing_reader.open(QIODevice::ReadOnly), "Cannot hold extracted OPF open");
        OPFResource extracted(scratch.path(), existing_path, "3.0");
        Require(ReadBytes(existing_path) == extracted_bytes, "OPF constructor overwrote an extracted package");
        existing_reader.close();
        Require(QDir(scratch.path()).mkpath("META-INF"), "Cannot create container directory");
        const QString container_path = scratch.path() + "/META-INF/container.xml";
        {
            QFile container(container_path);
            Require(container.open(QIODevice::WriteOnly), "Cannot create container fixture");
            Require(container.write("<container/>") == 12, "Cannot write container fixture");
        }
        FolderKeeper::UpdateContainerXML(scratch.path(), "extracted.opf");
        Require(ReadBytes(container_path).contains("full-path=\"extracted.opf\""),
                "Container repair did not update the rootfile");
        const QString path = scratch.path() + "/content.opf";
        OPFResource resource(scratch.path(), path, "3.0");
        resource.SetEpubVersion("3.0");
        HTMLResource added_chapter(scratch.path(), scratch.path() + "/new.xhtml", nullptr);
        resource.AddResource(&added_chapter);
        const QString added_opf = resource.GetText();
        const QRegularExpression item_pattern("<item\\b[^>]*id=\"([^\"]+)\"[^>]*href=\"new.xhtml\"[^>]*/>");
        const auto item = item_pattern.match(added_opf);
        const QRegularExpression itemref_pattern("<itemref\\b[^>]*idref=\"" +
                                                 QRegularExpression::escape(item.captured(1)) + "\"[^>]*/>");
        const auto itemref = itemref_pattern.match(added_opf);
        Require(item.hasMatch() && itemref.hasMatch(), "Adding XHTML did not update manifest and spine");
        Require(!item.captured().contains("xmlns:dc=") && !item.captured().contains("xmlns:opf=") &&
                !itemref.captured().contains("xmlns:dc=") && !itemref.captured().contains("xmlns:opf="),
                "Adding XHTML copied metadata-only namespaces to manifest or spine");
        Require(added_opf.contains("<metadata xmlns:dc="), "Adding XHTML changed metadata namespaces");
        const QString source = QString::fromUtf8(R"XML(<?xml version='1.0' encoding='UTF-8'?>
<package xmlns='http://www.idpf.org/2007/opf' xmlns:dc='http://purl.org/dc/elements/1.1/' xmlns:x='urn:publisher' version='3.0' unique-identifier='bookid'>
  <!-- metadata -->
  <metadata>
    <dc:identifier id='bookid'>urn:test</dc:identifier>
    <dc:title id='title'>Original</dc:title>
    <meta property='dcterms:modified' refines='#title'>2020-01-01T00:00:00Z</meta>
    <meta property='dcterms:modified'>2026-09-01T00:00:00Z</meta>
    <meta property='dcterms:modified'>2026-09-02T00:00:00Z</meta>
    <x:extra x:hint='a > b'>保留𠮷</x:extra>
  </metadata>
  <!-- manifest -->
  <manifest><item id='ncx' href='toc.ncx' media-type='application/x-dtbncx+xml'/></manifest>
  <spine toc='ncx'/>
</package>
)XML");
        resource.SetText(source);
        Require(resource.GetPrimaryBookTitle() == "Original", "The normalized model cannot read the title");
        Require(resource.GetText() == source, "Read-only metadata lookup changed source");

        // An unchanged model update must preserve the document's undo stack.
        auto &document = resource.GetTextDocumentForWriting();
        QTextCursor cursor(&document);
        cursor.setPosition(source.indexOf("Original"));
        cursor.insertText("X");
        const QString with_edit = resource.GetText();
        Require(document.isUndoAvailable(), "Test edit was not recorded");
        resource.UpdateNCXOnSpine("ncx");
        Require(resource.GetText() == with_edit && document.isUndoAvailable(), "No-op update replaced the document");
        document.undo();
        Require(resource.GetText() == source, "No-op update broke undo");

        auto metadata = resource.GetDCMetadata();
        for (auto &entry : metadata) {
            if (entry.m_name == "dc:title") entry.m_content = "Changed & 日本";
        }
        resource.SetDCMetadata(metadata);
        const QString expected = QString(source).replace("Original", "Changed &amp; 日本");
        if (resource.GetText() != expected) std::cerr << resource.GetText().toStdString() << '\n';
        Require(resource.GetText() == expected, "Changing a title also changed unrelated source/order");
        resource.SaveToDisk(false);
        QFile file(path);
        Require(file.open(QIODevice::ReadOnly), "Cannot read saved OPF");
        Require(file.readAll() == expected.toUtf8(), "Saving reformatted the OPF");
        file.close();

        const QString timestamp = resource.AddModificationDateMeta();
        const QDateTime parsed_time = QDateTime::fromString(timestamp, Qt::ISODate);
        Require(parsed_time.isValid() && qAbs(parsed_time.secsTo(QDateTime::currentDateTimeUtc())) < 10,
                "Modification time reinterpreted local wall time as UTC");
        Require(resource.GetText().contains("refines='#title'>2020-01-01T00:00:00Z</meta>"),
                "Updating publication modification time removed refined metadata");
        Require(resource.GetText().contains("<!-- metadata -->") && resource.GetText().contains("<x:extra"),
                "Updating modification time removed comments or extensions");
        OPFParser parsed;
        parsed.parse(CleanSource::ProcessXML(resource.GetText(), "application/oebps-package+xml"));
        int publication_dates = 0;
        for (const auto &entry : parsed.m_metadata) {
            if (entry.m_atts.value("property") == "dcterms:modified" && entry.m_atts.value("refines").isEmpty())
                ++publication_dates;
        }
        Require(publication_dates == 1, "Publication has duplicate modification dates");
        parsed.parse(CleanSource::ProcessXML(source, "application/oebps-package+xml"));
        Require(parsed.m_manifest.size() == 1, "Reusing the parser accumulated stale manifest entries");

        QString raw = QString(source).replace("UTF-8", "UTF-16")
            .replace("<!-- metadata -->", QString::fromUtf8("<!-- e\u0301 -->"))
            .replace("\n", "\r\n");
        raw.replace("<!-- manifest -->\r\n", "<!-- manifest -->\n");
        const QByteArray original_bytes = Utf16LE(raw);
        resource.SetSourceBytes(original_bytes);
        Require(!resource.GetText().contains('\r'), "Raw line endings leaked into editor offsets");
        resource.SaveToDisk(false);
        Require(ReadBytes(path) == original_bytes, "Unchanged save lost UTF-16/BOM/mixed line endings/NFD");
        Require(resource.LoadFromDisk(), "Native UTF-16 reload failed");
        auto encoded_metadata = resource.GetDCMetadata();
        for (auto &entry : encoded_metadata) {
            if (entry.m_name == "dc:title") entry.m_content = "Changed 日本";
        }
        resource.SetDCMetadata(encoded_metadata);
        resource.SaveToDisk(false);
        const QString changed_raw = QString(raw).replace("Original", "Changed 日本");
        Require(ReadBytes(path) == Utf16LE(changed_raw), "Structured edit changed unrelated original bytes");
        QTextCursor manual(&document);
        manual.setPosition(resource.GetText().indexOf("Changed 日本"));
        manual.insertText("Manual ");
        resource.SaveToDisk(false);
        Require(ReadBytes(path) == Utf16LE(QString(changed_raw).replace("Changed 日本", "Manual Changed 日本")),
                "Manual edit did not preserve encoding or source line endings");
        Require(document.isUndoAvailable(), "Saving cleared the manual edit's undo history");
        document.undo();
        resource.SaveToDisk(false);
        Require(ReadBytes(path) == Utf16LE(changed_raw), "Undo did not recover original source bytes");

        const QByteArray latin_bytes = "<?xml version='1.0' encoding='ISO-8859-1'?>\r\n"
            "<package xmlns='http://www.idpf.org/2007/opf' version='3.0'><metadata/><manifest/><spine/></package>";
        resource.SetSourceBytes(latin_bytes);
        resource.SaveToDisk(false);
        QTextCursor unrepresentable(&document);
        unrepresentable.movePosition(QTextCursor::End);
        unrepresentable.insertText(QString::fromUtf8("<!--日本-->"));
        const QString unsaved_text = resource.GetText();
        bool rejected = false;
        try {
            resource.SaveToDisk(false);
        } catch (const std::exception &) {
            rejected = true;
        }
        Require(rejected, "Unrepresentable text was silently transcoded");
        Require(ReadBytes(path) == latin_bytes, "Failed encoding save overwrote the original file");
        Require(resource.GetText() == unsaved_text && document.isModified() && document.isUndoAvailable(),
                "Failed save lost the user's edit or modified/undo state");
        document.undo();
        resource.SaveToDisk(false);
        Require(ReadBytes(path) == latin_bytes, "Undo after rejected save did not restore original bytes");

        // GBK now uses the frozen CPython table. This still checks that a real
        // resource preserves the original bytes and an ASCII insertion.
        const QByteArray gbk_bytes = "<?xml version='1.0' encoding='GBK'?>"
            "<package xmlns='http://www.idpf.org/2007/opf' xmlns:dc='http://purl.org/dc/elements/1.1/' version='3.0'>"
            "<metadata><dc:title>\xd6\xd0\xce\xc4</dc:title></metadata><manifest/><spine/></package>";
        resource.SetSourceBytes(gbk_bytes);
        Require(resource.GetText().contains(QString::fromUtf8("中文")), "GBK fallback did not decode the title");
        resource.SaveToDisk(false);
        Require(ReadBytes(path) == gbk_bytes, "GBK fallback did not preserve unchanged bytes");
        resource.SetText(QString(resource.GetText()).replace(QString::fromUtf8("中文"), QString::fromUtf8("中文 One")));
        resource.SaveToDisk(false);
        Require(ReadBytes(path) == QByteArray(gbk_bytes).replace("</dc:title>", " One</dc:title>"),
                "GBK fallback did not preserve edited encoding");

        // Declarations resolved through CPython's aliases use the frozen tables.
        const QList<QPair<QByteArray, QByteArray>> legacy_titles {
            {"GB18030", "\x95\x32\x82\x36\x81\x30\x81\x30"},  // U+20000 and U+0080 as four-byte sequences
            {"big5", "\xa4\xa4\xa4\xe5"},
            {"eucJP", "\x8f\xb0\xa1\xc6\xfc"},  // JIS X 0212 three-byte sequence
            {"uhc", "\xb0\xa1\x81\x41"},  // cp949 extension
            {"KOI8-R", "\xf2\xd5\xd3\xd3"},
        };
        for (const auto &[name, title] : legacy_titles) {
            const QByteArray bytes = "<?xml version='1.0' encoding='" + name + "'?>"
                "<package xmlns='http://www.idpf.org/2007/opf' xmlns:dc='http://purl.org/dc/elements/1.1/' version='3.0'>"
                "<metadata><dc:title>" + title + "</dc:title></metadata><manifest/><spine/></package>";
            Require(OPFSourceBytes::CanDecodeNatively(bytes), ("Frozen codec was not used for " + name).constData());
            resource.SetSourceBytes(bytes);
            resource.SaveToDisk(false);
            Require(ReadBytes(path) == bytes, ("Unchanged OPF was not preserved: " + name).constData());
            resource.SetText(QString(resource.GetText()).replace("</dc:title>", " One</dc:title>"));
            resource.SaveToDisk(false);
            Require(ReadBytes(path) == QByteArray(bytes).replace("</dc:title>", " One</dc:title>"),
                    ("Edited OPF did not keep its encoding: " + name).constData());
        }

        QString prefixed = source;
        prefixed.replace(QRegularExpression("<(/?)(package|metadata|meta|manifest|item|spine|itemref)(?=[\\s/>])"), "<\\1p:\\2");
        prefixed.replace("xmlns='http://www.idpf.org/2007/opf'", "xmlns:p='http://www.idpf.org/2007/opf'");
        prefixed.replace("dc:", "d:").replace("xmlns:dc=", "xmlns:d=");
        resource.SetText(prefixed);
        Require(resource.GetPrimaryBookTitle() == "Original", "Alternate OPF/DC prefixes broke title lookup");
        auto prefixed_metadata = resource.GetDCMetadata();
        for (auto &entry : prefixed_metadata) {
            if (entry.m_name == "dc:title") entry.m_content = "Prefixed";
        }
        resource.SetDCMetadata(prefixed_metadata);
        Require(resource.GetText() == QString(prefixed).replace("Original", "Prefixed"),
                "Editing prefixed OPF changed its original namespace syntax");

        settings.setPreserveOPFSource(false);
        resource.SetText(source);
        resource.SaveToDisk(false);
        Require(resource.GetText() != source, "Legacy formatting preference was ignored");

        settings.setPreserveOPFSource(true);
        settings.setCleanOn(0);
        const QString input = QString::fromLocal8Bit(argv[2]);
        ImportEPUB importer(input);
        const auto book = importer.GetBook();
        Require(!book->IsModified(), "Opening the valid EPUB marked it modified");
        const QByteArray imported_bytes = ReadBytes(book->GetOPF()->GetFullPath());
        Require(imported_bytes == ReadBytes(input + ".opf"), "Import rewrote original package bytes");
        ExportEPUB(input + ".unchanged.epub", book).WriteBook();
        auto chapter = qobject_cast<HTMLResource *>(book->GetFolderKeeper()->GetResourceByBookPath("OEBPS/a.xhtml"));
        Require(chapter != nullptr, "Fixture chapter is missing");
        chapter->SetText(QString(chapter->GetText()).replace("Original paragraph", "Changed paragraph"));
        book->SetModified(true);
        ExportEPUB(input + ".edited.epub", book).WriteBook();

        auto *book_opf = book->GetOPF();
        const QString source_before_repair = book_opf->GetText();
        const QString wrong_type = QString(source_before_repair).replace(
            "href='a.xhtml' media-type='application/xhtml+xml'", "href='a.xhtml' media-type='text/plain'");
        Require(wrong_type != source_before_repair, "Cannot introduce a manifest media type error");
        ValidationResultsView validation;
        validation.SetBook(book);
        auto *table = validation.findChild<QTableWidget *>();
        Require(table != nullptr, "Validation results table is missing");
        // The package tab has not been opened yet. F7 must still edit the
        // active OPF, exclude extension elements and support a single undo.
        const QString chapterItem = "<item id='a' href='a.xhtml' media-type='application/xhtml+xml'/>";
        QString duplicates = source_before_repair;
        duplicates.replace(chapterItem, chapterItem + "\n  <!-- keep this comment -->\n  " + chapterItem + "\n  " + chapterItem);
        Require(duplicates.count(chapterItem) == 3, "Could not prepare duplicate OPF entries");
        book_opf->SetText(duplicates);
        validation.ValidateCurrentBook();
        validation.hide();
        QList<int> offsets;
        for (int row = 0; row < table->rowCount(); ++row) {
            auto *message = table->item(row, 3);
            if (message && message->text().contains("重复") && message->text().contains("a.xhtml"))
                offsets.append(table->item(row, 2)->text().toInt());
        }
        const int second = duplicates.indexOf("a.xhtml", duplicates.indexOf(chapterItem) + chapterItem.size());
        Require(offsets == QList<int>{second, int(duplicates.lastIndexOf("a.xhtml"))},
                "F7 did not locate the two duplicate hrefs in the editable OPF");
        const QString repaired = book_opf->GetText();
        Require(repaired.count(chapterItem) == 1 && repaired.contains("<!-- keep this comment -->") &&
                repaired.contains("<x:item id='extension-only'") && repaired.contains("<itemref idref='a'"),
                "F7 did not preserve the first manifest entry, extension, comment and spine");
        auto &opf_document = book_opf->GetTextDocumentForWriting();
        Require(opf_document.isUndoAvailable(), "F7 duplicate repair cannot be undone");
        opf_document.undo();
        Require(book_opf->GetText() == duplicates, "Undo lost duplicate OPF entries");
        QString conflicting = source_before_repair;
        conflicting.replace(chapterItem, chapterItem + "\n  <item id='a' href='a.xhtml' media-type='application/xhtml+xml' properties='mathml'/>");
        book_opf->SetText(conflicting);
        validation.ValidateCurrentBook();
        validation.hide();
        Require(book_opf->GetText() == conflicting, "F7 silently removed conflicting manifest attributes");
        Require(!table->findItems("属性不同", Qt::MatchContains).isEmpty(),
                "F7 did not flag conflicting manifest attributes for manual review");

        book_opf->SetText(wrong_type);
        OPFTab opf_tab(book_opf);
        book->SetModified(false);
        validation.ValidateCurrentBook();
        validation.hide();
        app.processEvents();
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto *message = table->item(row, 3);
            Require(!message || !message->text().contains("xmlns:dc"),
                    "F7 reported a valid inherited Dublin Core namespace as absent");
        }
        if (book_opf->GetText() != source_before_repair) {
            std::cerr << "Expected:\n" << source_before_repair.toStdString()
                      << "\nActual:\n" << book_opf->GetText().toStdString() << '\n';
            for (int row = 0; row < table->rowCount(); ++row) {
                if (auto *message = table->item(row, 3)) std::cerr << message->text().toStdString() << '\n';
            }
        }
        Require(book_opf->GetText() == source_before_repair, "Validation changed OPF source outside the repair");
        Require(book->IsModified(), "OPF repair did not mark the book modified");
        Require(opf_document.isUndoAvailable(), "OPF repair was not recorded in undo history");
        opf_document.undo();
        Require(book_opf->GetText() == wrong_type, "Undo did not restore the OPF before validation");
        std::cout << "Native OPF resource regression passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
