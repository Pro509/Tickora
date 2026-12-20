// Tickora — AGPL-3.0
#include "ai/Mcp.h"

#include "core/AppSettings.h"
#include "core/Http.h"
#include "core/SecretStore.h"

#include <QDir>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSharedPointer>
#include <QTimer>
#include <QUuid>

namespace tickora {

static const char* kProtocol = "2025-06-18";

QJsonObject McpServerConfig::toJson() const {
    return {{"id", id}, {"name", name}, {"type", type}, {"url", url}, {"command", command}, {"args", args}, {"enabled", enabled}};
}

McpServerConfig McpServerConfig::fromJson(const QJsonObject& o) {
    McpServerConfig c;
    c.id = o.value("id").toString();
    c.name = o.value("name").toString();
    c.type = o.value("type").toString("http");
    c.url = o.value("url").toString();
    c.command = o.value("command").toString();
    c.args = o.value("args").toString();
    c.enabled = o.value("enabled").toBool(true);
    return c;
}

QString McpTool::plainName() const {
    QString s = name;
    s.replace(QRegularExpression("([a-z])([A-Z])"), "\\1 \\2");
    s.replace('_', ' ').replace('-', ' ');
    s = s.simplified().toLower();
    if (!s.isEmpty())
        s[0] = s[0].toUpper();
    return s;
}

QStringList splitArgs(const QString& s) {
    QStringList out;
    QString cur;
    QChar quote;
    bool any = false;
    for (const QChar c : s) {
        if (!quote.isNull()) {
            if (c == quote)
                quote = QChar();
            else
                cur += c;
        } else if (c == '"' || c == '\'') {
            quote = c;
            any = true;
        } else if (c.isSpace()) {
            if (!cur.isEmpty() || any)
                out << cur;
            cur.clear();
            any = false;
        } else
            cur += c;
    }
    if (!cur.isEmpty() || any)
        out << cur;
    return out;
}

QVector<QJsonObject> parseSse(const QByteArray& body) {
    QVector<QJsonObject> out;
    QByteArray data;
    const auto lines = body.split('\n');
    auto flush = [&] {
        if (!data.isEmpty()) {
            const auto doc = QJsonDocument::fromJson(data);
            if (doc.isObject())
                out << doc.object();
            data.clear();
        }
    };
    for (QByteArray l : lines) {
        if (l.endsWith('\r'))
            l.chop(1);
        if (l.isEmpty())
            flush();
        else if (l.startsWith("data:"))
            data += (data.isEmpty() ? "" : "\n") + l.mid(5).trimmed();
    }
    flush();
    return out;
}

// ── Safety ───────────────────────────────────────────────────────────────────

ToolPermission McpManager::classify(const QString& name, const QString& description, const QJsonObject& ann,
                                    QString* reason) {
    const QString n = name.toLower();
    static const QRegularExpression trading(
        "(^|[_\\-\\s.])(place|modify|cancel|buy|sell|exit|square|squareoff|transfer|withdraw|deposit|pay|payment|"
        "convert|trade_now|gtt|basket|mtf_place|order_place|place_order|execute)([_\\-\\s.]|$)|placeorder|modifyorder|"
        "cancelorder|squareoff");
    static const QRegularExpression write(
        "(^|[_\\-\\s.])(create|update|delete|remove|write|send|post|put|patch|set|submit|insert|edit|upload|move|"
        "rename|add|save|start|stop|run|install|enable|disable|login|logout|reset|approve)([_\\-\\s.]|$)");
    if (n.contains(trading)) {
        if (reason)
            *reason = "BLOCKED · NO TRADING";
        return ToolPermission::Blocked;
    }
    if (n.contains(write) || ann.value("destructiveHint").toBool(false) ||
        (ann.contains("readOnlyHint") && !ann.value("readOnlyHint").toBool())) {
        if (reason)
            *reason = "BLOCKED · CHANGES THINGS";
        return ToolPermission::Blocked;
    }
    Q_UNUSED(description);
    if (reason)
        reason->clear();
    // Reads of order or trade history are off until the user turns them on.
    if (n.contains("order") || n.contains("trade") || n.contains("transaction"))
        return ToolPermission::Off;
    return ToolPermission::Allowed;
}

// ── Connection ───────────────────────────────────────────────────────────────

McpConnection::McpConnection(const McpServerConfig& cfg, QObject* parent) : QObject(parent), cfg_(cfg) {}

McpConnection::~McpConnection() {
    if (proc_) {
        proc_->closeWriteChannel();
        if (!proc_->waitForFinished(500))
            proc_->kill();
    }
}

void McpConnection::handleMessage(const QJsonObject& msg) {
    if (!msg.contains("id") || msg.contains("method"))
        return; // notifications / server requests are ignored
    const int id = msg.value("id").toInt();
    auto cb = pending_.take(id);
    if (!cb)
        return;
    if (msg.contains("error"))
        cb(false, {}, msg.value("error").toObject().value("message").toString("Server error"));
    else
        cb(true, msg.value("result").toObject(), {});
}

void McpConnection::onStdout() {
    buf_ += proc_->readAllStandardOutput();
    int nl;
    while ((nl = buf_.indexOf('\n')) >= 0) {
        const QByteArray line = buf_.left(nl).trimmed();
        buf_.remove(0, nl + 1);
        if (line.isEmpty())
            continue;
        const auto doc = QJsonDocument::fromJson(line);
        if (doc.isObject())
            handleMessage(doc.object());
    }
}

void McpConnection::notify(const QString& method) {
    const QJsonObject msg{{"jsonrpc", "2.0"}, {"method", method}};
    if (cfg_.type == "stdio") {
        if (proc_)
            proc_->write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + "\n");
        return;
    }
    Headers h{{"Accept", "application/json, text/event-stream"}, {"MCP-Protocol-Version", kProtocol}};
    if (!sessionId_.isEmpty())
        h.insert("Mcp-Session-Id", sessionId_);
    const QString tok = SecretStore::get("mcp/" + cfg_.id + "/token");
    if (!tok.isEmpty())
        h.insert("Authorization", "Bearer " + tok);
    Http::postJson(QUrl(cfg_.url), msg, h, this, [](const HttpReply&) {});
}

void McpConnection::request(const QString& method, const QJsonObject& params, JsonCb cb, int timeoutMs) {
    const int id = nextId_++;
    const QJsonObject msg{{"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", params}};
    if (cfg_.type == "stdio") {
        if (!proc_ || proc_->state() != QProcess::Running) {
            cb(false, {}, "Program is not running");
            return;
        }
        pending_.insert(id, cb);
        proc_->write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + "\n");
        QTimer::singleShot(timeoutMs, this, [this, id] {
            if (auto c = pending_.take(id))
                c(false, {}, "Timed out waiting for the program");
        });
        return;
    }
    Headers h{{"Accept", "application/json, text/event-stream"}};
    if (initialized_)
        h.insert("MCP-Protocol-Version", kProtocol);
    if (!sessionId_.isEmpty())
        h.insert("Mcp-Session-Id", sessionId_);
    const QString tok = SecretStore::get("mcp/" + cfg_.id + "/token");
    if (!tok.isEmpty())
        h.insert("Authorization", "Bearer " + tok);
    Http::postJson(QUrl(cfg_.url), msg, h, this,
                   [this, id, cb](const HttpReply& r) {
                       if (r.headers.contains("mcp-session-id"))
                           sessionId_ = QString::fromUtf8(r.headers.value("mcp-session-id"));
                       if (!r.ok) {
                           cb(false, {}, r.status == 401 ? "The server asks for a sign-in token" : r.apiError());
                           return;
                       }
                       QVector<QJsonObject> msgs;
                       if (r.headers.value("content-type").contains("text/event-stream"))
                           msgs = parseSse(r.body);
                       else
                           msgs << r.json();
                       for (const auto& m : msgs)
                           if (m.value("id").toInt() == id) {
                               if (m.contains("error"))
                                   cb(false, {}, m.value("error").toObject().value("message").toString("Server error"));
                               else
                                   cb(true, m.value("result").toObject(), {});
                               return;
                           }
                       cb(false, {}, "No answer from the server");
                   },
                   timeoutMs);
}

void McpConnection::connectAndList(std::function<void(bool, const QVector<McpTool>&, const QString&)> cb) {
    auto start = [this, cb] {
        const QJsonObject init{{"protocolVersion", kProtocol},
                               {"capabilities", QJsonObject{}},
                               {"clientInfo", QJsonObject{{"name", "Tickora"}, {"version", TICKORA_VERSION}}}};
        request("initialize", init, [this, cb](bool ok, const QJsonObject&, const QString& err) {
            if (!ok) {
                cb(false, {}, err);
                return;
            }
            initialized_ = true;
            notify("notifications/initialized");
            request("tools/list", {}, [this, cb](bool ok2, const QJsonObject& res, const QString& err2) {
                if (!ok2) {
                    cb(false, {}, err2);
                    return;
                }
                QVector<McpTool> tools;
                for (const auto& v : res.value("tools").toArray()) {
                    const auto t = v.toObject();
                    McpTool tool;
                    tool.serverId = cfg_.id;
                    tool.serverName = cfg_.name;
                    tool.name = t.value("name").toString();
                    tool.description = t.value("description").toString();
                    tool.schema = t.value("inputSchema").toObject();
                    if (tool.schema.isEmpty())
                        tool.schema = QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}};
                    tool.annotations = t.value("annotations").toObject();
                    tool.permission = McpManager::classify(tool.name, tool.description, tool.annotations, &tool.blockReason);
                    tools << tool;
                }
                cb(true, tools, {});
            });
        });
    };
    if (cfg_.type != "stdio") {
        start();
        return;
    }
    proc_ = new QProcess(this);
    auto env = QProcessEnvironment::systemEnvironment();
    // GUI apps on macOS start with a short PATH; add the usual places for npx / uvx.
    env.insert("PATH", env.value("PATH") + ":/opt/homebrew/bin:/usr/local/bin:" + QDir::homePath() + "/.local/bin");
    proc_->setProcessEnvironment(env);
    connect(proc_, &QProcess::readyReadStandardOutput, this, &McpConnection::onStdout);
    connect(proc_, &QProcess::errorOccurred, this, [this, cb](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            cb(false, {}, "Could not start \"" + cfg_.command + "\"");
    });
    proc_->start(cfg_.command, splitArgs(cfg_.args));
    QTimer::singleShot(0, this, start);
}

void McpConnection::callTool(const QString& name, const QJsonObject& args, JsonCb cb) {
    request("tools/call", {{"name", name}, {"arguments", args}}, cb, 60000);
}

// ── Manager ──────────────────────────────────────────────────────────────────

McpManager& McpManager::instance() {
    static McpManager m;
    return m;
}

QVector<McpServerConfig> McpManager::servers() const {
    QVector<McpServerConfig> out;
    for (const auto& v : AppSettings::instance().jsonArray(keys::kMcpServers))
        out << McpServerConfig::fromJson(v.toObject());
    return out;
}

void McpManager::saveServer(const McpServerConfig& cfg0) {
    McpServerConfig cfg = cfg0;
    if (cfg.id.isEmpty())
        cfg.id = QUuid::createUuid().toString(QUuid::Id128).left(10);
    QJsonArray arr;
    bool replaced = false;
    for (const auto& s : servers()) {
        if (s.id == cfg.id) {
            arr << cfg.toJson();
            replaced = true;
        } else
            arr << s.toJson();
    }
    if (!replaced)
        arr << cfg.toJson();
    AppSettings::instance().setJsonArray(keys::kMcpServers, arr);
}

void McpManager::removeServer(const QString& id) {
    QJsonArray arr;
    for (const auto& s : servers())
        if (s.id != id)
            arr << s.toJson();
    AppSettings::instance().setJsonArray(keys::kMcpServers, arr);
    SecretStore::remove("mcp/" + id + "/token");
    if (auto* c = conns_.take(id))
        c->deleteLater();
    tools_.erase(std::remove_if(tools_.begin(), tools_.end(), [&](const McpTool& t) { return t.serverId == id; }),
                 tools_.end());
    emit toolsChanged();
}

QString McpManager::connectionState(const QString& id) { return instance().state_.value(id, "NOT CONNECTED"); }

void McpManager::refresh(std::function<void()> done) {
    for (auto* c : conns_)
        c->deleteLater();
    conns_.clear();
    tools_.clear();
    const auto list = servers();
    auto left = QSharedPointer<int>::create(0);
    for (const auto& s : list)
        if (s.enabled)
            ++*left;
    if (*left == 0) {
        emit toolsChanged();
        if (done)
            done();
        return;
    }
    for (const auto& s : list) {
        if (!s.enabled)
            continue;
        auto* c = new McpConnection(s, this);
        conns_.insert(s.id, c);
        state_[s.id] = "CONNECTING";
        c->connectAndList([this, s, left, done](bool ok, const QVector<McpTool>& tools, const QString& err) {
            state_[s.id] = ok ? QString("CONNECTED · %1 TOOLS").arg(tools.size()) : "ERROR · " + err.toUpper();
            if (ok) {
                for (auto t : tools) {
                    if (t.permission != ToolPermission::Blocked) {
                        const QVariant v = AppSettings::instance().value("mcp/tool_on/" + s.id + "/" + t.name);
                        if (v.isValid())
                            t.permission = v.toBool() ? ToolPermission::Allowed : ToolPermission::Off;
                    }
                    tools_ << t;
                }
            }
            emit toolsChanged();
            if (--*left == 0 && done)
                done();
        });
    }
}

void McpManager::test(const McpServerConfig& cfg, QObject* ctx, std::function<void(bool, QString)> cb) {
    auto* c = new McpConnection(cfg, ctx);
    c->connectAndList([c, cb](bool ok, const QVector<McpTool>& tools, const QString& err) {
        c->deleteLater();
        if (!ok) {
            cb(false, "Did not connect: " + err);
            return;
        }
        int blocked = 0;
        for (const auto& t : tools)
            blocked += t.permission == ToolPermission::Blocked;
        cb(true, QString("Works · %1 tools, %2 blocked because they change things").arg(tools.size()).arg(blocked));
    });
}

QVector<McpTool> McpManager::usableTools() const {
    QVector<McpTool> out;
    for (const auto& t : tools_)
        if (t.permission == ToolPermission::Allowed)
            out << t;
    return out;
}

void McpManager::setToolEnabled(const QString& serverId, const QString& tool, bool on) {
    for (auto& t : tools_)
        if (t.serverId == serverId && t.name == tool && t.permission != ToolPermission::Blocked) {
            t.permission = on ? ToolPermission::Allowed : ToolPermission::Off;
            AppSettings::instance().setValue("mcp/tool_on/" + serverId + "/" + tool, on);
        }
    emit toolsChanged();
}

void McpManager::call(const QString& serverId, const QString& tool, const QJsonObject& args, JsonCb cb) {
    // Re-check at call time: a blocked tool is never sent, whatever the model asks.
    for (const auto& t : tools_)
        if (t.serverId == serverId && t.name == tool) {
            if (t.permission != ToolPermission::Allowed) {
                cb(false, {}, "This tool is not allowed in Tickora");
                return;
            }
            auto* c = conns_.value(serverId);
            if (!c) {
                cb(false, {}, "Server not connected");
                return;
            }
            c->callTool(tool, args, cb);
            return;
        }
    cb(false, {}, "Unknown tool");
}

} // namespace tickora
