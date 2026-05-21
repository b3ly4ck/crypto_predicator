#pragma once


#include "domain/Types.h"

#include <vector>

class ATRCalculator {
public:
    
    
    static double compute(const std::vector<Candle>& candles, int period);

    
    static double true_range(const Candle& candle, double prev_close);
};
