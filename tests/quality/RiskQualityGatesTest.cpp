#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "quality/RiskQualityGates.h"
#include "quality/UserState.h"

// ── Helpers ────────────────────────────────────────────────────────────────

namespace {

Config make_cfg() {
    Config cfg{};
    cfg.no_structure_window_min    = 20;
    cfg.boredom_signal_burst_count = 3;
    cfg.max_staleness_ms           = 60'000;
    cfg.max_vol_ratio              = 3.0;
    cfg.min_spread_proxy           = 0.0001;
    cfg.loe_action_on_fail         = "reduce";
    cfg.user_state_confidence_mult = 0.6;
    cfg.ote_range.low              = 0.62;
    cfg.ote_range.high             = 0.79;
    cfg.confidence_delta_for_flip  = 0.15;
    cfg.outside_kz_mode            = "reduce_confidence";  // not "flat" by default
    return cfg;
}

FeatureSnapshot make_features(double eq_pos     = 0.3,
                               bool   in_discount = true,
                               bool   in_premium  = false) {
    FeatureSnapshot f{};
    f.eq_position       = eq_pos;
    f.in_discount       = in_discount;
    f.in_premium        = in_premium;
    f.in_ote            = false;
    f.atr_14            = 100.0;
    f.vol_ratio         = 1.0;
    f.spread_proxy      = 0.001;
    f.loe_pass          = true;
    f.rsi_14            = 50.0;
    f.session_tag       = SessionTag::LondonOpen;
    f.in_killzone       = true;
    f.computed_at_ms    = 1'000'000LL;
    f.data_staleness_ms = 0;
    f.is_warmed_up      = true;
    return f;
}

Recommendation make_long_rec(double conf = 0.75) {
    Recommendation r{};
    r.action         = Action::Long;
    r.confidence     = conf;
    r.ttl_ms         = 999'999'999LL;
    r.rationale      = "Rule R1: SSL sweep in discount";
    r.invalidation   = "BOS down on 1H";
    r.regime         = Regime::TrendUp;
    r.session_tag    = SessionTag::LondonOpen;
    r.generated_at_ms = 0;
    return r;
}

Recommendation make_short_rec(double conf = 0.75) {
    Recommendation r = make_long_rec(conf);
    r.action = Action::Short;
    r.rationale  = "Rule R2: BSL sweep in premium";
    return r;
}

bool has_flag(const Recommendation& rec, const std::string& flag) {
    return std::find(rec.quality_flags.begin(),
                     rec.quality_flags.end(),
                     flag) != rec.quality_flags.end();
}

UserState no_override() { return {}; }

}  // namespace

// ── R8: Data staleness ─────────────────────────────────────────────────────

TEST(RiskQualityGates, r8_stale_data_forces_flat) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    auto f = make_features();
    f.data_staleness_ms = 90'000;  // > max_staleness_ms (60 000)

    const auto res = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "stale_data"));
}

TEST(RiskQualityGates, r8_high_vol_forces_flat) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    auto f = make_features();
    f.vol_ratio = 4.0;  // > max_vol_ratio (3.0)

    const auto res = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "high_vol"));
}

TEST(RiskQualityGates, r8_low_spread_forces_flat) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    auto f = make_features();
    f.spread_proxy = 0.00005;  // < min_spread_proxy (0.0001)

    const auto res = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "low_spread"));
}

// ── R6: LoE gate ───────────────────────────────────────────────────────────

TEST(RiskQualityGates, r6_loe_block_forces_flat) {
    Config cfg    = make_cfg();
    cfg.loe_action_on_fail = "block";
    RiskQualityGates gates(cfg);

    auto f = make_features();
    f.loe_pass = false;

    const auto res = gates.apply(make_long_rec(0.8), f, Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "loe_fail"));
}

TEST(RiskQualityGates, r6_loe_reduce_lowers_confidence) {
    Config cfg    = make_cfg();
    cfg.loe_action_on_fail = "reduce";
    RiskQualityGates gates(cfg);

    auto f = make_features();
    f.loe_pass = false;

    const auto res = gates.apply(make_long_rec(0.8), f, Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Long);  // not blocked
    EXPECT_LT(res.confidence, 0.8);
    EXPECT_TRUE(has_flag(res, "loe_reduced"));
}

TEST(RiskQualityGates, r6_loe_not_applied_when_pass) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    auto f = make_features();
    f.loe_pass = true;  // gate should not fire

    const auto res = gates.apply(make_long_rec(0.8), f, Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Long);
    EXPECT_DOUBLE_EQ(res.confidence, 0.8);
    EXPECT_FALSE(has_flag(res, "loe_reduced"));
    EXPECT_FALSE(has_flag(res, "loe_fail"));
}

// ── R5: OTE / premium-discount gate ───────────────────────────────────────

TEST(RiskQualityGates, r5_long_in_premium_blocked) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    // Price in premium → LONG should be blocked
    auto f = make_features(0.7, false, true);

    const auto res = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "ote_gate"));
}

TEST(RiskQualityGates, r5_short_in_discount_blocked) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    // Price in discount → SHORT should be blocked
    auto f = make_features(0.3, true, false);

    const auto res = gates.apply(make_short_rec(), f, Regime::TrendDown, no_override(), 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "ote_gate"));
}

TEST(RiskQualityGates, r5_long_in_discount_passes) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    auto f = make_features(0.3, true, false);

    const auto res = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Long);
    EXPECT_FALSE(has_flag(res, "ote_gate"));
}

TEST(RiskQualityGates, r5_fvg_long_skips_ote_in_premium) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    auto r = make_long_rec();
    r.setup_kind = SetupKind::FVG;

    auto f = make_features(0.7, false, true);

    const auto res = gates.apply(r, f, Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Long);
    EXPECT_FALSE(has_flag(res, "ote_gate"));
}

TEST(RiskQualityGates, r5_fvg_short_skips_ote_in_discount) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    auto r = make_short_rec();
    r.setup_kind = SetupKind::FVG;

    auto f = make_features(0.3, true, false);

    const auto res = gates.apply(r, f, Regime::TrendDown, no_override(), 0);

    EXPECT_EQ(res.action, Action::Short);
    EXPECT_FALSE(has_flag(res, "ote_gate"));
}

TEST(RiskQualityGates, boredom_gate_passes_within_extended_default_window) {
    Config cfg = make_cfg();
    cfg.no_structure_window_min = 120;
    RiskQualityGates gates(cfg);

    gates.on_structure_event(0);

    const int64_t current_time_ms = 90LL * 60'000LL;
    const auto res =
        gates.apply(make_long_rec(), make_features(), Regime::TrendUp, no_override(),
                    current_time_ms);

    EXPECT_EQ(res.action, Action::Long);
    EXPECT_FALSE(has_flag(res, "no_structure"));
}

// ── R20: Boredom gate ──────────────────────────────────────────────────────

TEST(RiskQualityGates, boredom_gate_rule_r20) {
    Config cfg = make_cfg();
    cfg.no_structure_window_min = 20;
    RiskQualityGates gates(cfg);

    // Simulate a structure event at t=0
    gates.on_structure_event(0);

    const auto f = make_features();

    // At t = 25 min — beyond the 20-min window → boredom gate fires
    const int64_t current_time_ms = 25LL * 60'000LL;
    const auto res = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), current_time_ms);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "no_structure"));
}

TEST(RiskQualityGates, boredom_gate_passes_within_window) {
    Config cfg = make_cfg();
    cfg.no_structure_window_min = 20;
    RiskQualityGates gates(cfg);

    // Structure event at t=0; current at t=10 min → within window
    gates.on_structure_event(0);

    const auto f = make_features();
    const int64_t current_time_ms = 10LL * 60'000LL;
    const auto res = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), current_time_ms);

    EXPECT_EQ(res.action, Action::Long);
    EXPECT_FALSE(has_flag(res, "no_structure"));
}

TEST(RiskQualityGates, boredom_gate_not_applied_before_first_event) {
    Config cfg = make_cfg();
    cfg.no_structure_window_min = 20;
    RiskQualityGates gates(cfg);

    // No structure event ever → sentinel active → gate should NOT fire
    const auto f = make_features();
    const int64_t current_time_ms = 999LL * 60'000LL;  // very far in future
    const auto res = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), current_time_ms);

    EXPECT_EQ(res.action, Action::Long);
    EXPECT_FALSE(has_flag(res, "no_structure"));
}

// ── R21: Signal burst / overconfidence gate ────────────────────────────────

TEST(RiskQualityGates, r21_signal_burst_forces_flat) {
    Config cfg = make_cfg();
    cfg.boredom_signal_burst_count = 3;
    cfg.no_structure_window_min    = 20;
    RiskQualityGates gates(cfg);

    const auto f = make_features();

    // 1st and 2nd signal pass
    const auto r1 = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), 1'000LL);
    EXPECT_EQ(r1.action, Action::Long);

    const auto r2 = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), 2'000LL);
    EXPECT_EQ(r2.action, Action::Long);

    // 3rd signal → burst threshold reached → FLAT
    const auto r3 = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), 3'000LL);
    EXPECT_EQ(r3.action, Action::Flat);
    EXPECT_TRUE(has_flag(r3, "signal_burst"));
}

TEST(RiskQualityGates, r21_burst_resets_after_window) {
    Config cfg = make_cfg();
    cfg.boredom_signal_burst_count = 3;
    cfg.no_structure_window_min    = 1;  // 1 minute window for speed
    RiskQualityGates gates(cfg);

    const auto f = make_features();

    // Two signals in first window
    gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), 0LL);
    gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), 10'000LL);

    // Jump past the window (> 1 min)
    const int64_t after_window = 90'000LL;  // 1.5 min
    const auto res = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), after_window);

    // New window started; burst_count = 1 < 3 → should pass
    EXPECT_EQ(res.action, Action::Long);
    EXPECT_FALSE(has_flag(res, "signal_burst"));
}

// ── R17: Plan gate ─────────────────────────────────────────────────────────

TEST(RiskQualityGates, r17_missing_rationale_forces_flat) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    auto rec = make_long_rec();
    rec.rationale = "";  // empty → plan incomplete

    const auto res = gates.apply(rec, make_features(), Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "plan_incomplete"));
}

TEST(RiskQualityGates, r17_missing_invalidation_forces_flat) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    auto rec = make_long_rec();
    rec.invalidation = "";

    const auto res = gates.apply(rec, make_features(), Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "plan_incomplete"));
}

TEST(RiskQualityGates, r17_unknown_regime_forces_flat) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    const auto res = gates.apply(make_long_rec(), make_features(), Regime::Unknown, no_override(), 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "plan_incomplete"));
}

TEST(RiskQualityGates, r17_outside_kz_forces_flat_when_mode_is_flat) {
    Config cfg             = make_cfg();
    cfg.outside_kz_mode    = "flat";
    RiskQualityGates gates(cfg);

    auto f       = make_features();
    f.in_killzone = false;

    const auto res = gates.apply(make_long_rec(), f, Regime::TrendUp, no_override(), 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "plan_incomplete"));
}

TEST(RiskQualityGates, r17_flat_recommendation_skips_plan_gate) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    Recommendation rec{};
    rec.action     = Action::Flat;
    rec.confidence = 0.0;

    // Even with empty rationale/invalidation and Unknown regime → FLAT is untouched
    const auto res = gates.apply(rec, make_features(), Regime::Unknown, no_override(), 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_FALSE(has_flag(res, "plan_incomplete"));
}

// ── R19: User state ────────────────────────────────────────────────────────

TEST(RiskQualityGates, force_flat_overrides_all_signals) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    // Even with a valid LONG recommendation and all gates passing
    UserState us;
    us.override_action = "force_flat";

    const auto res = gates.apply(make_long_rec(0.9), make_features(), Regime::TrendUp, us, 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "user_force_flat"));
}

TEST(RiskQualityGates, force_flat_is_applied_last) {
    // Verify force_flat fires even after reduce_confidence
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    UserState us;
    us.override_action = "force_flat";

    auto f    = make_features();
    f.loe_pass = false;  // would normally trigger loe_reduced, not loe_fail

    const auto res = gates.apply(make_long_rec(0.9), f, Regime::TrendUp, us, 0);

    EXPECT_EQ(res.action, Action::Flat);
    EXPECT_TRUE(has_flag(res, "user_force_flat"));
    // loe_reduced may also be present, but force_flat is the final action
}

TEST(RiskQualityGates, r19_reduce_confidence_multiplies) {
    Config cfg                     = make_cfg();
    cfg.user_state_confidence_mult = 0.6;
    RiskQualityGates gates(cfg);

    UserState us;
    us.override_action = "reduce_confidence";

    const auto res = gates.apply(make_long_rec(0.8), make_features(), Regime::TrendUp, us, 0);

    EXPECT_EQ(res.action, Action::Long);
    EXPECT_NEAR(res.confidence, 0.8 * 0.6, 1e-9);
    EXPECT_TRUE(has_flag(res, "user_reduce_confidence"));
}

TEST(RiskQualityGates, r19_no_override_leaves_recommendation_unchanged) {
    Config cfg = make_cfg();
    RiskQualityGates gates(cfg);

    UserState us;  // override_action == ""

    const auto res = gates.apply(make_long_rec(0.8), make_features(), Regime::TrendUp, us, 0);

    EXPECT_EQ(res.action, Action::Long);
    EXPECT_DOUBLE_EQ(res.confidence, 0.8);
    EXPECT_FALSE(has_flag(res, "user_reduce_confidence"));
    EXPECT_FALSE(has_flag(res, "user_force_flat"));
}

// ── Quality flags accumulation ─────────────────────────────────────────────

TEST(RiskQualityGates, multiple_non_fatal_flags_accumulate) {
    // LoE reduce (non-fatal) + reduce_confidence should both appear
    Config cfg                     = make_cfg();
    cfg.loe_action_on_fail         = "reduce";
    cfg.user_state_confidence_mult = 0.7;
    RiskQualityGates gates(cfg);

    auto f    = make_features();
    f.loe_pass = false;

    UserState us;
    us.override_action = "reduce_confidence";

    const auto res = gates.apply(make_long_rec(1.0), f, Regime::TrendUp, us, 0);

    EXPECT_EQ(res.action, Action::Long);
    EXPECT_TRUE(has_flag(res, "loe_reduced"));
    EXPECT_TRUE(has_flag(res, "user_reduce_confidence"));
    // Confidence is reduced twice
    EXPECT_LT(res.confidence, 1.0);
}
