#pragma once

#include "../config/Config.h"
#include "../domain/Types.h"

#include <string>
#include <vector>

// Iterates a JSON candle fixture through the full pipeline and collects
// Recommendations for testing and off-line analysis.
//
// Pipeline order (per candle):
//   CandleStore → SwingDetector → StructureEngine + LiquidityMap →
//   FvgDetector → FeatureEngine → RegimeDetector →
//   Strategies → PolicyAggregator → RiskQualityGates → output JSONL
class ReplayDriver {
public:
    explicit ReplayDriver(const Config& config);

    // Load candles from JSON file and run the full pipeline.
    // Writes output to artifacts/replay_{unix_ts}.jsonl.
    // Keeps all recommendations in memory for testing (last_recommendations()).
    void run(const std::string& candles_file);

    // Recommendations produced in the last run (one per entry-TF candle after
    // the store has at least 1 candle pushed).
    [[nodiscard]] const std::vector<Recommendation>& last_recommendations() const;

    /// Serialize one Recommendation to a JSON string line (JSONL).
    [[nodiscard]] static std::string rec_to_jsonl(const Recommendation& rec);

private:
    const Config&             cfg_;
    std::vector<Recommendation> last_recs_;

    // JSON candle loading
    [[nodiscard]] std::vector<Candle> load_candles(const std::string& path) const;

    // Helpers for TF role lookup
    [[nodiscard]] std::string entry_tf()     const;
    [[nodiscard]] std::string context_tf()   const;
    [[nodiscard]] std::string direction_tf() const;

    // Output path: artifacts/replay_{unix_ts}.jsonl
    [[nodiscard]] static std::string make_output_path();
};
