// Tickora — AGPL-3.0
#include "data/Universe.h"

namespace tickora::universe {

QStringList nifty50() {
    // NIFTY 50 members after NSE's September 2025 rebalance.
    static const QStringList base = {
        "ADANIENT", "ADANIPORTS", "APOLLOHOSP", "ASIANPAINT", "AXISBANK",  "BAJAJ-AUTO", "BAJFINANCE", "BAJAJFINSV",
        "BEL",      "BHARTIARTL", "CIPLA",      "COALINDIA",  "DRREDDY",   "EICHERMOT",  "ETERNAL",    "GRASIM",
        "HCLTECH",  "HDFCBANK",   "HDFCLIFE",   "HINDALCO",   "HINDUNILVR", "ICICIBANK", "INDIGO",     "INFY",
        "ITC",      "JIOFIN",     "JSWSTEEL",   "KOTAKBANK",  "LT",        "M&M",        "MARUTI",     "MAXHEALTH",
        "NESTLEIND", "NTPC",      "ONGC",       "POWERGRID",  "RELIANCE",  "SBILIFE",    "SBIN",       "SHRIRAMFIN",
        "SUNPHARMA", "TATACONSUM", "TMPV",      "TATASTEEL",  "TCS",       "TECHM",      "TITAN",      "TRENT",
        "ULTRACEMCO", "WIPRO"};
    QStringList out;
    for (const auto& s : base)
        out << s + ".NS";
    return out;
}

QVector<IndexDef> sectors() {
    return {{"NIFTY_FIN_SERVICE.NS", "Financials"}, {"^CNXIT", "IT"},         {"^CNXENERGY", "Energy"},
            {"^CNXFMCG", "FMCG"},                   {"^CNXAUTO", "Auto"},     {"^CNXPHARMA", "Pharma"},
            {"^CNXMETAL", "Metals"},                {"^CNXREALTY", "Realty"}, {"^CNXPSUBANK", "PSU Bank"},
            {"^CNXINFRA", "Infra"},                 {"^CNXMEDIA", "Media"},   {"^NSEBANK", "Bank"}};
}

QVector<IndexDef> todayStrip() {
    return {{"^NSEI", "NIFTY 50"}, {"^BSESN", "SENSEX"},     {"^NSEBANK", "BANK NIFTY"},
            {"^CNXIT", "NIFTY IT"}, {"^INDIAVIX", "INDIA VIX"}, {"INR=X", "USD/INR"}};
}

} // namespace tickora::universe
