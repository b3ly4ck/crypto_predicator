#pragma once












#include "IStrategy.h"

class SweepReversalStrategy final : public IStrategy {
public:
    std::string id() const override { return "sweep_reversal"; }

    std::optional<StrategySignal> evaluate(const StrategyContext& ctx) const override;

private:
    

    
    static bool is_ssl_type(LiquidityType t);
    
    static bool is_bsl_type(LiquidityType t);

    
    std::vector<LiquidityLevel> find_swept_ssl_discount(
        const std::vector<LiquidityLevel>& levels,
        const FeatureSnapshot&             features,
        const Config&                      config) const;

    
    std::vector<LiquidityLevel> find_swept_bsl_premium(
        const std::vector<LiquidityLevel>& levels,
        const FeatureSnapshot&             features,
        const Config&                      config) const;

    static bool has_entry_mbos(const StrategyContext& ctx, StructureEventType type);

    
    static double compute_confidence(bool has_mbos);
};
