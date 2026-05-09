#pragma once

// Реализует Rule R4/R23: возврат цены в FVG по направлению HTF bias.

#include "IStrategy.h"

class FvgRebalanceStrategy final : public IStrategy {
public:
    std::string id() const override { return "fvg_rebalance"; }

    std::optional<StrategySignal> evaluate(const StrategyContext& ctx) const override;

private:
    struct FvgTouch {
        Zone   zone;
        double fill_pct = 0.0;
        double touch_price = 0.0;
        double confidence = 0.0;
    };

    static bool is_blocked_regime(Regime regime);
    static bool is_enabled(const Config& config);
    static std::string entry_tf(const Config& config);

    static std::optional<FvgTouch> best_touched_fvg(const std::vector<Zone>& zones,
                                                    const Candle&            current,
                                                    ZoneType                 type,
                                                    const Config&            config);
    static std::optional<FvgTouch> touch_fvg(const Zone&   zone,
                                             const Candle& current,
                                             const Config& config);
    static double confidence_weight(double fill_pct, const Config& config);
};
