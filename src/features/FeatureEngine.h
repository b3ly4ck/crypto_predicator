#pragma once


#include "config/Config.h"
#include "detection/StructureEngine.h"
#include "domain/Types.h"
#include "store/CandleStore.h"

#include <string>
#include <vector>

class FeatureEngine {
public:
    explicit FeatureEngine(const Config& config);

    
    FeatureSnapshot compute(const CandleStore&   store,
                            const std::string&   entry_tf,
                            const StructureEngine::StructureState*
                                direction_structure_for_pd = nullptr) const;

    
    static HtfBias htf_bias_from_structure(
        const StructureEngine::StructureState& structure);

private:
    const Config& cfg_;

    
    static constexpr int kMaxLookback        = 100;
    static constexpr int kAtrPeriod          = 14;
    static constexpr int kVolWindow          = 20;

    double compute_atr(const std::vector<Candle>& candles, int period) const;

    
    int count_impulse_bars(const std::vector<Candle>& candles) const;
    int count_correction_bars(const std::vector<Candle>& candles) const;
    void compute_loe_metrics(const std::vector<Candle>& candles,
                             FeatureSnapshot& snap) const;

    
    std::string effective_loe_mode(const std::string& entry_tf) const;

};
