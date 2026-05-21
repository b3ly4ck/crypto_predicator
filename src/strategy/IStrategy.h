#pragma once







#include "config/Config.h"
#include "detection/StructureEngine.h"
#include "domain/Types.h"
#include "store/CandleStore.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct StrategyContext {
    const CandleStore&                     store;
    const FeatureSnapshot&                 features;
    const Regime                           regime;
    
    const StructureEngine::StructureState& structure;
    
    const std::vector<LiquidityLevel>&     liquidity_levels;
    
    const std::vector<LiquidityLevel>&     swept_levels;
    const std::string&                     session_tag;
    int64_t                                current_time_ms;
    const Config&                          config;
    
    
    std::optional<StructureEventType>      entry_structure_trigger = std::nullopt;
};

class IStrategy {
public:
    virtual ~IStrategy() = default;

    
    virtual std::string id() const = 0;

    
    
    virtual std::optional<StrategySignal> evaluate(const StrategyContext& ctx) const = 0;
};
