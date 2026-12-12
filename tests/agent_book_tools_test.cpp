#include <cstdlib>
#include <iostream>

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "Agent/Execution/MemoryBookWorkspace.h"
#include "Agent/Execution/PatchRange.h"
#include "Agent/Tools/BookTools.h"
#include "Agent/Tools/ToolRegistry.h"

namespace
{

void Require(bool condition, const char *message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

} // namespace

int main()
{
    using namespace SigilAgent;
    MemoryBookWorkspace book = MemoryBookWorkspace::samplePhysicsBook();
    ToolRegistry registry;
    registerBookTools(&registry, &book);

    auto run = [&](const QString &name, const QJsonObject &arguments) {
        IAgentTool *tool = registry.find(name);
        Require(tool != nullptr, "shipped tool missing from registry");
        return tool->execute(arguments);
    };

    {
        const QJsonArray reads{QJsonObject{{"resource_id", "ch2"}}, QJsonObject{{"resource_id", "ch1"}}};
        const auto fragments = run("resource.read_many", {{"items", reads}}).data.value("items").toArray();
        Require(fragments.size() == 2 && fragments.first().toObject().value("resource_id") == "ch2", "batch order");
        const auto original = book.resourceText("ch1");
        const auto revision = fragments.last().toObject().value("resource_revision");
        Require(book.beginTransaction("batch").ok, "begin batch");
        const auto patch = [&](const QJsonArray &items) {
            return run("resource.patch_batch", {{"resource_id", "ch1"}, {"expected_resource_revision", revision}, {"items", items}});
        };
        const QJsonObject a{{"expected_text", "Water boils"}, {"text", "Liquid boils"}};
        const QJsonObject b{{"expected_text", "100 degrees"}, {"text", "100°C"}};
        Require(patch({a, a}).code == "PATCH_OVERLAP" && !patch({a, QJsonObject{{"expected_text", "not found"}, {"text", ""}}}).ok
                && book.workingText("ch1") == original, "failed batch staged partial edits");
        Require(patch({a,b}).ok && book.workingText("ch1").contains("Liquid boils at 100°C")
                && book.resourceText("ch1") == original, "patch batch must use a shared staged snapshot");
        Require(book.rollbackTransaction().ok, "rollback patch batch");
    }
    const QJsonArray schemas = registry.openaiToolSchemas();
    Require(!schemas.isEmpty(), "openai tool schemas must be published");
    for (const QJsonValue &value : schemas) {
        const QString wire = value.toObject()
                                 .value(QStringLiteral("function")).toObject()
                                 .value(QStringLiteral("name")).toString();
        Require(ToolRegistry::isValidWireName(wire),
                "OpenAI/DeepSeek tool names must match ^[a-zA-Z0-9_-]+$");
        Require(!wire.contains(QLatin1Char('.')),
                "dots are invalid in the Chat Completions tool name");
    }
    Require(registry.find(QStringLiteral("book_summary")) == registry.find(QStringLiteral("book.summary")),
            "wire names must resolve to the same shipped tool as dotted names");
    Require(ToolRegistry::toWireName(QStringLiteral("book.summary")) == QStringLiteral("book_summary"),
            "book.summary must be sent as book_summary");
    const QJsonArray read_only_schemas = registry.openaiToolSchemas(
        [](const AgentToolDescriptor &descriptor) {
            return !descriptor.mutatesBook;
        });
    Require(!read_only_schemas.isEmpty()
                && read_only_schemas.size() < schemas.size(),
            "schema filters must publish a strict read-only subset");
    for (const QJsonValue &value : read_only_schemas) {
        const QString wire = value.toObject()
                                 .value(QStringLiteral("function")).toObject()
                                 .value(QStringLiteral("name")).toString();
        Require(registry.find(wire) != nullptr
                    && !registry.find(wire)->descriptor().mutatesBook,
                "filtered schemas must retain only accepted descriptors");
    }

    const QString paragraph_impact = humanReadableImpact(
        QStringLiteral("paragraphs.apply"),
        QJsonObject {
            { QStringLiteral("plan_id"), QStringLiteral("plan-123") },
            { QStringLiteral("plan_digest"), QStringLiteral("digest-456") },
            { QStringLiteral("expected_book_revision"), 17 }
        });
    Require(paragraph_impact.contains(QStringLiteral("plan-123"))
                && paragraph_impact.contains(QStringLiteral("digest-456"))
                && paragraph_impact.contains(QStringLiteral("17"))
                && paragraph_impact.contains(QStringLiteral("unchanged")),
            "paragraph approval impact must identify the reviewed plan and staging boundary");

    const QString toc_impact = humanReadableImpact(
        QStringLiteral("toc.apply_transform"),
        QJsonObject {
            { QStringLiteral("plan_id"), QStringLiteral("toc-plan-123") },
            { QStringLiteral("plan_digest"), QStringLiteral("toc-digest-456") },
            { QStringLiteral("expected_book_revision"), 19 }
        });
    Require(toc_impact.contains(QStringLiteral("toc-plan-123"))
                && toc_impact.contains(QStringLiteral("toc-digest-456"))
                && toc_impact.contains(QStringLiteral("19"))
                && toc_impact.contains(QStringLiteral("XHTML headings"))
                && toc_impact.contains(QStringLiteral("unchanged")),
            "TOC approval impact must identify the plan and navigation-only staging boundary");

    const ToolResult summary = run(QStringLiteral("book.summary"), QJsonObject());
    Require(summary.ok && summary.data.value(QStringLiteral("title")).toString() == QStringLiteral("Junior Physics"),
            "book.summary must return the fixture title");
    Require(summary.data.value(QStringLiteral("title_length")).toInt() == 14
                && !summary.data.value(QStringLiteral("title_truncated")).toBool()
                && summary.data.value(QStringLiteral("language_length")).toInt() == 5
                && !summary.data.value(QStringLiteral("language_truncated")).toBool()
                && summary.data.value(QStringLiteral("spine_count")).toInt() == 2,
            "book.summary must report complete short fields and the real spine count");

    MemoryBookWorkspace bounded_summary_book;
    bounded_summary_book.setMetadata(QJsonObject {
        { QStringLiteral("title"),
          QString(700, QLatin1Char('t')) + QStringLiteral("TITLE-TAIL") },
        { QStringLiteral("language"),
          QString(200, QLatin1Char('l')) + QStringLiteral("LANGUAGE-TAIL") }
    });
    bounded_summary_book.setEpubVersion(
        QString(100, QLatin1Char('v')) + QStringLiteral("VERSION-TAIL"));
    ToolRegistry bounded_summary_registry;
    registerBookTools(&bounded_summary_registry, &bounded_summary_book);
    const ToolResult bounded_summary = bounded_summary_registry.find(
        QStringLiteral("book.summary"))->execute(QJsonObject());
    Require(bounded_summary.ok
                && bounded_summary.data.value(QStringLiteral("title")).toString().size()
                    == 512
                && bounded_summary.data.value(QStringLiteral("title_length")).toInt()
                    == 710
                && bounded_summary.data.value(QStringLiteral("title_truncated")).toBool()
                && bounded_summary.data.value(QStringLiteral("language")).toString().size()
                    == 128
                && bounded_summary.data.value(QStringLiteral("language_length")).toInt()
                    == 213
                && bounded_summary.data.value(QStringLiteral("language_truncated")).toBool()
                && bounded_summary.data.value(QStringLiteral("epub_version")).toString().size()
                    == 64
                && bounded_summary.data.value(
                       QStringLiteral("epub_version_length")).toInt() == 112
                && bounded_summary.data.value(
                       QStringLiteral("epub_version_truncated")).toBool()
                && !QJsonDocument(bounded_summary.data).toJson().contains("TITLE-TAIL")
                && !QJsonDocument(bounded_summary.data).toJson().contains("LANGUAGE-TAIL")
                && !QJsonDocument(bounded_summary.data).toJson().contains("VERSION-TAIL"),
            "book.summary must bound every model-visible package identity string");

    const ToolResult resources = run(QStringLiteral("book.resources"), QJsonObject());
    Require(resources.data.value(QStringLiteral("resources")).toArray().size() >= 4,
            "book.resources must list fixture files");
    Require(resources.data.value(QStringLiteral("total_count")).toInt() >= 4
                && !resources.data.value(QStringLiteral("has_more")).toBool(),
            "small resource inventories must publish complete pagination metadata");

    const ToolResult spine = run(QStringLiteral("book.spine"), QJsonObject());
    Require(spine.data.value(QStringLiteral("spine")).toArray().size() == 2,
            "book.spine must list both chapters");

    const ToolResult toc = run(QStringLiteral("book.toc"), QJsonObject());
    Require(toc.data.value(QStringLiteral("toc")).toArray().first().toObject()
                .value(QStringLiteral("label")).toString().contains(QStringLiteral("Heat")),
            "book.toc must return real labels");

    MemoryBookWorkspace paginated_book;
    QStringList paginated_spine;
    QJsonArray paginated_toc;
    for (int index = 0; index < 235; ++index) {
        MemoryResource item;
        item.id = QStringLiteral("page-%1").arg(index);
        item.bookPath = index < 55
            ? QStringLiteral("OEBPS/Styles/style-%1.css").arg(index)
            : QStringLiteral("OEBPS/Text/page-%1.xhtml").arg(index);
        item.kind = index < 55 ? QStringLiteral("css") : QStringLiteral("xhtml");
        item.mediaType = index < 55 ? QStringLiteral("text/css")
                                    : QStringLiteral("application/xhtml+xml");
        item.text = index < 55 ? QStringLiteral("p { color: #%1; }").arg(index)
                               : QStringLiteral("<p>Page %1</p>").arg(index);
        paginated_book.addResource(item);
        if (index < 225) paginated_spine.append(item.id);
        if (index < 215) {
            paginated_toc.append(QJsonObject {
                { QStringLiteral("label"), QStringLiteral("Entry %1").arg(index) },
                { QStringLiteral("href"), item.bookPath },
                { QStringLiteral("level"), 1 }
            });
        }
    }
    paginated_book.setSpine(paginated_spine);
    paginated_book.setToc(paginated_toc);
    QJsonObject paginated_metadata {
        { QStringLiteral("title"), QStringLiteral("Metadata Pagination") },
        { QStringLiteral("language"), QStringLiteral("en") }
    };
    for (int index = 0; index < 125; ++index) {
        paginated_metadata.insert(
            QStringLiteral("field-%1").arg(index, 3, 10, QLatin1Char('0')),
            QStringLiteral("value-%1").arg(index));
    }
    paginated_metadata.insert(
        QStringLiteral("field-023"),
        QString(10000, QLatin1Char('x')) + QStringLiteral("END"));
    paginated_book.setMetadata(paginated_metadata);
    ToolRegistry paginated_registry;
    registerBookTools(&paginated_registry, &paginated_book);
    auto run_paginated = [&](const QString &name, const QJsonObject &arguments) {
        IAgentTool *tool = paginated_registry.find(name);
        Require(tool != nullptr, "paginated inventory tool missing");
        return tool->execute(arguments);
    };
    const ToolResult resource_page = run_paginated(
        QStringLiteral("book.resources"), QJsonObject());
    Require(resource_page.data.value(QStringLiteral("resources")).toArray().size() == 100
                && resource_page.data.value(QStringLiteral("total_count")).toInt() == 235
                && resource_page.data.value(QStringLiteral("returned_count")).toInt() == 100
                && resource_page.data.value(QStringLiteral("has_more")).toBool()
                && resource_page.data.value(QStringLiteral("next_offset")).toInt() == 100,
            "resource inventory defaults must return a bounded first page");
    const QJsonObject resource_page_properties = paginated_registry
        .find(QStringLiteral("book.resources"))->descriptor().inputSchema
        .value(QStringLiteral("properties")).toObject();
    Require(resource_page_properties.value(QStringLiteral("offset")).toObject()
                    .value(QStringLiteral("minimum")).toInt() == 0
                && resource_page_properties.value(QStringLiteral("limit")).toObject()
                       .value(QStringLiteral("default")).toInt() == 100
                && resource_page_properties.value(QStringLiteral("limit")).toObject()
                       .value(QStringLiteral("maximum")).toInt() == 200,
            "resource pagination schema must disclose its default and hard bounds");
    const ToolResult resource_tail = run_paginated(
        QStringLiteral("book.resources"), QJsonObject {
            { QStringLiteral("offset"), 200 },
            { QStringLiteral("limit"), 999 }
        });
    Require(resource_tail.data.value(QStringLiteral("resources")).toArray().size() == 35
                && resource_tail.data.value(QStringLiteral("limit")).toInt() == 200
                && !resource_tail.data.value(QStringLiteral("has_more")).toBool()
                && !resource_tail.data.contains(QStringLiteral("next_offset")),
            "resource inventory tails must clamp limits and terminate pagination");
    const ToolResult spine_page = run_paginated(
        QStringLiteral("book.spine"), QJsonObject {
            { QStringLiteral("offset"), 100 },
            { QStringLiteral("limit"), 10 }
        });
    Require(spine_page.data.value(QStringLiteral("spine")).toArray().size() == 10
                && spine_page.data.value(QStringLiteral("spine")).toArray().first()
                       .toObject().value(QStringLiteral("index")).toInt() == 100
                && spine_page.data.value(QStringLiteral("next_offset")).toInt() == 110,
            "spine pages must preserve original reading-order indices");
    const ToolResult toc_tail = run_paginated(
        QStringLiteral("book.toc"), QJsonObject {
            { QStringLiteral("offset"), 200 },
            { QStringLiteral("limit"), 100 }
        });
    Require(toc_tail.data.value(QStringLiteral("toc")).toArray().size() == 15
                && toc_tail.data.value(QStringLiteral("toc")).toArray().first()
                       .toObject().value(QStringLiteral("label")).toString()
                    == QStringLiteral("Entry 200")
                && !toc_tail.data.value(QStringLiteral("has_more")).toBool(),
            "TOC pagination must return the requested stable tail");
    const ToolResult metadata_page = run_paginated(
        QStringLiteral("book.metadata"), QJsonObject());
    const QString metadata_digest = metadata_page.data.value(
        QStringLiteral("metadata_digest")).toString();
    Require(metadata_page.data.value(QStringLiteral("entries")).toArray().size() == 20
                && metadata_page.data.value(QStringLiteral("total_count")).toInt() == 127
                && metadata_page.data.value(QStringLiteral("returned_count")).toInt() == 20
                && metadata_page.data.value(QStringLiteral("next_offset")).toInt() == 20
                && metadata_digest.size() == 64
                && metadata_page.data.value(QStringLiteral("title")).toString()
                    == QStringLiteral("Metadata Pagination"),
            "metadata inventory defaults must return a bounded first page and stable digest");
    const QJsonObject metadata_page_properties = paginated_registry
        .find(QStringLiteral("book.metadata"))->descriptor().inputSchema
        .value(QStringLiteral("properties")).toObject();
    Require(metadata_page_properties.value(QStringLiteral("offset")).toObject()
                    .value(QStringLiteral("minimum")).toInt() == 0
                && metadata_page_properties.value(QStringLiteral("limit")).toObject()
                       .value(QStringLiteral("default")).toInt() == 20
                && metadata_page_properties.value(QStringLiteral("limit")).toObject()
                       .value(QStringLiteral("maximum")).toInt() == 50,
            "metadata pagination schema must disclose its default and hard bounds");
    const ToolResult metadata_tail = run_paginated(
        QStringLiteral("book.metadata"), QJsonObject {
            { QStringLiteral("offset"), 20 },
            { QStringLiteral("limit"), 999 }
        });
    const QJsonObject long_metadata_preview = metadata_tail.data
        .value(QStringLiteral("entries")).toArray().at(3).toObject();
    Require(metadata_tail.data.value(QStringLiteral("entries")).toArray().size() == 50
                && metadata_tail.data.value(QStringLiteral("limit")).toInt() == 50
                && metadata_tail.data.value(QStringLiteral("metadata_digest")).toString()
                    == metadata_digest
                && long_metadata_preview.value(QStringLiteral("index")).toInt() == 23
                && long_metadata_preview.value(QStringLiteral("name")).toString()
                    == QStringLiteral("field-023")
                && long_metadata_preview.value(QStringLiteral("content")).toString().size()
                    == 512
                && long_metadata_preview.value(QStringLiteral("content_length")).toInt()
                    == 10003
                && long_metadata_preview.value(QStringLiteral("content_truncated")).toBool(),
            "metadata pages must clamp item counts and bound individual content previews");
    const QJsonObject metadata_fragment_properties = paginated_registry
        .find(QStringLiteral("metadata.read_fragment"))->descriptor().inputSchema
        .value(QStringLiteral("properties")).toObject();
    Require(metadata_fragment_properties.value(QStringLiteral("offset")).toObject()
                    .value(QStringLiteral("default")).toInt() == 0
                && metadata_fragment_properties.value(QStringLiteral("limit")).toObject()
                       .value(QStringLiteral("default")).toInt() == 2048
                && metadata_fragment_properties.value(QStringLiteral("limit")).toObject()
                       .value(QStringLiteral("maximum")).toInt() == 8192,
            "metadata fragment schema must disclose its default and hard bounds");
    const ToolResult metadata_fragment = run_paginated(
        QStringLiteral("metadata.read_fragment"), QJsonObject {
            { QStringLiteral("index"), 23 },
            { QStringLiteral("metadata_digest"), metadata_digest },
            { QStringLiteral("offset"), 500 },
            { QStringLiteral("limit"), 99999 }
        });
    Require(metadata_fragment.ok
                && metadata_fragment.data.value(QStringLiteral("offset")).toInt() == 500
                && metadata_fragment.data.value(QStringLiteral("limit")).toInt() == 8192
                && metadata_fragment.data.value(QStringLiteral("length")).toInt() == 8192
                && metadata_fragment.data.value(QStringLiteral("total")).toInt() == 10003
                && metadata_fragment.data.value(QStringLiteral("truncated")).toBool()
                && metadata_fragment.data.value(QStringLiteral("continuation")).toInt()
                    == 8692,
            "metadata fragment reads must clamp oversized requests and publish continuation");
    const ToolResult metadata_fragment_tail = run_paginated(
        QStringLiteral("metadata.read_fragment"), QJsonObject {
            { QStringLiteral("index"), 23 },
            { QStringLiteral("metadata_digest"), metadata_digest },
            { QStringLiteral("offset"), 8692 }
        });
    Require(metadata_fragment_tail.ok
                && metadata_fragment_tail.data.value(QStringLiteral("text")).toString()
                       .endsWith(QStringLiteral("END"))
                && !metadata_fragment_tail.data.value(QStringLiteral("truncated")).toBool()
                && !metadata_fragment_tail.data.contains(QStringLiteral("continuation")),
            "metadata fragment tails must preserve exact content and terminate");
    paginated_metadata.insert(QStringLiteral("field-000"),
                              QStringLiteral("changed-value"));
    paginated_book.setMetadata(paginated_metadata);
    const ToolResult stale_metadata_fragment = run_paginated(
        QStringLiteral("metadata.read_fragment"), QJsonObject {
            { QStringLiteral("index"), 23 },
            { QStringLiteral("metadata_digest"), metadata_digest }
        });
    Require(!stale_metadata_fragment.ok
                && stale_metadata_fragment.code == QStringLiteral("METADATA_CHANGED")
                && stale_metadata_fragment.data.value(
                       QStringLiteral("actual_metadata_digest")).toString()
                    != metadata_digest,
            "metadata fragment reads must fail closed when the inventory digest changes");
    const ToolResult css_page = run_paginated(
        QStringLiteral("style.stylesheets"), QJsonObject());
    Require(css_page.data.value(QStringLiteral("stylesheets")).toArray().size() == 12
                && css_page.data.value(QStringLiteral("total_count")).toInt() == 55
                && css_page.data.value(QStringLiteral("next_offset")).toInt() == 12,
            "stylesheet reads must use a smaller bounded default page");
    const QJsonObject css_page_properties = paginated_registry
        .find(QStringLiteral("style.stylesheets"))->descriptor().inputSchema
        .value(QStringLiteral("properties")).toObject();
    Require(css_page_properties.value(QStringLiteral("limit")).toObject()
                    .value(QStringLiteral("default")).toInt() == 12
                && css_page_properties.value(QStringLiteral("limit")).toObject()
                       .value(QStringLiteral("maximum")).toInt() == 50,
            "stylesheet pagination schema must disclose its smaller text-page bound");
    const ToolResult css_tail = run_paginated(
        QStringLiteral("style.stylesheets"), QJsonObject {
            { QStringLiteral("offset"), 48 },
            { QStringLiteral("limit"), 50 }
        });
    Require(css_tail.data.value(QStringLiteral("stylesheets")).toArray().size() == 7
                && !css_tail.data.value(QStringLiteral("has_more")).toBool(),
            "stylesheet pagination must expose the final bounded page");

    MemoryBookWorkspace diagnostic_book;
    QStringList diagnostic_spine;
    for (int index = 0; index < 235; ++index) {
        MemoryResource page;
        page.id = QStringLiteral("diagnostic-page-%1").arg(index);
        page.bookPath = QStringLiteral("OEBPS/Text/diagnostic-%1.xhtml").arg(index);
        page.kind = QStringLiteral("xhtml");
        page.mediaType = QStringLiteral("application/xhtml+xml");
        page.text = QStringLiteral("<html><p>Missing body %1</p></html>").arg(index);
        diagnostic_book.addResource(page);
        diagnostic_spine.append(page.id);
        if (index < 225) {
            MemoryResource image;
            image.id = QStringLiteral("diagnostic-image-%1").arg(index);
            image.bookPath = QStringLiteral("OEBPS/Images/unused-%1.png").arg(index);
            image.kind = QStringLiteral("image");
            image.mediaType = QStringLiteral("image/png");
            image.binary = QByteArray("PNG");
            diagnostic_book.addResource(image);

            MemoryResource font;
            font.id = QStringLiteral("diagnostic-font-%1").arg(index);
            font.bookPath = QStringLiteral("OEBPS/Fonts/font-%1.otf").arg(index);
            font.kind = QStringLiteral("font");
            font.mediaType = QStringLiteral("font/otf");
            font.binary = QByteArray("OTTO-DIAGNOSTIC");
            diagnostic_book.addResource(font);
        }
        if (index < 215) {
            MemoryResource sheet;
            sheet.id = QStringLiteral("diagnostic-css-%1").arg(index);
            sheet.bookPath = QStringLiteral("OEBPS/Styles/font-%1.css").arg(index);
            sheet.kind = QStringLiteral("css");
            sheet.mediaType = QStringLiteral("text/css");
            sheet.text = QStringLiteral(
                "@font-face { font-family: Family%1; src: url(../Fonts/font-%1.otf); }")
                             .arg(index);
            diagnostic_book.addResource(sheet);
        }
    }
    diagnostic_book.setSpine(diagnostic_spine);
    ToolRegistry diagnostic_registry;
    registerBookTools(&diagnostic_registry, &diagnostic_book);
    auto run_diagnostic = [&](const QString &name, const QJsonObject &arguments) {
        IAgentTool *tool = diagnostic_registry.find(name);
        Require(tool != nullptr, "paginated diagnostic tool missing");
        return tool->execute(arguments);
    };
    const ToolResult font_page = run_diagnostic(
        QStringLiteral("font.inventory"), QJsonObject());
    const QJsonObject font_totals = font_page.data
        .value(QStringLiteral("total_counts")).toObject();
    const QJsonObject font_returned = font_page.data
        .value(QStringLiteral("returned_counts")).toObject();
    Require(font_page.data.value(QStringLiteral("embedded_fonts")).toArray().size() == 100
                && font_page.data.value(QStringLiteral("css_families")).toArray().size() == 100
                && font_page.data.value(QStringLiteral("declared_families")).toArray().size() == 100
                && font_totals.value(QStringLiteral("embedded_fonts")).toInt() == 225
                && font_totals.value(QStringLiteral("css_families")).toInt() == 215
                && font_totals.value(QStringLiteral("declared_families")).toInt() == 215
                && font_returned.value(QStringLiteral("embedded_fonts")).toInt() == 100
                && font_page.data.value(QStringLiteral("has_more")).toBool()
                && font_page.data.value(QStringLiteral("next_offset")).toInt() == 100
                && !QJsonDocument(font_page.data).toJson().contains("OTTO-DIAGNOSTIC"),
            "font inventory must bound every array, retain totals, and omit font bytes");
    const QJsonObject font_schema = diagnostic_registry
        .find(QStringLiteral("font.inventory"))->descriptor().inputSchema
        .value(QStringLiteral("properties")).toObject();
    Require(font_schema.value(QStringLiteral("limit")).toObject()
                    .value(QStringLiteral("default")).toInt() == 100
                && font_schema.value(QStringLiteral("limit")).toObject()
                       .value(QStringLiteral("maximum")).toInt() == 200,
            "diagnostic schemas must disclose default and maximum page sizes");
    const ToolResult font_tail = run_diagnostic(
        QStringLiteral("font.inventory"), QJsonObject {
            { QStringLiteral("offset"), 200 },
            { QStringLiteral("limit"), 999 }
        });
    Require(font_tail.data.value(QStringLiteral("embedded_fonts")).toArray().size() == 25
                && font_tail.data.value(QStringLiteral("css_families")).toArray().size() == 15
                && font_tail.data.value(QStringLiteral("declared_families")).toArray().size() == 15
                && font_tail.data.value(QStringLiteral("limit")).toInt() == 200
                && !font_tail.data.value(QStringLiteral("has_more")).toBool()
                && !font_tail.data.contains(QStringLiteral("next_offset")),
            "font inventory must terminate after the longest shared-offset array");

    const ToolResult validation_page = run_diagnostic(
        QStringLiteral("book.validate"), QJsonObject());
    Require(validation_page.data.value(QStringLiteral("issues")).toArray().size() == 100
                && validation_page.data.value(QStringLiteral("issue_count")).toInt() == 235
                && validation_page.data.value(QStringLiteral("total_counts")).toObject()
                       .value(QStringLiteral("issues")).toInt() == 235
                && validation_page.data.value(QStringLiteral("next_offset")).toInt() == 100,
            "book validation must return a bounded issue page with the full issue count");
    const ToolResult check_tail = run_diagnostic(
        QStringLiteral("book.check"), QJsonObject {
            { QStringLiteral("offset"), 200 },
            { QStringLiteral("limit"), 999 }
        });
    const QJsonObject check_totals = check_tail.data
        .value(QStringLiteral("total_counts")).toObject();
    const QJsonObject check_returned = check_tail.data
        .value(QStringLiteral("returned_counts")).toObject();
    Require(check_tail.data.value(QStringLiteral("issues")).toArray().size() == 35
                && check_tail.data.value(QStringLiteral("unused_images")).toArray().size() == 25
                && check_tail.data.value(QStringLiteral("wellformed")).toArray().size() == 35
                && check_totals.value(QStringLiteral("issues")).toInt() == 235
                && check_totals.value(QStringLiteral("unused_images")).toInt() == 225
                && check_totals.value(QStringLiteral("wellformed")).toInt() == 235
                && check_returned.value(QStringLiteral("issues")).toInt() == 35
                && check_returned.value(QStringLiteral("unused_images")).toInt() == 25
                && check_returned.value(QStringLiteral("wellformed")).toInt() == 35
                && !check_tail.data.value(QStringLiteral("has_more")).toBool(),
            "book QA must page issue, unused-image, and wellformedness arrays together");

    const ToolResult metadata = run(QStringLiteral("book.metadata"), QJsonObject());
    Require(metadata.data.value(QStringLiteral("language")).toString() == QStringLiteral("zh-CN"),
            "book.metadata must return language");

    const ToolResult search = run(QStringLiteral("book.search"), QJsonObject {
        { QStringLiteral("query"), QStringLiteral("boils") }
    });
    Require(search.data.value(QStringLiteral("matches")).toArray().size() == 1
                && search.data.value(QStringLiteral("match_count")).toInt() == 1
                && search.data.value(QStringLiteral("max_matches")).toInt() == 20
                && !search.data.value(QStringLiteral("match_limit_reached")).toBool(),
            "book.search must find the fixture sentence");

    MemoryBookWorkspace bounded_literal_book;
    MemoryResource long_literal_page;
    long_literal_page.id = QStringLiteral("long-literal");
    long_literal_page.bookPath = QStringLiteral("OEBPS/Text/long-literal.xhtml");
    long_literal_page.kind = QStringLiteral("xhtml");
    long_literal_page.mediaType = QStringLiteral("application/xhtml+xml");
    const QString long_query = QString(390, QLatin1Char('q'))
        + QStringLiteral("LITERAL-TAIL-SECRET");
    long_literal_page.text = QString(24, QLatin1Char('a')) + long_query
        + QString(24, QLatin1Char('b'));
    bounded_literal_book.addResource(long_literal_page);
    MemoryResource many_literal_hits;
    many_literal_hits.id = QStringLiteral("many-literal-hits");
    many_literal_hits.bookPath = QStringLiteral("OEBPS/Text/many-literal-hits.xhtml");
    many_literal_hits.kind = QStringLiteral("xhtml");
    many_literal_hits.mediaType = QStringLiteral("application/xhtml+xml");
    many_literal_hits.text = QString(200, QLatin1Char('z'));
    bounded_literal_book.addResource(many_literal_hits);
    ToolRegistry bounded_literal_registry;
    registerBookTools(&bounded_literal_registry, &bounded_literal_book);
    auto run_bounded_literal = [&](const QJsonObject &arguments) {
        return bounded_literal_registry.find(
            QStringLiteral("book.search"))->execute(arguments);
    };
    const ToolResult long_literal_search = run_bounded_literal(QJsonObject {
        { QStringLiteral("query"), long_query },
        { QStringLiteral("max_matches"), 999 }
    });
    const QJsonObject long_literal_hit = long_literal_search.data.value(
        QStringLiteral("matches")).toArray().first().toObject();
    Require(long_literal_search.ok
                && long_literal_search.data.value(QStringLiteral("query_length")).toInt()
                    == long_query.size()
                && long_literal_search.data.value(QStringLiteral("max_matches")).toInt() == 50
                && long_literal_hit.value(QStringLiteral("offset")).toInt() == 24
                && long_literal_hit.value(QStringLiteral("snippet_offset")).toInt() == 0
                && long_literal_hit.value(QStringLiteral("match_length")).toInt()
                    == long_query.size()
                && long_literal_hit.value(QStringLiteral("snippet_length")).toInt()
                    == long_literal_page.text.size()
                && long_literal_hit.value(QStringLiteral("snippet")).toString().size() == 240
                && long_literal_hit.value(QStringLiteral("snippet_truncated")).toBool()
                && !QJsonDocument(long_literal_search.data).toJson().contains(
                    "LITERAL-TAIL-SECRET"),
            "literal search must retain source positions while bounding long snippets");
    const ToolResult capped_literal_search = run_bounded_literal(QJsonObject {
        { QStringLiteral("query"), QStringLiteral("z") },
        { QStringLiteral("max_matches"), 999 }
    });
    Require(capped_literal_search.data.value(QStringLiteral("match_count")).toInt() == 50
                && capped_literal_search.data.value(
                    QStringLiteral("match_limit_reached")).toBool(),
            "literal search must clamp and disclose its match-count bound");

    MemoryBookWorkspace paged_book;
    MemoryResource first_page_resource;
    first_page_resource.id = QStringLiteral("page-a");
    first_page_resource.bookPath = QStringLiteral("OEBPS/Text/a.xhtml");
    first_page_resource.kind = QStringLiteral("xhtml");
    first_page_resource.mediaType = QStringLiteral("application/xhtml+xml");
    first_page_resource.text = QString(37, QLatin1Char('z'));
    paged_book.addResource(first_page_resource);
    MemoryResource second_page_resource = first_page_resource;
    second_page_resource.id = QStringLiteral("page-b");
    second_page_resource.bookPath = QStringLiteral("OEBPS/Text/b.xhtml");
    second_page_resource.text = QString(41, QLatin1Char('z'));
    paged_book.addResource(second_page_resource);
    ToolRegistry paged_registry;
    registerBookTools(&paged_registry, &paged_book);
    const auto paged_search = [&](const QJsonObject &arguments) {
        return paged_registry.find(QStringLiteral("book.search"))->execute(arguments);
    };
    const QJsonObject page_query {
        { QStringLiteral("query"), QStringLiteral("z") },
        { QStringLiteral("limit"), 30 }
    };
    const ToolResult page_one = paged_search(page_query);
    const QString second_cursor = page_one.data.value(QStringLiteral("next_cursor")).toString();
    QJsonObject page_two_query = page_query;
    page_two_query.insert(QStringLiteral("cursor"), second_cursor);
    const ToolResult page_two = paged_search(page_two_query);
    QJsonObject page_three_query = page_query;
    page_three_query.insert(QStringLiteral("cursor"),
                            page_two.data.value(QStringLiteral("next_cursor")));
    const ToolResult page_three = paged_search(page_three_query);
    const QJsonArray second_matches = page_two.data.value(QStringLiteral("matches")).toArray();
    Require(page_one.ok && page_two.ok && page_three.ok
                && page_one.data.value(QStringLiteral("total_count")).toInt() == 78
                && page_one.data.value(QStringLiteral("returned_count")).toInt() == 30
                && page_one.data.value(QStringLiteral("has_more")).toBool()
                && second_matches.size() == 30
                && second_matches.at(6).toObject().value(QStringLiteral("offset")).toInt() == 36
                && second_matches.at(7).toObject().value(QStringLiteral("resource_id")).toString()
                    == second_page_resource.id
                && page_three.data.value(QStringLiteral("returned_count")).toInt() == 18
                && !page_three.data.value(QStringLiteral("has_more")).toBool(),
            "literal search pages must enumerate every occurrence across resources");
    QJsonObject count_query = page_query;
    count_query.insert(QStringLiteral("count_only"), true);
    const ToolResult counted_search = paged_search(count_query);
    Require(counted_search.ok
                && counted_search.data.value(QStringLiteral("total_count")).toInt() == 78
                && counted_search.data.value(QStringLiteral("matches")).toArray().isEmpty(),
            "count-only literal search must return an exact total without snippets");
    first_page_resource.text.append(QLatin1Char('z'));
    paged_book.addResource(first_page_resource);
    Require(paged_search(page_two_query).code == QStringLiteral("SEARCH_SNAPSHOT_STALE"),
            "search cursor must reject changed source text even without a revision bump");
    const ToolResult rejected_literal_search = run_bounded_literal(QJsonObject {
        { QStringLiteral("query"), QString(513, QLatin1Char('x')) }
    });
    const QJsonObject literal_search_schema = bounded_literal_registry.find(
        QStringLiteral("book.search"))->descriptor().inputSchema
        .value(QStringLiteral("properties")).toObject();
    Require(!rejected_literal_search.ok
                && rejected_literal_search.code == QStringLiteral("SEARCH_QUERY_TOO_LONG")
                && rejected_literal_search.data.value(
                    QStringLiteral("query_length")).toInt() == 513
                && rejected_literal_search.data.value(
                    QStringLiteral("max_query_length")).toInt() == 512
                && literal_search_schema.value(QStringLiteral("query")).toObject()
                    .value(QStringLiteral("minLength")).toInt() == 1
                && literal_search_schema.value(QStringLiteral("query")).toObject()
                    .value(QStringLiteral("maxLength")).toInt() == 512
                && literal_search_schema.value(QStringLiteral("max_matches")).toObject()
                    .value(QStringLiteral("minimum")).toInt() == 1
                && literal_search_schema.value(QStringLiteral("max_matches")).toObject()
                    .value(QStringLiteral("default")).toInt() == 20
                && literal_search_schema.value(QStringLiteral("max_matches")).toObject()
                    .value(QStringLiteral("maximum")).toInt() == 50,
            "literal search must reject oversized queries and publish schema bounds");

    const ToolResult fragment = run(QStringLiteral("resource.read_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("ch1") },
        { QStringLiteral("offset"), 0 },
        { QStringLiteral("limit"), 80 }
    });
    Require(fragment.ok && fragment.data.value(QStringLiteral("text")).toString().contains(QStringLiteral("<html")),
            "resource.read_fragment must return real XHTML text");
    Require(fragment.data.value(QStringLiteral("truncated")).toBool(),
            "bounded fragment must truncate the fixture chapter");
    const ToolResult heat = run(QStringLiteral("resource.read_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("ch1") },
        { QStringLiteral("offset"), 0 },
        { QStringLiteral("limit"), 400 }
    });
    Require(heat.data.value(QStringLiteral("text")).toString().contains(QStringLiteral("Heat")),
            "a larger bounded read must include the chapter heading");
    Require(!fragment.data.value(QStringLiteral("text")).toString().contains(QStringLiteral("OTTO-FAKE-FONT")),
            "fragment must not include font bytes");

    MemoryBookWorkspace fragment_book;
    MemoryResource long_resource;
    long_resource.id = QStringLiteral("long-text");
    long_resource.bookPath = QStringLiteral("OEBPS/Text/long.xhtml");
    long_resource.kind = QStringLiteral("xhtml");
    long_resource.mediaType = QStringLiteral("application/xhtml+xml");
    long_resource.text = QString(10000, QLatin1Char('x')) + QStringLiteral("END");
    fragment_book.addResource(long_resource);
    ToolRegistry fragment_registry;
    registerBookTools(&fragment_registry, &fragment_book);
    auto run_fragment = [&](const QJsonObject &arguments) {
        IAgentTool *tool = fragment_registry.find(
            QStringLiteral("resource.read_fragment"));
        Require(tool != nullptr, "resource fragment tool missing");
        return tool->execute(arguments);
    };
    const QJsonObject fragment_properties = fragment_registry.find(
        QStringLiteral("resource.read_fragment"))->descriptor().inputSchema
        .value(QStringLiteral("properties")).toObject();
    Require(fragment_properties.value(QStringLiteral("resource_id")).toObject()
                    .value(QStringLiteral("minLength")).toInt() == 1
                && fragment_properties.value(QStringLiteral("offset")).toObject()
                       .value(QStringLiteral("minimum")).toInt() == 0
                && fragment_properties.value(QStringLiteral("offset")).toObject()
                       .value(QStringLiteral("default")).toInt() == 0
                && fragment_properties.value(QStringLiteral("limit")).toObject()
                       .value(QStringLiteral("minimum")).toInt() == 1
                && fragment_properties.value(QStringLiteral("limit")).toObject()
                       .value(QStringLiteral("default")).toInt() == 2048
                && fragment_properties.value(QStringLiteral("limit")).toObject()
                       .value(QStringLiteral("maximum")).toInt() == 8192,
            "resource fragment schema must disclose its default and hard bounds");
    const ToolResult default_fragment = run_fragment(QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("long-text") }
    });
    Require(default_fragment.ok
                && default_fragment.data.value(QStringLiteral("offset")).toInt() == 0
                && default_fragment.data.value(QStringLiteral("limit")).toInt() == 2048
                && default_fragment.data.value(QStringLiteral("length")).toInt() == 2048
                && default_fragment.data.value(QStringLiteral("total")).toInt() == 10003
                && default_fragment.data.value(QStringLiteral("truncated")).toBool()
                && default_fragment.data.value(QStringLiteral("continuation")).toInt() == 2048,
            "resource fragment defaults must return a bounded first segment and continuation");
    const ToolResult maximum_fragment = run_fragment(QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("long-text") },
        { QStringLiteral("limit"), 99999 }
    });
    Require(maximum_fragment.ok
                && maximum_fragment.data.value(QStringLiteral("limit")).toInt() == 8192
                && maximum_fragment.data.value(QStringLiteral("length")).toInt() == 8192
                && maximum_fragment.data.value(QStringLiteral("continuation")).toInt() == 8192,
            "resource fragment reads must clamp oversized limits at runtime");
    const ToolResult minimum_fragment = run_fragment(QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("long-text") },
        { QStringLiteral("offset"), -50 },
        { QStringLiteral("limit"), 0 }
    });
    Require(minimum_fragment.ok
                && minimum_fragment.data.value(QStringLiteral("offset")).toInt() == 0
                && minimum_fragment.data.value(QStringLiteral("limit")).toInt() == 1
                && minimum_fragment.data.value(QStringLiteral("length")).toInt() == 1
                && minimum_fragment.data.value(QStringLiteral("continuation")).toInt() == 1,
            "resource fragment reads must clamp schema-bypassing negative and zero bounds");
    const ToolResult fragment_tail = run_fragment(QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("long-text") },
        { QStringLiteral("offset"), 8192 },
        { QStringLiteral("limit"), 99999 }
    });
    Require(fragment_tail.ok
                && fragment_tail.data.value(QStringLiteral("offset")).toInt() == 8192
                && fragment_tail.data.value(QStringLiteral("length")).toInt() == 1811
                && fragment_tail.data.value(QStringLiteral("text")).toString()
                       .endsWith(QStringLiteral("END"))
                && !fragment_tail.data.value(QStringLiteral("truncated")).toBool()
                && !fragment_tail.data.value(QStringLiteral("continuation")).isDouble(),
            "resource fragment tails must preserve exact text and terminate continuation");
    const ToolResult fragment_past_end = run_fragment(QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("long-text") },
        { QStringLiteral("offset"), 99999 }
    });
    Require(fragment_past_end.ok
                && fragment_past_end.data.value(QStringLiteral("offset")).toInt() == 10003
                && fragment_past_end.data.value(QStringLiteral("end")).toInt() == 10003
                && fragment_past_end.data.value(QStringLiteral("length")).toInt() == 0
                && !fragment_past_end.data.value(QStringLiteral("truncated")).toBool(),
            "resource fragment offsets past EOF must normalize to a stable empty tail");

    const ToolResult fonts = run(QStringLiteral("font.inventory"), QJsonObject());
    Require(fonts.data.value(QStringLiteral("embedded_fonts")).toArray().size() == 1,
            "font.inventory must list the embedded font");
    Require(fonts.data.value(QStringLiteral("total_counts")).toObject()
                    .value(QStringLiteral("embedded_fonts")).toInt() == 1
                && !fonts.data.value(QStringLiteral("has_more")).toBool(),
            "small font inventories must remain complete on their first page");
    Require(!QJsonDocument(fonts.data).toJson().contains("OTTO-FAKE-FONT"),
            "font.inventory must never return font bytes");

    const ToolResult css = run(QStringLiteral("style.stylesheets"), QJsonObject());
    Require(css.data.value(QStringLiteral("stylesheets")).toArray().first().toObject()
                .value(QStringLiteral("text")).toString().contains(QStringLiteral("SerifFace")),
            "style.stylesheets must return CSS text");

    const ToolResult validate = run(QStringLiteral("book.validate"), QJsonObject());
    Require(validate.data.value(QStringLiteral("ok")).toBool(),
            "valid fixture must pass book.validate");
    Require(!validate.data.value(QStringLiteral("has_more")).toBool()
                && validate.data.value(QStringLiteral("total_counts")).toObject()
                       .value(QStringLiteral("issues")).toInt() == 0,
            "small validation reports must expose complete pagination metadata");
    const ToolResult checked = run(QStringLiteral("book.check"), QJsonObject());
    Require(!checked.data.value(QStringLiteral("has_more")).toBool()
                && checked.data.value(QStringLiteral("total_counts")).toObject()
                       .value(QStringLiteral("wellformed")).toInt() == 2,
            "small QA reports must remain complete on their first page");

    const QString original = book.resourceText(QStringLiteral("ch1"));
    const quint64 original_revision = book.revision();
    Require(run(QStringLiteral("transaction.begin"), QJsonObject()).ok, "transaction.begin failed");
    const QJsonObject patch_properties = registry.find(
        QStringLiteral("resource.patch_fragment"))->descriptor().inputSchema
        .value(QStringLiteral("properties")).toObject();
    Require(patch_properties.value(QStringLiteral("expected_text")).toObject()
                    .value(QStringLiteral("maxLength")).toInt() == 8192
                && patch_properties.value(QStringLiteral("text")).toObject()
                       .value(QStringLiteral("maxLength")).toInt() == 8192,
            "patch fragment schema must disclose expected and replacement bounds");
    const QString oversized_patch_text(8193, QLatin1Char('x'));
    const ToolResult oversized_expected = run(
        QStringLiteral("resource.patch_fragment"), QJsonObject {
            { QStringLiteral("resource_id"), QStringLiteral("ch1") },
            { QStringLiteral("expected_text"), oversized_patch_text },
            { QStringLiteral("text"), QStringLiteral("small") },
            { QStringLiteral("expected_revision"),
              static_cast<qint64>(book.resourceRevision(QStringLiteral("ch1"))) }
        });
    Require(!oversized_expected.ok
                && oversized_expected.code
                    == QStringLiteral("PATCH_EXPECTED_TEXT_TOO_LARGE")
                && oversized_expected.data.value(
                       QStringLiteral("expected_text_length")).toInt() == 8193,
            "oversized expected_text must be rejected before patch resolution");
    const ToolResult oversized_replacement = run(
        QStringLiteral("resource.patch_fragment"), QJsonObject {
            { QStringLiteral("resource_id"), QStringLiteral("ch1") },
            { QStringLiteral("expected_text"), QStringLiteral("<title>Heat</title>") },
            { QStringLiteral("text"), oversized_patch_text },
            { QStringLiteral("expected_revision"),
              static_cast<qint64>(book.resourceRevision(QStringLiteral("ch1"))) }
        });
    Require(!oversized_replacement.ok
                && oversized_replacement.code
                    == QStringLiteral("PATCH_REPLACEMENT_TOO_LARGE")
                && oversized_replacement.data.value(
                       QStringLiteral("replacement_length")).toInt() == 8193,
            "oversized patch replacement must be rejected before staging");
    Require(book.resourceText(QStringLiteral("ch1")) == original,
            "rejected oversized patches must leave the live book unchanged");
    const ToolResult patched = run(QStringLiteral("resource.patch_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("ch1") },
        { QStringLiteral("expected_text"), QStringLiteral("<title>Heat</title>") },
        { QStringLiteral("text"), QStringLiteral("<title>HELLO</title>") },
        { QStringLiteral("expected_revision"), static_cast<qint64>(book.resourceRevision(QStringLiteral("ch1"))) }
    });
    Require(patched.ok && patched.previewOnly, "patch must stage a preview");
    Require(book.resourceText(QStringLiteral("ch1")) == original,
            "staged patch must not change the live book");

    const ToolResult preview = run(QStringLiteral("transaction.preview"), QJsonObject());
    Require(preview.ok && preview.previewOnly, "preview must not apply");
    Require(book.resourceText(QStringLiteral("ch1")) == original,
            "preview must leave live book unchanged");

    const ToolResult committed = run(QStringLiteral("transaction.commit"), QJsonObject {
        { QStringLiteral("expected_revision"), static_cast<qint64>(original_revision) }
    });
    Require(committed.ok && committed.applied, "commit must apply staged patch");
    Require(book.resourceText(QStringLiteral("ch1")).contains(QStringLiteral("<title>HELLO</title>")),
            "commit must write the patched text");
    Require(book.revision() != original_revision, "commit must bump book revision");

    MemoryBookWorkspace paged_preview_book;
    QStringList preview_resource_ids;
    for (int index = 0; index < 135; ++index) {
        MemoryResource resource;
        resource.id = QStringLiteral("preview-%1").arg(index, 3, 10, QLatin1Char('0'));
        resource.bookPath = QStringLiteral("OEBPS/Text/preview-%1.xhtml")
                                .arg(index, 3, 10, QLatin1Char('0'));
        resource.kind = QStringLiteral("xhtml");
        resource.mediaType = QStringLiteral("application/xhtml+xml");
        resource.text = QStringLiteral("<p>before %1</p>").arg(index);
        preview_resource_ids.append(resource.id);
        paged_preview_book.addResource(resource);
    }
    Require(paged_preview_book.beginTransaction(
                QStringLiteral("large preview")).ok,
            "large preview transaction begin failed");
    for (int index = 0; index < preview_resource_ids.size(); ++index) {
        const QString &id = preview_resource_ids.at(index);
        Require(paged_preview_book.replaceText(
                    id, QStringLiteral("<p>after %1</p>").arg(index),
                    paged_preview_book.resourceRevision(id)).ok,
                "large preview text staging failed");
    }
    for (int index = 0; index < 125; ++index) {
        Require(paged_preview_book.deleteResource(
                    preview_resource_ids.at(index)).ok,
                "large preview removal staging failed");
    }
    ToolRegistry paged_preview_registry;
    registerBookTools(&paged_preview_registry, &paged_preview_book);
    auto run_preview = [&](const QJsonObject &arguments) {
        return paged_preview_registry.find(
            QStringLiteral("transaction.preview"))->execute(arguments);
    };
    const ToolResult preview_page = run_preview(QJsonObject());
    const ToolResult preview_page_again = run_preview(QJsonObject());
    const ToolResult preview_tail = run_preview(QJsonObject {
        { QStringLiteral("offset"), 100 },
        { QStringLiteral("limit"), 999 }
    });
    const QJsonObject preview_totals = preview_page.data.value(
        QStringLiteral("total_counts")).toObject();
    const QJsonObject preview_tail_returned = preview_tail.data.value(
        QStringLiteral("returned_counts")).toObject();
    const QJsonObject preview_schema = paged_preview_registry.find(
        QStringLiteral("transaction.preview"))->descriptor().inputSchema
        .value(QStringLiteral("properties")).toObject();
    const QJsonObject full_internal_preview = paged_preview_book
        .previewTransaction().data;
    Require(preview_page.ok && preview_page.previewOnly
                && preview_page.data.value(QStringLiteral("changes")).toArray().size()
                    == 50
                && preview_page.data.value(QStringLiteral("removed")).toArray().size()
                    == 50
                && preview_totals.value(QStringLiteral("changes")).toInt() == 135
                && preview_totals.value(QStringLiteral("removed")).toInt() == 125
                && preview_page.data.value(QStringLiteral("next_offset")).toInt() == 50
                && preview_page.data.value(QStringLiteral("changes")).toArray().first()
                    .toObject().value(QStringLiteral("resource_id")).toString()
                    == QStringLiteral("preview-000")
                && preview_page.data.value(QStringLiteral("preview_digest")).toString()
                    == preview_page_again.data.value(
                        QStringLiteral("preview_digest")).toString()
                && preview_page.data.value(QStringLiteral("changes")).toArray()
                    == preview_page_again.data.value(
                        QStringLiteral("changes")).toArray()
                && preview_tail.data.value(QStringLiteral("limit")).toInt() == 100
                && preview_tail.data.value(QStringLiteral("changes")).toArray().size()
                    == 35
                && preview_tail.data.value(QStringLiteral("removed")).toArray().size()
                    == 25
                && preview_tail_returned.value(QStringLiteral("changes")).toInt() == 35
                && preview_tail_returned.value(QStringLiteral("removed")).toInt() == 25
                && !preview_tail.data.value(QStringLiteral("has_more")).toBool()
                && preview_page.data.value(QStringLiteral("preview_digest")).toString()
                    == preview_tail.data.value(
                        QStringLiteral("preview_digest")).toString()
                && preview_schema.value(QStringLiteral("limit")).toObject()
                    .value(QStringLiteral("default")).toInt() == 50
                && preview_schema.value(QStringLiteral("limit")).toObject()
                    .value(QStringLiteral("maximum")).toInt() == 100
                && full_internal_preview.value(QStringLiteral("changes")).toArray().size()
                    == 135
                && full_internal_preview.value(QStringLiteral("removed")).toArray().size()
                    == 125
                && paged_preview_book.resourceText(QStringLiteral("preview-000"))
                    == QStringLiteral("<p>before 0</p>"),
            "transaction preview must page a stable digest without changing full staged state");
    Require(paged_preview_book.replaceText(
                QStringLiteral("preview-134"),
                QStringLiteral("<p>after changed snapshot</p>"),
                paged_preview_book.resourceRevision(
                    QStringLiteral("preview-134"))).ok,
            "preview digest mutation fixture failed");
    const ToolResult changed_preview = run_preview(QJsonObject());
    Require(changed_preview.data.value(QStringLiteral("preview_digest")).toString()
                != preview_page.data.value(
                    QStringLiteral("preview_digest")).toString(),
            "preview digest must change when staged content changes between pages");
    Require(paged_preview_book.rollbackTransaction().ok,
            "large preview transaction cleanup failed");

    MemoryBookWorkspace checkpoint_book = MemoryBookWorkspace::samplePhysicsBook();
    ToolRegistry checkpoint_registry;
    registerBookTools(&checkpoint_registry, &checkpoint_book);
    auto run_checkpoint = [&](const QString &name,
                              const QJsonObject &arguments) {
        return checkpoint_registry.find(name)->execute(arguments);
    };
    for (int index = 0; index < 55; ++index) {
        Require(run_checkpoint(
                    QStringLiteral("checkpoint.create"), QJsonObject {
                        { QStringLiteral("label"),
                          QStringLiteral("checkpoint-%1").arg(index) }
                    }).ok,
                "checkpoint pagination fixture creation failed");
    }
    QStringList affected_resource_ids;
    MemoryResource long_checkpoint_resource;
    long_checkpoint_resource.id = QString(300, QLatin1Char('i'))
        + QStringLiteral("CHECKPOINT-ID-TAIL-SECRET");
    long_checkpoint_resource.bookPath = QStringLiteral(
        "OEBPS/Text/long-checkpoint-id.xhtml");
    long_checkpoint_resource.kind = QStringLiteral("xhtml");
    long_checkpoint_resource.mediaType = QStringLiteral(
        "application/xhtml+xml");
    long_checkpoint_resource.text = QStringLiteral("<p>long id</p>");
    checkpoint_book.addResource(long_checkpoint_resource);
    affected_resource_ids.append(long_checkpoint_resource.id);
    for (int index = 0; index < 40; ++index) {
        MemoryResource affected;
        affected.id = QStringLiteral("affected-%1").arg(index);
        affected.bookPath = QStringLiteral("OEBPS/Text/affected-%1.xhtml").arg(index);
        affected.kind = QStringLiteral("xhtml");
        affected.mediaType = QStringLiteral("application/xhtml+xml");
        affected.text = QStringLiteral("<p>affected %1</p>").arg(index);
        checkpoint_book.addResource(affected);
        affected_resource_ids.append(affected.id);
    }
    Require(checkpoint_book.createTaskRestorePoint(
                QStringLiteral("large guarded restore"),
                affected_resource_ids).ok,
            "guarded checkpoint fixture creation failed");
    const ToolResult checkpoint_page = run_checkpoint(
        QStringLiteral("checkpoint.list"), QJsonObject());
    const ToolResult checkpoint_tail = run_checkpoint(
        QStringLiteral("checkpoint.list"), QJsonObject {
            { QStringLiteral("offset"), 50 },
            { QStringLiteral("limit"), 999 }
        });
    const QJsonObject guarded_checkpoint = checkpoint_tail.data.value(
        QStringLiteral("checkpoints")).toArray().last().toObject();
    const ToolResult rejected_checkpoint_label = run_checkpoint(
        QStringLiteral("checkpoint.create"), QJsonObject {
            { QStringLiteral("label"), QString(257, QLatin1Char('l')) }
        });
    const QJsonObject checkpoint_schema = checkpoint_registry.find(
        QStringLiteral("checkpoint.list"))->descriptor().inputSchema
        .value(QStringLiteral("properties")).toObject();
    const QJsonObject checkpoint_create_schema = checkpoint_registry.find(
        QStringLiteral("checkpoint.create"))->descriptor().inputSchema
        .value(QStringLiteral("properties")).toObject();
    Require(checkpoint_page.data.value(QStringLiteral("checkpoints")).toArray().size()
                    == 20
                && checkpoint_page.data.value(QStringLiteral("total_count")).toInt()
                    == 56
                && checkpoint_page.data.value(QStringLiteral("next_offset")).toInt()
                    == 20
                && checkpoint_tail.data.value(QStringLiteral("checkpoints")).toArray().size()
                    == 6
                && checkpoint_tail.data.value(QStringLiteral("limit")).toInt() == 50
                && !checkpoint_tail.data.value(QStringLiteral("has_more")).toBool()
                && guarded_checkpoint.value(
                    QStringLiteral("affected_resource_count")).toInt() == 41
                && guarded_checkpoint.value(
                    QStringLiteral("returned_affected_resource_count")).toInt() == 32
                && guarded_checkpoint.value(
                    QStringLiteral("affected_resources")).toArray().size() == 32
                && guarded_checkpoint.value(
                    QStringLiteral("affected_resources")).toArray().first().toString().size()
                    == 256
                && guarded_checkpoint.value(
                    QStringLiteral("affected_resource_ids_truncated")).toBool()
                && guarded_checkpoint.value(
                    QStringLiteral("affected_resources_truncated")).toBool()
                && !QJsonDocument(checkpoint_tail.data).toJson().contains(
                    "CHECKPOINT-ID-TAIL-SECRET")
                && !rejected_checkpoint_label.ok
                && rejected_checkpoint_label.code
                    == QStringLiteral("CHECKPOINT_LABEL_TOO_LONG")
                && checkpoint_schema.value(QStringLiteral("limit")).toObject()
                    .value(QStringLiteral("default")).toInt() == 20
                && checkpoint_schema.value(QStringLiteral("limit")).toObject()
                    .value(QStringLiteral("maximum")).toInt() == 50
                && checkpoint_create_schema.value(QStringLiteral("label")).toObject()
                    .value(QStringLiteral("maxLength")).toInt() == 256,
            "checkpoint catalog must bound pages, labels, and affected-resource previews");

    MemoryBookWorkspace recovery_book = MemoryBookWorkspace::samplePhysicsBook();
    const QString recovery_ch1_before = recovery_book.resourceText(QStringLiteral("ch1"));
    const QString recovery_ch2_before = recovery_book.resourceText(QStringLiteral("ch2"));
    Require(recovery_book.beginTransaction(QStringLiteral("two chapter edit")).ok,
            "recovery transaction begin failed");
    Require(recovery_book.patchFragment(
                QStringLiteral("ch1"), -1, -1, QStringLiteral("<title>RECOVER ONE</title>"),
                recovery_book.resourceRevision(QStringLiteral("ch1")),
                QStringLiteral("<title>Heat</title>")).ok,
            "first recovery patch failed");
    Require(recovery_book.patchFragment(
                QStringLiteral("ch2"), -1, -1, QStringLiteral("<title>RECOVER TWO</title>"),
                recovery_book.resourceRevision(QStringLiteral("ch2")),
                QStringLiteral("<title>Light</title>")).ok,
            "second recovery patch failed");
    const BookOpResult recovery_created = recovery_book.createTaskRestorePoint(
        QStringLiteral("two chapter edit"),
        QStringList { QStringLiteral("ch1"), QStringLiteral("ch2") });
    Require(recovery_created.ok, "guarded recovery point creation failed");
    const QString recovery_id = recovery_created.data
        .value(QStringLiteral("checkpoint_id")).toString();
    Require(recovery_book.commitTransaction(recovery_book.revision()).applied,
            "recovery transaction commit failed");
    Require(recovery_book.sealTaskRestorePoint(recovery_id).ok,
            "guarded recovery point sealing failed");
    Require(!recovery_book.restoreCheckpoint(recovery_id).ok,
            "generic checkpoint restore must not bypass task conflict guards");
    const BookOpResult recovered = recovery_book.restoreTaskRestorePoint(recovery_id);
    Require(recovered.ok && recovered.applied,
            "unchanged post-task resources must be restorable");
    Require(recovery_book.resourceText(QStringLiteral("ch1")) == recovery_ch1_before
                && recovery_book.resourceText(QStringLiteral("ch2")) == recovery_ch2_before,
            "task restore must restore every affected text resource");
    Require(recovery_book.restoreTaskRestorePoint(recovery_id).code
                == QStringLiteral("TASK_ALREADY_RESTORED"),
            "task restore points must be one-shot");

    MemoryBookWorkspace conflict_book = MemoryBookWorkspace::samplePhysicsBook();
    Require(conflict_book.beginTransaction(QStringLiteral("conflicting task")).ok,
            "conflict transaction begin failed");
    Require(conflict_book.patchFragment(
                QStringLiteral("ch1"), -1, -1, QStringLiteral("<title>TASK ONE</title>"),
                conflict_book.resourceRevision(QStringLiteral("ch1")),
                QStringLiteral("<title>Heat</title>")).ok,
            "conflict first task patch failed");
    Require(conflict_book.patchFragment(
                QStringLiteral("ch2"), -1, -1, QStringLiteral("<title>TASK TWO</title>"),
                conflict_book.resourceRevision(QStringLiteral("ch2")),
                QStringLiteral("<title>Light</title>")).ok,
            "conflict second task patch failed");
    const QString conflict_id = conflict_book.createTaskRestorePoint(
        QStringLiteral("conflicting task"),
        QStringList { QStringLiteral("ch1"), QStringLiteral("ch2") })
        .data.value(QStringLiteral("checkpoint_id")).toString();
    Require(conflict_book.commitTransaction(conflict_book.revision()).applied,
            "conflicting task commit failed");
    Require(conflict_book.sealTaskRestorePoint(conflict_id).ok,
            "conflicting task seal failed");
    const QString committed_ch1 = conflict_book.resourceText(QStringLiteral("ch1"));
    Require(conflict_book.beginTransaction(QStringLiteral("later manual edit")).ok,
            "later edit begin failed");
    Require(conflict_book.patchFragment(
                QStringLiteral("ch2"), -1, -1, QStringLiteral("<title>MANUAL</title>"),
                conflict_book.resourceRevision(QStringLiteral("ch2")),
                QStringLiteral("<title>TASK TWO</title>")).ok,
            "later manual edit failed");
    Require(conflict_book.commitTransaction(conflict_book.revision()).applied,
            "later manual edit commit failed");
    const QString manual_ch2 = conflict_book.resourceText(QStringLiteral("ch2"));
    const BookOpResult conflicted = conflict_book.restoreTaskRestorePoint(conflict_id);
    Require(!conflicted.ok && conflicted.code == QStringLiteral("TASK_RESTORE_CONFLICT")
                && conflicted.data.value(QStringLiteral("live_book_unchanged")).toBool(),
            "later edits to an affected resource must block the whole restore");
    Require(conflict_book.resourceText(QStringLiteral("ch1")) == committed_ch1
                && conflict_book.resourceText(QStringLiteral("ch2")) == manual_ch2,
            "a conflicted restore must not partially mutate any resource");

    const quint64 after_first = book.revision();
    book.bumpRevision();
    Require(run(QStringLiteral("transaction.begin"), QJsonObject()).ok, "second begin failed");
    run(QStringLiteral("resource.patch_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("ch2") },
        { QStringLiteral("expected_text"), QStringLiteral("<title>Light</title>") },
        { QStringLiteral("text"), QStringLiteral("<title>Z</title>") },
        { QStringLiteral("expected_revision"), static_cast<qint64>(book.resourceRevision(QStringLiteral("ch2"))) }
    });
    const QString ch2_before = book.resourceText(QStringLiteral("ch2"));
    const ToolResult stale = run(QStringLiteral("transaction.commit"), QJsonObject {
        { QStringLiteral("expected_revision"), static_cast<qint64>(after_first) }
    });
    Require(!stale.ok && stale.code == QStringLiteral("BOOK_REVISION_CONFLICT"),
            "stale expected revision must be rejected");
    Require(book.resourceText(QStringLiteral("ch2")) == ch2_before,
            "revision conflict must leave the live book unchanged");
    run(QStringLiteral("transaction.rollback"), QJsonObject());

    MemoryBookWorkspace failing = MemoryBookWorkspace::samplePhysicsBook();
    ToolRegistry failing_registry;
    registerBookTools(&failing_registry, &failing);
    auto run_failing = [&](const QString &name, const QJsonObject &arguments) {
        return failing_registry.find(name)->execute(arguments);
    };
    const QString ch1_live = failing.resourceText(QStringLiteral("ch1"));
    const QString css_live = failing.resourceText(QStringLiteral("css"));
    failing.setInjectedFailureIndex(1);
    run_failing(QStringLiteral("transaction.begin"), QJsonObject());
    run_failing(QStringLiteral("resource.patch_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("ch1") },
        { QStringLiteral("expected_text"), QStringLiteral("<title>Heat</title>") },
        { QStringLiteral("text"), QStringLiteral("<title>Q</title>") },
        { QStringLiteral("expected_revision"), static_cast<qint64>(failing.resourceRevision(QStringLiteral("ch1"))) }
    });
    run_failing(QStringLiteral("css.update_rules"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("css") },
        { QStringLiteral("text"), QStringLiteral("body{color:red}") },
        { QStringLiteral("expected_revision"), static_cast<qint64>(failing.resourceRevision(QStringLiteral("css"))) }
    });
    const ToolResult rolled = run_failing(QStringLiteral("transaction.commit"), QJsonObject {
        { QStringLiteral("expected_revision"), static_cast<qint64>(failing.revision()) }
    });
    Require(!rolled.ok && rolled.code == QStringLiteral("TRANSACTION_ROLLED_BACK"),
            "injected mid-batch failure must roll back");
    Require(failing.resourceText(QStringLiteral("ch1")) == ch1_live
                && failing.resourceText(QStringLiteral("css")) == css_live,
            "rollback after injected failure must restore every resource");
    Require(!failing.hasOpenTransaction(), "failed commit must not leave an open transaction");

    const QString skeleton = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<!DOCTYPE html>\n\n"
        "<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\">\n"
        "<head>\n"
        "  <title></title>\n"
        "</head>\n\n"
        "<body>\n"
        "  <p>&#160;</p>\n"
        "</body>\n"
        "</html>");
    MemoryBookWorkspace title_book;
    MemoryResource page;
    page.id = QStringLiteral("s1");
    page.bookPath = QStringLiteral("OEBPS/Text/Section0001.xhtml");
    page.mediaType = QStringLiteral("application/xhtml+xml");
    page.kind = QStringLiteral("xhtml");
    page.text = skeleton;
    title_book.addResource(page);
    title_book.setSpine({ QStringLiteral("s1") });
    ToolRegistry title_registry;
    registerBookTools(&title_registry, &title_book);
    auto run_title = [&](const QString &name, const QJsonObject &arguments) {
        return title_registry.find(name)->execute(arguments);
    };
    Require(run_title(QStringLiteral("transaction.begin"), QJsonObject()).ok, "title book begin failed");

    const ToolResult titled_fragment = run_title(QStringLiteral("resource.read_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("s1") },
        { QStringLiteral("offset"), 0 },
        { QStringLiteral("limit"), 400 }
    });
    Require(titled_fragment.data.value(QStringLiteral("text")).toString().contains(QStringLiteral("<title></title>")),
            "read_fragment text must be copyable expected_text without line prefixes");
    Require(titled_fragment.data.value(QStringLiteral("start_line")).toInt() == 1,
            "read_fragment must report 1-based start_line");
    Require(!titled_fragment.data.value(QStringLiteral("lines")).toArray().isEmpty(),
            "read_fragment must list line identity for start_line");

    MemoryBookWorkspace unique_book;
    MemoryResource unique_page = page;
    unique_book.addResource(unique_page);
    unique_book.setSpine({ QStringLiteral("s1") });
    ToolRegistry unique_registry;
    registerBookTools(&unique_registry, &unique_book);
    auto run_unique = [&](const QString &name, const QJsonObject &arguments) {
        return unique_registry.find(name)->execute(arguments);
    };
    Require(run_unique(QStringLiteral("transaction.begin"), QJsonObject()).ok, "unique-text book begin failed");
    const ToolResult no_offsets = run_unique(QStringLiteral("resource.patch_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("s1") },
        { QStringLiteral("expected_text"), QStringLiteral("<title></title>") },
        { QStringLiteral("text"), QStringLiteral("<title>测试</title>") },
        { QStringLiteral("expected_revision"), static_cast<qint64>(unique_book.resourceRevision(QStringLiteral("s1"))) }
    });
    Require(no_offsets.ok, "unique expected_text must locate the title without start/end offsets");
    Require(run_unique(QStringLiteral("transaction.commit"), QJsonObject {
        { QStringLiteral("expected_revision"), static_cast<qint64>(unique_book.revision()) }
    }).applied, "unique-text patch must commit");
    Require(unique_book.resourceText(QStringLiteral("s1")).contains(QStringLiteral("<title>测试</title>")),
            "committed title must be 测试 when located only by expected_text");
    Require(!unique_book.resourceText(QStringLiteral("s1")).contains(QStringLiteral("</title>e>")),
            "unique-text commit must not leave </title>e>");

    const ToolResult missing = run_title(QStringLiteral("resource.patch_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("s1") },
        { QStringLiteral("start"), 149 },
        { QStringLiteral("end"), 164 },
        { QStringLiteral("text"), QStringLiteral("<title>测试</title>") },
        { QStringLiteral("expected_revision"), static_cast<qint64>(title_book.resourceRevision(QStringLiteral("s1"))) }
    });
    Require(!missing.ok && missing.code == QStringLiteral("PATCH_EXPECTED_TEXT_REQUIRED"),
            "a patch without expected_text must be rejected");
    Require(title_book.resourceText(QStringLiteral("s1")) == skeleton,
            "rejected patch must not change the live book");

    const ToolResult split = run_title(QStringLiteral("resource.patch_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("s1") },
        { QStringLiteral("start"), 149 },
        { QStringLiteral("end"), 164 },
        { QStringLiteral("expected_text"), skeleton.mid(149, 15) },
        { QStringLiteral("text"), QStringLiteral("<title>测试</title>") },
        { QStringLiteral("expected_revision"), static_cast<qint64>(title_book.resourceRevision(QStringLiteral("s1"))) }
    });
    Require(!split.ok && split.code == QStringLiteral("PATCH_SPLITS_MARKUP"),
            "a range that cuts through </title> must be rejected");

    const ToolResult corrected = run_title(QStringLiteral("resource.patch_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("s1") },
        { QStringLiteral("start"), 149 },
        { QStringLiteral("end"), 164 },
        { QStringLiteral("expected_text"), QStringLiteral("<title></title>") },
        { QStringLiteral("text"), QStringLiteral("<title>测试</title>") },
        { QStringLiteral("expected_revision"), static_cast<qint64>(title_book.resourceRevision(QStringLiteral("s1"))) }
    });
    Require(corrected.ok && corrected.data.value(QStringLiteral("range_corrected")).toBool(),
            "wrong offsets with a unique expected_text must be corrected");
    Require(corrected.data.value(QStringLiteral("start")).toInt() == skeleton.indexOf(QStringLiteral("<title></title>")),
            "corrected start must be the unique <title></title> occurrence");
    const ToolResult staged_read = run_title(QStringLiteral("resource.read_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("s1") },
        { QStringLiteral("offset"), 0 },
        { QStringLiteral("limit"), 400 }
    });
    const QString staged_text = staged_read.data.value(QStringLiteral("text")).toString();
    Require(staged_text.contains(QStringLiteral("<title>测试</title>")),
            "staged fragment must contain the full replacement title");
    Require(!staged_text.contains(QStringLiteral("</title>e>")),
            "corrected patch must not leave a split </title>");
    const ToolResult previewed = run_title(QStringLiteral("transaction.preview"), QJsonObject());
    Require(previewed.ok && previewed.previewOnly, "preview after corrected patch must succeed");
    Require(!previewed.data.value(QStringLiteral("changes")).toArray().isEmpty(),
            "preview must list the staged resource");
    Require(run_title(QStringLiteral("transaction.commit"), QJsonObject {
        { QStringLiteral("expected_revision"), static_cast<qint64>(title_book.revision()) }
    }).applied, "corrected title patch must commit");
    Require(title_book.resourceText(QStringLiteral("s1")).contains(QStringLiteral("<title>测试</title>")),
            "committed title must be 测试");
    Require(!title_book.resourceText(QStringLiteral("s1")).contains(QStringLiteral("</title>e>")),
            "committed XHTML must not contain the leftover e>");

    Require(rangeSplitsMarkup(skeleton, 149, 164), "the live off-by-two title range must be detected as a tag split");
    const PatchRangeResolution resolved = resolvePatchRange(skeleton, 149, 164, QStringLiteral("<title></title>"));
    Require(resolved.ok && resolved.rangeCorrected, "resolvePatchRange must unique-match <title></title>");
    const PatchRangeResolution by_text_only = resolvePatchRange(
        skeleton, -1, -1, QStringLiteral("<title></title>"));
    Require(by_text_only.ok, "resolvePatchRange must work with no character offsets");

    const QString repeated_source(2 * 1024 * 1024, QLatin1Char('x'));
    QElapsedTimer repeated_timer;
    repeated_timer.start();
    const PatchRangeResolution repeated = resolvePatchRange(
        repeated_source, -1, -1, QStringLiteral("x"));
    const qint64 repeated_milliseconds = repeated_timer.elapsed();
    const QJsonArray repeated_occurrences = repeated.data.value(
        QStringLiteral("occurrences")).toArray();
    Require(!repeated.ok
                && repeated.code == QStringLiteral("PATCH_TEXT_AMBIGUOUS")
                && repeated_occurrences.size() == 20
                && repeated.data.value(
                       QStringLiteral("occurrences_truncated")).toBool()
                && repeated.data.value(
                       QStringLiteral("occurrence_count_lower_bound")).toInt()
                    == 21,
            "repeated patch text must return only a bounded occurrence preview");
    Require(repeated_milliseconds <= 100,
            "bounded repeated-text patch resolution exceeded 100 ms");

    QElapsedTimer mismatch_timer;
    mismatch_timer.start();
    const PatchRangeResolution large_mismatch = resolvePatchRange(
        repeated_source, 0, repeated_source.size(),
        QStringLiteral("not-present"));
    const qint64 mismatch_milliseconds = mismatch_timer.elapsed();
    Require(!large_mismatch.ok
                && large_mismatch.code == QStringLiteral("PATCH_TEXT_NOT_FOUND")
                && large_mismatch.data.value(
                       QStringLiteral("actual_text")).toString().size() == 512
                && large_mismatch.data.value(
                       QStringLiteral("actual_text_length")).toInt()
                    == repeated_source.size()
                && large_mismatch.data.value(
                       QStringLiteral("actual_text_truncated")).toBool()
                && large_mismatch.data.value(
                       QStringLiteral("context")).toString().size() == 512
                && large_mismatch.data.value(
                       QStringLiteral("context_truncated")).toBool()
                && QJsonDocument(large_mismatch.data).toJson(
                       QJsonDocument::Compact).size() < 4096,
            "large mismatch diagnostics must bound actual text and context previews");
    Require(mismatch_milliseconds <= 100,
            "bounded large-range mismatch diagnostics exceeded 100 ms");

    const QString near_source = QString(1000, QLatin1Char('x'))
        + QStringLiteral("\r\n<p>Shared anchor</p>\r\n<p>Actual translation</p>\r\n");
    const PatchRangeResolution near_mismatch = resolvePatchRange(
        near_source, -1, -1,
        QStringLiteral("<p>Shared anchor</p>\n<p>Outdated translation</p>"));
    const QJsonArray near_candidates = near_mismatch.data.value(
        QStringLiteral("nearby_candidates")).toArray();
    Require(near_mismatch.code == QStringLiteral("PATCH_TEXT_NOT_FOUND")
                && near_candidates.size() == 1
                && near_candidates.first().toObject().value(
                    QStringLiteral("line")).toInt() == 2
                && near_mismatch.data.value(QStringLiteral("source_has_crlf")).toBool()
                && near_mismatch.data.value(QStringLiteral("context_start")).toInt() > 900,
            "missing cross-line text must suggest a nearby source line and newline format");

    const PatchRangeResolution direct_oversized = resolvePatchRange(
        skeleton, -1, -1, oversized_patch_text);
    Require(!direct_oversized.ok
                && direct_oversized.code
                    == QStringLiteral("PATCH_EXPECTED_TEXT_TOO_LARGE")
                && direct_oversized.data.value(
                       QStringLiteral("max_expected_text_length")).toInt()
                    == 8192,
            "direct patch resolution must enforce the expected-text hard bound");

    MemoryBookWorkspace lines_book;
    MemoryResource twice;
    twice.id = QStringLiteral("s2");
    twice.bookPath = QStringLiteral("OEBPS/Text/twice.xhtml");
    twice.mediaType = QStringLiteral("application/xhtml+xml");
    twice.kind = QStringLiteral("xhtml");
    twice.text = QStringLiteral(
        "<html><body>\n<p>alpha</p>\n<p>alpha</p>\n</body></html>");
    lines_book.addResource(twice);
    lines_book.setSpine({ QStringLiteral("s2") });
    ToolRegistry lines_registry;
    registerBookTools(&lines_registry, &lines_book);
    auto run_lines = [&](const QString &name, const QJsonObject &arguments) {
        return lines_registry.find(name)->execute(arguments);
    };
    Require(run_lines(QStringLiteral("transaction.begin"), QJsonObject()).ok, "line-disambiguation begin failed");
    const ToolResult ambiguous = run_lines(QStringLiteral("resource.patch_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("s2") },
        { QStringLiteral("expected_text"), QStringLiteral("<p>alpha</p>") },
        { QStringLiteral("text"), QStringLiteral("<p>beta</p>") },
        { QStringLiteral("expected_revision"), static_cast<qint64>(lines_book.resourceRevision(QStringLiteral("s2"))) }
    });
    Require(!ambiguous.ok && ambiguous.code == QStringLiteral("PATCH_TEXT_AMBIGUOUS"),
            "repeated expected_text without start_line must be ambiguous");
    const PatchRangeResolution line_over_range = resolvePatchRange(
        twice.text,
        twice.text.indexOf(QStringLiteral("<p>alpha</p>")),
        twice.text.indexOf(QStringLiteral("<p>alpha</p>")) + 12,
        QStringLiteral("<p>alpha</p>"), 3);
    Require(line_over_range.ok && line_over_range.rangeCorrected
                && line_over_range.start
                    == twice.text.lastIndexOf(QStringLiteral("<p>alpha</p>")),
            "start_line must retain precedence over an exact competing range");
    const ToolResult lined = run_lines(QStringLiteral("resource.patch_fragment"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("s2") },
        { QStringLiteral("expected_text"), QStringLiteral("<p>alpha</p>") },
        { QStringLiteral("start_line"), 3 },
        { QStringLiteral("text"), QStringLiteral("<p>beta</p>") },
        { QStringLiteral("expected_revision"), static_cast<qint64>(lines_book.resourceRevision(QStringLiteral("s2"))) }
    });
    Require(lined.ok, "start_line must pick one of several identical substrings");
    Require(run_lines(QStringLiteral("transaction.commit"), QJsonObject {
        { QStringLiteral("expected_revision"), static_cast<qint64>(lines_book.revision()) }
    }).applied, "line-disambiguated patch must commit");
    const QString lined_text = lines_book.resourceText(QStringLiteral("s2"));
    Require(lined_text.contains(QStringLiteral("<p>alpha</p>")) && lined_text.contains(QStringLiteral("<p>beta</p>")),
            "start_line must change only the chosen occurrence");

    MemoryBookWorkspace newline_book;
    MemoryResource newline_resource;
    newline_resource.id = QStringLiteral("newline");
    newline_resource.bookPath = QStringLiteral("OEBPS/Text/newline.xhtml");
    newline_resource.mediaType = QStringLiteral("application/xhtml+xml");
    newline_resource.kind = QStringLiteral("xhtml");
    newline_resource.text = QStringLiteral("<p>one</p>\n<p>two</p>");
    newline_book.addResource(newline_resource);
    ToolRegistry newline_registry;
    registerBookTools(&newline_registry, &newline_book);
    auto run_newline = [&](const QString &name, const QJsonObject &arguments) {
        return newline_registry.find(name)->execute(arguments);
    };
    Require(run_newline(QStringLiteral("transaction.begin"), QJsonObject()).ok,
            "newline transaction begin failed");
    const qint64 newline_revision = static_cast<qint64>(newline_book.resourceRevision(
        QStringLiteral("newline")));
    const ToolResult first_newline = run_newline(QStringLiteral("resource.patch_fragment"),
        QJsonObject {
            { QStringLiteral("resource_id"), QStringLiteral("newline") },
            { QStringLiteral("expected_text"), QStringLiteral("<p>one</p>") },
            { QStringLiteral("text"), QStringLiteral("<p>one</p>\n<p class=\"zh\">一</p>") },
            { QStringLiteral("expected_resource_revision"), newline_revision }
        });
    Require(first_newline.ok, "first multiline patch must stage");
    const ToolResult staged_newline = run_newline(QStringLiteral("resource.read_fragment"),
        QJsonObject { { QStringLiteral("resource_id"), QStringLiteral("newline") } });
    const QString staged_newline_text = staged_newline.data.value(QStringLiteral("text")).toString();
    Require(staged_newline.ok
                && staged_newline.data.value(QStringLiteral("resource_revision")).toInteger()
                    == newline_revision
                && staged_newline.data.value(QStringLiteral("book_revision")).toInteger()
                    == static_cast<qint64>(newline_book.revision())
                && staged_newline_text.contains(QStringLiteral("</p>\n<p>two</p>"))
                && !staged_newline_text.contains(QChar(0x2029)),
            "staged reads must expose both revisions and preserve source newlines");
    const ToolResult second_newline = run_newline(QStringLiteral("resource.patch_fragment"),
        QJsonObject {
            { QStringLiteral("resource_id"), QStringLiteral("newline") },
            { QStringLiteral("expected_text"), QStringLiteral("<p class=\"zh\">一</p>\n<p>two</p>") },
            { QStringLiteral("text"), QStringLiteral("<p class=\"zh\">一</p>\n<p>two</p>\n<p class=\"zh\">二</p>") },
            { QStringLiteral("expected_resource_revision"), newline_revision }
        });
    Require(second_newline.ok, "a cross-line anchor copied from the staged view must match");
    Require(run_newline(QStringLiteral("transaction.commit"), QJsonObject {
        { QStringLiteral("expected_book_revision"), static_cast<qint64>(newline_book.revision()) }
    }).applied, "newline transaction must commit");
    Require(newline_book.resourceText(QStringLiteral("newline")).count(QLatin1Char('\n')) == 3,
            "committed staged text must retain LF line breaks");
    Require(run_newline(QStringLiteral("transaction.begin"), QJsonObject()).ok,
            "second newline transaction begin failed");
    const ToolResult stale_newline = run_newline(QStringLiteral("resource.patch_fragment"),
        QJsonObject {
            { QStringLiteral("resource_id"), QStringLiteral("newline") },
            { QStringLiteral("expected_text"), QStringLiteral("<p>two</p>") },
            { QStringLiteral("text"), QStringLiteral("<p>three</p>") },
            { QStringLiteral("expected_resource_revision"), newline_revision }
        });
    Require(!stale_newline.ok
                && stale_newline.code == QLatin1String("RESOURCE_REVISION_CONFLICT")
                && stale_newline.data.value(QStringLiteral("expected_resource_revision")).toInteger()
                    == newline_revision
                && stale_newline.data.value(QStringLiteral("actual_resource_revision")).toInteger()
                    == static_cast<qint64>(newline_book.resourceRevision(QStringLiteral("newline"))),
            "stale resource revisions must report the actual resource revision");
    Require(run_newline(QStringLiteral("transaction.rollback"), QJsonObject()).ok,
            "second newline transaction rollback failed");

    MemoryBookWorkspace mixed_book;
    MemoryResource mixed_resource = newline_resource;
    mixed_resource.id = QStringLiteral("mixed-newline");
    mixed_resource.text = QStringLiteral("<p>one</p>\r\n<p>two😀</p>")
        + QChar(0x2029) + QStringLiteral("<p>three</p>");
    mixed_book.addResource(mixed_resource);
    ToolRegistry mixed_registry;
    registerBookTools(&mixed_registry, &mixed_book);
    auto run_mixed = [&](const QString &name, const QJsonObject &arguments) {
        return mixed_registry.find(name)->execute(arguments);
    };
    Require(run_mixed(QStringLiteral("transaction.begin"), QJsonObject()).ok,
            "mixed-newline transaction begin failed");
    const ToolResult mixed_patch = run_mixed(QStringLiteral("resource.patch_fragment"),
        QJsonObject {
            { QStringLiteral("resource_id"), QStringLiteral("mixed-newline") },
            { QStringLiteral("expected_text"), QStringLiteral("<p>two😀</p>") },
            { QStringLiteral("text"), QStringLiteral("<p>二😀</p>") },
            { QStringLiteral("expected_resource_revision"),
              static_cast<qint64>(mixed_book.resourceRevision(QStringLiteral("mixed-newline"))) }
        });
    const ToolResult mixed_read = run_mixed(QStringLiteral("resource.read_fragment"),
        QJsonObject { { QStringLiteral("resource_id"), QStringLiteral("mixed-newline") } });
    const QString expected_mixed = QStringLiteral("<p>one</p>\r\n<p>二😀</p>")
        + QChar(0x2029) + QStringLiteral("<p>three</p>");
    Require(mixed_patch.ok && mixed_read.ok
                && mixed_read.data.value(QStringLiteral("text")).toString()
                    == expected_mixed
                && run_mixed(QStringLiteral("transaction.commit"), QJsonObject {
                    { QStringLiteral("expected_book_revision"),
                      static_cast<qint64>(mixed_book.revision()) }
                }).applied
                && mixed_book.resourceText(QStringLiteral("mixed-newline")) == expected_mixed,
            "UTF-16 edits after CRLF must preserve CRLF, U+2029, and non-BMP text");

    MemoryBookWorkspace copy_book = MemoryBookWorkspace::samplePhysicsBook();
    ToolRegistry copy_registry;
    registerBookTools(&copy_registry, &copy_book);
    auto run_copy = [&](const QString &name, const QJsonObject &arguments) {
        return copy_registry.find(name)->execute(arguments);
    };
    Require(run_copy(QStringLiteral("transaction.begin"), QJsonObject()).ok, "copy begin failed");
    const ToolResult copied = run_copy(QStringLiteral("resource.copy"), QJsonObject {
        { QStringLiteral("resource_id"), QStringLiteral("ch1") }
    });
    Require(copied.ok && copied.previewOnly, "resource.copy must stage a new file");
    Require(copied.data.value(QStringLiteral("book_path")).toString()
                == QStringLiteral("OEBPS/Text/ch3.xhtml"),
            "copy of ch1.xhtml must pick the next unique sibling path");
    const QString staging_id = copied.data.value(QStringLiteral("resource_id")).toString();
    Require(copy_book.resourceText(QStringLiteral("ch1")).contains(QStringLiteral("Heat")),
            "copy must not change the live source before commit");
    const ToolResult staged_copy_read = run_copy(QStringLiteral("resource.read_fragment"),
        QJsonObject { { QStringLiteral("resource_id"), staging_id } });
    const qint64 staged_copy_revision = staged_copy_read.data.value(
        QStringLiteral("resource_revision")).toInteger(-1);
    const ToolResult stale_copy_patch = run_copy(QStringLiteral("resource.patch_fragment"),
        QJsonObject {
            { QStringLiteral("resource_id"), staging_id },
            { QStringLiteral("expected_text"), QStringLiteral("<title>Heat</title>") },
            { QStringLiteral("text"), QStringLiteral("<title>Copy</title>") },
            { QStringLiteral("expected_resource_revision"), staged_copy_revision + 1 }
        });
    Require(staged_copy_read.ok && staged_copy_revision > 0
                && stale_copy_patch.code == QStringLiteral("RESOURCE_REVISION_CONFLICT")
                && stale_copy_patch.data.value(
                    QStringLiteral("actual_resource_revision")).toInteger()
                    == staged_copy_revision,
            "staged new resources must report their staged revision on patch conflicts");
    Require(run_copy(QStringLiteral("transaction.commit"), QJsonObject {
        { QStringLiteral("expected_revision"), static_cast<qint64>(copy_book.revision()) }
    }).applied, "copy commit must apply");
    Require(copy_book.resourceText(staging_id).contains(QStringLiteral("Heat")),
            "committed copy must contain the source XHTML");
    bool in_spine = false;
    for (const QJsonValue &value : copy_book.spine()) {
        if (value.toObject().value(QStringLiteral("resource_id")).toString() == staging_id) {
            in_spine = true;
        }
    }
    Require(in_spine, "copied XHTML must be inserted in the spine");

    return EXIT_SUCCESS;
}
