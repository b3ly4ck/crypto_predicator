#include "strategy/TrendContinuationStrategy.h"

#include <gtest/gtest.h>

static Config make_test_config()
{
    Config cfg;
    cfg.symbols = {"BTCUSDT"};
    cfg.timeframes = {
        {"4H", "context"}, {"1H", "direction"},
        {"15m", "trigger"}, {"5m", "entry"}
    };
    cfg.pattern_toggles["trend_continuation"] = true;
    return cfg;
}

static Candle make_entry_candle(double low, double high, double close)
{
    Candle c{};
    c.open_time_ms = 1'000LL;
    c.close_time_ms = 301'000LL;
    c.open = close;
    c.high = high;
    c.low = low;
    c.close = close;
    c.volume = 100.0;
    c.symbol = "BTCUSDT";
    c.timeframe = "5m";
    return c;
}

static FeatureSnapshot make_features(bool loe_pass = false, bool in_killzone = false)
{
    FeatureSnapshot f{};
    f.atr_14 = 5.0;
    f.vol_ratio = 1.0;
    f.spread_proxy = 0.001;
    f.eq_position = 0.45;
    f.in_discount = true;
    f.in_premium = false;
    f.loe_pass = loe_pass;
    f.in_killzone = in_killzone;
    f.session_tag = SessionTag::LondonOpen;
    return f;
}

static StructureEngine::StructureState bullish_state()
{
    StructureEngine::StructureState s{};
    s.bullish_structure = true;
    s.last_hh = 120.0;
    s.last_hl = 100.0;
    return s;
}

static StructureEngine::StructureState bearish_state()
{
    StructureEngine::StructureState s{};
    s.bearish_structure = true;
    s.last_ll = 80.0;
    s.last_lh = 100.0;
    return s;
}

static Zone make_bull_fvg_at_hl()
{
    Zone z{};
    z.type = ZoneType::FVG_Bull;
    z.price_bottom = 98.0;
    z.price_top = 103.0;
    z.price_mid = 100.5;
    z.fresh = true;
    z.fill_pct = 0.0;
    z.setup_kind = SetupKind::FVG;
    return z;
}

static StrategyContext make_context(Config& cfg,
                                    CandleStore& store,
                                    FeatureSnapshot& features,
                                    StructureEngine::StructureState& structure,
                                    std::vector<Zone>& zones,
                                    std::optional<StructureEventType> trigger,
                                    Regime regime = Regime::TrendUp)
{
    static const std::vector<LiquidityLevel> levels;
    static const std::vector<LiquidityLevel> swept;
    static const std::string               session = "LO";
    return StrategyContext{store, features, regime, structure,
                           zones, levels, swept, session, 1'000LL, cfg, trigger};
}

TEST(TrendContinuationStrategy, id_is_trend_continuation)
{
    TrendContinuationStrategy s;
    EXPECT_EQ(s.id(), "trend_continuation");
}

TEST(TrendContinuationStrategy, returns_nullopt_on_blocked_regime)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(98.0, 106.0, 103.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones;

    TrendContinuationStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones,
                            StructureEventType::mBOS_Up, Regime::Warmup);
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

TEST(TrendContinuationStrategy, returns_nullopt_when_toggle_disabled)
{
    Config cfg = make_test_config();
    cfg.pattern_toggles["trend_continuation"] = false;
    CandleStore store(cfg);
    store.push(make_entry_candle(98.0, 106.0, 103.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones;

    TrendContinuationStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones,
                            StructureEventType::mBOS_Up);
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

TEST(TrendContinuationStrategy, long_signal_on_hl_correction_and_mbos_up)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(98.0, 106.0, 103.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones;

    TrendContinuationStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones,
                            StructureEventType::mBOS_Up);
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_EQ(sig->action, Action::Long);
    EXPECT_EQ(sig->setup_kind, SetupKind::BOS);
    EXPECT_NEAR(sig->confidence, 0.4, 1e-9);
    EXPECT_NE(sig->rationale.find("Rule R3"), std::string::npos);
}

TEST(TrendContinuationStrategy, short_signal_on_lh_correction_and_mbos_down)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(94.0, 102.0, 97.0));
    auto features = make_features();
    auto structure = bearish_state();
    std::vector<Zone> zones;

    TrendContinuationStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones,
                            StructureEventType::mBOS_Down,
                            Regime::TrendDown);
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_EQ(sig->action, Action::Short);
    EXPECT_EQ(sig->setup_kind, SetupKind::BOS);
    EXPECT_NEAR(sig->confidence, 0.4, 1e-9);
}

TEST(TrendContinuationStrategy, confidence_increases_with_loe_fvg_and_kz)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(98.0, 106.0, 103.0));
    auto features = make_features(/*loe_pass=*/true, /*in_killzone=*/true);
    auto structure = bullish_state();
    std::vector<Zone> zones = {make_bull_fvg_at_hl()};

    TrendContinuationStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones,
                            StructureEventType::mBOS_Up);
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_NEAR(sig->confidence, 0.85, 1e-9);
    EXPECT_NE(sig->rationale.find("[LoE]"), std::string::npos);
    EXPECT_NE(sig->rationale.find("[FVG_Bull]"), std::string::npos);
    EXPECT_NE(sig->rationale.find("[KZ]"), std::string::npos);
}

TEST(TrendContinuationStrategy, returns_nullopt_without_mbos_trigger)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(98.0, 106.0, 103.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones;

    TrendContinuationStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones, std::nullopt);
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

TEST(TrendContinuationStrategy, returns_nullopt_when_price_not_near_correction_level)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(112.0, 118.0, 116.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones;

    TrendContinuationStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones,
                            StructureEventType::mBOS_Up);
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}
