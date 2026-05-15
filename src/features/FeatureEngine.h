#pragma once
// Реализует: Rules R6 (LoE bars), R25 (LoE energy), R15 (divergence modifier)

#include "config/Config.h"
#include "detection/StructureEngine.h"
#include "domain/Types.h"
#include "store/CandleStore.h"
#include "session/SessionEngine.h"

#include <string>
#include <vector>

class FeatureEngine {
public:
    explicit FeatureEngine(const Config& config);

    // Вычислить FeatureSnapshot по последним свечам из CandleStore (Rule R6, R25, R15).
    FeatureSnapshot compute(const CandleStore&   store,
                            const std::string&   entry_tf,
                            const SessionEngine& session,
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
    static constexpr int kRsiPeriod          = 14;
    static constexpr int kVolWindow          = 20;
    static constexpr int kDivergenceLookback = 20;
    // EQ midpoint — mathematical constant, not a trading parameter
    static constexpr double kEquilibrium     = 0.5;
    // RSI neutral value used when not enough data
    static constexpr double kRsiNeutral      = 50.0;

    double compute_atr(const std::vector<Candle>& candles, int period) const;
    double compute_rsi(const std::vector<Candle>& candles, int period) const;

    // Compute per-candle RSI series using Wilder's method.
    // STL: uses std::deque as internal rolling window.
    std::vector<double> compute_rsi_series(const std::vector<Candle>& candles,
                                           int period) const;

    // Rule R6 / R25: count phases and compute energy (Σ high-low per phase)
    int count_impulse_bars(const std::vector<Candle>& candles) const;
    int count_correction_bars(const std::vector<Candle>& candles) const;
    void compute_loe_metrics(const std::vector<Candle>& candles,
                             FeatureSnapshot& snap) const;

    // Rule R15: divergence as confidence modifier (never a standalone trigger)
    bool detect_hidden_divergence_bull(const std::vector<Candle>& candles,
                                       double rsi) const;
    bool detect_hidden_divergence_bear(const std::vector<Candle>& candles,
                                       double rsi) const;
    bool detect_classic_divergence_bull(const std::vector<Candle>& candles,
                                        double rsi) const;
    bool detect_classic_divergence_bear(const std::vector<Candle>& candles,
                                        double rsi) const;

    // Determine effective LoE mode for entry_tf (loe_mode_by_role > global loe_mode)
    std::string effective_loe_mode(const std::string& entry_tf) const;

    static SessionTag session_tag_from_string(const std::string& s);

    void compute_pa_and_context(const std::vector<Candle>& candles,
                                FeatureSnapshot&         snap) const;
};
