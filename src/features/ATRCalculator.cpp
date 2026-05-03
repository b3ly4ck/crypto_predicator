#include "ATRCalculator.h"

#include <algorithm>
#include <cmath>

double ATRCalculator::true_range(const Candle& candle, double prev_close) {
    return std::max({candle.high - candle.low,
                     std::abs(candle.high - prev_close),
                     std::abs(candle.low  - prev_close)});
}

double ATRCalculator::compute(const std::vector<Candle>& candles, int period) {
    if (period <= 0 || static_cast<int>(candles.size()) < period + 1) return 0.0;

    // Collect true ranges (index 0 = TR of candle[1] vs candle[0])
    const size_t n = candles.size();
    std::vector<double> trs;
    trs.reserve(n - 1);
    for (size_t i = 1; i < n; ++i) {
        trs.push_back(true_range(candles[i], candles[i - 1].close));
    }

    if (static_cast<int>(trs.size()) < period) return 0.0;

    // Initial ATR = simple average of the first `period` TRs
    double atr = 0.0;
    for (int i = 0; i < period; ++i) atr += trs[i];
    atr /= static_cast<double>(period);

    // Wilder's exponential smoothing for all subsequent TRs
    for (size_t i = static_cast<size_t>(period); i < trs.size(); ++i) {
        atr = (atr * static_cast<double>(period - 1) + trs[i]) /
              static_cast<double>(period);
    }

    return atr;
}
