// Tickora — AGPL-3.0. Read-only tools the AI may use, plus the Ask AI loop.
#pragma once
#include "ai/Llm.h"
#include "ai/Mcp.h"

#include <QObject>

namespace tickora {

class Tools {
  public:
    /// Built-in tools (respecting "What the AI can see") plus allowed MCP tools.
    static QVector<ToolSpec> specs();
    static void run(const QString& name, const QJsonObject& args, QObject* ctx, std::function<void(QString)> cb);
    static QString mcpToolName(const QString& serverId, const QString& tool);
    /// Plain words for the activity line: "Reading your holdings".
    static QString describe(const QString& name, const QJsonObject& args);
};

struct AssistantEvent {
    enum Kind { Thinking, ToolUse, Answer, Error } kind;
    QString text;
};

/// Runs one question through the model, calling read-only tools as needed.
class Assistant : public QObject {
    Q_OBJECT
  public:
    explicit Assistant(QObject* parent = nullptr);
    void ask(const QString& question);
    void reset();
    bool busy() const { return busy_; }
    static QString systemPrompt();

  signals:
    void event(const AssistantEvent& e);
    void finished();

  private:
    void step(int round);
    QVector<ChatMessage> history_;
    bool busy_ = false;
    bool toolsUnsupported_ = false;
};

} // namespace tickora
