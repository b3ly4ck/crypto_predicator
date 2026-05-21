#pragma once










#include "config/Config.h"
#include "domain/Types.h"

#include <cstdint>
#include <string>
#include <vector>

class PolicyAggregator {
public:
    explicit PolicyAggregator(const Config& config);

    
    static int64_t tf_duration_ms(const std::string& tf);

    Recommendation aggregate(
        const std::vector<StrategySignal>& signals,
        const FeatureSnapshot&             features,
        Regime                             regime,
        const Recommendation&              last_recommendation,
        int64_t                            current_time_ms);

private:
    const Config& cfg_;

    
    
    bool should_flip(const Recommendation& last,
                     Action                new_action,
                     double                new_confidence) const;

    
    int64_t compute_ttl(const StrategySignal& signal, int64_t current_time_ms) const;

    
    const StrategySignal& resolve_best(const std::vector<StrategySignal>& signals,
                                       int64_t                            current_time_ms) const;

    
    static std::string context_alignment(Action action, HtfBias htf_bias);

    static double alignment_confidence_mult(Action action, HtfBias htf_bias);

    
    static std::string pattern_id_str(const StrategySignal& sig);

    
    Recommendation make_forced_flat(std::vector<std::string> quality_flags,
                                    const std::string&       rationale,
                                    const FeatureSnapshot&   features,
                                    Regime                   regime,
                                    int64_t                  current_time_ms,
                                    int64_t                  ttl_ms) const;
};