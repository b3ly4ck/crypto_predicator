#include <gtest/gtest.h>

#include "detection/PremiumDiscountCalc.h"
#include "config/Config.h"

namespace {

Config make_config() {
    Config cfg;
    cfg.ote_range.low  = 0.62;
    cfg.ote_range.high = 0.79;
    return cfg;
}

} // namespace

// ── compute_eq_position ────────────────────────────────────────────────────
TEST(PremiumDiscount, compute_eq_position_boundaries) {
    EXPECT_NEAR(PremiumDiscountCalc::compute_eq_position(100.0, 100.0, 200.0), 0.0,  1e-9);
    EXPECT_NEAR(PremiumDiscountCalc::compute_eq_position(200.0, 100.0, 200.0), 1.0,  1e-9);
    EXPECT_NEAR(PremiumDiscountCalc::compute_eq_position(150.0, 100.0, 200.0), 0.5,  1e-9);
}

TEST(PremiumDiscount, compute_eq_position_midrange) {
    // 162 из диапазона [100..200] → eq=(162-100)/100=0.62
    EXPECT_NEAR(PremiumDiscountCalc::compute_eq_position(162.0, 100.0, 200.0), 0.62, 1e-9);
    // 179 из диапазона [100..200] → eq=0.79
    EXPECT_NEAR(PremiumDiscountCalc::compute_eq_position(179.0, 100.0, 200.0), 0.79, 1e-9);
}

// ── is_in_discount / is_in_premium ────────────────────────────────────────
TEST(PremiumDiscount, discount_and_premium_flags) {
    EXPECT_TRUE (PremiumDiscountCalc::is_in_discount(0.3));
    EXPECT_FALSE(PremiumDiscountCalc::is_in_discount(0.7));
    EXPECT_FALSE(PremiumDiscountCalc::is_in_discount(0.5));  // точно EQ → не discount

    EXPECT_TRUE (PremiumDiscountCalc::is_in_premium(0.7));
    EXPECT_FALSE(PremiumDiscountCalc::is_in_premium(0.3));
    EXPECT_FALSE(PremiumDiscountCalc::is_in_premium(0.5));   // точно EQ → не premium
}

// ── OTE zone (Rule R5): границы из конфига ────────────────────────────────
TEST(PremiumDiscount, ote_zone_boundaries) {
    const Config cfg = make_config();

    // eq=0.61 → ниже ote_range.low (0.62) → не OTE
    EXPECT_FALSE(PremiumDiscountCalc::is_in_ote(0.61, cfg));
    // eq=0.62 → точно на нижней границе → OTE (включительно)
    EXPECT_TRUE (PremiumDiscountCalc::is_in_ote(0.62, cfg));
    // eq=0.70 → внутри [0.62..0.79] → OTE
    EXPECT_TRUE (PremiumDiscountCalc::is_in_ote(0.70, cfg));
    // eq=0.79 → точно на верхней границе → OTE (включительно)
    EXPECT_TRUE (PremiumDiscountCalc::is_in_ote(0.79, cfg));
    // eq=0.80 → выше ote_range.high (0.79) → не OTE
    EXPECT_FALSE(PremiumDiscountCalc::is_in_ote(0.80, cfg));
}

// ── OTE: разные конфиги (подтверждает использование Config, не констант) ──
TEST(PremiumDiscount, ote_respects_config_values) {
    Config cfg;
    cfg.ote_range.low  = 0.55;
    cfg.ote_range.high = 0.65;

    EXPECT_FALSE(PremiumDiscountCalc::is_in_ote(0.54, cfg));
    EXPECT_TRUE (PremiumDiscountCalc::is_in_ote(0.60, cfg));
    EXPECT_FALSE(PremiumDiscountCalc::is_in_ote(0.70, cfg));
}

// ── Невалидный диапазон бросает исключение ────────────────────────────────
TEST(PremiumDiscount, invalid_range_throws) {
    EXPECT_THROW(PremiumDiscountCalc::compute_eq_position(100.0, 200.0, 100.0),
                 std::invalid_argument);
    EXPECT_THROW(PremiumDiscountCalc::compute_eq_position(100.0, 100.0, 100.0),
                 std::invalid_argument);
}
