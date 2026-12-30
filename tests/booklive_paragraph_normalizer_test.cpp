#include <QCoreApplication>
#include <QDomDocument>
#include <QRegularExpression>
#include <QString>
#include <QTextStream>

#include "BuiltinPlugins/BookLiveParagraphNormalizer.h"
#include "BuiltinPlugins/DivParagraphCssAnalyzer.h"
#include "BuiltinPlugins/DivParagraphNormalizationPlan.h"
#include "BuiltinPlugins/DivParagraphStylesheetResolver.h"

using BuiltinPlugins::BookLiveParagraphNormalizer;
using BuiltinPlugins::DivParagraphCssAnalyzer;
using BuiltinPlugins::DivParagraphNormalizationPlan;
using BuiltinPlugins::DivParagraphStylesheetResolver;

namespace
{

QString localName(const QDomNode& node)
{
    if (!node.isElement()) {
        return QString();
    }
    const QDomElement element = node.toElement();
    const QString local_name = element.localName();
    return (local_name.isEmpty() ? element.tagName() : local_name).toLower();
}

bool hasClass(const QDomElement& element, const QString& class_name)
{
    return element.attribute(QStringLiteral("class"))
        .split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts)
        .contains(class_name);
}

QDomElement findClass(const QDomNode& root, const QString& class_name)
{
    if (root.isElement() && hasClass(root.toElement(), class_name)) {
        return root.toElement();
    }
    for (QDomNode child = root.firstChild(); !child.isNull(); child = child.nextSibling()) {
        const QDomElement found = findClass(child, class_name);
        if (!found.isNull()) {
            return found;
        }
    }
    return QDomElement();
}

int countElements(const QDomNode& root, const QString& name)
{
    int count = root.isElement() && localName(root) == name ? 1 : 0;
    for (QDomNode child = root.firstChild(); !child.isNull(); child = child.nextSibling()) {
        count += countElements(child, name);
    }
    return count;
}

bool generatedParagraphContainsDiv(const QDomNode& root)
{
    if (root.isElement()) {
        const QDomElement element = root.toElement();
        if (localName(element) == QStringLiteral("p") &&
            hasClass(element, QStringLiteral("se-bl-paragraph")) &&
            countElements(element, QStringLiteral("div")) > 0) {
            return true;
        }
    }
    for (QDomNode child = root.firstChild(); !child.isNull(); child = child.nextSibling()) {
        if (generatedParagraphContainsDiv(child)) {
            return true;
        }
    }
    return false;
}

QString paragraphs(int count)
{
    QString result;
    for (int i = 0; i < count; ++i) {
        result += QStringLiteral("<div class=\"para\" style=\"line-height:1.75\">"
                                 "　正文%1<ruby>字<rt>じ</rt></ruby>。</div>")
                      .arg(i);
    }
    return result;
}

QString taggedParagraphs(int count, const QString& tag)
{
    QString result;
    for (int i = 0; i < count; ++i) {
        result += QStringLiteral("<%1 class='para' data-order=\"%2\">"
                                 "　正文%2\u00a0<ruby>字<rp>(</rp><rt>じ</rt><rp>)</rp></ruby>。"
                                 "</%1>\n")
                      .arg(tag)
                      .arg(i);
    }
    return result;
}

QString conservativeBody(const QString& paragraph_tag)
{
    return QStringLiteral("<div class=\"main\">\n"
                          "  <div class=\"content\">\n"
                          "    <div class=\"chapter-title\" data-keep=\"yes\">\n"
                          "      <!-- keep title wrapper byte-for-byte -->"
                          "<a id=\"chapter-1\"></a><h1>第一章</h1>\n"
                          "    </div>\n"
                          "    <div class=\"spacer\"><br /></div>\n"
                          "    <div class=\"scene\">◆ ◆ ◆</div>\n"
                          "    <div class=\"image\"><img src=\"cover.jpg\" /></div>\n"
                          "    <div class=\"styled\"><div class=\"inner\">题记</div></div>\n") +
        taggedParagraphs(12, paragraph_tag) +
        QStringLiteral("  </div>\n</div>");
}

QString xhtml(const QString& body, const QString& body_class = QString())
{
    return QStringLiteral(
        "<!DOCTYPE html><html xmlns=\"http://www.w3.org/1999/xhtml\" class=\"vrtl\">"
        "<head><meta charset=\"UTF-8\"/><title>x</title>"
        "<link rel=\"stylesheet\" href=\"../style/generated_styles.css\"/>"
        "<style>div, p { margin: 0; padding: 0; }</style></head>"
        "<body class=\"%1\">%2</body></html>")
        .arg(body_class, body);
}

int fail(const QString& message)
{
    QTextStream(stderr) << message << '\n';
    return 1;
}

int runTests()
{
    // BookLive can close a flow group in the middle of a paragraph, leaving
    // ruby/span nodes and the sentence ending beside the last paragraph div.
    // The following paragraphs then continue in the enclosing flow group.
    const QString split_flow = xhtml(
        QStringLiteral("<div class='main'><div class='outer-flow'>"
                       "<div class='first-group'><a id='chapter-start'/>") +
        paragraphs(12) +
        QStringLiteral("<div class='broken' style='line-height:1.75'>「途中</div>"
                       "<!-- preserve the continuation -->"
                       "<ruby>漢<rt>かん</rt></ruby><span class='tcy'>!?</span>」"
                       "</div>") + paragraphs(12) +
        QStringLiteral("</div></div>"));
    const auto split_analysis = BookLiveParagraphNormalizer::analyzeXhtmlText(split_flow);
    if (!split_analysis.safeToNormalize || split_analysis.paragraphLeaves != 25 ||
        split_analysis.convertibleLeaves != 25 || split_analysis.candidateRanges.count() != 25) {
        return fail(QStringLiteral("split BookLive flow was not fully recognized: %1")
                        .arg(split_analysis.message));
    }
    const auto split_result = BookLiveParagraphNormalizer::normalizeXhtmlText(split_flow);
    QDomDocument split_output;
    if (!split_result.ok || !split_result.changed || !split_output.setContent(split_result.text)) {
        return fail(QStringLiteral("split BookLive flow normalization failed: %1")
                        .arg(split_result.messages.join(QStringLiteral("; "))));
    }
    const QDomElement repaired = findClass(split_output, QStringLiteral("broken"));
    if (localName(repaired) != QStringLiteral("p") ||
        repaired.text() != QStringLiteral("「途中漢かん!?」") ||
        countElements(repaired, QStringLiteral("ruby")) != 1 ||
        countElements(repaired, QStringLiteral("span")) != 1 ||
        countElements(split_output, QStringLiteral("p")) != 25 ||
        localName(findClass(split_output, QStringLiteral("first-group"))) != QStringLiteral("div") ||
        localName(findClass(split_output, QStringLiteral("outer-flow"))) != QStringLiteral("div") ||
        !split_result.text.contains(QStringLiteral("preserve the continuation"))) {
        return fail(QStringLiteral("split paragraph continuation or flow wrappers were lost"));
    }
    const auto split_again = BookLiveParagraphNormalizer::normalizeXhtmlText(split_result.text);
    if (!split_again.ok || split_again.changed || split_again.text != split_result.text) {
        return fail(QStringLiteral("split BookLive flow normalization is not idempotent"));
    }
    if (BookLiveParagraphNormalizer::analyzeXhtmlText(
            split_flow, BookLiveParagraphNormalizer::Options::conservative()).safeToNormalize) {
        return fail(QStringLiteral("source-preserving preset must not move continuation nodes"));
    }
    QString blank_prefix = split_flow;
    blank_prefix.replace(QStringLiteral("「途中</div>"), QStringLiteral("　</div>"));
    const auto blank_result = BookLiveParagraphNormalizer::normalizeXhtmlText(blank_prefix);
    QDomDocument blank_output;
    if (!blank_result.ok || !blank_result.changed || !blank_output.setContent(blank_result.text) ||
        findClass(blank_output, QStringLiteral("broken")).text() != QStringLiteral("漢かん!?」") ||
        !blank_result.text.contains(QStringLiteral(">　<!-- preserve the continuation -->"))) {
        return fail(QStringLiteral("an indented paragraph split before its first ruby was skipped"));
    }
    QString text_continuation = blank_prefix;
    text_continuation.replace(QStringLiteral("　</div>"), QStringLiteral("&#x3000;</div>"));
    text_continuation.replace(QStringLiteral("<!-- preserve the continuation -->"), QString());
    text_continuation.replace(
        QStringLiteral("<ruby>漢<rt>かん</rt></ruby><span class='tcy'>!?</span>」"),
        QStringLiteral("本文<span class='tcy'> &#160; </span>」"));
    const auto text_result = BookLiveParagraphNormalizer::normalizeXhtmlText(text_continuation);
    QDomDocument text_output;
    if (!text_result.ok || !text_result.changed || !text_output.setContent(text_result.text) ||
        findClass(text_output, QStringLiteral("broken")).text() != QStringLiteral("　本文」") ||
        text_result.text.count(QChar(0x3000)) != 25 ||
        text_result.text.count(QChar(0x00a0)) != 1) {
        return fail(QStringLiteral("text-only continuation or encoded layout spacing was lost: %1")
                        .arg(text_result.messages.join(QStringLiteral("; "))));
    }
    QString unsafe_continuation = split_flow;
    unsafe_continuation.replace(QStringLiteral("<span class='tcy'>!?</span>"),
                                QStringLiteral("<span><table><tr><td>layout</td></tr></table></span>"));
    if (BookLiveParagraphNormalizer::analyzeXhtmlText(unsafe_continuation).candidate ||
        BookLiveParagraphNormalizer::normalizeXhtmlText(unsafe_continuation).ok) {
        return fail(QStringLiteral("a complex block was mistaken for a paragraph continuation"));
    }

    const QString body =
        QStringLiteral("<div class=\"main\"><div class=\"outer\"><div class=\"justify\">"
                       "<div class=\"content\"><a name=\"start\"></a>"
                       "<div class=\"image-box\"><img class=\"fit\" src=\"image.jpg\"/></div>"
                       "<div class=\"spacer\"><br/></div>"
                       "<div class=\"title-outer\" style=\"margin-top:2em\">"
                       "<div class=\"title-inner\">小节标题</div></div>") +
        paragraphs(12) +
        QStringLiteral("<div class=\"scene\">　◆　◆　◆</div>"
                       "</div></div></div></div>");
    const QString source = xhtml(body, QStringLiteral("chapter-page"));
    const BookLiveParagraphNormalizer::Analysis analysis =
        BookLiveParagraphNormalizer::analyzeXhtmlText(source);
    if (!analysis.safeToNormalize || analysis.paragraphLeaves != 12 ||
        analysis.wrappedBlockLeaves != 1 || analysis.spacerBrLeaves != 1 ||
        analysis.sceneBreaks != 1 || analysis.imageLeaves != 1 || analysis.anchorOnly != 1) {
        return fail(QStringLiteral("normal flow analysis failed: %1").arg(analysis.message));
    }

    const BookLiveParagraphNormalizer::NormalizeResult result =
        BookLiveParagraphNormalizer::normalizeXhtmlText(source);
    if (!result.ok || !result.changed ||
        result.after.pageKind != BookLiveParagraphNormalizer::PageKind::AlreadyNormalized) {
        return fail(QStringLiteral("normalization failed: %1")
                        .arg(result.messages.join(QStringLiteral("; "))));
    }

    QDomDocument output;
    if (!output.setContent(result.text)) {
        return fail(QStringLiteral("normalized output is not well-formed XML"));
    }
    const QDomElement title_outer = findClass(output, QStringLiteral("title-outer"));
    const QDomElement title_inner = findClass(output, QStringLiteral("title-inner"));
    const QDomElement spacer = findClass(output, QStringLiteral("spacer"));
    if (findClass(output, QStringLiteral("outer")).isNull() ||
        findClass(output, QStringLiteral("justify")).isNull() ||
        findClass(output, QStringLiteral("content")).isNull() ||
        localName(title_outer) != QStringLiteral("p") ||
        title_outer.attribute(QStringLiteral("style")) != QStringLiteral("margin-top:2em") ||
        localName(title_inner) != QStringLiteral("span") ||
        !hasClass(title_inner, QStringLiteral("se-bl-inner-block")) ||
        localName(spacer) != QStringLiteral("p") || countElements(spacer, QStringLiteral("br")) != 1) {
        return fail(QStringLiteral("layout, title style, or spacer was not preserved"));
    }
    if (generatedParagraphContainsDiv(output) ||
        result.text.contains(QStringLiteral("se-bl-credit")) ||
        result.text.contains(QStringLiteral("margin-top: 5em")) ||
        countElements(output, QStringLiteral("ruby")) != 12 ||
        countElements(output, QStringLiteral("rt")) != 12 ||
        !result.text.contains(QStringLiteral("name=\"start\"")) ||
        !result.text.contains(QStringLiteral("src=\"image.jpg\""))) {
        return fail(QStringLiteral("flattening or semantic preservation failed"));
    }

    const BookLiveParagraphNormalizer::NormalizeResult second =
        BookLiveParagraphNormalizer::normalizeXhtmlText(result.text);
    if (!second.ok || second.changed || second.text != result.text) {
        return fail(QStringLiteral("normalization is not idempotent"));
    }

    const BookLiveParagraphNormalizer::Options conservative =
        BookLiveParagraphNormalizer::Options::conservative();
    const QString conservative_source = xhtml(conservativeBody(QStringLiteral("div")));
    const QString conservative_expected = xhtml(conservativeBody(QStringLiteral("p")));
    const BookLiveParagraphNormalizer::Analysis conservative_analysis =
        BookLiveParagraphNormalizer::analyzeXhtmlText(conservative_source, conservative);
    if (!conservative_analysis.safeToNormalize ||
        conservative_analysis.presetId != QStringLiteral("conservative-v2") ||
        conservative_analysis.ruleVersion.isEmpty() ||
        conservative_analysis.beforeHash.length() != 64 ||
        conservative_analysis.paragraphLeaves != 12 ||
        conservative_analysis.convertibleLeaves != 12 ||
        conservative_analysis.protectedHeadingBlocks != 1 ||
        conservative_analysis.candidateRanges.count() != 12 ||
        conservative_analysis.protectedRanges.count() != 5) {
        return fail(QStringLiteral("conservative analysis or protected ranges failed: %1")
                        .arg(conservative_analysis.message));
    }

    const BookLiveParagraphNormalizer::NormalizeResult conservative_result =
        BookLiveParagraphNormalizer::normalizeXhtmlText(conservative_source, conservative);
    if (!conservative_result.ok || !conservative_result.changed ||
        conservative_result.text != conservative_expected ||
        conservative_result.text.contains(QStringLiteral("se-bl-normalized")) ||
        conservative_result.afterHash.length() != 64) {
        return fail(QStringLiteral("source-preserving conservative conversion failed: %1")
                        .arg(conservative_result.messages.join(QStringLiteral("; "))));
    }
    const BookLiveParagraphNormalizer::NormalizeResult conservative_second =
        BookLiveParagraphNormalizer::normalizeXhtmlText(conservative_result.text, conservative);
    if (!conservative_second.ok || conservative_second.changed ||
        conservative_second.text != conservative_result.text ||
        conservative_second.before.candidate ||
        !conservative_second.before.candidateRanges.isEmpty()) {
        return fail(QStringLiteral("conservative conversion did not produce an empty second plan"));
    }

    BookLiveParagraphNormalizer::Options wrapped_options = conservative;
    wrapped_options.convertSingleBlockWrappers = true;
    QString wrapped_expected = conservative_expected;
    wrapped_expected.replace(
        QStringLiteral("<div class=\"styled\"><div class=\"inner\">题记</div></div>"),
        QStringLiteral("<p class=\"styled\"><span class=\"inner\">题记</span></p>"));
    const BookLiveParagraphNormalizer::NormalizeResult wrapped_result =
        BookLiveParagraphNormalizer::normalizeXhtmlText(
            conservative_source, wrapped_options);
    if (!wrapped_result.ok || wrapped_result.text != wrapped_expected ||
        wrapped_result.before.convertibleLeaves != 13) {
        return fail(QStringLiteral("single-block source-range conversion failed: %1")
                        .arg(wrapped_result.messages.join(QStringLiteral("; "))));
    }

    const QString marked_with_new_candidates = xhtml(
        conservativeBody(QStringLiteral("div")), QStringLiteral("se-bl-normalized"));
    const BookLiveParagraphNormalizer::Analysis marked_analysis =
        BookLiveParagraphNormalizer::analyzeXhtmlText(marked_with_new_candidates, conservative);
    if (!marked_analysis.candidate || marked_analysis.convertibleLeaves != 12 ||
        marked_analysis.warnings.isEmpty()) {
        return fail(QStringLiteral("body marker hid newly added candidates"));
    }

    const QString invalid_transparent = xhtml(
        QStringLiteral("<div class=\"main\"><div class=\"content\">"
                       "<div><a href=\"x\"><div>not phrasing</div></a></div>") +
        paragraphs(12) + QStringLiteral("</div></div>"));
    const BookLiveParagraphNormalizer::Analysis invalid_analysis =
        BookLiveParagraphNormalizer::analyzeXhtmlText(invalid_transparent, conservative);
    if (invalid_analysis.pageKind != BookLiveParagraphNormalizer::PageKind::BlockLayout ||
        invalid_analysis.candidate) {
        return fail(QStringLiteral("transparent content with a block descendant did not fail closed"));
    }

    const DivParagraphCssAnalyzer::Result safe_css = DivParagraphCssAnalyzer::analyze({
        { QStringLiteral("safe.css"),
          QStringLiteral("div, p { margin: 0; }\n"
                         "@media (min-width: 10em) { body > div, body > p { text-indent: 1em; } }\n"
                         "[data-kind='div'] { color: black; }") }
    });
    if (safe_css.reviewRequired || !safe_css.dependencies.isEmpty()) {
        return fail(QStringLiteral("paired CSS selectors were reported as risky"));
    }

    const DivParagraphCssAnalyzer::Result risky_css = DivParagraphCssAnalyzer::analyze({
        { QStringLiteral("risky.css"),
          QStringLiteral("div, p { margin: 0; }\n"
                         "div.para { line-height: 1.8; }\n"
                         "p:nth-of-type(2) { margin-top: 0; }\n"
                         "@supports (display: block) { :is(div, p) + span { color: red; } }") }
    });
    if (!risky_css.reviewRequired || risky_css.dependencies.count() != 3 ||
        risky_css.dependencies.first().sourceId != QStringLiteral("risky.css")) {
        return fail(QStringLiteral("tag-dependent CSS selectors were not fully reported"));
    }

    QString css_risk_source = conservative_source;
    css_risk_source.replace(
        QStringLiteral("</head>"),
        QStringLiteral("<style>div.para { text-indent: 1em; }</style></head>"));
    const BookLiveParagraphNormalizer::Analysis css_risk_analysis =
        BookLiveParagraphNormalizer::analyzeXhtmlText(css_risk_source, conservative);
    if (!css_risk_analysis.candidate || css_risk_analysis.safeToNormalize ||
        !css_risk_analysis.cssReviewRequired ||
        css_risk_analysis.pageKind != BookLiveParagraphNormalizer::PageKind::CssRisk ||
        css_risk_analysis.cssDependencies.count() != 1) {
        return fail(QStringLiteral("CSS risk did not gate automatic normalization"));
    }
    if (BookLiveParagraphNormalizer::normalizeXhtmlText(css_risk_source, conservative).ok ||
        !BookLiveParagraphNormalizer::normalizeXhtmlText(
             css_risk_source, conservative, true).ok) {
        return fail(QStringLiteral("CSS manual-review gate failed"));
    }

    const DivParagraphCssAnalyzer::Result missing_css = DivParagraphCssAnalyzer::analyze({
        { QStringLiteral("Styles/missing.css"), QString(), false },
        { QStringLiteral("Styles/reset.css"),
          QStringLiteral("div, p { margin: 0; }"), true }
    });
    if (!missing_css.reviewRequired || missing_css.dependencies.count() != 1 ||
        !missing_css.dependencies.first().selector.isEmpty()) {
        return fail(QStringLiteral("an unresolved linked stylesheet did not require review"));
    }

    const QString resolver_xhtml = QStringLiteral(
        "<?xml-stylesheet type=\"text/css\" href=\"../Styles/pi.css\"?>"
        "<html xmlns=\"http://www.w3.org/1999/xhtml\"><head>"
        "<link rel=\"alternate stylesheet\" href=\"../Styles/main.css?x=1#top\"/>"
        "<link rel=\"stylesheet\" href=\"../Styles/missing.css\"/>"
        "<link rel=\"stylesheet\" href=\"https://example.invalid/remote.css\"/>"
        "<style>@import url('../Styles/inline.css');</style>"
        "</head><body/></html>");
    const QHash<QString, QString> resolver_css = {
        { QStringLiteral("OEBPS/Styles/main.css"),
          QStringLiteral("@import 'reset.css'; /* @import 'ignored.css'; */") },
        { QStringLiteral("OEBPS/Styles/reset.css"),
          QStringLiteral("@import 'main.css'; div, p { margin: 0; }") },
        { QStringLiteral("OEBPS/Styles/inline.css"), QStringLiteral("span { color: black; }") },
        { QStringLiteral("OEBPS/Styles/pi.css"), QStringLiteral("em { font-style: italic; }") }
    };
    const QVector<DivParagraphCssAnalyzer::Source> resolved_styles =
        DivParagraphStylesheetResolver::resolve(
            resolver_xhtml, QStringLiteral("OEBPS/Text/chapter.xhtml"), resolver_css);
    QHash<QString, bool> resolved_availability;
    for (const DivParagraphCssAnalyzer::Source& resolved : resolved_styles) {
        resolved_availability.insert(resolved.id, resolved.available);
    }
    if (resolved_styles.count() != 6 ||
        !resolved_availability.value(QStringLiteral("OEBPS/Styles/main.css")) ||
        !resolved_availability.value(QStringLiteral("OEBPS/Styles/reset.css")) ||
        !resolved_availability.value(QStringLiteral("OEBPS/Styles/inline.css")) ||
        !resolved_availability.value(QStringLiteral("OEBPS/Styles/pi.css")) ||
        resolved_availability.value(QStringLiteral("OEBPS/Styles/missing.css"), true) ||
        resolved_availability.value(QStringLiteral("https://example.invalid/remote.css"), true) ||
        resolved_availability.contains(QStringLiteral("OEBPS/Styles/ignored.css"))) {
        return fail(QStringLiteral("stylesheet link/import resolution failed"));
    }

    QString scripted_source = conservative_source;
    scripted_source.replace(
        QStringLiteral("</head>"),
        QStringLiteral("<script type=\"text/javascript\">void(0);</script></head>"));
    const BookLiveParagraphNormalizer::Analysis scripted_analysis =
        BookLiveParagraphNormalizer::analyzeXhtmlText(scripted_source, conservative);
    if (!scripted_analysis.candidate || scripted_analysis.safeToNormalize ||
        scripted_analysis.scriptElements != 1 ||
        scripted_analysis.pageKind != BookLiveParagraphNormalizer::PageKind::BlockLayout) {
        return fail(QStringLiteral("document-level script risk was not gated"));
    }

    QString fixed_source = conservative_source;
    fixed_source.replace(
        QStringLiteral("<meta charset=\"UTF-8\"/>"),
        QStringLiteral("<meta charset=\"UTF-8\"/>"
                       "<meta name=\"viewport\" content=\"width=1200\"/>"));
    const BookLiveParagraphNormalizer::Analysis fixed_analysis =
        BookLiveParagraphNormalizer::analyzeXhtmlText(fixed_source, conservative);
    if (!fixed_analysis.candidate || fixed_analysis.safeToNormalize ||
        fixed_analysis.fixedLayoutIndicators != 1) {
        return fail(QStringLiteral("fixed-layout indicator was not gated"));
    }

    const QVector<DivParagraphCssAnalyzer::Source> safe_stylesheets = {
        { QStringLiteral("Styles/safe.css"),
          QStringLiteral("div, p { margin: 0; }") }
    };
    const QVector<DivParagraphCssAnalyzer::Source> risky_stylesheets = {
        { QStringLiteral("Styles/risky.css"),
          QStringLiteral("div, p { margin: 0; } div.para { margin: 0; }") }
    };
    const QVector<DivParagraphNormalizationPlan::Input> plan_inputs = {
        { QStringLiteral("Text/chapter.xhtml"), conservative_source,
          QStringLiteral("revision-1"), safe_stylesheets },
        { QStringLiteral("Text/review.xhtml"), conservative_source,
          QStringLiteral("revision-2"), risky_stylesheets },
        { QStringLiteral("Text/done.xhtml"), conservative_expected,
          QStringLiteral("revision-3"), safe_stylesheets }
    };
    const DivParagraphNormalizationPlan::Result batch_plan =
        DivParagraphNormalizationPlan::build(plan_inputs, conservative);
    if (!batch_plan.ok || batch_plan.planId.length() != 64 ||
        batch_plan.ruleVersion.isEmpty() ||
        batch_plan.presetId != QStringLiteral("conservative-v2") ||
        batch_plan.applyFiles != 1 || batch_plan.reviewFiles != 1 ||
        batch_plan.skippedFiles != 1 || batch_plan.errorFiles != 0 ||
        batch_plan.conversionCount != 12 || batch_plan.entries.first().output != conservative_expected ||
        !DivParagraphNormalizationPlan::revisionConflicts(batch_plan, plan_inputs).isEmpty() ||
        DivParagraphNormalizationPlan::build(plan_inputs, conservative).planId != batch_plan.planId) {
        return fail(QStringLiteral("deterministic batch plan construction failed"));
    }

    const DivParagraphNormalizationPlan::Result cancelled_plan =
        DivParagraphNormalizationPlan::build(
            plan_inputs, conservative,
            [](int completed, int total) {
                Q_UNUSED(total)
                return completed < 1;
            });
    if (!cancelled_plan.cancelled || cancelled_plan.ok ||
        cancelled_plan.entries.count() != 1) {
        return fail(QStringLiteral("batch plan cancellation was not deterministic"));
    }

    QVector<DivParagraphNormalizationPlan::Input> changed_inputs = plan_inputs;
    changed_inputs[0].text += QStringLiteral("\n");
    const QStringList content_conflicts =
        DivParagraphNormalizationPlan::revisionConflicts(batch_plan, changed_inputs);
    if (content_conflicts.count() != 1 ||
        !content_conflicts.first().contains(QStringLiteral("content changed"))) {
        return fail(QStringLiteral("batch plan did not reject changed XHTML"));
    }
    changed_inputs = plan_inputs;
    changed_inputs[0].stylesheets[0].text += QStringLiteral("\nspan { color: red; }");
    const QStringList css_conflicts =
        DivParagraphNormalizationPlan::revisionConflicts(batch_plan, changed_inputs);
    if (css_conflicts.count() != 1 ||
        !css_conflicts.first().contains(QStringLiteral("stylesheet content changed"))) {
        return fail(QStringLiteral("batch plan did not reject changed CSS"));
    }
    changed_inputs = plan_inputs;
    changed_inputs[0].baseRevision = QStringLiteral("revision-new");
    const QStringList revision_conflicts =
        DivParagraphNormalizationPlan::revisionConflicts(batch_plan, changed_inputs);
    if (revision_conflicts.count() != 1 ||
        !revision_conflicts.first().contains(QStringLiteral("revision changed"))) {
        return fail(QStringLiteral("batch plan did not reject a revision conflict"));
    }

    const QString toc = xhtml(
        QStringLiteral("<div class=\"main\"><div><div><div>"
                       "<div>目次</div><div><a href=\"a.xhtml\">一</a></div>"
                       "<div><a href=\"b.xhtml\">二</a></div><div><br/></div>"
                       "<div><a href=\"c.xhtml\">三</a></div></div></div></div></div>"));
    if (BookLiveParagraphNormalizer::analyzeXhtmlText(toc).pageKind !=
        BookLiveParagraphNormalizer::PageKind::TocLike) {
        return fail(QStringLiteral("toc classification failed"));
    }

    const QString chapter_mentions_toc = xhtml(
        QStringLiteral("<div class=\"main\"><div class=\"content\">") +
        paragraphs(12) +
        QStringLiteral("<div>これは目次について説明する十分に長い本文であり、"
                       "目次ページそのものではありません。</div></div></div>"));
    if (BookLiveParagraphNormalizer::analyzeXhtmlText(
            chapter_mentions_toc, conservative).pageKind ==
        BookLiveParagraphNormalizer::PageKind::TocLike) {
        return fail(QStringLiteral("a body chapter was rejected solely for mentioning a TOC"));
    }

    const QString image = xhtml(
        QStringLiteral("<div class=\"main\"><p><img src=\"cover.jpg\"/></p></div>"),
        QStringLiteral("p-image"));
    if (BookLiveParagraphNormalizer::analyzeXhtmlText(image).pageKind !=
        BookLiveParagraphNormalizer::PageKind::ImageOrTitlePage) {
        return fail(QStringLiteral("image-page classification failed"));
    }

    const QString short_source = xhtml(
        QStringLiteral("<div class=\"main\"><div><div><div>") + paragraphs(4) +
        QStringLiteral("</div></div></div></div>"));
    const BookLiveParagraphNormalizer::Analysis short_analysis =
        BookLiveParagraphNormalizer::analyzeXhtmlText(short_source);
    if (!short_analysis.candidate || short_analysis.safeToNormalize ||
        BookLiveParagraphNormalizer::normalizeXhtmlText(short_source).ok ||
        !BookLiveParagraphNormalizer::normalizeXhtmlText(short_source, true).ok) {
        return fail(QStringLiteral("manual short-flow gate failed"));
    }

    const QString complex = xhtml(
        QStringLiteral("<div class=\"main\"><div><div><div>") + paragraphs(12) +
        QStringLiteral("<div><div><section>complex</section></div></div>"
                       "</div></div></div></div>"));
    const BookLiveParagraphNormalizer::Analysis complex_analysis =
        BookLiveParagraphNormalizer::analyzeXhtmlText(complex);
    if (complex_analysis.candidate ||
        complex_analysis.pageKind != BookLiveParagraphNormalizer::PageKind::BlockLayout) {
        return fail(QStringLiteral("complex block did not fail closed"));
    }

    // BookLive can split a spacer <div class="..."><br></br></div> right before
    // the <br></br> at the end of a nested flow group (p-006/p-007 pattern).
    const QString split_spacer = xhtml(
        QStringLiteral("<div class='main'><div class='outer-flow'>"
                       "<div class='first-group'><a id='chapter-start'/>") +
        paragraphs(12) +
        QStringLiteral("<div class='split-spacer'></div>\n      <br></br>\n"
                       "<a id='after-spacer' name='after-spacer'/></div>") +
        paragraphs(8) + QStringLiteral("</div></div>"));
    const auto split_spacer_analysis = BookLiveParagraphNormalizer::analyzeXhtmlText(split_spacer);
    if (!split_spacer_analysis.safeToNormalize ||
        split_spacer_analysis.spacerBrLeaves != 1 ||
        split_spacer_analysis.paragraphLeaves != 20 ||
        split_spacer_analysis.anchorOnly != 2 ||
        split_spacer_analysis.convertibleLeaves != 21 ||
        split_spacer_analysis.candidateRanges.count() != 21) {
        return fail(QStringLiteral("split BookLive spacer div + br was not recognized: %1")
                        .arg(split_spacer_analysis.message));
    }
    const auto split_spacer_result = BookLiveParagraphNormalizer::normalizeXhtmlText(split_spacer);
    QDomDocument split_spacer_output;
    if (!split_spacer_result.ok || !split_spacer_result.changed ||
        !split_spacer_output.setContent(split_spacer_result.text)) {
        return fail(QStringLiteral("split BookLive spacer normalization failed: %1")
                        .arg(split_spacer_result.messages.join(QStringLiteral("; "))));
    }
    const QDomElement merged_spacer = findClass(split_spacer_output, QStringLiteral("split-spacer"));
    if (localName(merged_spacer) != QStringLiteral("p") ||
        countElements(merged_spacer, QStringLiteral("br")) != 1 ||
        countElements(merged_spacer, QStringLiteral("a")) != 0 ||
        countElements(split_spacer_output, QStringLiteral("p")) != 21) {
        return fail(QStringLiteral("split spacer merge lost <br/> or swallowed following anchor"));
    }
    const auto split_spacer_again =
        BookLiveParagraphNormalizer::normalizeXhtmlText(split_spacer_result.text);
    if (!split_spacer_again.ok || split_spacer_again.changed ||
        split_spacer_again.text != split_spacer_result.text) {
        return fail(QStringLiteral("split spacer normalization is not idempotent"));
    }

    // Scene-break punctuation prefix split before ruby/text and empty div split before img.
    const QString split_dash_and_img = xhtml(
        QStringLiteral("<div class='main'><div class='outer-flow'><div class='first-group'>") +
        paragraphs(12) +
        QStringLiteral("<div class='dash-prefix'>　――</div><ruby>魔<rt>ま</rt></ruby>王が笑った。"
                       "<div class='img-prefix'></div><img class='fit' src='pic.jpg'/></div>") +
        paragraphs(4) + QStringLiteral("</div></div>"));
    const auto split_dash_result = BookLiveParagraphNormalizer::normalizeXhtmlText(split_dash_and_img);
    QDomDocument split_dash_output;
    if (!split_dash_result.ok || !split_dash_result.changed ||
        !split_dash_output.setContent(split_dash_result.text) ||
        findClass(split_dash_output, QStringLiteral("dash-prefix")).text() != QStringLiteral("　――魔ま王が笑った。") ||
        countElements(findClass(split_dash_output, QStringLiteral("img-prefix")), QStringLiteral("img")) != 1 ||
        split_dash_result.before.paragraphLeaves != 17 ||
        split_dash_result.before.imageLeaves != 1) {
        return fail(QStringLiteral("split dash prefix or split image wrapper was not repaired: %1")
                        .arg(split_dash_result.messages.join(QStringLiteral("; "))));
    }

    // XMDF / CleanEpub / TTBase patterns: standalone bare <br/>, <hr/>, empty decorative <div>,
    // plain standalone empty <div>, layout-space spacer <div>　</div>, <span id="..."/> anchor,
    // nested heading in <h2>, and single-<p> layout wrapper.
    const QString xmdf_patterns = xhtml(
        QStringLiteral("<div class='main'><div class='content'>"
                       "<div class='title-wrap'><h2><div class='inner-h'>第一章</div></h2></div>"
                       "<span id='page-1'/>"
                       "<div class='space-indent'>　</div>"
                       "<div class='css-divider' style='border-bottom:1px solid #000'></div>"
                       "<br/><div class='plain-empty'></div><hr/>"
                       "<div class='noise-empty' style='border:0; height:auto; background-color:transparent'></div><br/>"
                       "<div class='img-p'><p><img src='ill.jpg'/></p></div>") +
        paragraphs(12) + QStringLiteral("</div></div>"));
    const auto xmdf_result = BookLiveParagraphNormalizer::normalizeXhtmlText(xmdf_patterns);
    QDomDocument xmdf_output;
    if (!xmdf_result.ok || !xmdf_result.changed || !xmdf_output.setContent(xmdf_result.text) ||
        localName(findClass(xmdf_output, QStringLiteral("css-divider"))) != QStringLiteral("div") ||
        localName(findClass(xmdf_output, QStringLiteral("plain-empty"))) != QStringLiteral("div") ||
        localName(findClass(xmdf_output, QStringLiteral("noise-empty"))) != QStringLiteral("p") ||
        countElements(findClass(xmdf_output, QStringLiteral("noise-empty")), QStringLiteral("br")) != 1 ||
        localName(findClass(xmdf_output, QStringLiteral("space-indent"))) != QStringLiteral("p") ||
        localName(findClass(xmdf_output, QStringLiteral("title-wrap"))) != QStringLiteral("div") ||
        localName(findClass(xmdf_output, QStringLiteral("img-p"))) != QStringLiteral("div") ||
        countElements(xmdf_output, QStringLiteral("hr")) != 1 ||
        countElements(xmdf_output, QStringLiteral("br")) != 2) {
        return fail(QStringLiteral("XMDF/CleanEpub flow patterns were not safely handled: %1")
                        .arg(xmdf_result.messages.join(QStringLiteral("; "))));
    }
    const auto xmdf_again = BookLiveParagraphNormalizer::normalizeXhtmlText(xmdf_result.text);
    if (!xmdf_again.ok || xmdf_again.changed || xmdf_again.text != xmdf_result.text) {
        return fail(QStringLiteral("XMDF/CleanEpub flow normalization is not idempotent"));
    }

    // Body-direct div flow without an outer div.main wrapper (after CleanEpub strips unclassed divs).
    const QString body_direct = xhtml(paragraphs(12), QStringLiteral("p-text"));
    const auto body_direct_analysis = BookLiveParagraphNormalizer::analyzeXhtmlText(body_direct);
    const auto body_direct_result = BookLiveParagraphNormalizer::normalizeXhtmlText(body_direct);
    if (!body_direct_analysis.safeToNormalize || body_direct_analysis.wrapperDepth != 0 ||
        !body_direct_result.ok || !body_direct_result.changed ||
        BookLiveParagraphNormalizer::normalizeXhtmlText(body_direct_result.text).changed) {
        return fail(QStringLiteral("body-direct div flow without div.main failed: %1")
                        .arg(body_direct_analysis.message));
    }

    // WrappedBlock must not accept non-phrasing SVG descendants.
    const QString svg_wrapped = xhtml(
        QStringLiteral("<div class='main'><div class='content'>"
                       "<div class='outer'><div class='inner'><svg xmlns='http://www.w3.org/2000/svg'/></div></div>") +
        paragraphs(12) + QStringLiteral("</div></div>"));
    if (BookLiveParagraphNormalizer::analyzeXhtmlText(svg_wrapped).pageKind !=
        BookLiveParagraphNormalizer::PageKind::BlockLayout) {
        return fail(QStringLiteral("SVG inside wrapped div was not rejected as BlockLayout"));
    }

    // Short TOC without a literal "目次" heading must still classify as TocLike, not NoticeOrImprint.
    const QString short_toc = xhtml(
        QStringLiteral("<div class='main'><div class='content'>"
                       "<a id='mokuji' name='mokuji'/>"
                       "<div class='t'><div class='i'><a href='p-005.xhtml'>第一章</a></div></div>"
                       "<div class='t'><div class='i'><a href='p-006.xhtml'>第二章</a></div></div>"
                       "<div class='t'><div class='i'><a href='p-007.xhtml'>第三章</a></div></div>"
                       "<div class='t'><div class='i'><a href='p-008.xhtml'>第四章</a></div></div>"
                       "</div></div>"),
        QStringLiteral("p-toc.xhtml"));
    if (BookLiveParagraphNormalizer::analyzeXhtmlText(short_toc).pageKind !=
        BookLiveParagraphNormalizer::PageKind::TocLike) {
        return fail(QStringLiteral("short TOC without literal heading was not classified as TocLike"));
    }

    // Substantial prose afterword (9 long paragraphs + h2, >= 350 chars) should auto-normalize,
    // while short low-char lists remain manual ShortFlow.
    QString afterword_body = QStringLiteral("<div class='main'><div class='content'><h2>あとがき</h2>"
                                            "<div class='spacer'><br/></div>");
    for (int i = 0; i < 9; ++i) {
        afterword_body += QStringLiteral(
            "<div class='para'>　本作をお手に取っていただきありがとうございます。第%1段落として、"
            "書籍化に伴う加筆修正やキャラクターの裏話などを十分に長い本文で綴っています。</div>").arg(i);
    }
    afterword_body += QStringLiteral("</div></div>");
    const auto afterword_analysis = BookLiveParagraphNormalizer::analyzeXhtmlText(xhtml(afterword_body));
    const auto afterword_result = BookLiveParagraphNormalizer::normalizeXhtmlText(xhtml(afterword_body));
    if (!afterword_analysis.safeToNormalize ||
        afterword_analysis.pageKind != BookLiveParagraphNormalizer::PageKind::NormalBodyFlow ||
        !afterword_result.ok || !afterword_result.changed) {
        return fail(QStringLiteral("substantial prose afterword was not auto-safe: %1")
                        .arg(afterword_analysis.message));
    }

    if (BookLiveParagraphNormalizer::analyzeXhtmlText(
            QStringLiteral("<html><body><div></body></html>"))
            .pageKind != BookLiveParagraphNormalizer::PageKind::ParseError) {
        return fail(QStringLiteral("malformed XML classification failed"));
    }
    return 0;
}

}

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    return runTests();
}
