#include "policy/PolicyAggregator.h"
#include <gtest/gtest.h>
#include <climits>
#include <algorithm>

// ---------------------------------------------------------------------------
// Фикстуры
// ---------------------------------------------------------------------------

static Config make_test_config()
{
    Config cfg;
    cfg.symbols              = {"BTCUSDT"};
    cfg.max_symbols          = 3;
    cfg.warmup_bars_required = 50;
    cfg.timezone             = "UTC";
    cfg.timeframes = {
        {"4H","context"}, {"1H","direction"}, {"15m","trigger"}, {"5m","entry"}
    };
    cfg.confidence_delta_for_flip  = 0.15;
    cfg.minor_sweep_atr_mult       = 0.2;
    cfg.ote_range.low              = 0.62;
    cfg.ote_range.high             = 0.79;
    cfg.ttl.ob_extra_bars          = 1;
    cfg.ttl.fvg_ttl_min            = 15;
    cfg.ttl.sweep_ttl_min          = 30;
    cfg.ttl.po3_ttl_min            = 240;
    cfg.ttl.range_ttl_min          = 60;
    cfg.max_vol_ratio              = 3.0;
    cfg.min_spread_proxy           = 0.0001;
    return cfg;
}

static FeatureSnapshot make_features(double eq_pos = 0.3,
                                     bool   in_discount = true,
                                     bool   in_premium  = false,
                                     HtfBias htf_bias   = HtfBias::Neutral)
{
    FeatureSnapshot f{};
    f.eq_position       = eq_pos;
    f.in_discount       = in_discount;
    f.in_premium        = in_premium;
    f.in_ote            = false;
    f.atr_14            = 100.0;
    f.vol_ratio         = 1.0;
    f.spread_proxy      = 0.001;
    f.loe_pass          = false;
    f.rsi_14            = 50.0;
    f.session_tag       = SessionTag::LondonOpen;
    f.in_killzone       = true;
    f.computed_at_ms    = 0;
    f.data_staleness_ms = 0;
    f.htf_bias          = htf_bias;
    return f;
}

static StrategySignal make_signal(Action    action,
                                  double    confidence,
                                  SetupKind kind     = SetupKind::Sweep,
                                  const std::string& tf = "5m")
{
    StrategySignal s{};
    s.strategy_id     = "sweep_reversal";
    s.action          = action;
    s.confidence      = confidence;
    s.setup_kind      = kind;
    s.tf_trigger      = tf;
    s.rationale       = "Rule R1: SSL sweep confirmed";
    s.generated_at_ms = 0;
    return s;
}

static Recommendation make_last_rec(Action action, double confidence)
{
    Recommendation r{};
    r.action      = action;
    r.confidence  = confidence;
    r.ttl_ms      = 999'999'999LL;
    r.regime      = Regime::TrendUp;
    r.session_tag = SessionTag::LondonOpen;
    r.generated_at_ms = 0;
    return r;
}

// ---------------------------------------------------------------------------
// Тесты: Forced FLAT (R27, R8)
// ---------------------------------------------------------------------------

TEST(PolicyAggregator, forced_flat_on_warmup)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    auto features = make_features();
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {make_signal(Action::Long, 0.8)};

    const auto rec = policy.aggregate(signals, features, Regime::Warmup, last, 0LL);

    EXPECT_EQ(rec.action, Action::Flat);
    EXPECT_EQ(rec.ttl_ms, 0LL);  // Rule R27: ttl=0 при warmup
    ASSERT_FALSE(rec.quality_flags.empty());
    EXPECT_EQ(rec.quality_flags.front(), "warmup");
}

TEST(PolicyAggregator, forced_flat_on_high_vol)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    auto features = make_features();
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {make_signal(Action::Long, 0.9)};

    const auto rec = policy.aggregate(signals, features, Regime::HighVol, last, 0LL);

    EXPECT_EQ(rec.action, Action::Flat);
    EXPECT_TRUE(std::find(rec.quality_flags.begin(), rec.quality_flags.end(), "high_vol")
                != rec.quality_flags.end());
}

TEST(PolicyAggregator, forced_flat_on_low_liq)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    auto features = make_features();
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {make_signal(Action::Short, 0.9)};

    const auto rec = policy.aggregate(signals, features, Regime::LowLiq, last, 0LL);

    EXPECT_EQ(rec.action, Action::Flat);
    EXPECT_TRUE(std::find(rec.quality_flags.begin(), rec.quality_flags.end(), "low_liq")
                != rec.quality_flags.end());
}

// ---------------------------------------------------------------------------
// Тесты: нет сигналов → FLAT
// ---------------------------------------------------------------------------

TEST(PolicyAggregator, flat_when_no_signals)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    auto features = make_features();
    auto last     = make_last_rec(Action::Flat, 0.0);

    const auto rec = policy.aggregate({}, features, Regime::Range, last, 0LL);

    EXPECT_EQ(rec.action, Action::Flat);
}

// ---------------------------------------------------------------------------
// Тест Rule R5: OTE gate — Long заблокирован в premium (eq_pos=0.80)
// ---------------------------------------------------------------------------

TEST(PolicyAggregator, ote_gate_blocks_long_in_premium)
{
    Config cfg    = make_test_config();
    PolicyAggregator policy(cfg);
    // eq_position = 0.80 → premium
    auto features = make_features(0.80, /*in_discount=*/false, /*in_premium=*/true);
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {make_signal(Action::Long, 0.8)};

    const auto rec = policy.aggregate(signals, features, Regime::TrendUp, last, 0LL);

    EXPECT_EQ(rec.action, Action::Flat);
    EXPECT_TRUE(std::find(rec.quality_flags.begin(), rec.quality_flags.end(), "ote_gate")
                != rec.quality_flags.end());
}

TEST(PolicyAggregator, ote_gate_blocks_short_in_discount)
{
    Config cfg    = make_test_config();
    PolicyAggregator policy(cfg);
    // eq_position = 0.3 → discount
    auto features = make_features(0.3, /*in_discount=*/true, /*in_premium=*/false);
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {make_signal(Action::Short, 0.8)};

    const auto rec = policy.aggregate(signals, features, Regime::TrendDown, last, 0LL);

    EXPECT_EQ(rec.action, Action::Flat);
    EXPECT_TRUE(std::find(rec.quality_flags.begin(), rec.quality_flags.end(), "ote_gate")
                != rec.quality_flags.end());
}

TEST(PolicyAggregator, ote_gate_skipped_when_best_signal_is_fvg_long_in_premium)
{
    Config cfg    = make_test_config();
    PolicyAggregator policy(cfg);
    auto features = make_features(0.80, /*in_discount=*/false, /*in_premium=*/true);
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {
        make_signal(Action::Long, 0.8, SetupKind::FVG, "5m")};

    const auto rec = policy.aggregate(signals, features, Regime::TrendUp, last, 0LL);

    EXPECT_EQ(rec.action, Action::Long);
    EXPECT_EQ(rec.setup_kind, SetupKind::FVG);
    EXPECT_TRUE(rec.quality_flags.empty());
}

TEST(PolicyAggregator, ote_gate_skipped_when_best_signal_is_fvg_short_in_discount)
{
    Config cfg    = make_test_config();
    PolicyAggregator policy(cfg);
    auto features = make_features(0.3, /*in_discount=*/true, /*in_premium=*/false);
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {
        make_signal(Action::Short, 0.8, SetupKind::FVG, "5m")};

    const auto rec = policy.aggregate(signals, features, Regime::TrendDown, last, 0LL);

    EXPECT_EQ(rec.action, Action::Short);
    EXPECT_EQ(rec.setup_kind, SetupKind::FVG);
    EXPECT_TRUE(rec.quality_flags.empty());
}

// ---------------------------------------------------------------------------
// Тест Rule R7: anti-churn — flip заблокирован при малой дельте confidence
// delta = 0.75 - 0.70 = 0.05 < config.confidence_delta_for_flip (0.15)
// ---------------------------------------------------------------------------

TEST(PolicyAggregator, anti_churn_prevents_flip_when_delta_too_small)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    // Сценарий: последняя рек. LONG (из прошлого цикла когда было discount),
    // теперь цена в premium → SHORT проходит OTE gate, LONG не эмитируется.
    // delta = 0.75 - 0.70 = 0.05 < config.confidence_delta_for_flip (0.15) → держим LONG.
    auto features = make_features(0.75, /*in_discount=*/false, /*in_premium=*/true);
    auto last     = make_last_rec(Action::Long, 0.70);
    std::vector<StrategySignal> signals = {make_signal(Action::Short, 0.75)};

    const auto rec = policy.aggregate(signals, features, Regime::TrendDown, last, 0LL);

    // Должен удержать LONG (anti-churn Rule R7)
    EXPECT_EQ(rec.action, Action::Long);
    EXPECT_DOUBLE_EQ(rec.confidence, 0.70);
}

// ---------------------------------------------------------------------------
// Самопроверка 4: тест на РАВНЫЙ confidence — не флипать
// ---------------------------------------------------------------------------

TEST(PolicyAggregator, anti_churn_prevents_flip_on_equal_confidence)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    // premium → SHORT не заблокирован OTE gate; delta = 0.70 - 0.70 = 0 < 0.15 → держим LONG
    auto features = make_features(0.75, /*in_discount=*/false, /*in_premium=*/true);
    auto last     = make_last_rec(Action::Long, 0.70);
    std::vector<StrategySignal> signals = {make_signal(Action::Short, 0.70)};

    const auto rec = policy.aggregate(signals, features, Regime::TrendDown, last, 0LL);

    EXPECT_EQ(rec.action, Action::Long);
}

// ---------------------------------------------------------------------------
// Тест Rule R7: flip разрешён при достаточной дельте
// delta = 0.90 - 0.70 = 0.20 >= 0.15 → флип разрешён
// ---------------------------------------------------------------------------

TEST(PolicyAggregator, anti_churn_allows_flip_when_delta_sufficient)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    // premium → SHORT не заблокирован OTE; last = LONG
    auto features = make_features(0.80, false, true);
    auto last     = make_last_rec(Action::Flat, 0.0);  // из FLAT всегда флипать
    std::vector<StrategySignal> signals = {make_signal(Action::Short, 0.90)};

    const auto rec = policy.aggregate(signals, features, Regime::TrendDown, last, 0LL);

    EXPECT_EQ(rec.action, Action::Short);
    EXPECT_DOUBLE_EQ(rec.confidence, 0.90);
}

// ---------------------------------------------------------------------------
// Тесты Rule R24: TTL по SetupKind (Самопроверка 4: один тест на каждый kind)
// ---------------------------------------------------------------------------

TEST(PolicyAggregator, ttl_fvg_is_15_minutes)
{
    Config cfg = make_test_config();  // fvg_ttl_min = 15
    PolicyAggregator policy(cfg);

    auto features = make_features(0.3, true, false);
    auto last     = make_last_rec(Action::Flat, 0.0);
    const int64_t now = 1'000'000LL;
    std::vector<StrategySignal> signals = {make_signal(Action::Long, 0.8, SetupKind::FVG)};

    const auto rec = policy.aggregate(signals, features, Regime::TrendUp, last, now);

    EXPECT_EQ(rec.action, Action::Long);
    EXPECT_EQ(rec.ttl_ms, now + 15LL * 60'000LL);
}

TEST(PolicyAggregator, ttl_bos_is_int64_max)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    auto features = make_features(0.3, true, false);
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {make_signal(Action::Long, 0.8, SetupKind::BOS)};

    const auto rec = policy.aggregate(signals, features, Regime::TrendUp, last, 0LL);

    EXPECT_EQ(rec.ttl_ms, INT64_MAX);
}

TEST(PolicyAggregator, ttl_sweep_is_30_minutes)
{
    Config cfg = make_test_config();  // sweep_ttl_min = 30
    PolicyAggregator policy(cfg);

    auto features = make_features(0.3, true, false);
    auto last     = make_last_rec(Action::Flat, 0.0);
    const int64_t now = 0LL;
    std::vector<StrategySignal> signals = {make_signal(Action::Long, 0.8, SetupKind::Sweep)};

    const auto rec = policy.aggregate(signals, features, Regime::TrendUp, last, now);

    EXPECT_EQ(rec.ttl_ms, now + 30LL * 60'000LL);
}

TEST(PolicyAggregator, ttl_ob_uses_bar_boundary)
{
    Config cfg = make_test_config();  // ob_extra_bars = 1
    PolicyAggregator policy(cfg);

    auto features = make_features(0.3, true, false);
    auto last     = make_last_rec(Action::Flat, 0.0);

    // current_time_ms = 600000 = 2 * 300000 (ровно на границе 5m бара)
    // bar_open = 600000, bar_close = 900000, extra = 1*300000 → TTL = 1200000
    const int64_t now = 600'000LL;
    std::vector<StrategySignal> signals = {make_signal(Action::Long, 0.8, SetupKind::OB, "5m")};

    const auto rec = policy.aggregate(signals, features, Regime::TrendUp, last, now);

    const int64_t expected = 900'000LL + 300'000LL;  // bar_close + 1 extra 5m bar
    EXPECT_EQ(rec.ttl_ms, expected);
}

TEST(PolicyAggregator, ttl_range_uses_range_ttl_min)
{
    Config cfg = make_test_config();  // range_ttl_min = 60
    PolicyAggregator policy(cfg);

    auto features = make_features(0.3, true, false);
    auto last     = make_last_rec(Action::Flat, 0.0);
    const int64_t now = 0LL;
    std::vector<StrategySignal> signals = {make_signal(Action::Long, 0.8, SetupKind::Range)};

    const auto rec = policy.aggregate(signals, features, Regime::Range, last, now);

    EXPECT_EQ(rec.ttl_ms, now + 60LL * 60'000LL);
}

// ---------------------------------------------------------------------------
// Тест: pattern_ids содержит setup@tf строки
// ---------------------------------------------------------------------------

TEST(PolicyAggregator, pattern_ids_contains_all_signal_patterns)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    auto features = make_features(0.3, true, false);
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {
        make_signal(Action::Long, 0.8, SetupKind::Sweep, "5m"),
        make_signal(Action::Long, 0.6, SetupKind::FVG,   "15m")
    };

    const auto rec = policy.aggregate(signals, features, Regime::TrendUp, last, 0LL);

    ASSERT_EQ(rec.pattern_ids.size(), 2u);
    EXPECT_TRUE(std::find(rec.pattern_ids.begin(), rec.pattern_ids.end(), "Sweep@5m")
                != rec.pattern_ids.end());
    EXPECT_TRUE(std::find(rec.pattern_ids.begin(), rec.pattern_ids.end(), "FVG@15m")
                != rec.pattern_ids.end());
}

// ---------------------------------------------------------------------------
// Тест: context_alignment
// ---------------------------------------------------------------------------

TEST(PolicyAggregator, context_alignment_aligned_when_long_matches_bullish_htf_bias)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    auto features = make_features(0.3, true, false, HtfBias::Bullish);
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {make_signal(Action::Long, 0.8)};

    const auto rec = policy.aggregate(signals, features, Regime::TrendUp, last, 0LL);

    EXPECT_EQ(rec.context_alignment, "aligned");
    EXPECT_NEAR(rec.confidence, 0.92, 1e-9);
}

TEST(PolicyAggregator, context_alignment_counter_when_long_opposes_bearish_htf_bias)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    // discount → Long не заблокирован OTE
    auto features = make_features(0.3, true, false, HtfBias::Bearish);
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {make_signal(Action::Long, 0.8)};

    const auto rec = policy.aggregate(signals, features, Regime::TrendDown, last, 0LL);

    EXPECT_EQ(rec.context_alignment, "counter");
    EXPECT_NEAR(rec.confidence, 0.56, 1e-9);
}

TEST(PolicyAggregator, context_alignment_neutral_when_htf_bias_is_neutral)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    auto features = make_features(0.3, true, false, HtfBias::Neutral);
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {make_signal(Action::Long, 0.8)};

    const auto rec = policy.aggregate(signals, features, Regime::TrendUp, last, 0LL);

    EXPECT_EQ(rec.context_alignment, "neutral");
    EXPECT_NEAR(rec.confidence, 0.8, 1e-9);
}

// ---------------------------------------------------------------------------
// Тест: resolve_best — выбирает max confidence
// ---------------------------------------------------------------------------

TEST(PolicyAggregator, resolve_best_picks_highest_confidence)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    auto features = make_features(0.3, true, false);
    auto last     = make_last_rec(Action::Flat, 0.0);
    std::vector<StrategySignal> signals = {
        make_signal(Action::Long, 0.5, SetupKind::FVG),
        make_signal(Action::Long, 0.9, SetupKind::Sweep),
    };

    const auto rec = policy.aggregate(signals, features, Regime::TrendUp, last, 0LL);

    EXPECT_DOUBLE_EQ(rec.confidence, 0.9);
    EXPECT_EQ(rec.ttl_ms, 30LL * 60'000LL);  // Sweep 30 min
}

// ---------------------------------------------------------------------------
// Risk levels: SL / TP копируются с победившего StrategySignal
// ---------------------------------------------------------------------------

TEST(PolicyAggregator, copies_risk_levels_from_winning_signal)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    auto features = make_features(0.3, true, false);
    auto last     = make_last_rec(Action::Flat, 0.0);
    auto sig      = make_signal(Action::Long, 0.85, SetupKind::Sweep);
    sig.stop_loss      = 41'250.0;
    sig.take_profit_1  = 41'600.0;
    sig.take_profit_2  = 41'900.0;

    const auto rec =
        policy.aggregate(std::vector<StrategySignal>{sig}, features, Regime::TrendUp, last, 0LL);

    ASSERT_TRUE(rec.stop_loss.has_value());
    ASSERT_TRUE(rec.take_profit_1.has_value());
    ASSERT_TRUE(rec.take_profit_2.has_value());
    EXPECT_DOUBLE_EQ(*rec.stop_loss, 41'250.0);
    EXPECT_DOUBLE_EQ(*rec.take_profit_1, 41'600.0);
    EXPECT_DOUBLE_EQ(*rec.take_profit_2, 41'900.0);
}

TEST(PolicyAggregator, flat_recommendation_has_no_risk_levels)
{
    Config cfg = make_test_config();
    PolicyAggregator policy(cfg);

    auto features = make_features();
    auto last     = make_last_rec(Action::Flat, 0.0);

    const auto rec = policy.aggregate({}, features, Regime::Range, last, 0LL);

    EXPECT_EQ(rec.action, Action::Flat);
    EXPECT_FALSE(rec.stop_loss.has_value());
    EXPECT_FALSE(rec.take_profit_1.has_value());
    EXPECT_FALSE(rec.take_profit_2.has_value());
}
