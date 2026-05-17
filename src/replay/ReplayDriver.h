#pragma once

#include "../config/Config.h"
#include "../domain/Types.h"

#include <string>
#include <vector>

// Iterates a JSON candle fixture through the full pipeline and collects
// Recommendations for testing and off-line analysis.
//
class ReplayDriver {
public:
    explicit ReplayDriver(const Config& config);

    void run(const std::string& candles_file);

    [[nodiscard]] const std::vector<Recommendation>& last_recommendations() const;

private:
    const Config&             cfg_;
    std::vector<Recommendation> last_recs_;

    [[nodiscard]] std::vector<Candle> load_candles(const std::string& path) const;

    [[nodiscard]] std::string entry_tf()     const;
    [[nodiscard]] std::string context_tf()   const;
    [[nodiscard]] std::string direction_tf() const;
};
