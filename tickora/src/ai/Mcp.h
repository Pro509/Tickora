// Tickora — AGPL-3.0. MCP client (stdio programs and Streamable-HTTP web
// addresses). Only tools that read are ever offered to the AI: anything that
// could change something (orders, transfers, writes) is blocked outright.
#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QVector>
#include <functional>

namespace tickora {

struct McpServerConfig {
    QString id, name;
    QString type; // "http" or "stdio"
    QString url;  // http
    QString command, args; // stdio; args split on spaces, quotes respected
    bool enabled = true;
    QJsonObject toJson() const;
    static McpServerConfig fromJson(const QJsonObject& o);
};

enum class ToolPermission { Allowed, Off, Blocked };

struct McpTool {
    QString serverId, serverName;
    QString name, description;
    QJsonObject schema, annotations;
    ToolPermission permission = ToolPermission::Allowed;
    QString blockReason;
    /// Plain words for Settings: "get_holdings" -> "Get holdings"
    QString plainName() const;
};

using JsonCb = std::function<void(bool ok, const QJsonObject& result, const QString& error)>;

class McpConnection : public QObject {
    Q_OBJECT
  public:
    explicit McpConnection(const McpServerConfig& cfg, QObject* parent = nullptr);
    ~McpConnection() override;
    const McpServerConfig& config() const { return cfg_; }

    /// initialize + tools/list
    void connectAndList(std::function<void(bool ok, const QVector<McpTool>&, const QString& err)> cb);
    void callTool(const QString& name, const QJsonObject& args, JsonCb cb);

  private:
    void request(const QString& method, const QJsonObject& params, JsonCb cb, int timeoutMs = 30000);
    void notify(const QString& method);
    void onStdout();
    void handleMessage(const QJsonObject& msg);

    McpServerConfig cfg_;
    QProcess* proc_ = nullptr;
    QByteArray buf_;
    int nextId_ = 1;
    QHash<int, JsonCb> pending_;
    QString sessionId_;
    bool initialized_ = false;
};

class McpManager : public QObject {
    Q_OBJECT
  public:
    static McpManager& instance();

    QVector<McpServerConfig> servers() const;
    void saveServer(const McpServerConfig& cfg);
    void removeServer(const QString& id);

    /// Connects to every enabled server and refreshes the tool list.
    void refresh(std::function<void()> done = {});
    /// Tests one server: "Works · 12 tools (3 blocked)".
    void test(const McpServerConfig& cfg, QObject* ctx, std::function<void(bool, QString)> cb);

    const QVector<McpTool>& tools() const { return tools_; }
    QVector<McpTool> usableTools() const;
    void setToolEnabled(const QString& serverId, const QString& tool, bool on);

    void call(const QString& serverId, const QString& tool, const QJsonObject& args, JsonCb cb);

    /// Safety rule, exposed for tests and the Settings page.
    static ToolPermission classify(const QString& name, const QString& description, const QJsonObject& annotations,
                                   QString* reason);
    static QString connectionState(const QString& serverId);

  signals:
    void toolsChanged();

  private:
    McpManager() = default;
    QHash<QString, McpConnection*> conns_;
    QVector<McpTool> tools_;
    QHash<QString, QString> state_;
};

/// Splits a command line into arguments, respecting quotes.
QStringList splitArgs(const QString& s);
/// Extracts JSON-RPC messages from an SSE body ("data: {...}").
QVector<QJsonObject> parseSse(const QByteArray& body);

} // namespace tickora
