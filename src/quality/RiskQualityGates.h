#pragma once

#include "UserState.h"
#include "../config/Config.h"
#include "../domain/Types.h"

#include <cstdint>

//   R8  → R6 → R5 → R20 → R21 → R17 → R19(reduce) → R19(force_flat)
class RiskQualityGates {
public:
    explicit RiskQualityGates(const Config& config);

    // Notify that a structural event (BOS / mBOS / sweep) has occurred.
    // Resets the boredom window (Rule R20).
    void on_structure_event(int64_t time_ms);

    Recommendation apply(
        Recommendation         rec,
        const FeatureSnapshot& features,
        Regime                 regime,
        const UserState&       user_state,
        int64_t                current_time_ms
    );

private:
    const Config& cfg_;

    // Rule R20: last time a BOS/mBOS/sweep was observed
    int64_t last_structure_event_ms_ = kNoEventSentinel;

    // Rule R21: burst tracking
    int64_t burst_window_start_ms_ = kNoEventSentinel;
    int     burst_count_           = 0;

    static constexpr int64_t kNoEventSentinel = -1LL;
};
