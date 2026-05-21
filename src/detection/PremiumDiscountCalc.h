#pragma once


#include "config/Config.h"

class PremiumDiscountCalc {
public:
    
    
    static double compute_eq_position(double price,
                                      double range_low,
                                      double range_high);

    
    static bool is_in_discount(double eq_position);

    
    static bool is_in_premium(double eq_position);

    
    static bool is_in_ote(double eq_position, const Config& config);

private:
    
    static constexpr double kEquilibrium = 0.5;
};
