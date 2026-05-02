#pragma once
// Реализует: Rule R5; Glossary: EQ, OTE, Premium, Discount

#include "config/Config.h"

class PremiumDiscountCalc {
public:
    // eq_position: 0.0 = range_low, 1.0 = range_high, 0.5 = EQ (midpoint)
    // Бросает std::invalid_argument если range_high <= range_low.
    static double compute_eq_position(double price,
                                      double range_low,
                                      double range_high);

    // Discount: eq_position < kEquilibrium (< 0.5)
    static bool is_in_discount(double eq_position);

    // Premium: eq_position > kEquilibrium (> 0.5)
    static bool is_in_premium(double eq_position);

    // OTE zone: [config.ote_range.low .. config.ote_range.high] (Rule R5, default 0.62..0.79)
    static bool is_in_ote(double eq_position, const Config& config);

private:
    // EQ = математическая середина диапазона (не параметр конфига)
    static constexpr double kEquilibrium = 0.5;
};
