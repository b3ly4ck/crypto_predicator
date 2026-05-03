// Реализует: Rules R8 (quality-forced flat prerequisite), R16 (Wyckoff context MVP), R27 (warmup)

#include "RegimeDetector.h"

RegimeDetector::RegimeDetector(const Config& config) : cfg_(config) {}

Regime RegimeDetector::classify(
        const FeatureSnapshot&                 features,
        const StructureEngine::StructureState& structure,
        [[maybe_unused]] const std::string&    direction_tf) const {

    // Priority 0 — Rule R27: warmup until enough bars collected
    if (!features.is_warmed_up) {
        return Regime::Warmup;
    }

    // Priority 1 — Rule R8: low liquidity (spread too tight)
    if (features.spread_proxy < cfg_.min_spread_proxy) {
        return Regime::LowLiq;
    }

    // Priority 2 — Rule R8: high volatility overrides directional signals
    if (features.vol_ratio > cfg_.max_vol_ratio) {
        return Regime::HighVol;
    }

    // Priority 3 — bullish market structure (HH-HL pattern confirmed)
    if (structure.bullish_structure) {
        return Regime::TrendUp;
    }

    // Priority 4 — bearish market structure (LL-LH pattern confirmed)
    if (structure.bearish_structure) {
        return Regime::TrendDown;
    }

    // Priority 5 — Rule R16 MVP: range + below-average volume
    // Simplified Wyckoff context: no trend structure + vol below average
    // Full Wyckoff state-machine (phases A-E) is deferred to Phase 7 backlog.
    if (features.vol_ratio < kAvgVolRatio) {
        return Regime::WyckoffAccumulation;
    }

    // Default — sideways range
    return Regime::Range;
}
