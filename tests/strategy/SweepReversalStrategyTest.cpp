#include "strategy/SweepReversalStrategy.h"

#include <gtest/gtest.h>
#include <vector>

static Config make_test_config()
{
    Config cfg;
    cfg.symbols              = {"BTCUSDT"};
    cfg.max_symbols          = 3;
    cfg.warmup_bars_required = 50;
    cfg.minor_sweep_atr_mult = 0.2;
    cfg.timeframes = {
        {"4H", "context"}, {"1H", "direction"},
        {"15m", "trigger"}, {"5m", "entry"}
    };
    cfg.ote_range.low  = 0.62;
    cfg.ote_range.high = 0.79;
    cfg.pattern_toggles["sweep_reversal"] = true;
    return cfg;
}

static FeatureSnapshot make_features(double eq_pos,
                                     bool   loe_pass    = false,
                                     double atr_14      = 100.0,
                                     bool   hidden_bull = false,
                                     bool   hidden_bear = false)
{
    FeatureSnapshot f{};
    f.eq_position         = eq_pos;
    f.in_discount         = eq_pos < 0.5;
    f.in_premium          = eq_pos > 0.5;
    f.in_ote              = (eq_pos >= 0.62 && eq_pos <= 0.79);
    f.atr_14              = atr_14;
    f.vol_ratio           = 1.0;
    f.spread_proxy        = 0.001;
    f.loe_pass            = loe_pass;
    f.rsi_14              = 50.0;
    f.rsi_hidden_div_bull = hidden_bull;
    f.rsi_hidden_div_bear = hidden_bear;
    f.session_tag         = SessionTag::LondonOpen;
    f.in_killzone         = true;
    f.computed_at_ms      = 0;
    f.data_staleness_ms   = 0;
    return f;
}

static LiquidityLevel make_ssl_level(double price,
                                     const std::string& tf = "5m",
                                     bool swept            = true,
                                     double depth_atr      = 0.3)
{
    LiquidityLevel lv{};
    lv.type             = LiquidityType::SSL;
    lv.price            = price;
    lv.formed_time_ms   = 0;
    lv.swept            = swept;
    lv.sweep_depth_atr  = depth_atr;
    lv.timeframe        = tf;
    return lv;
}

static LiquidityLevel make_bsl_level(double price,
                                     const std::string& tf = "5m",
                                     bool swept            = true,
                                     double depth_atr      = 0.3)
{
    LiquidityLevel lv{};
    lv.type             = LiquidityType::BSL;
    lv.price            = price;
    lv.formed_time_ms   = 0;
    lv.swept            = swept;
    lv.sweep_depth_atr  = depth_atr;
    lv.timeframe        = tf;
    return lv;
}

static Zone make_bull_fvg_zone()
{
    Zone z{};
    z.type           = ZoneType::FVG_Bull;
    z.price_top      = 105.0;
    z.price_bottom   = 100.0;
    z.price_mid      = 102.5;
    z.fresh          = true;
    z.fill_pct       = 0.0;
    z.setup_kind     = SetupKind::FVG;
    return z;
}

static Zone make_bear_fvg_zone()
{
    Zone z{};
    z.type           = ZoneType::FVG_Bear;
    z.price_top      = 110.0;
    z.price_bottom   = 105.0;
    z.price_mid      = 107.5;
    z.fresh          = true;
    z.fill_pct       = 0.0;
    z.setup_kind     = SetupKind::FVG;
    return z;
}

// Инициализировать StructureState как бычью
static StructureEngine::StructureState bullish_state()
{
    StructureEngine::StructureState s{};
    s.bullish_structure = true;
    s.bearish_structure = false;
    s.last_hh = 110.0;
    s.last_hl = 100.0;
    return s;
}

static StructureEngine::StructureState bearish_state()
{
    StructureEngine::StructureState s{};
    s.bullish_structure = false;
    s.bearish_structure = true;
    s.last_ll = 90.0;
    s.last_lh = 100.0;
    return s;
}

static StructureEngine::StructureState neutral_state()
{
    StructureEngine::StructureState s{};
    s.bullish_structure = false;
    s.bearish_structure = false;
    return s;
}

// ---------------------------------------------------------------------------
// Тесты: id()
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, id_is_sweep_reversal)
{
    SweepReversalStrategy s;
    EXPECT_EQ(s.id(), "sweep_reversal");
}

// ---------------------------------------------------------------------------
// Тесты: обязательный guard — запрещённые режимы (IStrategy rule)
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, returns_nullopt_on_warmup)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    auto features           = make_features(0.3);
    auto structure          = bullish_state();
    std::vector<Zone>           zones   = {};
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0)};
    const std::string           session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::Warmup, structure,
                        zones, active, swept, session, 0LL, cfg};
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

TEST(SweepReversalStrategy, returns_nullopt_on_low_liq)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    auto features           = make_features(0.3);
    auto structure          = bullish_state();
    std::vector<Zone>           zones;
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0)};
    const std::string           session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::LowLiq, structure,
                        zones, active, swept, session, 0LL, cfg};
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

TEST(SweepReversalStrategy, returns_nullopt_on_high_vol)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    auto features           = make_features(0.3);
    auto structure          = bullish_state();
    std::vector<Zone>           zones;
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0)};
    const std::string           session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::HighVol, structure,
                        zones, active, swept, session, 0LL, cfg};
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

// ---------------------------------------------------------------------------
// Тесты: pattern_toggles
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, returns_nullopt_when_toggle_disabled)
{
    Config cfg              = make_test_config();
    cfg.pattern_toggles["sweep_reversal"] = false;
    CandleStore store(cfg);
    auto features           = make_features(0.3);
    auto structure          = bullish_state();
    std::vector<Zone>           zones;
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0)};
    const std::string           session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::TrendUp, structure,
                        zones, active, swept, session, 0LL, cfg};
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

// ---------------------------------------------------------------------------
// Тест: нет снятых уровней → nullopt
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, nullopt_when_no_swept_levels)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    auto features           = make_features(0.3);
    auto structure          = bullish_state();
    std::vector<Zone> zones;
    // SSL не снят → только в active, swept пуст
    std::vector<LiquidityLevel> active = {make_ssl_level(90.0, "5m", /*swept=*/false)};
    std::vector<LiquidityLevel> swept;
    const std::string session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::TrendUp, structure,
                        zones, active, swept, session, 0LL, cfg};
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

// ---------------------------------------------------------------------------
// Тест: Rule R1 — SSL sweep в discount + bullish_structure → LONG (base confidence)
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, long_signal_on_ssl_sweep_in_discount)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    // eq_position = 0.3 → discount
    auto features           = make_features(0.3);
    auto structure          = bullish_state();
    std::vector<Zone> zones;
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0)};
    const std::string session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::TrendUp, structure,
                        zones, active, swept, session, 12345LL, cfg};
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_EQ(sig->action,     Action::Long);
    EXPECT_EQ(sig->setup_kind, SetupKind::Sweep);
    EXPECT_NEAR(sig->confidence, 0.35, 1e-9);  // base, mBOS/FVG опциональны
    EXPECT_EQ(sig->strategy_id, "sweep_reversal");
    EXPECT_EQ(sig->generated_at_ms, 12345LL);
    // Самопроверка 4: rationale содержит "Rule R1"
    EXPECT_NE(sig->rationale.find("Rule R1"), std::string::npos);
}

// ---------------------------------------------------------------------------
// Тест: Rule R1 — SSL в premium (eq_pos = 0.7) → nullopt (не discount)
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, nullopt_when_ssl_sweep_in_premium)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    auto features           = make_features(0.7);  // premium
    auto structure          = bullish_state();
    std::vector<Zone> zones;
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0)};
    const std::string session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::TrendUp, structure,
                        zones, active, swept, session, 0LL, cfg};
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

// ---------------------------------------------------------------------------
// Тест: Rule R2 — BSL sweep в premium + bearish_structure → SHORT
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, short_signal_on_bsl_sweep_in_premium)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    // eq_position = 0.75 → premium
    auto features           = make_features(0.75);
    auto structure          = bearish_state();
    std::vector<Zone> zones;
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_bsl_level(120.0)};
    const std::string session = "NYO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::TrendDown, structure,
                        zones, active, swept, session, 99999LL, cfg};
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_EQ(sig->action,     Action::Short);
    EXPECT_EQ(sig->setup_kind, SetupKind::Sweep);
    EXPECT_NEAR(sig->confidence, 0.35, 1e-9);
    // Самопроверка 4: rationale содержит "Rule R2"
    EXPECT_NE(sig->rationale.find("Rule R2"), std::string::npos);
}

// ---------------------------------------------------------------------------
// Тест: нет сигнала при neutral structure (R1 и R2 не выполнены)
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, nullopt_when_neutral_structure)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    auto features           = make_features(0.3);
    auto structure          = neutral_state();
    std::vector<Zone> zones;
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0)};
    const std::string session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::Range, structure,
                        zones, active, swept, session, 0LL, cfg};
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

// ---------------------------------------------------------------------------
// Тест: confidence += 0.15 за FVG подтверждение
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, confidence_increases_with_fvg_confirmation)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    auto features           = make_features(0.3);
    auto structure          = bullish_state();
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0)};
    const std::string session = "LO";

    // Без FVG → confidence = 0.35
    {
        std::vector<Zone> no_zones;
        SweepReversalStrategy s;
        StrategyContext ctx{store, features, Regime::TrendUp, structure,
                            no_zones, active, swept, session, 0LL, cfg};
        const auto sig = s.evaluate(ctx);
        ASSERT_TRUE(sig.has_value());
        EXPECT_NEAR(sig->confidence, 0.35, 1e-9);
    }

    // С FVG_Bull → confidence = 0.5
    {
        std::vector<Zone> zones_fvg = {make_bull_fvg_zone()};
        SweepReversalStrategy s;
        StrategyContext ctx{store, features, Regime::TrendUp, structure,
                            zones_fvg, active, swept, session, 0LL, cfg};
        const auto sig = s.evaluate(ctx);
        ASSERT_TRUE(sig.has_value());
        EXPECT_NEAR(sig->confidence, 0.5, 1e-9);
    }
}

// ---------------------------------------------------------------------------
// Тест: LoE больше не меняет confidence sweep-сигнала
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, confidence_ignores_loe_pass)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    // loe_pass = true
    auto features           = make_features(0.3, /*loe_pass=*/true);
    auto structure          = bullish_state();
    std::vector<Zone> zones;
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0)};
    const std::string session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::TrendUp, structure,
                        zones, active, swept, session, 0LL, cfg};
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_NEAR(sig->confidence, 0.35, 1e-9);
}

// ---------------------------------------------------------------------------
// Тест: confidence += 0.2 за mBOS и += 0.15 за FVG
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, confidence_increases_with_mbos_and_fvg)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    auto features           = make_features(0.3, /*loe_pass=*/true, 100.0,
                                            /*hidden_bull=*/true);
    auto structure          = bullish_state();
    std::vector<Zone> zones = {make_bull_fvg_zone()};
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0), make_ssl_level(88.0)};
    const std::string session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::TrendUp, structure,
                        zones, active, swept, session, 0LL, cfg,
                        StructureEventType::mBOS_Up};
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_NEAR(sig->confidence, 0.7, 1e-9);
    EXPECT_NE(sig->rationale.find("[mBOS_Up]"), std::string::npos);
    EXPECT_NE(sig->rationale.find("[FVG_Bull]"), std::string::npos);
}

// ---------------------------------------------------------------------------
// Тест: Rule R11 — уровень с малой глубиной прокола игнорируется
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, nullopt_when_sweep_depth_below_atr_mult)
{
    Config cfg              = make_test_config();
    cfg.minor_sweep_atr_mult = 0.2;
    CandleStore store(cfg);
    auto features           = make_features(0.3);
    auto structure          = bullish_state();
    std::vector<Zone> zones;
    // depth_atr = 0.1 < minor_sweep_atr_mult (0.2) → уровень не проходит R11
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0, "5m", true, /*depth=*/0.1)};
    const std::string session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::TrendUp, structure,
                        zones, active, swept, session, 0LL, cfg};
    EXPECT_FALSE(s.evaluate(ctx).has_value());
}

// ---------------------------------------------------------------------------
// Тест: Rule R2 + FVG_Bear → confidence = 0.6
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, short_confidence_increases_with_bear_fvg)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    auto features           = make_features(0.75);  // premium
    auto structure          = bearish_state();
    std::vector<Zone> zones_fvg = {make_bear_fvg_zone()};
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_bsl_level(120.0)};
    const std::string session = "NYO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::TrendDown, structure,
                        zones_fvg, active, swept, session, 0LL, cfg};
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    EXPECT_EQ(sig->action, Action::Short);
    EXPECT_NEAR(sig->confidence, 0.5, 1e-9);  // base 0.35 + 0.15 FVG_Bear
}

// ---------------------------------------------------------------------------
// Тест: contributing_events содержит снятый SSL
// ---------------------------------------------------------------------------

TEST(SweepReversalStrategy, contributing_events_contains_swept_ssl)
{
    Config cfg              = make_test_config();
    CandleStore store(cfg);
    auto features           = make_features(0.3);
    auto structure          = bullish_state();
    std::vector<Zone> zones;
    std::vector<LiquidityLevel> active;
    std::vector<LiquidityLevel> swept = {make_ssl_level(90.0)};
    const std::string session = "LO";

    SweepReversalStrategy s;
    StrategyContext ctx{store, features, Regime::TrendUp, structure,
                        zones, active, swept, session, 0LL, cfg};
    const auto sig = s.evaluate(ctx);

    ASSERT_TRUE(sig.has_value());
    ASSERT_EQ(sig->contributing_events.size(), 1u);
    EXPECT_NE(sig->contributing_events[0].find("SSL@"), std::string::npos);
}
