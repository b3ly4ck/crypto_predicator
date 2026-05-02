#include <gtest/gtest.h>

#include "detection/FvgDetector.h"
#include "config/Config.h"
#include "domain/Types.h"

#include <array>

namespace {

Config make_config() {
    Config cfg;
    cfg.fvg_weights.start = 0.6;
    cfg.fvg_weights.mid   = 1.0;
    cfg.fvg_weights.full  = 0.4;
    cfg.ote_range.low     = 0.62;
    cfg.ote_range.high    = 0.79;
    return cfg;
}

Candle make_candle(double open, double high, double low, double close,
                   int64_t t_ms = 0,
                   const std::string& tf = "5m") {
    Candle c{};
    c.open_time_ms  = t_ms;
    c.close_time_ms = t_ms + 300'000;
    c.open          = open;
    c.high          = high;
    c.low           = low;
    c.close         = close;
    c.volume        = 1.0;
    c.symbol        = "BTCUSDT";
    c.timeframe     = tf;
    c.is_synthetic  = false;
    return c;
}

} // namespace

// ── Bullish FVG: high[0]=100, low[2]=103 → gap [100..103] ──────────────────
TEST(FvgDetector, detects_bullish_fvg) {
    const Config cfg = make_config();
    FvgDetector  det(cfg);

    const std::array<Candle, 3> candles = {
        make_candle(98.0, 100.0,  95.0,  97.0,       0),
        make_candle(97.0,  99.0,  94.0,  95.0,  300000),
        make_candle(104.0, 107.0, 103.0, 106.0, 600000)
    };

    const auto zone = det.detect(candles, "5m");

    ASSERT_TRUE(zone.has_value());
    EXPECT_EQ(zone->type,          ZoneType::FVG_Bull);
    EXPECT_DOUBLE_EQ(zone->price_bottom, 100.0);
    EXPECT_DOUBLE_EQ(zone->price_top,    103.0);
    EXPECT_DOUBLE_EQ(zone->price_mid,    101.5);
    EXPECT_TRUE(zone->fresh);
    EXPECT_DOUBLE_EQ(zone->fill_pct, 0.0);
    EXPECT_EQ(zone->setup_kind,    SetupKind::FVG);
    EXPECT_EQ(zone->timeframe,     "5m");
}

// ── Bearish FVG: low[0]=97, high[2]=94 → gap [94..97] ─────────────────────
TEST(FvgDetector, detects_bearish_fvg) {
    const Config cfg = make_config();
    FvgDetector  det(cfg);

    const std::array<Candle, 3> candles = {
        make_candle(105.0, 108.0,  97.0, 100.0,       0),
        make_candle(100.0, 102.0,  96.0,  98.0,  300000),
        make_candle( 93.0,  94.0,  90.0,  91.0,  600000)
    };

    const auto zone = det.detect(candles, "5m");

    ASSERT_TRUE(zone.has_value());
    EXPECT_EQ(zone->type, ZoneType::FVG_Bear);
    EXPECT_DOUBLE_EQ(zone->price_bottom, 94.0);
    EXPECT_DOUBLE_EQ(zone->price_top,    97.0);
    EXPECT_DOUBLE_EQ(zone->price_mid,    95.5);
}

// ── Нет FVG: low[2] <= high[0] → разрыва нет ──────────────────────────────
TEST(FvgDetector, no_fvg_when_gap_absent) {
    const Config cfg = make_config();
    FvgDetector  det(cfg);

    // c2.low=99 ≤ c0.high=100 → нет разрыва
    const std::array<Candle, 3> candles = {
        make_candle( 98.0, 100.0,  95.0,  97.0,      0),
        make_candle( 97.0,  99.0,  94.0,  95.0, 300000),
        make_candle( 99.0, 103.0,  99.0, 102.0, 600000)
    };

    EXPECT_FALSE(det.detect(candles, "5m").has_value());
}

// ── Fill progress = 50% при входе в середину зоны ─────────────────────────
TEST(FvgDetector, fill_progress_at_50pct) {
    const Config cfg = make_config();
    FvgDetector  det(cfg);

    // Bullish FVG [100, 103], mid=101.5
    Zone zone{};
    zone.type         = ZoneType::FVG_Bull;
    zone.price_bottom = 100.0;
    zone.price_top    = 103.0;
    zone.price_mid    = 101.5;
    zone.fresh        = true;
    zone.fill_pct     = 0.0;
    zone.setup_kind   = SetupKind::FVG;
    zone.timeframe    = "5m";

    // Свеча с low == mid (101.5) → fill = (103-101.5)/3 = 0.5
    const Candle c = make_candle(105.0, 105.0, 101.5, 102.0, 0);
    const auto touch = det.check_touch(zone, c);

    ASSERT_TRUE(touch.has_value());
    EXPECT_NEAR(touch->fill_pct, 0.5, 1e-9);
    EXPECT_DOUBLE_EQ(touch->touch_price, 101.5);
}

// ── Нет touch: цена выше зоны ──────────────────────────────────────────────
TEST(FvgDetector, no_touch_when_price_above_zone) {
    const Config cfg = make_config();
    FvgDetector  det(cfg);

    Zone zone{};
    zone.type         = ZoneType::FVG_Bull;
    zone.price_bottom = 100.0;
    zone.price_top    = 103.0;
    zone.price_mid    = 101.5;
    zone.fresh        = true;
    zone.fill_pct     = 0.0;
    zone.setup_kind   = SetupKind::FVG;
    zone.timeframe    = "5m";

    // low=104 → ещё выше zone.price_top=103 → нет touch
    const Candle c = make_candle(106.0, 108.0, 104.0, 105.0, 0);
    EXPECT_FALSE(det.check_touch(zone, c).has_value());
}

// ── Fill = 1.0 при полном заполнении (low ≤ bottom) ───────────────────────
TEST(FvgDetector, fill_progress_full_at_1_0) {
    const Config cfg = make_config();
    FvgDetector  det(cfg);

    Zone zone{};
    zone.type         = ZoneType::FVG_Bull;
    zone.price_bottom = 100.0;
    zone.price_top    = 103.0;
    zone.price_mid    = 101.5;
    zone.fresh        = true;
    zone.fill_pct     = 0.0;
    zone.setup_kind   = SetupKind::FVG;
    zone.timeframe    = "5m";

    // low=99 < bottom=100 → полное заполнение → fill_pct = 1.0
    const Candle c = make_candle(105.0, 105.0, 99.0, 100.5, 0);
    const auto touch = det.check_touch(zone, c);

    ASSERT_TRUE(touch.has_value());
    EXPECT_NEAR(touch->fill_pct, 1.0, 1e-9);
}

// ── Rule R23: веса из конфига, не захардкожены ─────────────────────────────
TEST(FvgDetector, rule_r23_weights) {
    Config cfg = make_config();
    FvgDetector det(cfg);

    // Якорные точки
    EXPECT_NEAR(det.confidence_weight(0.0, cfg), cfg.fvg_weights.start, 1e-9);
    EXPECT_NEAR(det.confidence_weight(0.5, cfg), cfg.fvg_weights.mid,   1e-9);
    EXPECT_NEAR(det.confidence_weight(1.0, cfg), cfg.fvg_weights.full,  1e-9);

    // Интерполяция в промежутке: fill=0.25 → lerp(0.6, 1.0, 0.5) = 0.8
    EXPECT_NEAR(det.confidence_weight(0.25, cfg), 0.8, 1e-9);

    // Нестандартные веса из конфига (самопроверка: нет захардкоженных чисел)
    cfg.fvg_weights.start = 0.5;
    cfg.fvg_weights.mid   = 0.9;
    cfg.fvg_weights.full  = 0.3;
    EXPECT_NEAR(det.confidence_weight(0.0, cfg), 0.5, 1e-9);
    EXPECT_NEAR(det.confidence_weight(0.5, cfg), 0.9, 1e-9);
    EXPECT_NEAR(det.confidence_weight(1.0, cfg), 0.3, 1e-9);
}
