#include <gtest/gtest.h>

#include "regime/RegimeDetector.h"
#include "detection/StructureEngine.h"
#include "config/Config.h"
#include "domain/Types.h"

namespace {

Config make_cfg() {
    Config cfg;
    cfg.max_vol_ratio    = 3.0;
    cfg.min_spread_proxy = 0.0001;
    return cfg;
}

// Snapshot that looks like a normal warmed-up, calm market
FeatureSnapshot normal_snap() {
    FeatureSnapshot f{};
    f.is_warmed_up  = true;
    f.vol_ratio     = 1.0;   // average volume
    f.spread_proxy  = 0.001; // normal spread
    f.atr_14        = 10.0;
    f.eq_position   = 0.5;
    f.session_tag   = SessionTag::OffSession;
    return f;
}

// State with no structure labels
StructureEngine::StructureState flat_state() {
    return {}; // bullish_structure=false, bearish_structure=false
}

StructureEngine::StructureState bullish_state() {
    StructureEngine::StructureState s{};
    s.bullish_structure = true;
    return s;
}

StructureEngine::StructureState bearish_state() {
    StructureEngine::StructureState s{};
    s.bearish_structure = true;
    return s;
}

} // namespace

// ── Rule R27 (priority 0) ──────────────────────────────────────────────────

TEST(RegimeDetector, forced_warmup_when_store_not_ready) {
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    auto snap = normal_snap();
    snap.is_warmed_up = false;  // warmup not complete

    EXPECT_EQ(rd.classify(snap, bullish_state(), "1H"), Regime::Warmup);
}

// Warmup overrides everything — even HighVol
TEST(RegimeDetector, warmup_overrides_high_vol) {
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    auto snap         = normal_snap();
    snap.is_warmed_up = false;
    snap.vol_ratio    = 99.0; // would be HighVol if warmed up

    EXPECT_EQ(rd.classify(snap, flat_state(), "1H"), Regime::Warmup);
}

// ── Rule R8 (priority 1–2) ─────────────────────────────────────────────────

TEST(RegimeDetector, low_liq_when_spread_below_min) {
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    auto snap          = normal_snap();
    snap.spread_proxy  = cfg.min_spread_proxy * 0.5; // below threshold

    EXPECT_EQ(rd.classify(snap, flat_state(), "1H"), Regime::LowLiq);
}

// LowLiq has priority over HighVol
TEST(RegimeDetector, low_liq_overrides_high_vol) {
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    auto snap         = normal_snap();
    snap.spread_proxy = cfg.min_spread_proxy * 0.5;
    snap.vol_ratio    = cfg.max_vol_ratio + 1.0; // also high vol

    EXPECT_EQ(rd.classify(snap, flat_state(), "1H"), Regime::LowLiq);
}

TEST(RegimeDetector, high_vol_overrides_trend) {
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    auto snap      = normal_snap();
    snap.vol_ratio = cfg.max_vol_ratio + 0.1; // just above threshold

    // bullish_structure is true, but HighVol has higher priority
    EXPECT_EQ(rd.classify(snap, bullish_state(), "1H"), Regime::HighVol);
}

TEST(RegimeDetector, high_vol_at_exact_threshold_is_not_triggered) {
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    auto snap      = normal_snap();
    snap.vol_ratio = cfg.max_vol_ratio; // exactly at threshold → NOT high vol

    EXPECT_NE(rd.classify(snap, flat_state(), "1H"), Regime::HighVol);
}

// ── Structure (priority 3–4) ────────────────────────────────────────────────

TEST(RegimeDetector, bullish_structure_gives_trend_up) {
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    EXPECT_EQ(rd.classify(normal_snap(), bullish_state(), "1H"), Regime::TrendUp);
}

TEST(RegimeDetector, bearish_structure_gives_trend_down) {
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    EXPECT_EQ(rd.classify(normal_snap(), bearish_state(), "1H"), Regime::TrendDown);
}

// ── Rule R16 MVP (priority 5) ─────────────────────────────────────────────

TEST(RegimeDetector, wyckoff_accumulation_on_low_vol_range) {
    // No structure + vol_ratio < 1.0 (below average) → WyckoffAccumulation
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    auto snap      = normal_snap();
    snap.vol_ratio = 0.6; // below average

    EXPECT_EQ(rd.classify(snap, flat_state(), "1H"), Regime::WyckoffAccumulation);
}

// WyckoffAccumulation is suppressed when there IS a trend structure
TEST(RegimeDetector, wyckoff_suppressed_when_bullish_structure) {
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    auto snap      = normal_snap();
    snap.vol_ratio = 0.6;

    EXPECT_EQ(rd.classify(snap, bullish_state(), "1H"), Regime::TrendUp);
}

// ── Default range (priority 6) ────────────────────────────────────────────

TEST(RegimeDetector, range_when_no_special_condition) {
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    auto snap      = normal_snap();
    snap.vol_ratio = 1.5; // above average but not high-vol

    EXPECT_EQ(rd.classify(snap, flat_state(), "1H"), Regime::Range);
}

// At exactly vol_ratio == 1.0, check boundary: kAvgVolRatio = 1.0
// vol_ratio < 1.0 → Wyckoff; vol_ratio >= 1.0 → Range
TEST(RegimeDetector, boundary_vol_ratio_one_gives_range) {
    const Config cfg = make_cfg();
    RegimeDetector rd(cfg);

    auto snap      = normal_snap();
    snap.vol_ratio = 1.0; // exactly average → Range, not Wyckoff

    EXPECT_EQ(rd.classify(snap, flat_state(), "1H"), Regime::Range);
}
