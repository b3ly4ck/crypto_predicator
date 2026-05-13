#include "strategy/FvgRebalanceStrategy.h"

#include <gtest/gtest.h>

static Config make_test_config()
{
    Config cfg;
    cfg.symbols = {"BTCUSDT"};
    cfg.timeframes = {
        {"4H", "context"}, {"1H", "direction"},
        {"15m", "trigger"}, {"5m", "entry"}
    };
    cfg.fvg_weights.start = 0.6;
    cfg.fvg_weights.mid = 1.0;
    cfg.fvg_weights.full = 0.4;
    cfg.pattern_toggles["fvg_rebalance"] = true;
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

static FeatureSnapshot make_features()
{
    FeatureSnapshot f{};
    f.atr_14 = 5.0;
    f.vol_ratio = 1.0;
    f.spread_proxy = 0.001;
    f.eq_position = 0.45;
    f.in_discount = true;
    f.in_premium = false;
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

static Zone make_fvg(ZoneType type)
{
    Zone z{};
    z.type = type;
    z.price_bottom = 100.0;
    z.price_top = 110.0;
    z.price_mid = 105.0;
    z.fresh = true;
    z.fill_pct = 0.0;
    z.setup_kind = SetupKind::FVG;
    z.timeframe = "5m";
    return z;
}

static StrategyContext make_context(Config& cfg,
                                    CandleStore& store,
                                    FeatureSnapshot& features,
                                    StructureEngine::StructureState& structure,
                                    std::vector<Zone>& zones,
                                    Regime regime)
{
    static const std::vector<LiquidityLevel> levels;
    static const std::vector<LiquidityLevel> swept;
    static const std::string               session = "LO";
    return StrategyContext{store, features, regime, structure,
                           zones, levels, swept, session, 1'000LL, cfg};
}

TEST(FvgRebalanceStrategy, id_is_fvg_rebalance)
{
    FvgRebalanceStrategy s;
    EXPECT_EQ(s.id(), "fvg_rebalance");
}

TEST(FvgRebalanceStrategy, returns_nullopt_on_blocked_regime)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(105.0, 115.0, 108.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones = {make_fvg(ZoneType::FVG_Bull)};

    FvgRebalanceStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones, Regime::Warmup);
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

TEST(FvgRebalanceStrategy, returns_nullopt_when_toggle_disabled)
{
    Config cfg = make_test_config();
    cfg.pattern_toggles["fvg_rebalance"] = false;
    CandleStore store(cfg);
    store.push(make_entry_candle(105.0, 115.0, 108.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones = {make_fvg(ZoneType::FVG_Bull)};

    FvgRebalanceStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones, Regime::TrendUp);
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

TEST(FvgRebalanceStrategy, long_signal_on_bullish_fvg_mid_touch)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(105.0, 115.0, 108.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones = {make_fvg(ZoneType::FVG_Bull)};

    FvgRebalanceStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones, Regime::TrendUp);
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_EQ(sig->action, Action::Long);
    EXPECT_EQ(sig->setup_kind, SetupKind::FVG);
    EXPECT_NEAR(sig->confidence, 0.4, 1e-9);
    EXPECT_NE(sig->rationale.find("Rule R4/R23"), std::string::npos);
}

TEST(FvgRebalanceStrategy, short_signal_on_bearish_fvg_mid_touch)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(95.0, 105.0, 102.0));
    auto features = make_features();
    auto structure = bearish_state();
    std::vector<Zone> zones = {make_fvg(ZoneType::FVG_Bear)};

    FvgRebalanceStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones, Regime::TrendDown);
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_EQ(sig->action, Action::Short);
    EXPECT_EQ(sig->setup_kind, SetupKind::FVG);
    EXPECT_NEAR(sig->confidence, 0.4, 1e-9);
}

TEST(FvgRebalanceStrategy, confidence_near_start_uses_start_weight)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(109.999, 115.0, 111.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones = {make_fvg(ZoneType::FVG_Bull)};

    FvgRebalanceStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones, Regime::TrendUp);
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_NEAR(sig->confidence, 0.4 * cfg.fvg_weights.start, 1e-4);
}

TEST(FvgRebalanceStrategy, confidence_full_fill_uses_full_weight)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(98.0, 115.0, 104.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones = {make_fvg(ZoneType::FVG_Bull)};

    FvgRebalanceStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones, Regime::TrendUp);
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_NEAR(sig->confidence, 0.4 * cfg.fvg_weights.full, 1e-9);
}

TEST(FvgRebalanceStrategy, returns_nullopt_when_fvg_is_against_bias)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(95.0, 105.0, 102.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones = {make_fvg(ZoneType::FVG_Bear)};

    FvgRebalanceStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones, Regime::TrendUp);
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

TEST(FvgRebalanceStrategy, returns_nullopt_when_price_does_not_touch_fvg)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    store.push(make_entry_candle(111.0, 116.0, 114.0));
    auto features = make_features();
    auto structure = bullish_state();
    std::vector<Zone> zones = {make_fvg(ZoneType::FVG_Bull)};

    FvgRebalanceStrategy s;
    auto ctx = make_context(cfg, store, features, structure, zones, Regime::TrendUp);
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}
