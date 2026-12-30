// Tickora — AGPL-3.0. Portfolio maths: returns, beta, volatility, correlation, drawdown,
// Sharpe, historical value-at-risk, concentration (HHI) and XIRR. Pure functions, unit tested.
#pragma once
#include <QDate>
#include <QPair>
#include <QVector>

namespace tickora::an {

/// Simple period returns: p[i]/p[i-1] - 1 (skips non-positive prices).
QVector<double> returns(const QVector<double>& prices);
double mean(const QVector<double>& v);
double stdev(const QVector<double>& v); // sample standard deviation
double covariance(const QVector<double>& a, const QVector<double>& b);
double correlation(const QVector<double>& a, const QVector<double>& b);
/// Slope of a's returns against market returns m.
double beta(const QVector<double>& a, const QVector<double>& m);
double annualVol(const QVector<double>& r, int periodsPerYear = 252);
/// Largest fall from a peak, as a negative fraction (−0.089 = −8.9%).
double maxDrawdown(const QVector<double>& values);
/// Annualised Sharpe ratio for period returns r and an annual risk-free rate.
double sharpe(const QVector<double>& r, double riskFreeAnnual, int periodsPerYear = 252);
/// One-period historical VaR at `confidence`, as a positive loss fraction.
double historicalVaR(const QVector<double>& r, double confidence = 0.95);
/// Herfindahl–Hirschman index of weights (fractions that sum to 1).
double hhi(const QVector<double>& weights);
/// XIRR of dated cash flows (negative = money in, positive = money out). NaN if it does not converge.
double xirr(const QVector<QPair<QDate, double>>& flows);

/// Several daily price series lined up by trading day: missing days carry the last price forward.
struct Aligned {
    QVector<qint64> t;               // one timestamp per day (the first series' time that day)
    QVector<QVector<double>> prices; // prices[series][day], NaN before a series starts
};
Aligned align(const QVector<QVector<qint64>>& times, const QVector<QVector<double>>& prices);

} // namespace tickora::an
