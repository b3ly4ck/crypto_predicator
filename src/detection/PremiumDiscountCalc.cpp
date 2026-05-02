// Реализует: Rule R5; Glossary: EQ, OTE, Premium, Discount

#include "PremiumDiscountCalc.h"

#include <stdexcept>

double PremiumDiscountCalc::compute_eq_position(double price,
                                                double range_low,
                                                double range_high) {
    const double range_size = range_high - range_low;
    if (range_size <= 0.0) {
        throw std::invalid_argument("range_high must be strictly greater than range_low");
    }
    return (price - range_low) / range_size;
}

bool PremiumDiscountCalc::is_in_discount(double eq_position) {
    return eq_position < kEquilibrium;
}

bool PremiumDiscountCalc::is_in_premium(double eq_position) {
    return eq_position > kEquilibrium;
}

bool PremiumDiscountCalc::is_in_ote(double eq_position, const Config& config) {
    return eq_position >= config.ote_range.low &&
           eq_position <= config.ote_range.high;
}
