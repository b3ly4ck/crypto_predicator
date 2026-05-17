#pragma once
// Реализует: Rules R6 (LoE bars), R25 (LoE energy)

#include "config/Config.h"
#include "detection/StructureEngine.h"
#include "domain/Types.h"
#include "store/CandleStore.h"

#include <string>
#include <vector>

class FeatureEngine {
public:
    explicit FeatureEngine(const Config& config);

    // Вычислить FeatureSnapshot по последним свечам из CandleStore (Rule R6, R25, R15).
    FeatureSnapshot compute(const CandleStore&   store,
                            const std::string&   entry_tf,
                            const StructureEngine::StructureState*
                                direction_structure_for_pd = nullptr) const;

    // Rules R1-R5: HTF bias comes from the context timeframe structure.
    static HtfBias htf_bias_from_structure(
        const StructureEngine::StructureState& structure);

private:
    const Config& cfg_;

    // Number of most recent candles used for feature computation
    static constexpr int kMaxLookback        = 100;
    static constexpr int kAtrPeriod          = 14;
    static constexpr int kVolWindow          = 20;

    double compute_atr(const std::vector<Candle>& candles, int period) const;

    // Rule R6 / R25: count phases and compute energy (Σ high-low per phase)
    int count_impulse_bars(const std::vector<Candle>& candles) const;
    int count_correction_bars(const std::vector<Candle>& candles) const;
    void compute_loe_metrics(const std::vector<Candle>& candles,
                             FeatureSnapshot& snap) const;

    // Determine effective LoE mode for entry_tf (loe_mode_by_role > global loe_mode)
    std::string effective_loe_mode(const std::string& entry_tf) const;

};
