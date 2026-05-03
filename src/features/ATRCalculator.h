#pragma once
// Wilder's Smoothed ATR utility.

#include "domain/Types.h"

#include <vector>

class ATRCalculator {
public:
    // Wilder's Smoothed ATR(period) over candles.
    // Requires at least period + 1 candles; returns 0.0 otherwise.
    static double compute(const std::vector<Candle>& candles, int period);

    // True Range for a single candle given the previous candle's close price.
    static double true_range(const Candle& candle, double prev_close);
};
