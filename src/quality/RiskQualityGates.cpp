#include "RiskQualityGates.h"

namespace {

// Rule R6: confidence reduction factor when LoE fails and loe_action_on_fail == "reduce"
constexpr double kLoEReduceFactor = 0.85;

// Rule R21: the boredom burst window reuses the same window as R20
inline bool is_long_or_short(Action a) {
    return a == Action::Long || a == Action::Short;
}

inline void strip_risk_levels_unless_directional(Recommendation& r)
{
    if (!is_long_or_short(r.action)) {
        r.stop_loss.reset();
        r.take_profit_1.reset();
        r.take_profit_2.reset();
    }
}

}  // namespace

// ────────────────────────────────────────────────────────────
// Ctor / event notification
// ────────────────────────────────────────────────────────────

RiskQualityGates::RiskQualityGates(const Config& config) : cfg_(config) {}

void RiskQualityGates::on_structure_event(int64_t time_ms) {
    last_structure_event_ms_ = time_ms;
}

Recommendation RiskQualityGates::apply(
    Recommendation         rec,
    const FeatureSnapshot& features,
    Regime                 regime,
    const UserState&       user_state,
    int64_t                current_time_ms)
{
    // ── R8: Data staleness ───────────────────────────────────────────────────
    if (features.data_staleness_ms > static_cast<int64_t>(cfg_.max_staleness_ms)) {
        rec.action = Action::Flat;
        rec.quality_flags.push_back("stale_data");
        strip_risk_levels_unless_directional(rec);
        return rec;
    }

    // ── R8: Excessive volatility (defense-in-depth, regime gate already in Policy) ──
    if (features.vol_ratio > cfg_.max_vol_ratio) {
        rec.action = Action::Flat;
        rec.quality_flags.push_back("high_vol");
        strip_risk_levels_unless_directional(rec);
        return rec;
    }

    // ── R8: Insufficient spread / liquidity proxy ────────────────────────────
    if (features.spread_proxy < cfg_.min_spread_proxy) {
        rec.action = Action::Flat;
        rec.quality_flags.push_back("low_spread");
        strip_risk_levels_unless_directional(rec);
        return rec;
    }

    // ── R6: LoE momentum quality gate ───────────────────────────────────────
    if (is_long_or_short(rec.action) && !features.loe_pass) {
        if (cfg_.loe_action_on_fail == "block") {
            rec.action = Action::Flat;
            rec.quality_flags.push_back("loe_fail");
            strip_risk_levels_unless_directional(rec);
            return rec;
        } else {
            // "reduce" mode: lower confidence without blocking
            rec.confidence *= kLoEReduceFactor;
            rec.quality_flags.push_back("loe_reduced");
        }
    }

    // ── R5: OTE / premium-discount gate (defense-in-depth) ───────────────────
    // Rule R5: LONG only in discount, SHORT only in premium
    // PolicyAggregator уже ослабляет R5 для FVG; здесь тот же контракт (double-check).
    const bool ote_applies = (rec.setup_kind != SetupKind::FVG);
    if (ote_applies && rec.action == Action::Long && features.in_premium) {
        rec.action = Action::Flat;
        rec.quality_flags.push_back("ote_gate");
        strip_risk_levels_unless_directional(rec);
        return rec;
    }
    if (ote_applies && rec.action == Action::Short && features.in_discount) {
        rec.action = Action::Flat;
        rec.quality_flags.push_back("ote_gate");
        strip_risk_levels_unless_directional(rec);
        return rec;
    }

    // ── R20: Boredom gate ────────────────────────────────────────────────────
    // If no structural event occurred within the window, hold FLAT
    if (is_long_or_short(rec.action) &&
        last_structure_event_ms_ != kNoEventSentinel) {
        const int64_t window_ms =
            static_cast<int64_t>(cfg_.no_structure_window_min) * 60'000LL;
        if ((current_time_ms - last_structure_event_ms_) > window_ms) {
            rec.action = Action::Flat;
            rec.quality_flags.push_back("no_structure");
            strip_risk_levels_unless_directional(rec);
            return rec;
        }
    }

    // ── R21: Overconfidence / signal burst gate ───────────────────────────────
    // Track consecutive non-FLAT recommendations within the no_structure window
    if (is_long_or_short(rec.action)) {
        const int64_t window_ms =
            static_cast<int64_t>(cfg_.no_structure_window_min) * 60'000LL;

        if (burst_window_start_ms_ == kNoEventSentinel ||
            (current_time_ms - burst_window_start_ms_) > window_ms) {
            // Start a new burst window
            burst_window_start_ms_ = current_time_ms;
            burst_count_           = 1;
        } else {
            ++burst_count_;
            if (burst_count_ >= cfg_.boredom_signal_burst_count) {
                rec.action = Action::Flat;
                rec.quality_flags.push_back("signal_burst");
                // Reset so next window can start fresh
                burst_window_start_ms_ = kNoEventSentinel;
                burst_count_           = 0;
                strip_risk_levels_unless_directional(rec);
                return rec;
            }
        }
    }

    // ── R17: Trading plan gate ───────────────────────────────────────────────
    // Applies only to LONG/SHORT; FLAT always passes
    if (is_long_or_short(rec.action)) {
        bool plan_ok = !rec.rationale.empty() &&
                       !rec.invalidation.empty() &&
                       regime != Regime::Unknown;

        // If config requires being in a killzone and we are not → plan incomplete
        if (cfg_.outside_kz_mode == "flat" && !features.in_killzone) {
            plan_ok = false;
        }

        if (!plan_ok) {
            rec.action = Action::Flat;
            rec.quality_flags.push_back("plan_incomplete");
            strip_risk_levels_unless_directional(rec);
            return rec;
        }
    }

    // ── R19: User state — reduce_confidence ─────────────────────────────────
    if (user_state.override_action == "reduce_confidence" &&
        is_long_or_short(rec.action)) {
        rec.confidence *= cfg_.user_state_confidence_mult;
        rec.quality_flags.push_back("user_reduce_confidence");
    }

    // ── R19: User state — force_flat (LAST, overrides everything) ───────────
    if (user_state.override_action == "force_flat") {
        rec.action = Action::Flat;
        rec.quality_flags.push_back("user_force_flat");
        strip_risk_levels_unless_directional(rec);
        return rec;
    }

    strip_risk_levels_unless_directional(rec);
    return rec;
}
