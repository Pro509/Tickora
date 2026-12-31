// Tickora — AGPL-3.0. Fixed lists the Today screen reads: NIFTY 50 members (for movers and
// breadth) and NSE sector indices (for the heatmap). Review the member list when NSE rebalances.
#pragma once
#include "data/MarketData.h"

namespace tickora::universe {

QStringList nifty50();         // Yahoo symbols, e.g. "INFY.NS"
QVector<IndexDef> sectors();   // sector indices with short labels
QVector<IndexDef> todayStrip(); // the six index tiles on Today

} // namespace tickora::universe
