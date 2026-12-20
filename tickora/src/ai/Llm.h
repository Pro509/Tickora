// Tickora — AGPL-3.0. AI providers: local models (Ollama, LM Studio, any
// OpenAI-compatible server) and the user's own cloud keys. No Fincept model.
#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QVector>
#include <functional>

namespace tickora {

enum class Wire { OpenAI, Anthropic };

struct Provider {
    QString id;       // "ollama", "openai", ...
    QString name;     // "Ollama"
    bool local = false;
    Wire wire = Wire::OpenAI;
    QString baseUrl;  // ends before /chat/completions (OpenAI) or /v1/messages (Anthropic)
    QString keyUrl;   // where to get a key (cloud only)
};

struct ModelInfo {
    QString id;
    bool tools = true; // best-effort guess; small local models may not call tools well
};

struct ChatMessage {
    QString role; // system, user, assistant, tool
    QString content;
    QJsonArray toolCalls; // assistant: [{id, name, arguments(object)}]
    QString toolCallId;   // tool
    QString toolName;     // tool
};

struct ToolSpec {
    QString name, description;
    QJsonObject schema; // JSON Schema of the arguments
};

struct ChatResult {
    bool ok = false;
    QString text;
    QJsonArray toolCalls; // [{id, name, arguments}]
    QString error;
};

class Llm : public QObject {
    Q_OBJECT
  public:
    static Llm& instance();

    static QVector<Provider> providers();
    static Provider provider(const QString& id);
    static QString apiKey(const QString& providerId);
    static void setApiKey(const QString& providerId, const QString& key);
    /// Base URL for local servers (user can change it), cloud defaults otherwise.
    static QString baseUrl(const QString& providerId);

    /// Lists models; used both by TEST ("Works: 42 models available") and the model pickers.
    void listModels(const QString& providerId, QObject* ctx,
                    std::function<void(bool ok, const QVector<ModelInfo>&, const QString& err)> cb,
                    const QString& keyOverride = {});

    /// One chat turn. If tools are given the model may answer with tool calls instead of text.
    void chat(const QString& providerId, const QString& model, const QVector<ChatMessage>& messages,
              const QVector<ToolSpec>& tools, QObject* ctx, std::function<void(const ChatResult&)> cb);

    static bool isConfigured(const QString& providerId);
    static QString defaultProvider();
    static QString defaultModel();

    // Exposed for tests.
    static QJsonObject buildOpenAIRequest(const QString& model, const QVector<ChatMessage>& msgs,
                                          const QVector<ToolSpec>& tools);
    static QJsonObject buildAnthropicRequest(const QString& model, const QVector<ChatMessage>& msgs,
                                             const QVector<ToolSpec>& tools);
    static ChatResult parseOpenAIResponse(const QJsonObject& o);
    static ChatResult parseAnthropicResponse(const QJsonObject& o);
    static bool guessToolSupport(const QString& providerId, const QString& model);
};

} // namespace tickora
