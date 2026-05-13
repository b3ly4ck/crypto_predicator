// Реализует: Rules R1, R2, R11; Glossary: BSL, SSL, PDH/PDL, PMH/PWH/PML/PWL, EQH/EQL

#include "LiquidityMap.h"

#include <algorithm>
#include <cmath>

LiquidityMap::LiquidityMap(const Config& config) : cfg_(config) {}

void LiquidityMap::clear_tf(const std::string& tf) {
    levels_.erase(std::remove_if(levels_.begin(), levels_.end(),
                                 [&](const LiquidityLevel& l) { return l.timeframe == tf; }),
                  levels_.end());
}

void LiquidityMap::add_level(LiquidityLevel level) {
    levels_.push_back(std::move(level));
}

std::vector<LiquidityLevel> LiquidityMap::get_levels(LiquidityType       type,
                                                     const std::string& tf) const {
    std::vector<LiquidityLevel> out;
    for (const auto& lv : levels_) {
        if (lv.type == type && lv.timeframe == tf) out.push_back(lv);
    }
    return out;
}

std::vector<LiquidityLevel> LiquidityMap::get_active_levels(const std::string& tf) const {
    std::vector<LiquidityLevel> out;
    for (const auto& lv : levels_) {
        if (!lv.swept && lv.timeframe == tf) out.push_back(lv);
    }
    return out;
}

std::vector<LiquidityLevel> LiquidityMap::get_swept_levels(const std::string& tf) const {
    std::vector<LiquidityLevel> out;
    for (const auto& lv : levels_) {
        if (lv.swept && lv.timeframe == tf) out.push_back(lv);
    }
    return out;
}

bool LiquidityMap::is_high_side_pool(LiquidityType t) {
    switch (t) {
    case LiquidityType::BSL:
    case LiquidityType::EQH:
    case LiquidityType::PDH:
    case LiquidityType::PWH:
    case LiquidityType::PMH:
        return true;
    default:
        return false;
    }
}

std::optional<double> LiquidityMap::penetration_depth_atr(LiquidityType type,
                                                          double        level_price,
                                                          double        sweep_price,
                                                          double        atr_14) {
    if (!(atr_14 > 0.0) || !std::isfinite(atr_14) || !std::isfinite(level_price) ||
        !std::isfinite(sweep_price)) {
        return std::nullopt;
    }

    if (is_high_side_pool(type)) {
        if (sweep_price < level_price) return std::nullopt;
        return (sweep_price - level_price) / atr_14;
    }
    // SSL, EQL, PDL, PWL, PML — ликвидность ниже экстремума (Rule R1, glossary SSL)
    if (sweep_price > level_price) return std::nullopt;
    return (level_price - sweep_price) / atr_14;
}

std::vector<LiquiditySweepDetected> LiquidityMap::try_mark_sweeps(double              sweep_price,
                                                                  double              atr_14,
                                                                  const std::string& tf,
                                                                  [[maybe_unused]] int64_t time_ms,
                                                                  bool closed_back) {
    std::vector<LiquiditySweepDetected> out;
    const double min_depth_atr = cfg_.minor_sweep_atr_mult;

    for (auto& lv : levels_) {
        if (lv.timeframe != tf || lv.swept) continue;

        const auto depth_atr =
            penetration_depth_atr(lv.type, lv.price, sweep_price, atr_14);
        if (!depth_atr.has_value()) continue;
        if (*depth_atr < min_depth_atr) continue;

        lv.swept           = true;
        lv.sweep_depth_atr = *depth_atr;

        LiquiditySweepDetected ev{};
        ev.level           = lv;
        ev.sweep_depth_atr = *depth_atr;
        ev.closed_back     = closed_back;
        ev.timeframe       = tf;
        out.push_back(ev);
    }
    return out;
}
