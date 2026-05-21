

#include "RegimeDetector.h"

RegimeDetector::RegimeDetector(const Config& config) : cfg_(config) {}

Regime RegimeDetector::classify(
        const FeatureSnapshot&                 features,
        const StructureEngine::StructureState& structure,
        [[maybe_unused]] const std::string&    direction_tf) const {

    
    if (!features.is_warmed_up) {
        return Regime::Warmup;
    }

    
    if (features.spread_proxy < cfg_.min_spread_proxy) {
        return Regime::LowLiq;
    }

    
    if (features.vol_ratio > cfg_.max_vol_ratio) {
        return Regime::HighVol;
    }

    
    if (structure.bullish_structure) {
        return Regime::TrendUp;
    }

    
    if (structure.bearish_structure) {
        return Regime::TrendDown;
    }

    
    
    
    if (features.vol_ratio < kAvgVolRatio) {
        return Regime::WyckoffAccumulation;
    }

    
    return Regime::Range;
}
