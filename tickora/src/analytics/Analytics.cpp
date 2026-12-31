// Tickora — AGPL-3.0
#include "analytics/Analytics.h"

#include <QDateTime>
#include <QMap>
#include <algorithm>
#include <cmath>
#include <limits>

namespace tickora::an {

static const double kNaN = std::numeric_limits<double>::quiet_NaN();

QVector<double> returns(const QVector<double>& p) {
    QVector<double> r;
    for (int i = 1; i < p.size(); ++i)
        if (p[i - 1] > 0 && p[i] > 0 && std::isfinite(p[i - 1]) && std::isfinite(p[i]))
            r << p[i] / p[i - 1] - 1.0;
    return r;
}

double mean(const QVector<double>& v) {
    if (v.isEmpty())
        return kNaN;
    double s = 0;
    for (double x : v)
        s += x;
    return s / v.size();
}

double stdev(const QVector<double>& v) {
    if (v.size() < 2)
        return kNaN;
    const double m = mean(v);
    double s = 0;
    for (double x : v)
        s += (x - m) * (x - m);
    return std::sqrt(s / (v.size() - 1));
}

double covariance(const QVector<double>& a, const QVector<double>& b) {
    const int n = std::min(a.size(), b.size());
    if (n < 2)
        return kNaN;
    const QVector<double> x = a.mid(a.size() - n), y = b.mid(b.size() - n);
    const double mx = mean(x), my = mean(y);
    double s = 0;
    for (int i = 0; i < n; ++i)
        s += (x[i] - mx) * (y[i] - my);
    return s / (n - 1);
}

double correlation(const QVector<double>& a, const QVector<double>& b) {
    const int n = std::min(a.size(), b.size());
    if (n < 2)
        return kNaN;
    const QVector<double> x = a.mid(a.size() - n), y = b.mid(b.size() - n);
    const double sx = stdev(x), sy = stdev(y);
    if (!(sx > 0) || !(sy > 0))
        return kNaN;
    return covariance(x, y) / (sx * sy);
}

double beta(const QVector<double>& a, const QVector<double>& m) {
    const int n = std::min(a.size(), m.size());
    if (n < 2)
        return kNaN;
    const QVector<double> mm = m.mid(m.size() - n);
    const double var = stdev(mm);
    if (!(var > 0))
        return kNaN;
    return covariance(a.mid(a.size() - n), mm) / (var * var);
}

double annualVol(const QVector<double>& r, int ppy) { return stdev(r) * std::sqrt(double(ppy)); }

double maxDrawdown(const QVector<double>& v) {
    double peak = -std::numeric_limits<double>::max(), worst = 0;
    for (double x : v) {
        if (!std::isfinite(x))
            continue;
        peak = std::max(peak, x);
        if (peak > 0)
            worst = std::min(worst, x / peak - 1.0);
    }
    return worst;
}

double sharpe(const QVector<double>& r, double rf, int ppy) {
    const double sd = stdev(r);
    if (!(sd > 0))
        return kNaN;
    const double rfp = std::pow(1.0 + rf, 1.0 / ppy) - 1.0;
    return (mean(r) - rfp) / sd * std::sqrt(double(ppy));
}

double historicalVaR(const QVector<double>& r, double confidence) {
    if (r.size() < 20)
        return kNaN;
    QVector<double> s = r;
    std::sort(s.begin(), s.end());
    const double pos = (1.0 - confidence) * (s.size() - 1);
    const int i = int(std::floor(pos));
    const double f = pos - i;
    const double q = i + 1 < s.size() ? s[i] * (1 - f) + s[i + 1] * f : s[i];
    return std::max(0.0, -q);
}

double hhi(const QVector<double>& w) {
    double s = 0;
    for (double x : w)
        s += x * x;
    return s;
}

double xirr(const QVector<QPair<QDate, double>>& flows) {
    if (flows.size() < 2)
        return kNaN;
    bool pos = false, neg = false;
    QDate d0 = flows.first().first;
    for (const auto& f : flows) {
        pos |= f.second > 0;
        neg |= f.second < 0;
        d0 = std::min(d0, f.first);
    }
    if (!pos || !neg)
        return kNaN;
    auto npv = [&](double r) {
        double s = 0;
        for (const auto& f : flows)
            s += f.second / std::pow(1.0 + r, d0.daysTo(f.first) / 365.0);
        return s;
    };
    // Bisection on a wide bracket: robust where Newton overshoots.
    double lo = -0.9999, hi = 10.0;
    double flo = npv(lo), fhi = npv(hi);
    if (!std::isfinite(flo) || !std::isfinite(fhi) || flo * fhi > 0)
        return kNaN;
    for (int i = 0; i < 300; ++i) {
        const double mid = (lo + hi) / 2, fm = npv(mid);
        if (std::abs(fm) < 1e-9 || (hi - lo) < 1e-10)
            return mid;
        if (flo * fm < 0) {
            hi = mid;
        } else {
            lo = mid;
            flo = fm;
        }
    }
    return (lo + hi) / 2;
}

Aligned align(const QVector<QVector<qint64>>& times, const QVector<QVector<double>>& prices) {
    Aligned out;
    const int m = std::min(times.size(), prices.size());
    // Day key → time; each series' price per day (last price that day).
    QMap<qint64, qint64> dayTime;
    QVector<QMap<qint64, double>> perDay(m);
    for (int s = 0; s < m; ++s)
        for (int i = 0; i < times[s].size() && i < prices[s].size(); ++i) {
            if (!std::isfinite(prices[s][i]) || prices[s][i] <= 0)
                continue;
            const qint64 day = QDateTime::fromSecsSinceEpoch(times[s][i]).date().toJulianDay();
            if (!dayTime.contains(day))
                dayTime.insert(day, times[s][i]);
            perDay[s].insert(day, prices[s][i]);
        }
    out.prices = QVector<QVector<double>>(m);
    QVector<double> last(m, kNaN);
    for (auto it = dayTime.begin(); it != dayTime.end(); ++it) {
        out.t << it.value();
        for (int s = 0; s < m; ++s) {
            const auto f = perDay[s].find(it.key());
            if (f != perDay[s].end())
                last[s] = f.value();
            out.prices[s] << last[s];
        }
    }
    return out;
}

} // namespace tickora::an
