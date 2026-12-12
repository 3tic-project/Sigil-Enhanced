#include "BuiltinPlugins/Translation/TranslationController.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QDir>
#include <QSaveFile>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QSignalBlocker>
#include <QTimer>
#include <QUuid>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include "Agent/Model/ModelRetry.h"

namespace BuiltinPlugins::Translation {
namespace {
class Sink : public SigilAgent::ModelStreamSink {
public:
    explicit Sink(std::shared_ptr<std::atomic_bool> flag) : cancelled(std::move(flag)) {}
    void onReasoningDelta(const QString &) override {}
    void onContentDelta(const QString &) override {}
    void onToolCallsUpdated(const QList<SigilAgent::ToolCall> &) override {}
    bool isCancelled() const override { return cancelled->load(); }
    std::shared_ptr<std::atomic_bool> cancelled;
};

QStringList strings(const QJsonArray &array)
{
    QStringList result;
    for (const auto &item : array) if (item.isString()) result.append(item.toString());
    return result;
}
}

TranslationController::TranslationController(QObject *parent) : QObject(parent)
{
    m_pool.setMaxThreadCount(8);
    m_cancel = std::make_shared<std::atomic_bool>(false);
    m_completion = [](const SigilAgent::OpenAIProviderConfig &config, const SigilAgent::ModelRequest &request,
                      const std::shared_ptr<std::atomic_bool> &cancelled) {
        SigilAgent::OpenAICompatibleProvider provider(config);
        Sink sink(cancelled);
        return provider.stream(request, sink);
    };
}

TranslationController::~TranslationController()
{
    m_cancel->store(true);
    m_pool.waitForDone();
}

void TranslationController::setWorkspace(SigilAgent::IBookWorkspace *workspace)
{
    m_workspace = workspace; reset();
}
void TranslationController::setConfigurationProvider(Configuration provider) { m_configuration = std::move(provider); }
void TranslationController::setCompletion(Completion completion) { m_completion = std::move(completion); }
void TranslationController::setFormatHandler(Format handler) { m_format = std::move(handler); }
void TranslationController::setMiscFolder(const QString &folder) { m_miscFolder = folder; }
void TranslationController::bindAgentSession(const QString &sessionId)
{
    if (m_agentSession == sessionId) return;
    m_agentSession = sessionId;
    reset();
}
QString TranslationController::agentSessionId() const { return m_agentSession; }
bool TranslationController::running() const { return m_state == QLatin1String("running") || m_state == QLatin1String("paused"); }
QString TranslationController::contextId() const { return m_id; }
bool TranslationController::current() const { return m_workspace && m_workspace->bookSessionId() == m_bookSession; }
bool TranslationController::validContext(const QJsonObject &args) const
{
    return current() && !m_id.isEmpty() && (!args.contains(QStringLiteral("session_id"))
        || args.value(QStringLiteral("session_id")).toString() == m_id);
}

void TranslationController::reset()
{
    m_cancel->store(true); ++m_token;
    m_cancel = std::make_shared<std::atomic_bool>(false);
    m_samples.clear();
    m_dryRun = m_reviewFlagged = false;
    m_progressLock.reset();
    m_recoveryFile.clear();
    m_resumable = m_resuming = m_aggregated = false;
    m_id.clear(); m_bookSession.clear(); m_units.clear(); m_queue.clear(); m_resources.clear();
    m_terms = {}; m_plan = {}; m_memory.clear(); m_scanMemory.clear(); m_aggregateMemory.clear();
    m_assemblies.clear(); m_parsedResources.clear(); m_termMatches.clear(); m_parseHits = 0;
    m_termHits = 0; m_latencies.clear(); m_sectionMemory.clear(); m_successStreak = 0;
    m_errors.clear(); m_prepareErrors.clear(); m_resourceCounts.clear();
    m_networkRetries = 0; m_lastRetry.clear(); m_recentRequests = {}; m_requestStats = {};
    m_cache.clear(); m_active = 0; m_stage = -1; m_state = QStringLiteral("idle"); m_phase.clear();
    m_requests = m_cacheHits = m_retries = m_unknownUsage = 0;
    m_inputTokens = m_outputTokens = m_cachedTokens = 0;
    m_requestBytes = 0; m_cooldownUntil = 0; m_runtimeConcurrency = 4;
    m_language = QStringLiteral("zh-Hans"); m_style = QStringLiteral("忠实通顺，保持人物口吻和日式引号");
    m_failedStages.clear(); m_retryFailedOnly = false;
    m_configuredConcurrency = 4; m_concurrencySuccessStreak = 0; m_peakInFlight = 0;
    m_stages.clear(); m_wholeBook = true; m_retranslate = false; m_targetCharacters = 3000;
    m_checkpoint = false; m_instruction.clear(); m_focusTerms.clear(); m_onlyParagraphs.clear(); m_advancePending = false; ++m_contextRevision;
    emit changed();
}

void TranslationController::recordError(const QString &message)
{
    m_errors.append(message.left(600));
    if (m_errors.size() > 50) m_errors.removeFirst();
}

TextResult TranslationController::parsedResource(const QString &id)
{
    const QString source = m_workspace->resourceText(id);
    const auto digest = QCryptographicHash::hash(source.toUtf8(), QCryptographicHash::Sha256);
    if (const auto *cached = m_parsedResources.object(id); cached && cached->digest == digest) {
        ++m_parseHits; return cached->document;
    }
    const auto document = extract(source);
    m_parsedResources.insert(id, new ParsedResource {digest, document}, qMax(1, int(source.size() / 512)));
    return document;
}

void TranslationController::invalidateGlossaryReviews(const QJsonArray &previous)
{
    // matchingTerms sends mappings and aliases to reviewers, never glossary notes.
    // Compare by source so reordering the glossary leaves completed reviews intact.
    QHash<QString, QJsonObject> old;
    for (const auto &row : previous) {
        auto term = row.toObject();
        term.remove("note");
        old.insert(term.value("source").toString(), term);
    }
    QSet<QString> changed;
    const auto collect = [&changed](const QJsonObject &term) {
        if (term.isEmpty()) return;
        changed.insert(term.value("source").toString());
        for (const auto &alias : term.value("aliases").toArray()) changed.insert(alias.toString());
    };
    for (const auto &row : m_terms) {
        auto term = row.toObject();
        term.remove("note");
        const auto prior = old.take(term.value("source").toString());
        if (term == prior) continue;
        collect(prior);
        collect(term);
    }
    for (const auto &term : std::as_const(old)) collect(term);
    if (changed.isEmpty()) return;
    for (auto &unit : m_units) {
        if (!unit.reviewed) continue;
        for (const auto &surface : std::as_const(changed)) {
            if (unit.paragraph.text.contains(surface)) { unit.reviewed = false; break; }
        }
    }
}

void TranslationController::invalidateContext()
{
    ++m_contextRevision; m_cache.clear(); m_termMatches.clear();
    // Accepted fragments have not yet touched the Book. Reissue only those
    // fragments so a changed glossary/style cannot produce a mixed paragraph.
    for (auto it = m_assemblies.begin(); it != m_assemblies.end(); ++it) {
        auto &assembly = it.value();
        if (assembly.applied) continue;
        for (int i = 0; i < assembly.items.size(); ++i) if (assembly.complete.at(i)) {
            Work work; work.phase = m_phase; work.items = {assembly.items.at(i)};
            m_queue.append(work); assembly.complete[i] = false; assembly.results[i].clear();
        }
    }
}

TranslationController::Result TranslationController::prepare(const QJsonObject &args)
{
    if (!m_workspace) return Result::error("NO_BOOK", tr("No open book"));
    if (running()) return Result::error("TRANSLATION_RUNNING", tr("Pause/stop the current translation before preparing another range"));
    if (m_workspace->hasOpenTransaction()) return Result::error("TRANSACTION_OPEN", tr("Finish the current book transaction first"));
    const auto retainedTerms = m_terms;
    const QString retainedMemory = m_memory;
    const QJsonObject retainedPlan = m_plan;
    const QString retainedLanguage = m_language, retainedStyle = m_style;
    const bool sameBook = current();
    { const QSignalBlocker blocker(this); reset(); }
    if (sameBook) { m_terms = retainedTerms; m_memory = retainedMemory; m_plan = retainedPlan; }
    m_id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_bookSession = m_workspace->bookSessionId();
    m_language = args.value(QStringLiteral("language")).toString(sameBook ? retainedLanguage : QStringLiteral("zh-Hans"));
    m_style = args.value(QStringLiteral("style")).toString(sameBook ? retainedStyle : QStringLiteral("忠实通顺，保持人物口吻和日式引号")).left(2000);
    m_resources = strings(args.value(QStringLiteral("resource_ids")).toArray());
    m_wholeBook = m_resources.isEmpty();
    const auto resources = m_workspace->resources();
    QHash<QString, QJsonObject> byId;
    for (const auto &row : resources) byId.insert(row.toObject().value(QStringLiteral("resource_id")).toString(), row.toObject());
    if (m_resources.isEmpty()) {
        for (const auto &row : m_workspace->spine()) m_resources.append(row.toObject().value(QStringLiteral("resource_id")).toString());
        // EPUB navigation may be outside the spine; include it once.
        for (const auto &row : resources) {
            const auto object = row.toObject();
            const QString path = object.value(QStringLiteral("book_path")).toString();
            if (object.value(QStringLiteral("kind")).toString() == QLatin1String("xhtml")
                && (object.value("is_nav").toBool() || path.contains("nav", Qt::CaseInsensitive) || path.contains("toc", Qt::CaseInsensitive))) {
                m_resources.append(object.value(QStringLiteral("resource_id")).toString());
            }
            if (object.value("kind") == "ncx") m_resources.append(object.value("resource_id").toString());
        }
    }
    m_resources.removeDuplicates();
    const int selectionStart = args.value(QStringLiteral("selection_start")).toInt(-1);
    const int selectionEnd = args.value(QStringLiteral("selection_end")).toInt(-1);
    if (selectionStart >= 0 && (m_resources.size() != 1 || selectionEnd <= selectionStart)) {
        return Result::error("INVALID_RANGE", tr("Selection requires one resource and a nonempty source range"));
    }
    for (const QString &id : m_resources) {
        const auto resource = byId.value(id);
        if (resource.isEmpty()) { recordError(tr("Unknown resource: %1").arg(id)); continue; }
        if (resource.value("kind") != "xhtml" && resource.value("kind") != "ncx") continue;
        const QString source = m_workspace->resourceText(id);
        const auto parsed = parsedResource(id);
        if (!parsed.error.isEmpty()) { recordError(resource.value("book_path").toString() + ": " + parsed.error); continue; }
        m_resourceCounts[id] = parsed.paragraphs.size();
        const int byteStart = selectionStart < 0 ? -1 : source.left(selectionStart).toUtf8().size();
        const int byteEnd = selectionEnd < 0 ? -1 : source.left(selectionEnd).toUtf8().size();
        for (int i = 0; i < parsed.paragraphs.size(); ++i) {
            const auto &paragraph = parsed.paragraphs.at(i);
            if (byteStart >= 0 && (paragraph.end <= byteStart || paragraph.start >= byteEnd)) continue;
            m_units.append({id, resource.value(QStringLiteral("book_path")).toString(), i, paragraph, false, false, {}});
        }
    }
    const int offset = args.value("paragraph_offset").toInt(0);
    const int limit = args.value("paragraph_limit").toInt(-1);
    if (offset < 0 || (args.contains("paragraph_limit") && limit < 1)) return Result::error("INVALID_RANGE", tr("Use a nonnegative paragraph offset and positive limit"));
    if (offset || limit > 0) {
        m_units = m_units.mid(offset, limit);
        m_wholeBook = false;
    }
    if (!m_wholeBook) {
        QStringList scoped;
        for (const auto &unit : m_units) if (!scoped.contains(unit.resource)) scoped.append(unit.resource);
        m_resources = scoped;
    }
    if (m_units.isEmpty()) { m_state = "idle"; emit changed(); return Result::error("NO_TEXT", tr("No translatable paragraphs in this range"), status()); }
    m_recoveryFile = recoveryPath();
    m_resumable = !m_recoveryFile.isEmpty() && QFileInfo(m_recoveryFile).isFile();
    m_state = QStringLiteral("ready");
    m_prepareErrors = m_errors;
    m_plan["scope"] = m_wholeBook ? QStringLiteral("whole_book") : QStringLiteral("selection");
    m_plan["language"] = m_language; m_plan["style"] = m_style;
    emit changed();
    return Result::success(status());
}

QString TranslationController::recoveryPath() const
{
    if (m_recoveryDirectory.isEmpty() || m_units.isEmpty()) return {};
    // Resource IDs are window-local. Source keys exclude generated translations.
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QJsonDocument(QJsonArray{1, m_language, m_style, m_wholeBook}).toJson(QJsonDocument::Compact));
    for (const auto &unit : m_units) {
        hash.addData(QJsonDocument(QJsonArray{unit.path, unit.index}).toJson(QJsonDocument::Compact));
        hash.addData(unit.paragraph.sourceKey);
    }
    return QDir(m_recoveryDirectory).filePath(QString::fromLatin1(hash.result().toHex()) + ".json");
}

static constexpr qint64 MaxRecoveryBytes = 32 * 1024 * 1024;

bool TranslationController::saveProgress()
{
    if (!m_progressLock) return true;
    QJsonArray rows;
    for (const auto &unit : m_units)
        rows.append(QJsonArray{unit.scanned, unit.reviewed, unit.paragraph.translation});
    QJsonObject sections;
    for (auto it = m_sectionMemory.cbegin(); it != m_sectionMemory.cend(); ++it)
        sections[it.key()] = QJsonArray::fromStringList(it.value());
    const QJsonObject state{{"scope", QFileInfo(m_recoveryFile).baseName()}, {"units", rows},
        {"plan", m_plan}, {"terms", m_terms}, {"memory", m_memory}, {"sections", sections},
        {"scan", QJsonArray::fromStringList(m_scanMemory)}, {"aggregated", m_aggregated}};
    const auto bytes = QJsonDocument(state).toJson(QJsonDocument::Compact);
    QSaveFile file(m_recoveryFile);
    if (bytes.size() > MaxRecoveryBytes || !file.open(QIODevice::WriteOnly)
        || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        || file.write(bytes) != bytes.size() || !file.commit()) {
        m_progressLock.reset();
        recordError(tr("Translation recovery snapshot could not be written"));
        return false;
    }
    m_resumable = true;
    return true;
}

TranslationController::Result TranslationController::restoreProgress()
{
    QFile file(m_recoveryFile);
    const auto invalid = Result::error("INVALID_PROGRESS", tr("No valid translation snapshot for this scope"));
    if (!file.open(QIODevice::ReadOnly) || file.size() > MaxRecoveryBytes) return invalid;
    const auto state = QJsonDocument::fromJson(file.read(MaxRecoveryBytes + 1)).object();
    const auto rows = state.value("units").toArray();
    QString error;
    const auto terms = normalizeTerms(state.value("terms"), &error);
    if (state.value("scope") != QFileInfo(m_recoveryFile).baseName() || rows.size() != m_units.size()
        || !error.isEmpty() || !state.value("plan").isObject()) return invalid;
    Work work;
    work.phase = "translate";
    work.token = m_token;
    ParsedBatch recovered;
    QHash<QString, TextResult> documents;
    for (int i = 0; i < rows.size(); ++i) {
        const auto row = rows.at(i).toArray();
        if (row.size() != 3 || !row.at(0).isBool() || !row.at(1).isBool() || !row.at(2).isString()) return invalid;
        const auto &unit = m_units.at(i);
        if (!documents.contains(unit.resource)) documents.insert(unit.resource, parsedResource(unit.resource));
        const auto &doc = documents[unit.resource];
        if (!doc.error.isEmpty() || doc.paragraphs.size() != m_resourceCounts.value(unit.resource)
            || doc.paragraphs.at(unit.index).sourceKey != unit.paragraph.sourceKey
            || doc.paragraphs.at(unit.index).translation != unit.paragraph.translation)
            return Result::error("STALE_PROGRESS", tr("Book changed after preparation"));
        if (unit.paragraph.translation.isEmpty() && !row.at(2).toString().isEmpty()) {
            recovered.texts.insert(work.items.size(), row.at(2).toString());
            work.items.append(BatchText{i, unit.paragraph.text});
        }
    }
    if (!work.items.isEmpty()) {
        m_assemblies.clear();
        const auto restored = apply(work, recovered);
        if (!restored.ok) return restored;
    }
    for (int i = 0; i < rows.size(); ++i) {
        const auto row = rows.at(i).toArray();
        auto &unit = m_units[i];
        unit.scanned = row.at(0).toBool();
        unit.reviewed = row.at(1).toBool() && row.at(2) == unit.paragraph.translation;
    }
    m_terms = terms;
    m_plan = state.value("plan").toObject();
    m_memory = state.value("memory").toString();
    m_scanMemory = strings(state.value("scan").toArray());
    m_sectionMemory.clear();
    const auto sections = state.value("sections").toObject();
    for (auto it = sections.begin(); it != sections.end(); ++it)
        m_sectionMemory[it.key()] = strings(it.value().toArray());
    m_aggregated = state.value("aggregated").toBool();
    m_termMatches.clear();
    m_cache.clear();
    return Result::success({});
}

QList<BatchText> TranslationController::texts(const QString &phase) const
{
    QList<BatchText> result;
    QJsonArray focus;
    for (const auto &term : m_focusTerms) focus.append(QJsonObject {{"source", term}, {"target", term}});
    for (int i = 0; i < m_units.size(); ++i) {
        if (!m_onlyParagraphs.isEmpty() && !m_onlyParagraphs.contains(i)) continue;
        const auto &unit = m_units.at(i);
        if (m_retryFailedOnly && ((phase == "scan" && unit.scanned) || (phase == "review" && unit.reviewed))) continue;
        if (phase == QLatin1String("translate") && !m_retranslate && !unit.paragraph.translation.isEmpty()
            && !(m_retryFailedOnly && unit.stageErrors.contains("translate"))) continue;
        if (phase == QLatin1String("review") && unit.paragraph.translation.isEmpty()) continue;
        if (phase == "review" && m_reviewFlagged
            && qualityFlags(unit.paragraph.text, unit.paragraph.translation, m_language, m_terms).isEmpty()) continue;
        if (phase == QLatin1String("review") && !m_focusTerms.isEmpty()) {
            if (matchingTerms(focus, unit.paragraph.text).isEmpty()) continue;
        }
        result.append({i, unit.paragraph.text, unit.paragraph.translation, unit.paragraph.readings, QFileInfo(unit.path).fileName()});
    }
    return result;
}

TranslationController::Result TranslationController::run(const QJsonObject &args)
{
    if (!validContext(args)) return Result::error("NO_CONTEXT", tr("Prepare a range in the current book first"));
    if (m_units.isEmpty()) return Result::error("NO_TEXT", tr("No prepared reading paragraphs"));
    if (running()) return Result::error("TRANSLATION_RUNNING", tr("Translation already running"));
    const auto configuration = m_configuration ? m_configuration() : RequestConfiguration {};
    const QStringList requestedStages = strings(args.value("stages").toArray());
    if (args.contains("stages") && requestedStages.isEmpty()) return Result::error("INVALID_STAGE", tr("Choose at least one stage; omit stages for the default workflow"));
    QSet<int> selected;
    for (const auto &value : args.value("only_paragraphs").toArray()) {
        if (!value.isDouble() || value.toInt(-1) < 0 || value.toDouble() != value.toInt() || value.toInt() >= m_units.size())
            return Result::error("INVALID_RANGE", tr("Paragraph indexes must come from this prepared scope"));
        selected.insert(value.toInt());
    }
    if (args.contains("only_paragraphs") && selected.isEmpty()) return Result::error("INVALID_RANGE", tr("Select at least one prepared paragraph"));
    QStringList stages = requestedStages;
    const bool dryRun = args.value("dry_run").toBool();
    if (dryRun) {
        if ((!stages.isEmpty() && stages != QStringList{"translate"}) || args.value("persist").toBool()
            || args.value("resume").toBool() || selected.size() > 10)
            return Result::error("INVALID_SAMPLE", tr("Preview supports translation only and up to ten paragraphs"));
        stages = {"translate"};
        if (selected.isEmpty()) {
            for (int i = 0; i < m_units.size() && selected.size() < 10; ++i)
                if (m_units.at(i).resource == m_units.first().resource) selected.insert(i);
        }
    }
    if (stages.isEmpty()) stages = {"scan", "aggregate", "translate", "review", "format"};
    const QSet<QString> allowed {"scan", "aggregate", "translate", "review", "format"};
    for (const auto &stage : stages) if (!allowed.contains(stage)) return Result::error("INVALID_STAGE", tr("Unknown translation stage"));
    const bool analysis = stages.contains("scan") || stages.contains("aggregate") || (configuration.reviewWithAgent && stages.contains("review"));
    const bool translation = stages.contains("translate") || (!configuration.reviewWithAgent && stages.contains("review"));
    const auto configured = [](const SigilAgent::OpenAIProviderConfig &config) {
        return !config.model.isEmpty() && !config.baseUrl.isEmpty() && !config.apiKey.isEmpty();
    };
    if ((analysis && !configured(configuration.agent)) || (translation && !configured(configuration.translator))) {
        return Result::error("NO_MODEL", tr("Configure the Agent connection, model and API key first"));
    }
    const bool resume = args.value("resume").toBool();
    if (resume && (m_state != "ready" || !selected.isEmpty() || args.value("retranslate").toBool()
        || !stages.contains("translate") || !m_resumable))
        return Result::error("INVALID_PROGRESS", tr("Prepare the matching scope and resume its full translation"));
    if (resume || args.value("persist").toBool()) {
        if (m_recoveryFile.isEmpty() || !QDir().mkpath(m_recoveryDirectory))
            return Result::error("PROGRESS_UNAVAILABLE", tr("No local translation recovery directory"));
        if (!m_progressLock) {
            auto lock = std::make_unique<QLockFile>(m_recoveryFile + ".lock");
            lock->setStaleLockTime(0);
            if (!lock->tryLock()) return Result::error("PROGRESS_BUSY", tr("Translation snapshot is in use"));
            if (!resume && QFile::exists(m_recoveryFile))
                return Result::error("PROGRESS_EXISTS", tr("Resume or explicitly remove the existing translation snapshot"));
            m_progressLock = std::move(lock);
        }
        if (resume) {
            const auto restored = restoreProgress();
            if (!restored.ok) { m_progressLock.reset(); return restored; }
        }
    }
    if (args.contains("persist") && !args.value("persist").toBool() && !resume) m_progressLock.reset();
    if (!dryRun || !args.value("retry_failed_only").toBool()) m_samples.clear();
    m_dryRun = dryRun;
    m_reviewFlagged = args.value("review_flagged_only").toBool();
    m_resuming = resume;
    m_stages = stages;
    m_retranslate = dryRun || args.value(QStringLiteral("retranslate")).toBool();
    const bool retryOnly = args.value("retry_failed_only").toBool();
    m_configuredConcurrency = qBound(1, configuration.concurrency, 8);
    m_concurrencySuccessStreak = 0;
    m_runtimeConcurrency = retryOnly ? qMin(m_runtimeConcurrency, qBound(1, configuration.concurrency, 8)) : qBound(1, configuration.concurrency, 8);
    m_cooldownUntil = 0;
    m_targetCharacters = configuration.translationCharacters > 0 ? configuration.translationCharacters : retryOnly ? m_targetCharacters : 3000;
    m_successStreak = 0;
    m_instruction = args.value(QStringLiteral("instruction")).toString().left(4000);
    m_focusTerms = strings(args.value(QStringLiteral("focus_terms")).toArray());
    m_onlyParagraphs = selected;
    m_retryFailedOnly = resume || args.value("retry_failed_only").toBool();
    if (!m_retryFailedOnly) m_failedStages.clear();
    if (m_retranslate) m_cache.clear();
    m_plan[QStringLiteral("preset")] = args.value(QStringLiteral("preset")).toString(
        resume ? m_plan.value("preset").toString("preserve") : m_wholeBook && m_onlyParagraphs.isEmpty() ? QStringLiteral("chinese") : QStringLiteral("preserve"));
    m_plan[QStringLiteral("stages")] = QJsonArray::fromStringList(m_stages);
    m_cancel = std::make_shared<std::atomic_bool>(false); ++m_token;
    if (!m_dryRun && m_progressLock && !saveProgress())
        return Result::error("PROGRESS_WRITE_FAILED", tr("Cannot persist translation progress"));
    m_phase.clear();
    m_stage = -1; m_active = 0; m_queue.clear(); m_errors = m_prepareErrors; m_state = "running"; m_advancePending = false;
    for (int i = 0; i < m_units.size(); ++i) {
        if (!m_onlyParagraphs.isEmpty() && !m_onlyParagraphs.contains(i)) continue;
        if (!m_retryFailedOnly) { m_units[i].stageErrors.clear(); m_units[i].error.clear(); }
    }
    const auto token = m_token;
    QTimer::singleShot(0, this, [this, token]() { if (token == m_token) dispatch(); });
    emit changed();
    return Result::success(status());
}

void TranslationController::beginPhase()
{
    if (m_state != QLatin1String("running")) return;
    if (!current()) { control({{"action", "stop"}}); return; }
    const auto phaseToken = m_token;
    ++m_stage;
    if (m_stage >= m_stages.size()) {
        bool partial = !m_errors.isEmpty() || !m_failedStages.isEmpty();
        for (int i = 0; i < m_units.size(); ++i)
            if (m_onlyParagraphs.isEmpty() || m_onlyParagraphs.contains(i)) partial = partial || !m_units.at(i).error.isEmpty();
        m_state = partial ? "partial" : "completed"; emit changed();
        if (phaseToken == m_token) emit finished();
        return;
    }
    m_phase = m_stages.at(m_stage);
    m_failedStages.remove(m_phase);
    m_assemblies.clear();
    if (m_phase == "scan" && !m_retryFailedOnly) {
        m_scanMemory.clear();
        m_sectionMemory.clear();
        m_aggregated = false;
    }
    if (m_phase == "aggregate" && m_resuming && m_aggregated) {
        QTimer::singleShot(0, this, [this, phaseToken]() { if (phaseToken == m_token) beginPhase(); });
        return;
    }
    if (m_phase == QLatin1String("format")) {
        auto result = format({{"preset", m_plan.value("preset")}});
        if (phaseToken != m_token || !current()) return;
        if (!result.ok) { recordError(result.message); m_failedStages.insert(m_phase); }
        const auto token = m_token;
        QTimer::singleShot(0, this, [this, token]() { if (token == m_token) beginPhase(); }); return;
    }
    if (m_phase == QLatin1String("aggregate")) {
        m_aggregateMemory.clear();
        const QString summaries = m_memory + QLatin1Char('\n') + m_scanMemory.join(QLatin1Char('\n'));
        const auto groups = relatedTermGroups(m_terms);
        const int count = qMax(1, qMax(int(groups.size()), (int(summaries.size()) + 5999) / 6000));
        const int memoryChunk = (int(summaries.size()) + count - 1) / count;
        for (int i = 0; i < count; ++i) {
            Work work; work.phase = m_phase; work.token = m_token; work.contextRevision = m_contextRevision;
            if (i < groups.size()) for (const auto &term : groups.at(i)) work.terms.append(term);
            work.memory = summaries.mid(i * memoryChunk, memoryChunk);
            m_queue.append(work);
        }
    } else {
        auto limits = m_phase == QLatin1String("scan") ? BatchLimits {10000, 15000, 512}
            : m_phase == QLatin1String("review") ? BatchLimits {6000, 9000, 96} : BatchLimits {};
        if (m_phase == "translate") limits.targetCharacters = m_targetCharacters;
        const auto config = m_configuration();
        const qint64 window = qMax<qint64>(4096, m_phase == "scan" || (m_phase == "review" && config.reviewWithAgent) ? config.agentContext : config.translatorContext);
        const int room = int((window - qMin<qint64>(8192, window / 3) - 1200) * 2 / 3);
        limits.maximumCharacters = qMin(limits.maximumCharacters, qMax(256, room));
        limits.targetCharacters = qMin(limits.targetCharacters, limits.maximumCharacters);
        QList<BatchText> items;
        QHash<QString, TextResult> scopeDocuments;
        for (const auto &item : texts(m_phase)) {
            auto &unit = m_units[item.paragraph];
            if (!scopeDocuments.contains(unit.resource)) scopeDocuments.insert(unit.resource, parsedResource(unit.resource));
            const auto &currentText = scopeDocuments[unit.resource];
            if (!currentText.error.isEmpty() || currentText.paragraphs.size() != m_resourceCounts.value(unit.resource)
                || currentText.paragraphs.at(unit.index).sourceKey != unit.paragraph.sourceKey
                || currentText.paragraphs.at(unit.index).translation != unit.paragraph.translation) {
                unit.fail(m_phase, tr("Source or translation changed; prepare this range again")); continue;
            }
            const bool pair = m_phase == "review";
            const auto parts = splitParagraph(item, limits.maximumCharacters, pair);
            if (parts.isEmpty()) { m_units[item.paragraph].fail(m_phase, tr("Paragraph has no safe sentence/word boundaries; preserving source")); continue; }
            if (parts.size() > 1) {
                Assembly assembly; assembly.items = parts; assembly.expectedTranslation = item.translation;
                for (int i = 0; i < parts.size(); ++i) { assembly.results.append(QString()); assembly.complete.append(false); }
                m_assemblies.insert(item.paragraph, assembly);
            }
            items.append(parts);
        }
        for (const auto &batch : makeBatches(items, limits, m_phase == QLatin1String("review"))) {
            Work work; work.phase = m_phase; work.items = batch; work.token = m_token;
            work.contextRevision = m_contextRevision; m_queue.append(work);
        }
    }
    emit changed();
    QTimer::singleShot(0, this, [this]() { dispatch(); });
}

void TranslationController::dispatch()
{
    if (m_state != QLatin1String("running")) return;
    if (!current()) { control({{"action", "stop"}}); return; }
    if (m_stage < 0) { beginPhase(); return; }
    const auto dispatchToken = m_token;
    const auto configuration = m_configuration();
    m_configuredConcurrency = qBound(1, configuration.concurrency, 8);
    m_runtimeConcurrency = qMin(m_runtimeConcurrency, m_configuredConcurrency);
    const qint64 wait = m_cooldownUntil - QDateTime::currentMSecsSinceEpoch();
    if (wait > 0) {
        const auto token = m_token;
        QTimer::singleShot(int(qMin<qint64>(wait, 5000)), this, [this, token]() { if (token == m_token) dispatch(); });
        return;
    }
    while (!m_queue.isEmpty() && m_active < qMin(m_runtimeConcurrency, qBound(1, configuration.concurrency, 8))) {
        if (dispatchToken != m_token) return;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        int ready = -1; qint64 next = 60000;
        for (int i = 0; i < m_queue.size(); ++i) {
            if (m_queue.at(i).readyAt <= now) { ready = i; break; }
            next = qMin(next, m_queue.at(i).readyAt - now);
        }
        if (ready < 0) {
            const auto token = m_token;
            QTimer::singleShot(int(next), this, [this, token]() { if (token == m_token) dispatch(); });
            break;
        }
        Work work = m_queue.takeAt(ready);
        work.token = m_token; work.contextRevision = m_contextRevision;
        for (auto &item : work.items) if (item.fragment < 0) item.translation = m_units.at(item.paragraph).paragraph.translation;
        const bool analysis = work.phase == QLatin1String("scan") || work.phase == QLatin1String("aggregate");
        const bool useAgent = analysis || (work.phase == "review" && configuration.reviewWithAgent);
        const auto config = useAgent ? configuration.agent : configuration.translator;
        QStringList neighbors;
        if (!work.items.isEmpty()) {
            const int first = work.items.first().paragraph, last = work.items.last().paragraph;
            if (first > 0 && m_units.at(first - 1).paragraph.text.size() <= 600) neighbors.append(m_units.at(first - 1).paragraph.text);
            if (last + 1 < m_units.size() && m_units.at(last + 1).paragraph.text.size() <= 600) neighbors.append(m_units.at(last + 1).paragraph.text);
        }
        QJsonArray terms = work.terms;
        QString memory = m_memory;
        if (work.phase != "aggregate") {
            QString sources; QSet<QString> sections;
            for (const auto &item : work.items) { sources += item.source + QLatin1Char('\n'); sections.insert(item.section); }
            const auto key = QCryptographicHash::hash(sources.toUtf8(), QCryptographicHash::Sha256);
            if (const auto *cached = m_termMatches.object(key)) { terms = *cached; ++m_termHits; }
            else { terms = matchingTerms(m_terms, sources); m_termMatches.insert(key, new QJsonArray(terms)); }
            if (!analysis) {
                QString local;
                for (const auto &section : sections) local += m_sectionMemory.value(section).join(QLatin1Char('\n'));
                if (!local.isEmpty()) memory = m_memory.left(1800) + QLatin1Char('\n') + local.left(700);
            }
        }
        auto payload = batchPayload(work.phase, work.items, terms,
                                    work.phase == "aggregate" ? work.memory : memory, neighbors, true);
        if (!m_instruction.isEmpty() && work.phase == QLatin1String("review")) payload[QStringLiteral("correction")] = m_instruction;
        SigilAgent::ModelRequest request;
        request.model = config.model; request.sessionId = m_id; request.thinking = config.thinking;
        request.reasoningEffort = config.reasoningEffort; request.reasoningProtocol = config.reasoningProtocol;
        request.includeUsage = config.requestUsage; request.timeoutMs = config.firstTokenTimeoutMs;
        const qint64 window = qMax<qint64>(4096, useAgent ? configuration.agentContext : configuration.translatorContext);
        const int usualOutput = work.phase == "scan" ? 4096 : 8192;
        const int requestedOutput = qMax(work.outputLimit, request.thinking ? qMax(usualOutput, 12288) : usualOutput);
        request.maxOutputTokens = int(qMin<qint64>(requestedOutput, window / 2));
        request.messages = {{"system", systemPrompt(work.phase, m_language, m_style)},
                            {"user", QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact))}};
        const QByteArray wire = QJsonDocument(SigilAgent::OpenAICompatibleProvider::buildChatBody(request)).toJson(QJsonDocument::Compact);
        QJsonArray ids;
        for (const auto &item : work.items) ids.append(item.paragraph);
        const QByteArray cacheInput = m_id.toUtf8() + config.baseUrl.toUtf8()
            + QCryptographicHash::hash(config.apiKey.toUtf8(), QCryptographicHash::Sha256)
            + wire + QJsonDocument(ids).toJson(QJsonDocument::Compact);
        work.cacheKey = QCryptographicHash::hash(cacheInput, QCryptographicHash::Sha256);
        ++m_active;
        // Conservative byte-based estimate when no tokenizer is available.
        if (wire.size() > 96 * 1024 || wire.size() / 2 + request.maxOutputTokens > window) {
            retry(work, tr("Batch exceeds model context/output space; reducing batch size"), {}, true); continue;
        }
        if (const auto *cached = m_cache.object(work.cacheKey)) {
            ++m_cacheHits; work.startedAt = 0; accept(work, *cached); continue;
        }
        ++m_requests;
        m_peakInFlight = qMax(m_peakInFlight, m_active);
        work.startedAt = QDateTime::currentMSecsSinceEpoch(); work.maxOutputTokens = request.maxOutputTokens;
        work.model = request.model; work.thinking = request.thinking; work.effort = request.reasoningEffort;
        m_requestBytes += wire.size();
        auto *watcher = new QFutureWatcher<SigilAgent::ModelTurn>(this);
        connect(watcher, &QFutureWatcher<SigilAgent::ModelTurn>::finished, this, [this, watcher, work]() {
            const auto turn = watcher->result(); watcher->deleteLater(); receive(work, turn);
        });
        const auto completion = m_completion;
        const auto cancel = m_cancel;
        watcher->setFuture(QtConcurrent::run(&m_pool, [completion, config, request, cancel]() {
            return completion(config, request, cancel);
        }));
    }
    if (m_queue.isEmpty() && m_active == 0 && m_phase == "aggregate" && m_aggregateMemory.size() > 1) {
        const auto summaries = m_aggregateMemory;
        m_aggregateMemory.clear();
        Work summary; summary.phase = "aggregate"; summary.token = m_token; summary.contextRevision = m_contextRevision;
        for (const QString &memory : summaries) {
            if (!summary.memory.isEmpty() && summary.memory.size() + memory.size() > 10000) {
                m_queue.append(summary); summary.memory.clear();
            }
            summary.memory += memory + QLatin1Char('\n');
        }
        if (!summary.memory.isEmpty() || m_queue.isEmpty()) m_queue.append(summary);
        if (m_queue.size() == 1 && m_terms.size() <= 160) m_queue.first().terms = m_terms;
        // Each response is at most 2600 characters: this reduction strictly
        // reduces the number of summaries and never discards the book's tail.
        QTimer::singleShot(0, this, [this]() { dispatch(); });
        return;
    }
    if (m_queue.isEmpty() && m_active == 0 && !m_advancePending) {
        if (m_phase == "aggregate") {
            m_aggregated = !m_failedStages.contains("aggregate");
            saveProgress();
        }
        m_advancePending = true;
        const auto token = m_token;
        QTimer::singleShot(0, this, [this, token]() {
            if (token != m_token) return;
            m_advancePending = false;
            if (m_queue.isEmpty() && m_active == 0) beginPhase();
        });
    }
    emit changed();
}

void TranslationController::receive(Work work, SigilAgent::ModelTurn turn)
{
    if (work.token != m_token || !current()) return;
    m_latencies.append(qMax<qint64>(0, QDateTime::currentMSecsSinceEpoch() - work.startedAt));
    if (m_latencies.size() > 512) m_latencies.removeFirst();
    work.outputTokens = turn.usage.outputTokens;
    m_recentRequests.append(QJsonObject {{"phase", work.phase}, {"items", work.items.size()},
        {"model", work.model}, {"thinking", work.thinking}, {"reasoning_effort", work.effort},
        {"max_output_tokens", work.maxOutputTokens}, {"output_tokens", turn.usage.outputTokens},
        {"reasoning_tokens", turn.usage.reasoningTokens}, {"duration_ms", m_latencies.last()},
        {"finish_reason", turn.finishReason}, {"http_status", turn.httpStatus}, {"error", turn.error.left(300)}});
    if (m_recentRequests.size() > 32) m_recentRequests.removeFirst();
    auto stats = m_requestStats.value(work.phase).toObject();
    stats["requests"] = stats.value("requests").toInt() + 1;
    if (turn.finishReason == "length") stats["truncated"] = stats.value("truncated").toInt() + 1;
    if (SigilAgent::retryableModelError(turn)) stats["network_errors"] = stats.value("network_errors").toInt() + 1;
    m_requestStats[work.phase] = stats;
    if (turn.usage.inputTokens < 0 || turn.usage.outputTokens < 0) ++m_unknownUsage;
    if (turn.usage.inputTokens >= 0) m_inputTokens += turn.usage.inputTokens;
    if (turn.usage.outputTokens >= 0) m_outputTokens += turn.usage.outputTokens;
    if (turn.usage.cachedInputTokens >= 0) m_cachedTokens += turn.usage.cachedInputTokens;
    if (m_cancel->load()) return;
    if (!turn.error.isEmpty()) {
        const QString lower = turn.error.toLower();
        if (lower.contains("context_length") || lower.contains("maximum context") || lower.contains("too many tokens")) {
            retry(work, turn.error, {}, true); return;
        }
        static const QRegularExpression permanent(QStringLiteral("^HTTP\\s+(?:400|401|403|404|422)\\b"));
        if (turn.httpStatus == 400 || turn.httpStatus == 401 || turn.httpStatus == 403 || turn.httpStatus == 404 || turn.httpStatus == 422 || permanent.match(turn.error).hasMatch()) {
            work.retries = 2; retry(work, turn.error);
            m_queue.clear(); m_state = "stopped"; m_cancel->store(true); ++m_token; m_active = 0;
            const auto stoppedToken = m_token; emit changed();
            if (stoppedToken == m_token) emit finished();
            return;
        }
        const QString message = turn.httpStatus >= 400 && !turn.error.startsWith("HTTP ")
            ? QStringLiteral("HTTP %1: %2").arg(turn.httpStatus).arg(turn.error) : turn.error;
        retry(work, message, {}, false, SigilAgent::retryableModelError(turn), turn.retryAfterMs); return;
    }
    if (turn.finishReason == QLatin1String("length")) {
        const auto config = m_configuration();
        const bool agent = work.phase == "scan" || work.phase == "aggregate" || (work.phase == "review" && config.reviewWithAgent);
        work.outputLimit = int(qMin<qint64>(work.maxOutputTokens * 2, qMax<qint64>(4096, agent ? config.agentContext : config.translatorContext) / 2));
        retry(work, tr("Model output truncated; reducing batch and reserving output space"), {}, true); return;
    }
    auto parsed = parseBatch(work.phase, turn.content, work.items.size());
    if (!parsed.error.isEmpty()) { retry(work, parsed.error, {}, work.retries > 0); return; }
    if (work.contextRevision != m_contextRevision) { --m_active; m_queue.append(work); dispatch(); return; }
    accept(work, std::move(parsed));
}

void TranslationController::accept(Work work, ParsedBatch parsed)
{
    if (work.token != m_token || !current() || m_cancel->load()) return;
    if ((work.phase == QLatin1String("translate") || work.phase == QLatin1String("review"))
        && m_workspace->hasOpenTransaction()) {
        QTimer::singleShot(100, this, [this, work, parsed]() { accept(work, parsed); }); return;
    }
    if (work.contextRevision != m_contextRevision) { --m_active; m_queue.append(work); dispatch(); return; }
    if (work.phase == QLatin1String("scan") || work.phase == QLatin1String("aggregate")) {
        m_terms = unifyAliases(mergeTerms(m_terms, parsed.terms)); m_termMatches.clear();
        if (work.phase == QLatin1String("scan")) {
            for (const auto &item : work.items) {
                if (item.fragment < 0) m_units[item.paragraph].scanned = true;
                else {
                    auto &assembly = m_assemblies[item.paragraph]; assembly.complete[item.fragment] = true;
                    m_units[item.paragraph].scanned = std::all_of(assembly.complete.begin(), assembly.complete.end(), [](bool done) { return done; });
                }
                if (m_units[item.paragraph].scanned) m_units[item.paragraph].clear("scan");
            }
            m_aggregated = false;
            m_scanMemory.append(parsed.memory);
            QSet<QString> sections;
            for (const auto &item : work.items) sections.insert(item.section);
            for (const auto &section : sections) m_sectionMemory[section].append(parsed.memory.left(600));
        } else {
            m_aggregateMemory.append(parsed.memory);
            m_memory = parsed.memory.trimmed().left(2600);
        }
    } else {
        const auto result = apply(work, parsed);
        if (work.token != m_token || !current() || m_cancel->load()) return;
        if (!result.ok) { retry(work, result.message); return; }
        if (work.phase == QLatin1String("review")) {
            for (int i = 0; i < work.items.size(); ++i) {
                const auto &item = work.items.at(i);
                if (item.fragment < 0 && !parsed.missing.contains(i) && m_units[item.paragraph].stageErrors.value("review").isEmpty()) m_units[item.paragraph].reviewed = true;
            }
        }
    }
    if (!m_dryRun) saveProgress();
    if (parsed.missing.isEmpty()) {
        m_cache.insert(work.cacheKey, new ParsedBatch(parsed));
        --m_active;
        if (work.startedAt > 0 && m_runtimeConcurrency < m_configuredConcurrency && ++m_concurrencySuccessStreak >= 3) {
            ++m_runtimeConcurrency; m_concurrencySuccessStreak = 0;
        }
        if (work.phase == "translate" && work.retries == 0 && work.outputTokens >= 0
            && work.outputTokens < work.maxOutputTokens * .65 && ++m_successStreak >= 3
            && m_configuration().translationCharacters == 0) {
            m_successStreak = 0; adjustBatches(qMin(4500, m_targetCharacters + 375));
        }
    } else {
        retry(work, tr("Missing/empty paragraph translations"), parsed.missing);
    }
    emit changed();
    QTimer::singleShot(0, this, [this]() { dispatch(); });
}

void TranslationController::retry(Work work, const QString &message, const QList<int> &missing, bool reduce, bool network, int retryAfterMs)
{
    --m_active;
    m_successStreak = 0; m_concurrencySuccessStreak = 0;
    if (reduce && work.phase == "translate" && m_configuration().translationCharacters == 0) adjustBatches(qMax(500, m_targetCharacters / 2));
    QList<BatchText> pending;
    if (missing.isEmpty()) pending = work.items;
    else for (int i : missing) pending.append(work.items.at(i));
    if ((network ? work.networkRetries < SigilAgent::MODEL_NETWORK_RETRIES : work.retries < 2) && m_state != QLatin1String("stopped")) {
        ++m_retries;
        if (network) {
            ++work.networkRetries; ++m_networkRetries;
            work.readyAt = QDateTime::currentMSecsSinceEpoch() + SigilAgent::modelRetryDelay(work.networkRetries, retryAfterMs);
            m_lastRetry = tr("Reconnecting %1/%2: %3").arg(work.networkRetries).arg(SigilAgent::MODEL_NETWORK_RETRIES).arg(message.left(200));
        } else {
            ++work.retries;
            m_lastRetry = tr("Retrying smaller/failed batch %1/2: %2").arg(work.retries).arg(message.left(200));
        }
        work.items = pending;
        if (message.contains("429")) {
            m_runtimeConcurrency = qMax(1, m_runtimeConcurrency / 2);
            m_cooldownUntil = QDateTime::currentMSecsSinceEpoch() + 1000 * qMax(work.retries, work.networkRetries);
        }
        if (reduce && pending.size() > 1 && missing.isEmpty()) {
            Work second = work;
            work.items = pending.mid(0, pending.size() / 2);
            second.items = pending.mid(pending.size() / 2);
            m_queue.prepend(second);
        } else if (reduce && work.phase == "aggregate" && work.terms.size() > 1) {
            const auto terms = work.terms;
            Work second = work;
            work.terms = {}; second.terms = {};
            for (int i = 0; i < terms.size(); ++i) {
                if (i < terms.size() / 2) work.terms.append(terms.at(i)); else second.terms.append(terms.at(i));
            }
            m_queue.prepend(second);
        }
        m_queue.prepend(work);
    } else {
        recordError(work.phase + QStringLiteral(": ") + message);
        m_failedStages.insert(work.phase);
        for (const auto &item : pending) {
            m_units[item.paragraph].fail(work.phase, message); m_units[item.paragraph].reviewed = false;
            if (item.fragment >= 0) m_assemblies[item.paragraph].error = message;
        }
    }
    emit changed();
    const auto token = m_token;
    QTimer::singleShot(0, this, [this, token]() { if (token == m_token) dispatch(); });
}

void TranslationController::adjustBatches(int target)
{
    const auto config = m_configuration();
    const qint64 window = qMax<qint64>(4096, config.translatorContext);
    target = qMin(target, qMax(256, int((window - qMin<qint64>(8192, window / 3) - 1200) * 2 / 3)));
    if (target == m_targetCharacters) return;
    m_targetCharacters = target;
    QList<BatchText> items;
    for (const auto &work : m_queue) {
        if (work.phase != "translate" || work.retries != 0) return;
        items.append(work.items);
    }
    m_queue.clear();
    for (const auto &batch : makeBatches(items, {target, 4500, 128})) {
        Work work; work.phase = "translate"; work.items = batch; m_queue.append(work);
    }
}

TranslationController::Result TranslationController::commitTexts(const QHash<QString, QString> &texts, const QString &label)
{
    const auto token = m_token;
    if (!current()) return Result::error("BOOK_CHANGED", tr("Current book changed"));
    if (m_workspace->hasOpenTransaction()) return Result::error("TRANSACTION_OPEN", tr("Another book transaction is active"));
    if (!m_checkpoint) {
        auto checkpoint = m_workspace->createCheckpoint(tr("Before bilingual translation"));
        if (!checkpoint.ok) return checkpoint;
        if (token != m_token || !current()) return Result::error("CONTEXT_CHANGED", tr("Translation session changed"));
        m_checkpoint = true;
    }
    auto result = m_workspace->beginTransaction(label);
    if (!result.ok) return result;
    for (auto it = texts.begin(); it != texts.end(); ++it) {
        result = m_workspace->replaceText(it.key(), it.value(), m_workspace->resourceRevision(it.key()));
        if (!result.ok) { m_workspace->rollbackTransaction(); return result; }
    }
    result = m_workspace->commitTransaction(m_workspace->revision());
    if (!result.ok) m_workspace->rollbackTransaction();
    if (result.ok) emit bookModified();
    return result;
}

TranslationController::Result TranslationController::apply(const Work &work, const ParsedBatch &parsed)
{
    QHash<QString, QList<Replacement>> byResource;
    QHash<QString, QList<int>> globals;
    QHash<QString, TextResult> observed;
    QSet<int> valid;
    for (const auto &item : work.items) {
        auto &unit = m_units[item.paragraph];
        if (item.fragment >= 0 && m_assemblies.value(item.paragraph).applied) continue;
        if (item.fragment >= 0 && !m_assemblies.value(item.paragraph).error.isEmpty()) {
            unit.fail(work.phase, m_assemblies.value(item.paragraph).error); continue;
        }
        if (!observed.contains(unit.resource)) observed.insert(unit.resource, parsedResource(unit.resource));
        const auto &document = observed[unit.resource];
        if (!document.error.isEmpty() || document.paragraphs.size() != m_resourceCounts.value(unit.resource)
            || document.paragraphs.at(unit.index).sourceKey != unit.paragraph.sourceKey
            || document.paragraphs.at(unit.index).translation != (item.fragment < 0 ? item.translation : m_assemblies.value(item.paragraph).expectedTranslation)) {
            unit.fail(work.phase, tr("Source or translation changed; preserving your edit"));
            if (item.fragment >= 0) m_assemblies[item.paragraph].error = unit.error;
            unit.reviewed = false;
        } else { valid.insert(item.paragraph); unit.clear(work.phase); }
    }
    QHash<int, QString> completeTexts;
    for (int i = 0; i < work.items.size(); ++i) {
        const auto &item = work.items.at(i);
        if (!valid.contains(item.paragraph)) continue;
        if (parsed.missing.contains(i)) continue;
        if (item.fragment >= 0) {
            auto &assembly = m_assemblies[item.paragraph];
            assembly.results[item.fragment] = parsed.texts.value(i, item.translation);
            if (item.fragment + 1 < item.fragments) {
                static const QRegularExpression whitespace(QStringLiteral("(\\s+)$"));
                const auto original = whitespace.match(work.phase == "review" ? item.translation : item.source);
                auto &text = assembly.results[item.fragment];
                if (original.hasMatch() && !text.isEmpty() && !text.back().isSpace()) text += original.captured(1);
            }
            assembly.complete[item.fragment] = true;
            if (std::all_of(assembly.complete.begin(), assembly.complete.end(), [](bool done) { return done; }))
                completeTexts.insert(item.paragraph, assembly.results.join(QString()));
        } else if (parsed.texts.contains(i)) completeTexts.insert(item.paragraph, parsed.texts.value(i));
    }
    if (m_dryRun) {
        for (auto it = completeTexts.cbegin(); it != completeTexts.cend(); ++it)
            m_samples.insert(it.key(), it.value());
        return Result::success({});
    }
    for (auto it = completeTexts.begin(); it != completeTexts.end(); ++it) {
        const int global = it.key();
        const auto &unit = m_units.at(global);
        const auto expected = m_assemblies.contains(global) ? m_assemblies.value(global).expectedTranslation : unit.paragraph.translation;
        byResource[unit.resource].append({unit.index, unit.paragraph.sourceKey, expected, it.value()});
        globals[unit.resource].append(global);
    }
    if (byResource.isEmpty()) return Result::success({});
    QHash<QString, QString> texts;
    QSet<int> successful;
    for (auto it = byResource.begin(); it != byResource.end(); ++it) {
        const QString currentText = m_workspace->resourceText(it.key());
        const auto &currentParsed = observed[it.key()];
        if (!currentParsed.error.isEmpty() || currentParsed.paragraphs.size() != m_resourceCounts.value(it.key())) {
            for (int global : globals.value(it.key())) m_units[global].fail(work.phase, tr("Source structure changed; prepare this resource again"));
            continue;
        }
        const auto result = writePairs(currentText, it.value(), m_language, &currentParsed, m_configuration().spacing);
        if (!result.error.isEmpty()) return Result::error("TRANSLATION_WRITE_FAILED", result.error);
        for (int global : globals.value(it.key())) {
            if (result.applied.contains(m_units.at(global).index)) successful.insert(global);
            else m_units[global].fail(work.phase, tr("Source or translation changed; preserving your edit"));
        }
        if (!result.applied.isEmpty()) texts.insert(it.key(), result.text);
    }
    if (!texts.isEmpty()) {
        const auto result = commitTexts(texts, tr("Batch bilingual translation"));
        if (!result.ok) return result;
        if (work.token != m_token || !current()) return Result::error("CONTEXT_CHANGED", tr("Translation session changed"));
        QHash<QString, TextResult> written;
        for (const auto &resource : texts.keys()) written.insert(resource, parsedResource(resource));
        for (auto it = completeTexts.begin(); it != completeTexts.end(); ++it) {
            const int global = it.key();
            if (!successful.contains(global)) continue;
            auto &unit = m_units[global];
            const auto &actual = written[unit.resource];
            if (actual.error.isEmpty() && actual.paragraphs.size() == m_resourceCounts.value(unit.resource)) unit.paragraph = actual.paragraphs.at(unit.index);
            else unit.paragraph.translation = normalizedTranslation(unit.paragraph.text, it.value());
            if (m_assemblies.contains(global)) m_assemblies[global].applied = true;
            if (work.phase == QLatin1String("translate")) unit.reviewed = false;
            else if (work.phase == QLatin1String("review")) unit.reviewed = true;
            unit.clear(work.phase);
        }
    }
    return Result::success({{"applied", successful.size()}}, !texts.isEmpty());
}

TranslationController::Result TranslationController::control(const QJsonObject &args)
{
    const QString action = args.value(QStringLiteral("action")).toString();
    if (action == QLatin1String("stop")) {
        m_cancel->store(true); ++m_token; m_queue.clear(); m_active = 0; m_state = "stopped";
        emit changed(); return Result::success(status());
    }
    if (!validContext(args)) return Result::error("NO_CONTEXT", tr("No translation in this book"));
    if (action == "forget_progress" && !running() && !m_recoveryFile.isEmpty()) {
        QLockFile lock(m_recoveryFile + ".lock");
        if (!m_progressLock && !lock.tryLock()) return Result::error("PROGRESS_BUSY", tr("Translation snapshot is in use"));
        if (QFile::exists(m_recoveryFile) && !QFile::remove(m_recoveryFile))
            return Result::error("PROGRESS_DELETE_FAILED", tr("Cannot remove translation snapshot"));
        m_progressLock.reset();
        m_resumable = false;
        return Result::success(status());
    }
    if (action == QLatin1String("pause") && running()) { m_state = "paused"; emit changed(); return Result::success(status()); }
    if (action == QLatin1String("resume") && m_state == QLatin1String("paused")) {
        m_state = "running"; emit changed(); QTimer::singleShot(0, this, [this]() { dispatch(); }); return Result::success(status());
    }
    if (action == QLatin1String("retry_failed") && !running()) {
        QJsonArray selected, stages;
        bool scan = false, translate = false, review = false;
        for (int i = 0; i < m_units.size(); ++i) {
            if (!m_onlyParagraphs.isEmpty() && !m_onlyParagraphs.contains(i)) continue;
            const auto &unit = m_units.at(i);
            const bool needsScan = m_stages.contains("scan") && !unit.scanned;
            const bool needsTranslate = m_dryRun ? !m_samples.contains(i) : m_stages.contains("translate")
                && (unit.paragraph.translation.isEmpty() || unit.stageErrors.contains("translate"));
            const bool needsReview = m_stages.contains("review") && !unit.reviewed && !unit.paragraph.translation.isEmpty();
            if (needsScan || needsTranslate || needsReview) selected.append(i);
            scan |= needsScan; translate |= needsTranslate; review |= needsReview;
        }
        if (scan) stages.append("scan");
        if (scan || (m_stages.contains("aggregate") && m_failedStages.contains("aggregate"))) stages.append("aggregate");
        if (translate) stages.append("translate");
        if (review || (translate && m_stages.contains("review"))) stages.append("review");
        if (m_stages.contains("format") && m_failedStages.contains("format")) stages.append("format");
        if (stages.isEmpty()) return Result::success(status());
        QJsonObject options {{"stages", stages}, {"retry_failed_only", true}, {"preset", m_plan.value("preset")}};
        if (!selected.isEmpty()) options["only_paragraphs"] = selected;
        options["dry_run"] = m_dryRun;
        options["review_flagged_only"] = m_reviewFlagged;
        return run(options);
    }
    return Result::error("INVALID_ACTION", tr("Unknown/unavailable translation action"));
}

TranslationController::Result TranslationController::context(const QJsonObject &args)
{
    if (!validContext(args)) return Result::error("NO_CONTEXT", tr("Prepare this book first"));
    const QString kind = args.value("kind").toString("glossary");
    if (args.value("action").toString("read") == QLatin1String("update")) {
        const auto value = args.value("value");
        if (kind == QLatin1String("glossary")) {
            QString error; const auto terms = normalizeTerms(value, &error);
            if (!error.isEmpty()) return Result::error("INVALID_GLOSSARY", error);
            QJsonArray manual = terms;
            const QJsonArray original = value.isObject() ? value.toObject().value("terms").toArray() : value.toArray();
            for (int i = 0; i < manual.size(); ++i) {
                auto term = manual.at(i).toObject();
                if (!original.at(i).toObject().contains("locked") && !term.value("target").toString().isEmpty()) term["locked"] = true;
                manual[i] = term;
            }
            // The Agent often sends just the corrected rows, even for a large imported glossary.
            const auto prior = args.value("replace_glossary").toBool() ? QJsonArray{} : m_terms;
            const auto merged = mergeTerms(prior, manual, true);
            if (merged.size() > 10000) return Result::error("INVALID_GLOSSARY", tr("Too many glossary entries"));
            const auto previous = m_terms;
            m_terms = unifyAliases(merged);
            invalidateGlossaryReviews(previous);
        } else if (kind == QLatin1String("memory") && value.isString()) m_memory = value.toString().left(8000);
        else if (kind == QLatin1String("plan") && value.isObject()) {
            m_plan = value.toObject();
            if (m_plan.contains("style")) m_style = m_plan.value("style").toString().left(2000);
        } else return Result::error("INVALID_CONTEXT", tr("Use plan object, memory string or glossary array"));
        if (kind != "glossary") for (auto &unit : m_units) unit.reviewed = false;
        const auto nextFile = recoveryPath();
        if (m_recoveryFile != nextFile) m_progressLock.reset();
        m_recoveryFile = nextFile;
        m_resumable = !m_recoveryFile.isEmpty() && QFileInfo(m_recoveryFile).isFile();
        m_aggregated = false;
        invalidateContext(); saveProgress(); emit changed();
    }
    QJsonObject result;
    if (kind == QLatin1String("glossary")) {
        const int offset = qMax(0, args.value("offset").toInt());
        const int limit = qBound(1, args.value("limit").toInt(50), 200);
        QJsonArray rows;
        for (int i = offset; i < qMin(offset + limit, int(m_terms.size())); ++i) rows.append(m_terms.at(i));
        result = {{"terms", rows}, {"total", m_terms.size()}, {"next_offset", offset + rows.size()}, {"has_more", offset + rows.size() < m_terms.size()}};
    } else if (kind == QLatin1String("memory")) result["memory"] = m_memory;
    else if (kind == QLatin1String("plan")) result["plan"] = m_plan;
    else return Result::error("INVALID_CONTEXT", tr("Unknown context kind"));
    return Result::success(result);
}

TranslationController::Result TranslationController::revise(const QJsonObject &args)
{
    if (!validContext(args)) return Result::error("NO_CONTEXT", tr("Prepare this book first"));
    if (running()) return Result::error("TRANSLATION_RUNNING", tr("Stop the current run before correcting terminology"));
    const QString instruction = args.value("instruction").toString().left(4000);
    QJsonArray focus;
    if (args.contains("terms")) {
        QString error; const auto terms = normalizeTerms(args.value("terms"), &error);
        if (!error.isEmpty()) return Result::error("INVALID_GLOSSARY", error);
        const auto previous = m_terms;
        const auto merged = mergeTerms(m_terms, terms, true);
        if (merged.size() > 10000) return Result::error("INVALID_GLOSSARY", tr("Too many glossary entries"));
        m_terms = merged;
        // Include reverse aliases and carry an explicit correction to every
        // spelling of that same entity, without substring-based identity.
        for (const auto &cluster : relatedTermGroups(m_terms, 0)) {
            QString target; bool selected = false;
            for (const auto &term : terms) for (const auto &member : cluster) {
                if (term.toObject().value("source") == member.value("source")) {
                    target = term.toObject().value("target").toString(); selected = true;
                }
            }
            if (!selected) continue;
            for (const auto &member : cluster) {
                const auto name = member.value("source"); if (!focus.contains(name)) focus.append(name);
                for (const auto &alias : member.value("aliases").toArray()) if (!focus.contains(alias)) focus.append(alias);
                for (int i = 0; i < m_terms.size(); ++i) if (m_terms.at(i).toObject().value("source") == name) {
                    auto row = m_terms.at(i).toObject(); row["target"] = target; row["locked"] = true; m_terms[i] = row;
                }
            }
        }
        invalidateGlossaryReviews(previous);
        invalidateContext();
    }
    m_cache.clear();
    return run({{"stages", QJsonArray {"review"}}, {"instruction", instruction}, {"focus_terms", focus}});
}

TranslationController::Result TranslationController::format(const QJsonObject &args)
{
    const auto token = m_token;
    if (!validContext(args)) return Result::error("NO_CONTEXT", tr("Prepare this book first"));
    if (m_active > 0) return Result::error("TRANSLATION_RUNNING", tr("Wait for in-flight batches before formatting"));
    if (!m_format) return Result::error("FORMAT_UNAVAILABLE", tr("Book format conversion is available in the Sigil window"));
    auto options = args;
    QStringList scoped = m_resources;
    if (!m_onlyParagraphs.isEmpty()) {
        scoped.clear();
        for (const int i : m_onlyParagraphs) if (!scoped.contains(m_units.at(i).resource)) scoped.append(m_units.at(i).resource);
    }
    options["resource_ids"] = QJsonArray::fromStringList(scoped);
    options["whole_book"] = m_wholeBook && m_onlyParagraphs.isEmpty();
    if (!m_checkpoint) {
        const auto result = m_workspace->createCheckpoint(tr("Before translation formatting"));
        if (!result.ok) return result;
        if (token != m_token || !current()) return Result::error("CONTEXT_CHANGED", tr("Translation session changed"));
        m_checkpoint = true;
    }
    QHash<QString, TextResult> before;
    for (const auto &id : m_resources) before.insert(id, parsedResource(id));
    const auto result = m_format(options);
    if (token != m_token || !current()) return Result::error("CONTEXT_CHANGED", tr("Translation session changed"));
    if (result.ok) {
        QHash<QString, TextResult> parsed;
        for (const auto &id : m_resources) parsed.insert(id, extract(m_workspace->resourceText(id)));
        for (auto &unit : m_units) {
            const auto &document = parsed[unit.resource];
            const auto &prior = before[unit.resource];
            if (document.error.isEmpty() && prior.error.isEmpty() && document.paragraphs.size() == prior.paragraphs.size()
                && unit.index < document.paragraphs.size() && prior.paragraphs.at(unit.index).sourceKey == unit.paragraph.sourceKey
                && prior.paragraphs.at(unit.index).translation == unit.paragraph.translation) unit.paragraph = document.paragraphs.at(unit.index);
        }
        m_cache.clear(); emit bookModified(); emit changed();
    }
    return result;
}

TranslationController::Result TranslationController::saveGlossary(const QJsonObject &args)
{
    if (!validContext(args)) return Result::error("NO_CONTEXT", tr("No glossary in this book"));
    if (running()) return Result::error("TRANSLATION_RUNNING", tr("Wait for background translation to finish before saving the completed glossary"));
    if (m_workspace->hasOpenTransaction()) return Result::error("TRANSACTION_OPEN", tr("Finish the current book transaction first"));
    const QString text = QString::fromUtf8(QJsonDocument(QJsonObject {{"format", "sigil-translation-glossary-v1"},
        {"target_language", m_language}, {"terms", m_terms}}).toJson(QJsonDocument::Indented));
    const QString target = args.value("resource_id").toString();
    if (!target.isEmpty()) {
        bool misc = false;
        for (const auto &row : m_workspace->resources()) {
            const auto resource = row.toObject();
            if (resource.value("resource_id").toString() == target
                && resource.value("book_path").toString().startsWith(m_miscFolder + QLatin1Char('/'))
                && resource.value("book_path").toString().endsWith(".json", Qt::CaseInsensitive)) misc = true;
        }
        if (!misc) return Result::error("INVALID_RESOURCE", tr("Select a JSON glossary in this book's Misc folder"));
        return commitTexts({{target, text}}, tr("Update translation glossary"));
    }
    QString name = args.value("filename").toString("translation-glossary.json");
    if (name != QFileInfo(name).fileName() || !name.endsWith(".json", Qt::CaseInsensitive)) return Result::error("INVALID_PATH", tr("Use a JSON filename without a directory"));
    if (m_miscFolder.isEmpty()) return Result::error("NO_MISC_FOLDER", tr("The current book's Misc folder is unavailable"));
    QSet<QString> existing;
    for (const auto &row : m_workspace->resources()) existing.insert(row.toObject().value("book_path").toString().toCaseFolded());
    QString path = m_miscFolder + QLatin1Char('/') + name;
    for (int n = 2; existing.contains(path.toCaseFolded()); ++n) path = m_miscFolder + QLatin1Char('/') + QFileInfo(name).completeBaseName() + QStringLiteral("-%1.json").arg(n);
    auto result = m_workspace->beginTransaction(tr("Save translation glossary"));
    if (!result.ok) return result;
    result = m_workspace->createResource(path, QStringLiteral("text"), text, false, {});
    if (result.ok) result = m_workspace->commitTransaction(m_workspace->revision());
    if (!result.ok) m_workspace->rollbackTransaction();
    else { result.data["book_path"] = path; emit bookModified(); }
    return result;
}

QJsonObject TranslationController::status(const QJsonObject &args) const
{
    auto latencies = m_latencies; std::sort(latencies.begin(), latencies.end());
    const auto percentile = [&](int p) -> qint64 { return latencies.isEmpty() ? 0 : latencies.at((latencies.size() - 1) * p / 100); };
    int scanned = 0, translated = 0, reviewed = 0, failed = 0;
    int selectedTotal = 0, phaseDone = 0;
    QJsonArray problems;
    QJsonObject stageFailures;
    for (int i = 0; i < m_units.size(); ++i) {
        const auto &unit = m_units.at(i);
        const bool selected = m_onlyParagraphs.isEmpty() || m_onlyParagraphs.contains(i);
        if (selected) {
            ++selectedTotal;
            phaseDone += m_phase == "scan" ? unit.scanned : m_phase == "review" ? unit.reviewed : !unit.paragraph.translation.isEmpty();
        }
        if (selected) for (auto it = unit.stageErrors.cbegin(); it != unit.stageErrors.cend(); ++it) stageFailures[it.key()] = stageFailures.value(it.key()).toInt() + 1;
        scanned += unit.scanned; translated += !unit.paragraph.translation.isEmpty(); reviewed += unit.reviewed;
        if (selected && !unit.error.isEmpty()) {
            QJsonObject errors;
            for (auto it = unit.stageErrors.cbegin(); it != unit.stageErrors.cend(); ++it) errors[it.key()] = it.value();
            ++failed;
            if (problems.size() < 20) problems.append(QJsonObject {{"resource_id", unit.resource}, {"book_path", unit.path},
                {"line", unit.paragraph.line}, {"message", unit.error},
                {"stage_errors", errors}});
        }
    }
    QJsonObject result {{"session_id", m_id}, {"state", m_state}, {"phase", m_phase}, {"paragraphs", m_units.size()},
        {"scanned", scanned}, {"translated", translated}, {"written", translated}, {"reviewed", reviewed}, {"failed", failed},
        {"stage_failures", stageFailures}, {"failed_stages", QJsonArray::fromStringList(m_failedStages.values())},
        {"stages", QJsonArray::fromStringList(m_stages)},
        {"selection_expands_to_paragraphs", true}, {"selected_paragraphs", selectedTotal},
        {"phase_completed", phaseDone}, {"phase_total", selectedTotal},
        {"in_flight", m_active}, {"queued_batches", m_queue.size()}, {"terms", m_terms.size()},
        {"requests", m_requests}, {"local_cache_hits", m_cacheHits}, {"retries", m_retries},
        {"network_retries", m_networkRetries}, {"last_retry", m_lastRetry},
        {"request_bytes", m_requestBytes}, {"effective_concurrency", m_runtimeConcurrency},
        {"configured_concurrency", m_configuredConcurrency}, {"peak_in_flight", m_peakInFlight},
        {"resource_cache_hits", m_parseHits},
        {"term_cache_hits", m_termHits}, {"translation_target_characters", m_targetCharacters},
        {"request_latency_p50_ms", percentile(50)}, {"request_latency_p95_ms", percentile(95)},
        {"input_tokens", m_inputTokens}, {"output_tokens", m_outputTokens}, {"cached_input_tokens", m_cachedTokens},
        {"unknown_usage_requests", m_unknownUsage}, {"problems", problems}, {"messages", QJsonArray::fromStringList(m_errors)},
        {"epub_saved_by_translation", false}};
    if (m_dryRun) {
        result["dry_run"] = true;
        result["sample_count"] = m_samples.size();
        result["phase_completed"] = m_samples.size();
        QJsonArray samples;
        auto indexes = m_samples.keys();
        std::sort(indexes.begin(), indexes.end());
        for (int i : indexes) {
            const auto &paragraph = m_units.at(i).paragraph;
            samples.append(QJsonObject{{"index", i}, {"source", paragraph.text.left(80)},
                {"translation", m_samples.value(i).left(80)}});
        }
        result["samples"] = samples;
    }
    result["resumable_session"] = m_resumable;
    result["persisting"] = bool(m_progressLock);
    qint64 wait = 0;
    for (const auto &work : m_queue) wait = qMax(wait, work.readyAt - QDateTime::currentMSecsSinceEpoch());
    result["retry_wait_ms"] = qMax<qint64>(0, wait);
    const bool qa = args.value("include_qa").toBool();
    if (qa || args.value("include_paragraphs").toBool()) {
        QJsonArray rows;
        const int offset = qMax(0, args.value("offset").toInt());
        const int limit = qBound(1, args.value("limit").toInt(20), 100);
        for (int i = offset; i < qMin<qint64>(qint64(offset) + limit, m_units.size()); ++i) {
            const auto &unit = m_units.at(i);
            if (qa) {
                rows.append(QJsonObject{{"index", i}, {"line", unit.paragraph.line}, {"book_path", unit.path},
                    {"flags", QJsonArray::fromStringList(qualityFlags(unit.paragraph.text,
                        unit.paragraph.translation, m_language, m_terms))}});
                continue;
            }
            rows.append(QJsonObject {{"index", i}, {"resource_id", unit.resource}, {"line", unit.paragraph.line},
                {"source_excerpt", unit.paragraph.text.left(200)}, {"translated", !unit.paragraph.translation.isEmpty()}, {"reviewed", unit.reviewed}});
        }
        result["items"] = rows; result["next_offset"] = offset + rows.size();
    }
    return result;
}

QJsonObject TranslationController::diagnostics() const
{
    auto result = status(); result["recent_requests"] = m_recentRequests; result["request_stats"] = m_requestStats; return result;
}

} // namespace BuiltinPlugins::Translation
