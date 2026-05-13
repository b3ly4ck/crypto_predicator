#include <gtest/gtest.h>

#include "features/ATRCalculator.h"
#include "features/FeatureEngine.h"
#include "detection/StructureEngine.h"
#include "session/SessionEngine.h"
#include "store/CandleStore.h"
#include "config/Config.h"
#include "domain/Types.h"

#include <vector>
#include <string>

namespace {

// ── Helpers ────────────────────────────────────────────────────────────────

Candle make_candle(double open, double high, double low, double close,
                   int64_t t_ms        = 0,
                   const std::string& tf = "5m") {
    Candle c{};
    c.open_time_ms  = t_ms;
    c.close_time_ms = t_ms + 300'000;
    c.open  = open;
    c.high  = high;
    c.low   = low;
    c.close = close;
    c.volume    = 100.0;
    c.symbol    = "TEST";
    c.timeframe = tf;
    c.is_synthetic = false;
    return c;
}

// 15 candles where every TR == 2.0 exactly:
//   prev_close == open, high = open+1, low = open-1, close = open
// TR = max(high-low, |high-prev|, |low-prev|) = max(2, 1, 1) = 2
std::vector<Candle> constant_tr_candles(int count, double base = 100.0,
                                        const std::string& tf = "5m") {
    std::vector<Candle> v;
    v.reserve(count);
    double price = base;
    for (int i = 0; i < count; ++i) {
        v.push_back(make_candle(price, price + 1.0, price - 1.0, price,
                                static_cast<int64_t>(i) * 300'000LL, tf));
    }
    return v;
}

Config make_cfg(const std::string& loe_mode = "bars",
                const std::string& tf = "5m") {
    Config cfg;
    cfg.loe_mode             = loe_mode;
    cfg.warmup_bars_required = 1;
    cfg.timeframes           = {{tf, "entry"}};
    cfg.ote_range.low        = 0.62;
    cfg.ote_range.high       = 0.79;
    return cfg;
}

// Push a vector of candles into a CandleStore
void feed(CandleStore& store, const std::vector<Candle>& candles) {
    for (const auto& c : candles) store.push(c);
}

} // namespace

// ── ATRCalculator ──────────────────────────────────────────────────────────

TEST(ATRCalculator, insufficient_candles_returns_zero) {
    const auto candles = constant_tr_candles(14);
    EXPECT_DOUBLE_EQ(ATRCalculator::compute(candles, 14), 0.0);
}

TEST(ATRCalculator, atr_matches_reference) {
    // 16 candles, all TR = 2.0 → ATR(14) = 2.0 (Wilder's smoothing stays at 2.0)
    const auto candles = constant_tr_candles(16);
    const double atr = ATRCalculator::compute(candles, 14);
    EXPECT_NEAR(atr, 2.0, 2.0 * 0.0001);   // ±0.01%
}

TEST(ATRCalculator, atr_period_1_equals_last_tr) {
    std::vector<Candle> c2;
    c2.push_back(make_candle(100.0, 102.0, 98.0, 100.0));
    c2.push_back(make_candle(100.0, 105.0, 97.0, 101.0)); // TR = max(8, 5, 3) = 8
    EXPECT_DOUBLE_EQ(ATRCalculator::compute(c2, 1), 8.0);
}

TEST(ATRCalculator, true_range_no_gap) {
    // prev_close = 100, high=103, low=97 → TR = 6
    const Candle c = make_candle(101.0, 103.0, 97.0, 100.0);
    EXPECT_DOUBLE_EQ(ATRCalculator::true_range(c, 100.0), 6.0);
}

TEST(ATRCalculator, true_range_gap_up) {
    // prev_close=100, high=108, low=105 → max(3, 8, 5) = 8
    const Candle c = make_candle(106.0, 108.0, 105.0, 106.0);
    EXPECT_DOUBLE_EQ(ATRCalculator::true_range(c, 100.0), 8.0);
}

// ── FeatureEngine – LoE (Rules R6, R25) ────────────────────────────────────

// Scenario: 3 small bullish bars (impulse) + 1 large bearish bar (correction)
// bars mode:   impulse_bars=3 >= correction_bars=1 → loe_pass = true  (R6 naive)
// energy mode: impulse_energy(3×1.0=3) < correction_energy(1×10=10) → loe_pass = false (R25)
TEST(FeatureEngine, loe_energy_mode_vs_bars_mode) {
    // 14 bearish seed candles (separates prior trend from impulse) +
    // 3 small bullish impulse (range=1.0) + 1 large bearish correction (range=10.0)
    auto build_candles = [](const std::string& tf) {
        std::vector<Candle> v;
        // 14 bearish seed: range=3.0, clearly bearish
        for (int i = 0; i < 14; ++i) {
            v.push_back(make_candle(101.0, 102.0, 99.0, 99.5,
                                    static_cast<int64_t>(i) * 300'000LL, tf));
        }
        // 3 small bullish impulse: range=1.0, close > open
        for (int i = 0; i < 3; ++i) {
            const int64_t t = (14 + i) * 300'000LL;
            v.push_back(make_candle(99.5, 100.0, 99.0, 99.8, t, tf));
        }
        // 1 large bearish correction: range=10.0, close < open
        v.push_back(make_candle(99.8, 100.0, 90.0, 90.5, 17 * 300'000LL, tf));
        return v;
    };

    // ── bars mode ─────────────────────────────────────────────────────────
    {
        Config cfg         = make_cfg("bars");
        CandleStore store(cfg);
        feed(store, build_candles("5m"));
        SessionEngine sess(cfg);
        FeatureEngine fe(cfg);

        const auto snap = fe.compute(store, "5m", sess);
        EXPECT_EQ(snap.correction_bars, 1);
        EXPECT_EQ(snap.impulse_bars,    3);
        EXPECT_TRUE(snap.loe_pass) << "bars mode: 3 impulse bars >= 1 correction bar";
    }

    // ── energy mode ───────────────────────────────────────────────────────
    {
        Config cfg         = make_cfg("energy");
        CandleStore store(cfg);
        feed(store, build_candles("5m"));
        SessionEngine sess(cfg);
        FeatureEngine fe(cfg);

        const auto snap = fe.compute(store, "5m", sess);
        EXPECT_EQ(snap.correction_bars, 1);
        EXPECT_EQ(snap.impulse_bars,    3);
        // impulse: 3 candles × range(100.0-99.0)=1.0 → energy=3.0
        // correction: 1 candle × range(100.0-90.0)=10.0 → energy=10.0
        EXPECT_NEAR(snap.impulse_energy,    3.0,  1e-9);
        EXPECT_NEAR(snap.correction_energy, 10.0, 1e-9);
        EXPECT_FALSE(snap.loe_pass) << "energy mode: impulse 3.0 < correction 10.0";
    }
}

// ── FeatureEngine – ATR field via compute() ────────────────────────────────
TEST(FeatureEngine, atr_field_populated) {
    Config cfg = make_cfg();
    CandleStore store(cfg);
    feed(store, constant_tr_candles(20));
    SessionEngine sess(cfg);
    FeatureEngine fe(cfg);

    const auto snap = fe.compute(store, "5m", sess);
    EXPECT_NEAR(snap.atr_14, 2.0, 2.0 * 0.0001);
}

// ── FeatureEngine – Premium / Discount (Rule R5) ────────────────────────────
TEST(FeatureEngine, eq_position_in_range) {
    Config cfg = make_cfg();
    CandleStore store(cfg);

    // Range: [90..110], last close = 100 → eq = 0.5 (EQ)
    std::vector<Candle> candles;
    candles.push_back(make_candle(90.0, 90.5, 90.0, 90.0, 0));        // sets low
    candles.push_back(make_candle(110.0, 110.0, 109.5, 110.0, 300000)); // sets high
    for (int i = 2; i < 18; ++i) {
        candles.push_back(make_candle(100.0, 101.0, 99.0, 100.0,
                                      static_cast<int64_t>(i) * 300'000LL));
    }
    feed(store, candles);
    SessionEngine sess(cfg);
    FeatureEngine fe(cfg);

    const auto snap = fe.compute(store, "5m", sess);
    // eq_position = (100 - 90) / (110 - 90) = 0.5
    EXPECT_NEAR(snap.eq_position, 0.5, 0.01);
    EXPECT_FALSE(snap.in_discount);
    EXPECT_FALSE(snap.in_premium);
}

// ── FeatureEngine – compute returns snapshot with computed_at set ───────────
TEST(FeatureEngine, computed_at_set_to_last_candle_close_time) {
    Config cfg = make_cfg();
    CandleStore store(cfg);
    const auto candles = constant_tr_candles(20);
    feed(store, candles);
    SessionEngine sess(cfg);
    FeatureEngine fe(cfg);

    const auto snap = fe.compute(store, "5m", sess);
    EXPECT_EQ(snap.computed_at_ms, candles.back().close_time_ms);
}

// ── FeatureEngine – RSI default when not enough data ───────────────────────
TEST(FeatureEngine, rsi_neutral_when_not_enough_candles) {
    Config cfg = make_cfg();
    CandleStore store(cfg);
    // Only 5 candles — not enough for RSI(14)
    feed(store, constant_tr_candles(5));
    SessionEngine sess(cfg);
    FeatureEngine fe(cfg);

    const auto snap = fe.compute(store, "5m", sess);
    // RSI should fall back to neutral (50.0)
    EXPECT_NEAR(snap.rsi_14, 50.0, 1e-9);
}

// ── FeatureEngine – loe_mode_by_role overrides global loe_mode ─────────────
TEST(FeatureEngine, loe_mode_by_role_overrides_global) {
    Config cfg;
    cfg.loe_mode             = "bars";               // global
    cfg.loe_mode_by_role     = {{"entry", "energy"}}; // override for "entry" role
    cfg.warmup_bars_required = 1;
    cfg.timeframes           = {{"5m", "entry"}};
    cfg.ote_range.low        = 0.62;
    cfg.ote_range.high       = 0.79;

    CandleStore store(cfg);

    // Same scenario as loe_energy_mode_vs_bars_mode
    std::vector<Candle> v;
    for (int i = 0; i < 14; ++i)
        v.push_back(make_candle(101.0, 102.0, 99.0, 99.5,
                                static_cast<int64_t>(i) * 300'000LL));
    for (int i = 0; i < 3; ++i)
        v.push_back(make_candle(99.5, 100.0, 99.0, 99.8,
                                (14 + i) * 300'000LL));
    v.push_back(make_candle(99.8, 100.0, 90.0, 90.5, 17 * 300'000LL));
    feed(store, v);

    SessionEngine sess(cfg);
    FeatureEngine fe(cfg);
    const auto snap = fe.compute(store, "5m", sess);
    EXPECT_FALSE(snap.loe_pass) << "role override to energy should give false";
}

TEST(FeatureEngine, htf_bias_from_bullish_context_structure) {
    StructureEngine::StructureState st{};
    st.bullish_structure = true;
    st.bearish_structure = false;

    EXPECT_EQ(FeatureEngine::htf_bias_from_structure(st), HtfBias::Bullish);
}

TEST(FeatureEngine, htf_bias_from_bearish_context_structure) {
    StructureEngine::StructureState st{};
    st.bullish_structure = false;
    st.bearish_structure = true;

    EXPECT_EQ(FeatureEngine::htf_bias_from_structure(st), HtfBias::Bearish);
}

TEST(FeatureEngine, htf_bias_ambiguous_structure_resolves_by_latest_touch_time) {
    StructureEngine::StructureState st{};
    st.bullish_structure = true;
    st.bearish_structure = true;
    st.last_touch_bullish_ms = 200;
    st.last_touch_bearish_ms = 100;
    EXPECT_EQ(FeatureEngine::htf_bias_from_structure(st), HtfBias::Bullish);

    st.last_touch_bearish_ms = 300;
    EXPECT_EQ(FeatureEngine::htf_bias_from_structure(st), HtfBias::Bearish);

    st.last_touch_bearish_ms = 200;
    EXPECT_EQ(FeatureEngine::htf_bias_from_structure(st), HtfBias::Neutral);
}

TEST(FeatureEngine, eq_position_uses_direction_structure_when_bullish) {
    Config cfg = make_cfg();
    CandleStore store(cfg);
    std::vector<Candle> v;
    for (int i = 0; i < 25; ++i) {
        v.push_back(make_candle(90.0, 120.0, 90.0, 100.0,
                                static_cast<int64_t>(i) * 300'000LL));
    }
    feed(store, v);
    SessionEngine sess(cfg);
    FeatureEngine fe(cfg);

    StructureEngine::StructureState dir{};
    dir.bullish_structure = true;
    dir.last_hl           = 95.0;
    dir.last_hh           = 105.0;

    const auto snap = fe.compute(store, "5m", sess, &dir);
    // close 100 in structural range [95,105] → EQ mid
    EXPECT_NEAR(snap.eq_position, 0.5, 1e-9);
}
