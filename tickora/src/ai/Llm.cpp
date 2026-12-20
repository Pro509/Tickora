// Tickora — AGPL-3.0
#include "ai/Llm.h"

#include "core/AppSettings.h"
#include "core/Http.h"
#include "core/SecretStore.h"

#include <QJsonDocument>
#include <QUuid>

namespace tickora {

Llm& Llm::instance() {
    static Llm l;
    return l;
}

QVector<Provider> Llm::providers() {
    return {
        {"ollama", "Ollama", true, Wire::OpenAI, "http://127.0.0.1:11434/v1", "https://ollama.com/download"},
        {"lmstudio", "LM Studio", true, Wire::OpenAI, "http://127.0.0.1:1234/v1", "https://lmstudio.ai"},
        {"custom", "Other local server", true, Wire::OpenAI, "http://127.0.0.1:8080/v1", ""},
        {"openai", "OpenAI", false, Wire::OpenAI, "https://api.openai.com/v1", "https://platform.openai.com/api-keys"},
        {"anthropic", "Anthropic", false, Wire::Anthropic, "https://api.anthropic.com/v1",
         "https://console.anthropic.com/settings/keys"},
        {"gemini", "Gemini", false, Wire::OpenAI, "https://generativelanguage.googleapis.com/v1beta/openai",
         "https://aistudio.google.com/apikey"},
        {"groq", "Groq", false, Wire::OpenAI, "https://api.groq.com/openai/v1", "https://console.groq.com/keys"},
        {"openrouter", "OpenRouter", false, Wire::OpenAI, "https://openrouter.ai/api/v1", "https://openrouter.ai/keys"},
        {"deepseek", "DeepSeek", false, Wire::OpenAI, "https://api.deepseek.com/v1",
         "https://platform.deepseek.com/api_keys"},
    };
}

Provider Llm::provider(const QString& id) {
    for (const auto& p : providers())
        if (p.id == id)
            return p;
    return {};
}

QString Llm::apiKey(const QString& id) { return SecretStore::get("ai/" + id); }
void Llm::setApiKey(const QString& id, const QString& key) { SecretStore::set("ai/" + id, key.trimmed()); }

QString Llm::baseUrl(const QString& id) {
    const auto p = provider(id);
    if (p.local) {
        QString u = AppSettings::instance().str("ai/base_url/" + id, p.baseUrl).trimmed();
        while (u.endsWith('/'))
            u.chop(1);
        if (!u.endsWith("/v1"))
            u += "/v1";
        return u;
    }
    return p.baseUrl;
}

bool Llm::isConfigured(const QString& id) {
    const auto p = provider(id);
    if (p.id.isEmpty())
        return false;
    return p.local ? AppSettings::instance().flag("ai/local_ok/" + id, false) : !apiKey(id).isEmpty();
}

QString Llm::defaultProvider() { return AppSettings::instance().str(keys::kDefaultProvider); }
QString Llm::defaultModel() { return AppSettings::instance().str(keys::kDefaultModel); }

static Headers authHeaders(const Provider& p, const QString& key) {
    Headers h;
    if (p.wire == Wire::Anthropic) {
        h.insert("x-api-key", key);
        h.insert("anthropic-version", "2023-06-01");
    } else if (!key.isEmpty()) {
        h.insert("Authorization", "Bearer " + key);
    }
    if (p.id == "openrouter") {
        h.insert("HTTP-Referer", "https://github.com/tickora");
        h.insert("X-Title", "Tickora");
    }
    return h;
}

bool Llm::guessToolSupport(const QString& providerId, const QString& model) {
    const auto p = provider(providerId);
    if (!p.local)
        return true;
    const QString m = model.toLower();
    // Model families known to handle function calling reasonably at small sizes.
    for (const char* good : {"qwen2.5", "qwen3", "llama3.1", "llama3.2", "llama3.3", "llama4", "mistral", "mixtral",
                             "command-r", "firefunction", "hermes", "granite3", "gpt-oss", "phi4-mini", "smollm2"})
        if (m.contains(good))
            return true;
    return false;
}

void Llm::listModels(const QString& id, QObject* ctx,
                     std::function<void(bool, const QVector<ModelInfo>&, const QString&)> cb,
                     const QString& keyOverride) {
    const auto p = provider(id);
    if (p.id.isEmpty()) {
        cb(false, {}, "Unknown provider");
        return;
    }
    const QString key = keyOverride.isEmpty() ? apiKey(id) : keyOverride;
    if (!p.local && key.isEmpty()) {
        cb(false, {}, "No key entered");
        return;
    }
    const QString url = (p.local ? baseUrl(id) : p.baseUrl) + "/models";
    Http::get(QUrl(url), authHeaders(p, key), ctx,
              [id, cb](const HttpReply& r) {
                  if (!r.ok) {
                      cb(false, {}, r.apiError());
                      return;
                  }
                  QVector<ModelInfo> models;
                  const auto o = r.json();
                  const auto arr = o.value("data").isArray() ? o.value("data").toArray() : o.value("models").toArray();
                  for (const auto& v : arr) {
                      const auto m = v.toObject();
                      QString mid = m.value("id").toString(m.value("name").toString());
                      if (mid.startsWith("models/"))
                          mid = mid.mid(7);
                      if (mid.isEmpty() || mid.contains("embed") || mid.contains("whisper") || mid.contains("tts") ||
                          mid.contains("dall-e") || mid.contains("moderation"))
                          continue;
                      models.push_back({mid, guessToolSupport(id, mid)});
                  }
                  std::sort(models.begin(), models.end(), [](const ModelInfo& a, const ModelInfo& b) { return a.id < b.id; });
                  cb(true, models, {});
              },
              p.local ? 4000 : 20000);
}

// ── Request builders ─────────────────────────────────────────────────────────

QJsonObject Llm::buildOpenAIRequest(const QString& model, const QVector<ChatMessage>& msgs,
                                    const QVector<ToolSpec>& tools) {
    QJsonArray messages;
    for (const auto& m : msgs) {
        QJsonObject o{{"role", m.role}};
        if (m.role == "tool") {
            o["tool_call_id"] = m.toolCallId;
            o["content"] = m.content;
        } else if (m.role == "assistant" && !m.toolCalls.isEmpty()) {
            o["content"] = m.content.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(m.content);
            QJsonArray calls;
            for (const auto& c : m.toolCalls) {
                const auto co = c.toObject();
                calls << QJsonObject{{"id", co.value("id")},
                                     {"type", "function"},
                                     {"function", QJsonObject{{"name", co.value("name")},
                                                              {"arguments", QString::fromUtf8(QJsonDocument(
                                                                  co.value("arguments").toObject()).toJson(QJsonDocument::Compact))}}}};
            }
            o["tool_calls"] = calls;
        } else {
            o["content"] = m.content;
        }
        messages << o;
    }
    QJsonObject req{{"model", model}, {"messages", messages}, {"stream", false}};
    if (!tools.isEmpty()) {
        QJsonArray t;
        for (const auto& s : tools)
            t << QJsonObject{{"type", "function"},
                             {"function", QJsonObject{{"name", s.name}, {"description", s.description}, {"parameters", s.schema}}}};
        req["tools"] = t;
    }
    return req;
}

QJsonObject Llm::buildAnthropicRequest(const QString& model, const QVector<ChatMessage>& msgs,
                                       const QVector<ToolSpec>& tools) {
    QString system;
    QJsonArray messages;
    for (const auto& m : msgs) {
        if (m.role == "system") {
            system += (system.isEmpty() ? "" : "\n\n") + m.content;
            continue;
        }
        if (m.role == "tool") {
            QJsonObject block{{"type", "tool_result"}, {"tool_use_id", m.toolCallId}, {"content", m.content}};
            // Consecutive tool results go into one user message.
            if (!messages.isEmpty()) {
                auto last = messages.last().toObject();
                const auto lc = last.value("content");
                if (last.value("role") == "user" && lc.isArray() &&
                    lc.toArray().first().toObject().value("type") == "tool_result") {
                    auto arr = lc.toArray();
                    arr << block;
                    last["content"] = arr;
                    messages[messages.size() - 1] = last;
                    continue;
                }
            }
            messages << QJsonObject{{"role", "user"}, {"content", QJsonArray{block}}};
            continue;
        }
        if (m.role == "assistant" && !m.toolCalls.isEmpty()) {
            QJsonArray content;
            if (!m.content.isEmpty())
                content << QJsonObject{{"type", "text"}, {"text", m.content}};
            for (const auto& c : m.toolCalls) {
                const auto co = c.toObject();
                content << QJsonObject{{"type", "tool_use"},
                                       {"id", co.value("id")},
                                       {"name", co.value("name")},
                                       {"input", co.value("arguments").toObject()}};
            }
            messages << QJsonObject{{"role", "assistant"}, {"content", content}};
            continue;
        }
        messages << QJsonObject{{"role", m.role}, {"content", m.content}};
    }
    QJsonObject req{{"model", model}, {"max_tokens", 4096}, {"messages", messages}};
    if (!system.isEmpty())
        req["system"] = system;
    if (!tools.isEmpty()) {
        QJsonArray t;
        for (const auto& s : tools)
            t << QJsonObject{{"name", s.name}, {"description", s.description}, {"input_schema", s.schema}};
        req["tools"] = t;
    }
    return req;
}

ChatResult Llm::parseOpenAIResponse(const QJsonObject& o) {
    ChatResult r;
    const auto choices = o.value("choices").toArray();
    if (choices.isEmpty()) {
        r.error = o.value("error").toObject().value("message").toString("Empty answer from the model");
        return r;
    }
    const auto msg = choices.first().toObject().value("message").toObject();
    r.text = msg.value("content").toString();
    // Some local models put reasoning in <think> blocks; keep only the answer.
    const int endThink = r.text.indexOf("</think>");
    if (r.text.trimmed().startsWith("<think>") && endThink >= 0)
        r.text = r.text.mid(endThink + 8).trimmed();
    for (const auto& v : msg.value("tool_calls").toArray()) {
        const auto c = v.toObject();
        const auto f = c.value("function").toObject();
        QJsonObject args;
        const auto a = f.value("arguments");
        if (a.isObject())
            args = a.toObject();
        else
            args = QJsonDocument::fromJson(a.toString().toUtf8()).object();
        QString id = c.value("id").toString();
        if (id.isEmpty())
            id = "call_" + QUuid::createUuid().toString(QUuid::Id128).left(12);
        r.toolCalls << QJsonObject{{"id", id}, {"name", f.value("name").toString()}, {"arguments", args}};
    }
    r.ok = true;
    return r;
}

ChatResult Llm::parseAnthropicResponse(const QJsonObject& o) {
    ChatResult r;
    if (o.value("type") == "error") {
        r.error = o.value("error").toObject().value("message").toString("Model error");
        return r;
    }
    for (const auto& v : o.value("content").toArray()) {
        const auto b = v.toObject();
        if (b.value("type") == "text")
            r.text += b.value("text").toString();
        else if (b.value("type") == "tool_use")
            r.toolCalls << QJsonObject{{"id", b.value("id")}, {"name", b.value("name")}, {"arguments", b.value("input")}};
    }
    r.ok = true;
    return r;
}

void Llm::chat(const QString& providerId, const QString& model, const QVector<ChatMessage>& messages,
               const QVector<ToolSpec>& tools, QObject* ctx, std::function<void(const ChatResult&)> cb) {
    const auto p = provider(providerId);
    if (p.id.isEmpty() || model.isEmpty()) {
        cb({false, {}, {}, "No AI model chosen. Pick one in Settings → AI engine."});
        return;
    }
    const QString key = apiKey(providerId);
    if (!p.local && key.isEmpty()) {
        cb({false, {}, {}, p.name + " has no key. Add one in Settings."});
        return;
    }
    if (p.wire == Wire::Anthropic) {
        Http::postJson(QUrl(p.baseUrl + "/messages"), buildAnthropicRequest(model, messages, tools), authHeaders(p, key),
                       ctx, [cb](const HttpReply& r) {
                           if (!r.ok && r.json().isEmpty()) {
                               cb({false, {}, {}, r.error});
                               return;
                           }
                           auto res = parseAnthropicResponse(r.json());
                           if (!r.ok && res.error.isEmpty())
                               res = {false, {}, {}, r.apiError()};
                           cb(res);
                       });
        return;
    }
    const QString url = (p.local ? baseUrl(providerId) : p.baseUrl) + "/chat/completions";
    Http::postJson(QUrl(url), buildOpenAIRequest(model, messages, tools), authHeaders(p, key), ctx,
                   [cb](const HttpReply& r) {
                       if (!r.ok) {
                           cb({false, {}, {}, r.apiError()});
                           return;
                       }
                       cb(parseOpenAIResponse(r.json()));
                   },
                   p.local ? 300000 : 120000);
}

} // namespace tickora
