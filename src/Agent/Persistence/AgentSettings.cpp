/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#include "Agent/Persistence/AgentSettings.h"

#include <QJsonDocument>
#include <QJsonParseError>

#include "Agent/AgentTypes.h"
#include "Agent/Core/AgentRunner.h"
#include "Agent/Model/HistoryAssembler.h"
#include "Agent/Model/AgentModelCatalog.h"
#include "Misc/SettingsStore.h"

namespace SigilAgent
{

namespace
{

QJsonObject readJsonObject(const QString &key)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(AgentSettings::groupName()));
    const QByteArray raw = store.value(key).toByteArray();
    if (raw.isEmpty()) return QJsonObject();
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(raw, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) return QJsonObject();
    return document.object();
}

void writeJsonObject(const QString &key, const QJsonObject &object)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(AgentSettings::groupName()));
    store.setValue(key, QJsonDocument(object).toJson(QJsonDocument::Compact));
}

} // namespace

const char *AgentSettings::groupName()
{
    return "native_agent";
}

QString AgentSettings::provider() const
{
    return providerKindName(providerKind());
}

void AgentSettings::setProvider(const QString &provider)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("provider"), provider);
}

AgentProviderKind AgentSettings::providerKind() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    const QString stored = store.value(QStringLiteral("provider")).toString();
    if (stored.isEmpty()) return inferProviderKind(baseUrl());
    return providerKindFromName(stored);
}

QString AgentSettings::baseUrl() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return store.value(QStringLiteral("base_url")).toString();
}

void AgentSettings::setBaseUrl(const QString &url)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("base_url"), url);
}

QString AgentSettings::apiKey() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return store.value(QStringLiteral("api_key")).toString();
}

void AgentSettings::setApiKey(const QString &key)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("api_key"), key);
}

QString AgentSettings::model() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    const QString model = store.value(QStringLiteral("model")).toString();
    if (!model.isEmpty()) return model;
    return presetFor(providerKind()).defaultModel;
}

void AgentSettings::setModel(const QString &model)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("model"), model);
}

bool AgentSettings::thinkingEnabled() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return store.value(QStringLiteral("thinking"), true).toBool();
}

void AgentSettings::setThinkingEnabled(bool enabled)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("thinking"), enabled);
}

bool AgentSettings::tokenUsageEnabled() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return store.value(QStringLiteral("request_token_usage"), true).toBool();
}

void AgentSettings::setTokenUsageEnabled(bool enabled)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("request_token_usage"), enabled);
}

int AgentSettings::firstTokenTimeoutSeconds() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    const int seconds = store.value(QStringLiteral("first_token_timeout_seconds"),
                                    DEFAULT_FIRST_TOKEN_TIMEOUT_MS / 1000).toInt();
    if (seconds < 1) return DEFAULT_FIRST_TOKEN_TIMEOUT_MS / 1000;
    return qMin(seconds, MAX_FIRST_TOKEN_TIMEOUT_MS / 1000);
}

void AgentSettings::setFirstTokenTimeoutSeconds(int seconds)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("first_token_timeout_seconds"),
                   qBound(1, seconds, MAX_FIRST_TOKEN_TIMEOUT_MS / 1000));
}

int AgentSettings::historyPreviousTurnBudgetBytes() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    const int bytes = store.value(
        QStringLiteral("history_previous_turn_budget_bytes"),
        DEFAULT_PREVIOUS_TURN_HISTORY_BUDGET_BYTES).toInt();
    if (bytes < 0) return DEFAULT_PREVIOUS_TURN_HISTORY_BUDGET_BYTES;
    return qMin(bytes, MAX_PREVIOUS_TURN_HISTORY_BUDGET_BYTES);
}

void AgentSettings::setHistoryPreviousTurnBudgetBytes(int bytes)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("history_previous_turn_budget_bytes"),
                   qBound(0, bytes,
                          MAX_PREVIOUS_TURN_HISTORY_BUDGET_BYTES));
}

int AgentSettings::maxModelSteps() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    const int steps = store.value(QStringLiteral("max_model_steps"),
                                  DEFAULT_MAX_MODEL_STEPS).toInt();
    if (steps < 1) return DEFAULT_MAX_MODEL_STEPS;
    return qMin(steps, MAX_MODEL_STEPS);
}

void AgentSettings::setMaxModelSteps(int steps)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("max_model_steps"),
                   qBound(1, steps, MAX_MODEL_STEPS));
}

int AgentSettings::maxToolCalls() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    const int calls = store.value(QStringLiteral("max_tool_calls"),
                                  DEFAULT_MAX_TOOL_CALLS).toInt();
    if (calls < 1) return DEFAULT_MAX_TOOL_CALLS;
    return qMin(calls, MAX_TOOL_CALLS);
}

void AgentSettings::setMaxToolCalls(int calls)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("max_tool_calls"),
                   qBound(1, calls, MAX_TOOL_CALLS));
}

QString AgentSettings::reasoningEffort() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    const QString effort = store.value(QStringLiteral("reasoning_effort")).toString();
    return effort.isEmpty() ? QStringLiteral("medium") : effort;
}

void AgentSettings::setReasoningEffort(const QString &effort)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("reasoning_effort"), effort);
}

AgentMode AgentSettings::defaultMode() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    const QString stored = store.value(QStringLiteral("mode")).toString();
    if (stored.isEmpty()) return AgentMode::Auto;
    return modeFromName(stored);
}

void AgentSettings::setDefaultMode(AgentMode mode)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("mode"), modeName(mode));
}

bool AgentSettings::modelSupportsReasoning() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    const bool deepseek_default = providerKind() == AgentProviderKind::DeepSeek;
    return store.value(QStringLiteral("model_supports_reasoning"), deepseek_default).toBool();
}

void AgentSettings::setModelSupportsReasoning(bool enabled)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("model_supports_reasoning"), enabled);
}

bool AgentSettings::modelSupportsTools() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return store.value(QStringLiteral("model_supports_tools"), true).toBool();
}

void AgentSettings::setModelSupportsTools(bool enabled)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("model_supports_tools"), enabled);
}

qint64 AgentSettings::modelContextLength() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return store.value(QStringLiteral("model_context_length"), 0).toLongLong();
}

void AgentSettings::setModelContextLength(qint64 tokens)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("model_context_length"), tokens);
}

QString AgentSettings::catalogJson() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return QString::fromUtf8(store.value(QStringLiteral("catalog_json")).toByteArray());
}

void AgentSettings::setCatalogJson(const QString &json)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("catalog_json"), json.toUtf8());
}

QJsonObject AgentSettings::providerSecrets() const
{
    return readJsonObject(QStringLiteral("provider_secrets"));
}

void AgentSettings::setProviderSecrets(const QJsonObject &secrets)
{
    writeJsonObject(QStringLiteral("provider_secrets"), secrets);
}

QJsonObject AgentSettings::providerModels() const
{
    return readJsonObject(QStringLiteral("provider_models"));
}

void AgentSettings::setProviderModels(const QJsonObject &models)
{
    writeJsonObject(QStringLiteral("provider_models"), models);
}

QJsonObject AgentSettings::providerUrls() const
{
    return readJsonObject(QStringLiteral("provider_urls"));
}

void AgentSettings::setProviderUrls(const QJsonObject &urls)
{
    writeJsonObject(QStringLiteral("provider_urls"), urls);
}

QJsonObject AgentSettings::providerCatalogs() const
{
    return readJsonObject(QStringLiteral("provider_catalogs"));
}

void AgentSettings::setProviderCatalogs(const QJsonObject &catalogs)
{
    writeJsonObject(QStringLiteral("provider_catalogs"), catalogs);
}

QString AgentSettings::connectionTestFingerprint() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return store.value(QStringLiteral("connection_test_fingerprint")).toString();
}

qint64 AgentSettings::connectionTestSucceededAtMs() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return store.value(QStringLiteral("connection_test_succeeded_at_ms"), 0).toLongLong();
}

void AgentSettings::setConnectionTestVerification(const QString &fingerprint,
                                                  qint64 succeeded_at_ms)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    if (fingerprint.isEmpty() || succeeded_at_ms <= 0) {
        store.remove(QStringLiteral("connection_test_fingerprint"));
        store.remove(QStringLiteral("connection_test_succeeded_at_ms"));
        return;
    }
    store.setValue(QStringLiteral("connection_test_fingerprint"), fingerprint);
    store.setValue(QStringLiteral("connection_test_succeeded_at_ms"), succeeded_at_ms);
}

qint64 AgentSettings::verifiedConnectionAtMs() const
{
    const qint64 succeeded_at_ms = connectionTestSucceededAtMs();
    const QString saved_fingerprint = connectionTestFingerprint();
    if (succeeded_at_ms <= 0 || saved_fingerprint.isEmpty()) return 0;
    const OpenAIProviderConfig config = providerConfig();
    const QString current_fingerprint = providerConfigurationFingerprint(
        providerKind(), config.baseUrl, config.apiKey, config.model);
    return saved_fingerprint == current_fingerprint ? succeeded_at_ms : 0;
}

OpenAIProviderConfig AgentSettings::providerConfig() const
{
    const AgentProviderKind kind = providerKind();
    OpenAIProviderConfig config;
    config.baseUrl = chatCompletionsUrl(kind, baseUrl());
    config.apiKey = apiKey();
    config.model = model();
    config.contextLength = modelContextLength();
    config.thinking = thinkingEnabled();
    config.requestUsage = tokenUsageEnabled();
    config.firstTokenTimeoutMs = firstTokenTimeoutSeconds() * 1000;
    config.reasoningEffort = reasoningEffort();
    config.reasoningProtocol = reasoningProtocolFor(kind, config.baseUrl);
    if (kind == AgentProviderKind::OpenRouter && !modelSupportsReasoning()) {
        config.reasoningProtocol = ReasoningProtocol::None;
        config.thinking = false;
    }
    if (kind == AgentProviderKind::OpenRouter) {
        config.httpReferer = agentHttpReferer();
        config.httpTitle = agentHttpTitle();
        const QJsonDocument catalog = QJsonDocument::fromJson(catalogJson().toUtf8());
        if (catalog.isObject()) {
            const CatalogResult cached = AgentModelCatalog::fromCacheJson(catalog.object());
            for (const CatalogModel &entry : cached.models) {
                if (entry.id != config.model) continue;
                if (entry.contextLength > 0) config.contextLength = entry.contextLength;
                config.supportedReasoningEfforts = entry.supportedReasoningEfforts;
                config.defaultReasoningEffort = entry.defaultReasoningEffort;
                config.reasoningEffortSelectable = entry.reasoningEffortSelectable;
                break;
            }
        }
    } else if (kind == AgentProviderKind::OpenCodeGo) {
        config.openCodeGo = true;
        config.userAgent = agentUserAgent();
    }
    return config;
}

QString AgentSettings::translationModel(const QString &providerId) const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return store.value(QStringLiteral("translation_model_") + (providerId.isEmpty() ? provider() : providerId)).toString();
}

void AgentSettings::setTranslationModel(const QString &model, const QString &providerId)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("translation_model_") + (providerId.isEmpty() ? provider() : providerId), model.trimmed());
}

QString AgentSettings::translationThinking() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return store.value(QStringLiteral("translation_thinking"), QStringLiteral("auto")).toString();
}

void AgentSettings::setTranslationThinking(const QString &thinking)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("translation_thinking"), thinking);
}

int AgentSettings::translationConcurrency() const
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    return qBound(1, store.value(QStringLiteral("translation_concurrency"), 4).toInt(), 8);
}

void AgentSettings::setTranslationConcurrency(int concurrency)
{
    SettingsStore store;
    store.beginGroup(QLatin1String(groupName()));
    store.setValue(QStringLiteral("translation_concurrency"), qBound(1, concurrency, 8));
}

OpenAIProviderConfig AgentSettings::translationProviderConfig() const
{
    auto config = providerConfig();
    if (!translationModel().isEmpty()) config.model = translationModel();
    CatalogModel selected;
    const auto cached = QJsonDocument::fromJson(catalogJson().toUtf8());
    for (const auto &entry : AgentModelCatalog::fromCacheJson(cached.object()).models) {
        if (entry.id == config.model) { selected = entry; break; }
    }
    if (config.model != model() || selected.contextLength > 0) config.contextLength = selected.contextLength;
    // A different translator must not inherit the main model's disabled
    // protocol (e.g. OpenRouter chat model -> reasoning translator).
    if (config.model != model() || selected.reasoning)
        config.reasoningProtocol = reasoningProtocolFor(providerKind(), config.baseUrl);
    config.supportedReasoningEfforts = selected.supportedReasoningEfforts;
    config.defaultReasoningEffort = selected.defaultReasoningEffort;
    config.reasoningEffortSelectable = selected.reasoningEffortSelectable;
    const QString thinking = translationThinking();
    if (!selected.id.isEmpty() && !selected.reasoning) {
        config.thinking = false; config.reasoningProtocol = ReasoningProtocol::None;
    } else if (thinking == QLatin1String("auto") || thinking == QLatin1String("off")) {
        config.thinking = selected.reasoningMandatory;
        config.reasoningEffort.clear();
        if (selected.reasoningMandatory) {
            for (const QString &level : {QStringLiteral("minimal"), QStringLiteral("low"), QStringLiteral("medium"), QStringLiteral("high")}) {
                if (selected.supportedReasoningEfforts.contains(level)) { config.reasoningEffort = level; break; }
            }
            if (config.reasoningEffort.isEmpty()) config.reasoningEffort = selected.defaultReasoningEffort;
        }
    } else if (thinking != QLatin1String("inherit") && selected.supportedReasoningEfforts.contains(thinking)) {
        config.thinking = true; config.reasoningEffort = thinking;
    } else if (selected.reasoningMandatory) config.thinking = true;
    return config;
}

int AgentSettings::translationBatchCharacters() const
{
    SettingsStore store; store.beginGroup(QLatin1String(groupName()));
    const int value = store.value("translation_batch_characters", 0).toInt();
    return value == 0 ? 0 : qBound(500, value, 4500);
}
void AgentSettings::setTranslationBatchCharacters(int value)
{
    SettingsStore store; store.beginGroup(QLatin1String(groupName()));
    store.setValue("translation_batch_characters", value == 0 ? 0 : qBound(500, value, 4500));
}
bool AgentSettings::translationReviewWithAgent() const
{
    SettingsStore store; store.beginGroup(QLatin1String(groupName()));
    return store.value("translation_review_with_agent", false).toBool();
}
void AgentSettings::setTranslationReviewWithAgent(bool value)
{
    SettingsStore store; store.beginGroup(QLatin1String(groupName())); store.setValue("translation_review_with_agent", value);
}
double AgentSettings::translationSpacing() const
{
    SettingsStore store; store.beginGroup(QLatin1String(groupName())); return qBound(0.0, store.value("translation_spacing", 1.0).toDouble(), 4.0);
}
void AgentSettings::setTranslationSpacing(double value)
{
    SettingsStore store; store.beginGroup(QLatin1String(groupName())); store.setValue("translation_spacing", qBound(0.0, value, 4.0));
}

bool AgentSettings::looksLikeSecret(const QString &text)
{
    return text.startsWith(QLatin1String("sk-")) && text.size() > 12;
}

} // namespace SigilAgent
