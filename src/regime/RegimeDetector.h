#pragma once
// Реализует: Rules R8 (quality-forced flat prerequisite), R16 (Wyckoff context MVP), R27 (warmup)

#include "config/Config.h"
#include "domain/Types.h"
#include "detection/StructureEngine.h"

#include <string>

class RegimeDetector {
public:
    explicit RegimeDetector(const Config& config);

    // Классифицировать текущий рыночный режим по приоритетам:
    //   0. Regime::Warmup      — !features.is_warmed_up (Rule R27)
    //   1. Regime::LowLiq      — spread_proxy < min_spread_proxy (Rule R8)
    //   2. Regime::HighVol     — vol_ratio > max_vol_ratio (Rule R8)
    //   3. Regime::TrendUp     — bullish_structure (структура направления)
    //   4. Regime::TrendDown   — bearish_structure
    //   5. Regime::WyckoffAccumulation — range + ниже-среднего объём (Rule R16 MVP)
    //   6. Regime::Range       — по умолчанию
    Regime classify(const FeatureSnapshot&                  features,
                    const StructureEngine::StructureState&  structure,
                    const std::string&                      direction_tf) const;

private:
    const Config& cfg_;

    // vol_ratio == 1.0 означает средний объём по определению;
    // ниже среднего → признак боковика с накоплением/распределением (R16 MVP)
    static constexpr double kAvgVolRatio = 1.0;
};
