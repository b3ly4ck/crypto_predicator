#include <gtest/gtest.h>

#include "store/LiquidityMap.h"
#include "config/Config.h"

namespace {

Config make_cfg() {
    Config cfg;
    cfg.minor_sweep_atr_mult = 0.2;
    return cfg;
}

LiquidityLevel pdh_level(double price, const std::string& tf = "1H") {
    LiquidityLevel lv{};
    lv.type             = LiquidityType::PDH;
    lv.price            = price;
    lv.formed_time_ms   = 1000;
    lv.swept            = false;
    lv.sweep_depth_atr  = 0.0;
    lv.timeframe        = tf;
    return lv;
}

LiquidityLevel ssl_level(double price, const std::string& tf = "1H") {
    LiquidityLevel lv{};
    lv.type             = LiquidityType::SSL;
    lv.price            = price;
    lv.formed_time_ms   = 1000;
    lv.swept            = false;
    lv.sweep_depth_atr  = 0.0;
    lv.timeframe        = tf;
    return lv;
}

} // namespace

TEST(LiquidityMap, find_pdh_via_get_levels) {
    const Config   cfg = make_cfg();
    LiquidityMap   map(cfg);

    map.add_level(pdh_level(41'250.0));

    const auto pdhs = map.get_levels(LiquidityType::PDH, "1H");
    ASSERT_EQ(pdhs.size(), 1u);
    EXPECT_DOUBLE_EQ(pdhs[0].price, 41'250.0);
    EXPECT_FALSE(pdhs[0].swept);
}

/// Rule R11: depth_atr >= minor_sweep_atr_mult → swept (PDH / high-side)
TEST(LiquidityMap, sweep_marks_level_when_depth_meets_atr_threshold) {
    const Config cfg = make_cfg();
    LiquidityMap map(cfg);

    map.add_level(pdh_level(100.0));

    const double atr_14      = 10.0;
    const double sweep_price = 102.0; // +2 pt = 0.2 ATR при mult=0.2

    const auto events =
        map.try_mark_sweeps(sweep_price, atr_14, "1H", 2000, false);

    ASSERT_EQ(events.size(), 1u);
    EXPECT_DOUBLE_EQ(events[0].sweep_depth_atr, 0.2);
    EXPECT_TRUE(events[0].level.swept);

    const auto active = map.get_active_levels("1H");
    EXPECT_TRUE(active.empty());
}

/// Глубина строго ниже порога cfg.minor_sweep_atr_mult → не swept
TEST(LiquidityMap, sweep_below_threshold_does_not_mark) {
    const Config cfg = make_cfg();
    LiquidityMap map(cfg);

    map.add_level(pdh_level(100.0));

    const double atr_14      = 10.0;
    const double sweep_price = 101.99; // +1.99 pt → 0.199 ATR < 0.2

    const auto events = map.try_mark_sweeps(sweep_price, atr_14, "1H", 2000, false);
    EXPECT_TRUE(events.empty());

    const auto active = map.get_active_levels("1H");
    ASSERT_EQ(active.size(), 1u);
    EXPECT_FALSE(active[0].swept);
}

TEST(LiquidityMap, get_swept_levels_contains_marked_sweeps) {
    const Config cfg = make_cfg();
    LiquidityMap map(cfg);

    map.add_level(pdh_level(100.0));
    map.add_level(ssl_level(95.0));

    (void)map.try_mark_sweeps(102.0, 10.0, "1H", 2000, false);

    const auto swept = map.get_swept_levels("1H");
    ASSERT_EQ(swept.size(), 1u);
    EXPECT_EQ(swept[0].type, LiquidityType::PDH);
    EXPECT_TRUE(swept[0].swept);

    const auto active = map.get_active_levels("1H");
    ASSERT_EQ(active.size(), 1u);
    EXPECT_EQ(active[0].type, LiquidityType::SSL);
    EXPECT_DOUBLE_EQ(active[0].price, 95.0);
}

/// SSL: цена должна уйти не ниже уровня (Rule R1 / glossary SSL)
TEST(LiquidityMap, ssl_sweep_requires_downside_penetration) {
    const Config cfg = make_cfg();
    LiquidityMap map(cfg);

    map.add_level(ssl_level(100.0));

    const auto ev_up = map.try_mark_sweeps(105.0, 10.0, "1H", 2000, false);
    EXPECT_TRUE(ev_up.empty());

    const auto ev_down = map.try_mark_sweeps(98.0, 10.0, "1H", 2000, false);
    ASSERT_EQ(ev_down.size(), 1u);
    EXPECT_DOUBLE_EQ(ev_down[0].sweep_depth_atr, 0.2);
}

TEST(LiquidityMap, clear_tf_removes_levels) {
    const Config cfg = make_cfg();
    LiquidityMap map(cfg);

    map.add_level(pdh_level(100.0));
    map.clear_tf("1H");

    EXPECT_TRUE(map.get_levels(LiquidityType::PDH, "1H").empty());
}
