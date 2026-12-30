// Tickora — AGPL-3.0. Unit tests for the parts that do not need the network.
#include "ai/Llm.h"
#include "analytics/Analytics.h"
#include "ai/Mcp.h"
#include "core/AppSettings.h"
#include "core/Format.h"
#include "core/Totp.h"
#include "data/MarketData.h"
#include "data/News.h"
#include "data/Portfolio.h"
#include "ui/AnswerFormat.h"
#include "update/Updater.h"

#include <QJsonDocument>
#include <QTextBlock>
#include <QTextDocument>
#include <QStandardPaths>
#include <QtTest>
#include <cmath>

using namespace tickora;

class TickoraTests : public QObject {
    Q_OBJECT
  private slots:
    void analyticsBasics() {
        const QVector<double> px = {100, 110, 99, 99, 108.9};
        const auto r = an::returns(px);
        QCOMPARE(r.size(), 4);
        QVERIFY(std::abs(r[0] - 0.10) < 1e-12);
        QVERIFY(std::abs(r[1] + 0.10) < 1e-12);
        QVERIFY(std::abs(an::maxDrawdown(px) + 0.10) < 1e-12); // 110 → 99
        QVERIFY(std::abs(an::hhi({0.5, 0.5}) - 0.5) < 1e-12);
        // A series against itself: beta 1, correlation 1; twice the moves: beta 2.
        const QVector<double> m = {0.01, -0.02, 0.015, 0.003, -0.007};
        QVector<double> twice;
        for (double x : m)
            twice << 2 * x;
        QVERIFY(std::abs(an::beta(m, m) - 1.0) < 1e-9);
        QVERIFY(std::abs(an::beta(twice, m) - 2.0) < 1e-9);
        QVERIFY(std::abs(an::correlation(twice, m) - 1.0) < 1e-9);
        QVERIFY(std::isnan(an::correlation({1, 1, 1}, {1, 2, 3})));
    }
    void analyticsVarAndXirr() {
        QVector<double> r;
        for (int i = 0; i < 100; ++i)
            r << (i - 50) / 1000.0; // -5.0% … +4.9%
        const double var = an::historicalVaR(r, 0.95);
        QVERIFY(var > 0.044 && var < 0.046);
        // −100 today, +110 in exactly a year: 10% a year.
        const QDate d0(2025, 1, 1);
        const double x = an::xirr({{d0, -100.0}, {d0.addDays(365), 110.0}});
        QVERIFY(std::abs(x - 0.10) < 1e-6);
        QVERIFY(std::isnan(an::xirr({{d0, 100.0}, {d0.addDays(10), 50.0}}))); // no outflow
    }
    void analyticsAlign() {
        // Second series misses a day: the last price carries forward; days before it starts are NaN.
        const qint64 day = 86400, t0 = 1735700000;
        const auto al = an::align({{t0, t0 + day, t0 + 2 * day}, {t0 + day, t0 + 2 * day}},
                                  {{1, 2, 3}, {10, 20}});
        QCOMPARE(al.t.size(), 3);
        QVERIFY(std::isnan(al.prices[1][0]));
        QCOMPARE(al.prices[1][2], 20.0);
        QCOMPARE(al.prices[0][2], 3.0);
    }
    void csvMapping() {
        const auto r = Portfolio::parseCsv("Symbol,ISIN,Quantity Available,Average Price\nINFY,INE009A01021,10,1500\n", "csv");
        QCOMPARE(r.header.size(), 4);
        QCOMPARE(r.columns.value("Symbol"), 0);
        QCOMPARE(r.columns.value("Quantity"), 2);
        QCOMPARE(r.columns.value("Average price"), 3);
        QCOMPARE(r.sample.value(1), QString("INE009A01021"));
        QCOMPARE(r.rows, 1);
    }
    void updaterVersions() {
        QVERIFY(Updater::compareVersions("v0.2.0", "0.1.0") > 0);
        QVERIFY(Updater::compareVersions("0.10.0", "0.9.9") > 0);
        QCOMPARE(Updater::compareVersions("v1.0.0-beta1", "1.0.0"), 0);
        QVERIFY(Updater::compareVersions("0.1.0", "0.1.1") < 0);
        QCOMPARE(Updater::repo(), QString("Pro509/Tickora"));
    }
    void updaterPicksRelease() {
        auto rel = [](const char* tag, bool pre, bool draft, const char* host = "https://github.com/") {
            const QString t = tag, v = QString(tag).mid(1);
            return QJsonObject{{"tag_name", t}, {"prerelease", pre}, {"draft", draft}, {"html_url", QString(host) + "r/" + t},
                               {"assets", QJsonArray{QJsonObject{{"name", "Tickora-" + v + "-arm64.dmg"}, {"size", 26000000},
                                                                  {"browser_download_url", QString(host) + "d/" + v + ".dmg"}},
                                                     QJsonObject{{"name", "Tickora-" + v + "-arm64.dmg.sha256"},
                                                                 {"browser_download_url", QString(host) + "d/" + v + ".sha"}}}}};
        };
        const QJsonArray list{rel("v0.2.0", false, false), rel("v0.4.0", false, true), rel("v0.3.0-beta1", true, false),
                              rel("v0.9.0", false, false, "https://evil.example/"), QJsonObject{{"tag_name", "v0.5.0"}}};
        const Release stable = Updater::pickRelease(list, false);
        QVERIFY(stable.valid);
        QCOMPARE(stable.version, QString("0.2.0"));       // draft, test build, foreign host, no assets all skipped
        QCOMPARE(stable.dmgName, QString("Tickora-0.2.0-arm64.dmg"));
        QCOMPARE(Updater::pickRelease(list, true).version, QString("0.3.0-beta1"));
        QVERIFY(!Updater::pickRelease(QJsonArray{}, true).valid);
    }
    void updaterChecksum() {
        const QByteArray t = "912f6d5d8b66ca3dc5c13b7254ee9a963798bc46eac621237376a7d06491a6a0  Tickora-0.2.0-arm64.dmg\n";
        QCOMPARE(Updater::parseSha256(t, "Tickora-0.2.0-arm64.dmg"),
                 QString("912f6d5d8b66ca3dc5c13b7254ee9a963798bc46eac621237376a7d06491a6a0"));
        QVERIFY(Updater::parseSha256(t, "Other.dmg").isEmpty());
        QVERIFY(Updater::parseSha256("not a checksum", "Tickora-0.2.0-arm64.dmg").isEmpty());
    }
    void answerTypography() {
        QTextDocument d;
        d.setMarkdown("\u201cBuy the rumour\u201d is an old saying.\n\nUse `RELIANCE.NS` here.");
        ui::polishAnswer(d, "Monospace", 13, QColor("#241908"), QColor("#f5a623"));
        QVERIFY2(d.begin().blockFormat().textIndent() < 0, "opening quote should hang in the margin");
        const QTextBlock second = d.begin().next();
        QCOMPARE(second.blockFormat().textIndent(), 0.0);
        QVERIFY(second.text().contains(QString(QChar(0x00A0)) + "RELIANCE.NS" + QChar(0x00A0)));
        bool highlighted = false;
        for (auto it = second.begin(); !it.atEnd(); ++it)
            if (it.fragment().text().contains("RELIANCE") && it.fragment().charFormat().background().color() == QColor("#241908"))
                highlighted = true;
        QVERIFY2(highlighted, "inline code should carry the highlight");
    }
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void indianGrouping() {
        AppSettings::instance().setValue(keys::kNumberFormat, "indian");
        QCOMPARE(fmt::number(1234567.891), QString("12,34,567.89"));
        QCOMPARE(fmt::number(-999.5, 1), QString("-999.5"));
        QCOMPARE(fmt::compact(25000000), QString("2.50 Cr"));
        QCOMPARE(fmt::compact(350000), QString("3.50 L"));
        AppSettings::instance().setValue(keys::kNumberFormat, "western");
        QCOMPARE(fmt::number(1234567.891), QString("1,234,567.89"));
        QCOMPARE(fmt::compact(2500000000.0), QString("2.50 B"));
        AppSettings::instance().setValue(keys::kNumberFormat, "indian");
        QCOMPARE(fmt::percent(1.234), QString("+1.23%"));
    }

    void yahooSymbols() {
        QCOMPARE(MarketData::yahooSymbol("INFY", "NSE"), QString("INFY.NS"));
        QCOMPARE(MarketData::yahooSymbol("INFY-EQ", "NSE"), QString("INFY.NS"));
        QCOMPARE(MarketData::yahooSymbol("BAJAJ-AUTO", "NSE"), QString("BAJAJ-AUTO.NS"));
        QCOMPARE(MarketData::yahooSymbol("RELIANCE", "BSE"), QString("RELIANCE.BO"));
        QCOMPARE(MarketData::yahooSymbol("AAPL", "NASDAQ"), QString("AAPL"));
        QCOMPARE(MarketData::yahooSymbol("^NSEI", ""), QString("^NSEI"));
        QCOMPARE(MarketData::yahooSymbol("BTC-USD", ""), QString("BTC-USD"));
    }

    void totpRfc6238() {
        const auto c = crypto::generate_totp("GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", 59);
        QCOMPARE(c.code, QString("287082"));
    }

    void csvZerodhaConsole() {
        const QByteArray csv = "Holdings Statement\n\n"
                               "Symbol,ISIN,Sector,Quantity Available,Quantity Discrepant,Average Price,Previous Closing Price\n"
                               "INFY,INE009A01021,IT,10,0,1450.50,1600\n"
                               "\"HDFCBANK\",INE040A01034,Banks,\"1,200\",0,\"1,520.00\",1700\n"
                               "TOTAL,,,,,,\n";
        const auto r = Portfolio::parseCsv(csv);
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(r.holdings.size(), 2);
        QCOMPARE(r.holdings[0].yahoo, QString("INFY.NS"));
        QCOMPARE(r.holdings[1].qty, 1200.0);
        QCOMPARE(r.holdings[1].avg, 1520.0);
    }

    void csvKite() {
        const QByteArray csv = "\"Instrument\",\"Qty.\",\"Avg. cost\",\"LTP\",\"Cur. val\",\"P&L\"\n"
                               "\"TCS\",\"5\",\"3200.10\",\"3900\",\"19500\",\"3499.5\"\n";
        const auto r = Portfolio::parseCsv(csv);
        QCOMPARE(r.holdings.size(), 1);
        QCOMPARE(r.holdings[0].symbol, QString("TCS"));
        QCOMPARE(r.holdings[0].avg, 3200.10);
    }

    void csvGrowwNames() {
        const QByteArray csv = "Stock Name,ISIN,Quantity,Average buy price,Buy value\n"
                               "Infosys Ltd,INE009A01021,3,1500,4500\n";
        const auto r = Portfolio::parseCsv(csv);
        QCOMPARE(r.holdings.size(), 1);
        QCOMPARE(r.holdings[0].name, QString("Infosys Ltd"));
        QVERIFY(r.holdings[0].yahoo.isEmpty()); // resolved by name search in the UI
    }

    void csvTradebook() {
        const QByteArray csv = "symbol,isin,trade_date,exchange,segment,series,trade_type,quantity,price\n"
                               "SBIN,X,2026-01-02,NSE,EQ,EQ,buy,10,500\n"
                               "SBIN,X,2026-02-02,NSE,EQ,EQ,buy,10,600\n"
                               "SBIN,X,2026-03-02,NSE,EQ,EQ,sell,5,700\n";
        const auto r = Portfolio::parseCsv(csv);
        QCOMPARE(r.transactions.size(), 3);
        QCOMPARE(r.holdings.size(), 1);
        QCOMPARE(r.holdings[0].qty, 15.0);
        QCOMPARE(r.holdings[0].avg, 550.0);
    }

    void csvRejectsGarbage() { QVERIFY(!Portfolio::parseCsv("hello\nworld\n").error.isEmpty()); }

    void rssAndAtom() {
        const QByteArray rss = "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel><title>Mint Markets</title>\n"
"            <item><title>Sensex rises 500 points</title><link>https://example.com/a</link>\n"
"            <description><![CDATA[<p>Stocks <b>rose</b> today.</p>]]></description>\n"
"            <pubDate>Fri, 18 Dec 2026 10:15:00 +0530</pubDate></item>\n"
"            <item><title>Rupee steady</title><link>https://example.com/b</link><pubDate>Fri, 18 Dec 2026 09:00:00 IST</pubDate></item>\n"
"            </channel></rss>";
        const auto items = News::parse(rss, "x");
        QCOMPARE(items.size(), 2);
        QCOMPARE(items[0].source, QString("Mint Markets"));
        QCOMPARE(items[0].summary, QString("Stocks rose today."));
        QVERIFY(items[0].published.isValid());
        QVERIFY(items[1].published.isValid());
        const QByteArray atom = "<feed xmlns=\"http://www.w3.org/2005/Atom\"><title>Blog</title>\n"
"            <entry><title>Hello</title><link rel=\"alternate\" href=\"https://e.com/1\"/><updated>2026-12-18T10:00:00Z</updated></entry></feed>";
        const auto a = News::parse(atom, "x");
        QCOMPARE(a.size(), 1);
        QCOMPARE(a[0].link, QString("https://e.com/1"));
        QString err;
        QVERIFY(News::parse("<html>nope</html>", "x", &err).isEmpty());
        QVERIFY(!err.isEmpty());
    }

    void mcpSafety() {
        QString why;
        QCOMPARE(McpManager::classify("place_order", "", {}, &why), ToolPermission::Blocked);
        QCOMPARE(why, QString("BLOCKED · NO TRADING"));
        QCOMPARE(McpManager::classify("modify_gtt_order", "", {}, &why), ToolPermission::Blocked);
        QCOMPARE(McpManager::classify("cancel_order", "", {}, &why), ToolPermission::Blocked);
        QCOMPARE(McpManager::classify("placeOrder", "", {}, &why), ToolPermission::Blocked);
        QCOMPARE(McpManager::classify("delete_file", "", {}, &why), ToolPermission::Blocked);
        QCOMPARE(McpManager::classify("get_holdings", "", {}, &why), ToolPermission::Allowed);
        QCOMPARE(McpManager::classify("get_quotes", "", {}, &why), ToolPermission::Allowed);
        QCOMPARE(McpManager::classify("get_order_history", "", {}, &why), ToolPermission::Off);
        QCOMPARE(McpManager::classify("search_instruments", "", {}, &why), ToolPermission::Allowed);
        QCOMPARE(McpManager::classify("lookup", "", QJsonObject{{"destructiveHint", true}}, &why), ToolPermission::Blocked);
        QCOMPARE(McpManager::classify("lookup", "", QJsonObject{{"readOnlyHint", false}}, &why), ToolPermission::Blocked);
    }

    void sseAndArgs() {
        const auto m = parseSse("event: message\ndata: {\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{}}\n\n");
        QCOMPARE(m.size(), 1);
        QCOMPARE(m[0].value("id").toInt(), 1);
        QCOMPARE(splitArgs("-y \"@scope/pkg name\" --dir '/a b'"), (QStringList{"-y", "@scope/pkg name", "--dir", "/a b"}));
    }

    void llmWire() {
        QVector<ChatMessage> msgs{{"system", "S", {}, {}, {}},
                                  {"user", "Q", {}, {}, {}},
                                  {"assistant", "", QJsonArray{QJsonObject{{"id", "c1"}, {"name", "get_quote"},
                                                                           {"arguments", QJsonObject{{"symbol", "TCS.NS"}}}}},
                                   {}, {}},
                                  {"tool", "{\"price\":1}", {}, "c1", "get_quote"}};
        QVector<ToolSpec> tools{{"get_quote", "d", QJsonObject{{"type", "object"}}}};
        const auto oa = Llm::buildOpenAIRequest("m", msgs, tools);
        QCOMPARE(oa.value("messages").toArray().size(), 4);
        QCOMPARE(oa.value("messages").toArray()[2].toObject().value("tool_calls").toArray()[0].toObject()
                     .value("function").toObject().value("arguments").toString(),
                 QString("{\"symbol\":\"TCS.NS\"}"));
        const auto an = Llm::buildAnthropicRequest("m", msgs, tools);
        QCOMPARE(an.value("system").toString(), QString("S"));
        QCOMPARE(an.value("messages").toArray().size(), 3);
        QCOMPARE(an.value("messages").toArray()[2].toObject().value("content").toArray()[0].toObject().value("type").toString(),
                 QString("tool_result"));
        const auto r = Llm::parseOpenAIResponse(QJsonDocument::fromJson("{\"choices\":[{\"message\":{\"content\":null,\n"
"            \"tool_calls\":[{\"id\":\"x\",\"type\":\"function\",\"function\":{\"name\":\"get_quote\",\"arguments\":\"{\\\"symbol\\\":\\\"A\\\"}\"}}]}}]}").object());
        QVERIFY(r.ok);
        QCOMPARE(r.toolCalls[0].toObject().value("arguments").toObject().value("symbol").toString(), QString("A"));
        const auto r2 = Llm::parseAnthropicResponse(QJsonDocument::fromJson("{\"content\":[{\"type\":\"text\",\"text\":\"Hi\"},\n"
"            {\"type\":\"tool_use\",\"id\":\"t\",\"name\":\"n\",\"input\":{\"a\":1}}]}").object());
        QCOMPARE(r2.text, QString("Hi"));
        QCOMPARE(r2.toolCalls.size(), 1);
        const auto r3 = Llm::parseOpenAIResponse(QJsonDocument::fromJson("{\"choices\":[{\"message\":{\"content\":\"<think>hmm</think>Answer\"}}]}").object());
        QCOMPARE(r3.text, QString("Answer"));
    }
};

QTEST_MAIN(TickoraTests)
#include "tst_tickora.moc"
