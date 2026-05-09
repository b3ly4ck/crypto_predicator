#pragma once

// Реализует Rule R3: trend continuation через HH-HL / LL-LH,
// коррекцию к last_hl/last_lh и локальный entry mBOS.

#include "IStrategy.h"

class TrendContinuationStrategy final : public IStrategy {
public:
    std::string id() const override { return "trend_continuation"; }

    std::optional<StrategySignal> evaluate(const StrategyContext& ctx) const override;

private:
    static bool is_blocked_regime(Regime regime);
    static bool is_enabled(const Config& config);
    static std::string entry_tf(const Config& config);

    static bool has_entry_trigger(const StrategyContext& ctx, StructureEventType type);
    static bool correction_touched_level(const Candle& candle,
                                         double        level,
                                         double        atr,
                                         bool          long_side);
    static bool has_fvg_in_level_zone(const std::vector<Zone>& zones,
                                      ZoneType                 type,
                                      double                   level,
                                      double                   atr);
    static double compute_confidence(int confirmations);
};
