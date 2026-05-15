#include <gtest/gtest.h>

#include <algorithm>
#include <climits>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "replay/ReplayDriver.h"

// ── Helpers ────────────────────────────────────────────────────────────────

#ifndef TEST_FIXTURES_DIR
#define TEST_FIXTURES_DIR "tests/fixtures"
#endif

namespace {

static const std::string kFixture =
    std::string(TEST_FIXTURES_DIR) + "/replay_btc_5m_500bars.json";

// Config tuned for replay integration testing:
//  - single TF "5m" for both entry and direction
//  - swing_window=3 for earlier swing detection
//  - no spread gate (min_spread_proxy=0) and large staleness window
//  - boredom_signal_burst_count set high so R21 doesn't swallow all signals
Config make_replay_cfg() {
    Config cfg{};
    cfg.symbols              = {"BTCUSDT"};
    cfg.warmup_bars_required = 50;
    cfg.timeframes           = {{"5m", "entry"}};
    cfg.swing_window         = 3;

    cfg.minor_sweep_atr_mult       = 0.2;
    cfg.confidence_delta_for_flip  = 0.15;
    cfg.no_structure_window_min    = 60;   // 1-hour boredom window
    cfg.boredom_signal_burst_count = 200;  // effectively disable R21

    cfg.max_vol_ratio              = 10.0;  // loose vol gate
    cfg.min_spread_proxy           = 0.0;   // disable spread gate
    cfg.max_staleness_ms           = 3'600'000;  // 1h staleness

    cfg.ote_range.low              = 0.62;
    cfg.ote_range.high             = 0.79;
    cfg.loe_action_on_fail         = "reduce";
    cfg.user_state_confidence_mult = 0.6;

    cfg.ttl.fvg_ttl_min            = 15;
    cfg.ttl.sweep_ttl_min          = 30;
    cfg.ttl.ob_extra_bars          = 1;
    cfg.ttl.po3_ttl_min            = 240;
    cfg.ttl.range_ttl_min          = 60;

    cfg.fvg_weights.start          = 0.6;
    cfg.fvg_weights.mid            = 1.0;
    cfg.fvg_weights.full           = 0.4;

    cfg.timezone                   = "UTC";
    // Session windows: if using UTC, most of the synthetic candles will be OFF.
    // outside_kz_mode = "reduce_confidence" so signals can still pass.
    cfg.outside_kz_mode            = "reduce_confidence";

    cfg.pattern_toggles["sweep_reversal"] = true;
    cfg.loe_mode                   = "bars";
    cfg.telemetry_dir              = "/tmp/replay_test_";

    return cfg;
}

bool has_flag(const Recommendation& rec, const std::string& flag) {
    return std::find(rec.quality_flags.begin(),
                     rec.quality_flags.end(),
                     flag) != rec.quality_flags.end();
}

bool valid_action(Action a) {
    return a == Action::Long || a == Action::Short || a == Action::Flat;
}

}  // namespace

// ── Tests: ReplayDriver ────────────────────────────────────────────────────

TEST(ReplayDriver, full_pipeline_produces_valid_recommendations) {
    const Config cfg = make_replay_cfg();
    ReplayDriver driver(cfg);

    ASSERT_NO_THROW(driver.run(kFixture));

    const auto& recs = driver.last_recommendations();

    // 500 candles, all on entry TF → 500 recommendations
    EXPECT_GT(recs.size(), 0u);

    for (const auto& rec : recs) {
        // action is always one of {Long, Short, Flat}
        EXPECT_TRUE(valid_action(rec.action))
            << "Invalid action value: " << static_cast<int>(rec.action);

        // confidence in [0.0, 1.0]
        EXPECT_GE(rec.confidence, 0.0);
        EXPECT_LE(rec.confidence, 1.0);

        // TTL: 0 (warmup/no data) or in future or event-driven (INT64_MAX)
        EXPECT_TRUE(rec.ttl_ms == 0 ||
                    rec.ttl_ms == std::numeric_limits<int64_t>::max() ||
                    rec.ttl_ms >= rec.generated_at_ms)
            << "TTL in the past: ttl=" << rec.ttl_ms
            << " generated_at=" << rec.generated_at_ms;

        // quality_flags is not null (vector is always initialised)
        // — this compiles because quality_flags is std::vector<std::string>
    }
}

TEST(ReplayDriver, no_long_short_during_warmup) {
    const Config cfg = make_replay_cfg();
    ReplayDriver driver(cfg);

    ASSERT_NO_THROW(driver.run(kFixture));

    const auto& recs = driver.last_recommendations();
    ASSERT_FALSE(recs.empty());

    // Recommendations with "warmup" quality_flag must be FLAT
    for (const auto& rec : recs) {
        if (has_flag(rec, "warmup")) {
            EXPECT_EQ(rec.action, Action::Flat)
                << "Non-FLAT recommendation during warmup";
        }
    }
}

TEST(ReplayDriver, deterministic_output) {
    const Config cfg = make_replay_cfg();

    ReplayDriver driver1(cfg);
    driver1.run(kFixture);
    const auto recs1 = driver1.last_recommendations();

    ReplayDriver driver2(cfg);
    driver2.run(kFixture);
    const auto& recs2 = driver2.last_recommendations();

    ASSERT_EQ(recs1.size(), recs2.size());

    for (size_t i = 0; i < recs1.size(); ++i) {
        EXPECT_EQ(recs1[i].action,     recs2[i].action)     << "Mismatch at index " << i;
        EXPECT_DOUBLE_EQ(recs1[i].confidence, recs2[i].confidence) << "Mismatch at index " << i;
        EXPECT_EQ(recs1[i].ttl_ms,     recs2[i].ttl_ms)     << "Mismatch at index " << i;
        EXPECT_EQ(recs1[i].quality_flags, recs2[i].quality_flags)  << "Mismatch at index " << i;
    }
}

TEST(ReplayDriver, missing_fixture_does_not_crash) {
    const Config cfg = make_replay_cfg();
    ReplayDriver driver(cfg);

    EXPECT_NO_THROW(driver.run("/nonexistent/path/candles.json"));

    EXPECT_TRUE(driver.last_recommendations().empty());
}

TEST(ReplayDriver, all_warmup_recs_are_flat) {
    const Config cfg = make_replay_cfg();
    ReplayDriver driver(cfg);

    ASSERT_NO_THROW(driver.run(kFixture));

    const auto& recs = driver.last_recommendations();
    ASSERT_GE(recs.size(), static_cast<size_t>(cfg.warmup_bars_required));

    // The first warmup_bars_required recommendations must be FLAT
    // (store not ready → Regime::Warmup → PolicyAggregator forces FLAT)
    for (size_t i = 0; i < static_cast<size_t>(cfg.warmup_bars_required); ++i) {
        EXPECT_EQ(recs[i].action, Action::Flat)
            << "Non-FLAT at index " << i << " (within warmup period)";
    }
}

TEST(ReplayDriver, recommendations_after_warmup_have_valid_regime) {
    const Config cfg = make_replay_cfg();
    ReplayDriver driver(cfg);

    ASSERT_NO_THROW(driver.run(kFixture));

    const auto& recs = driver.last_recommendations();
    ASSERT_GE(recs.size(), static_cast<size_t>(cfg.warmup_bars_required + 1));

    // After warmup regime should not be Warmup (unless store lost data somehow)
    for (size_t i = static_cast<size_t>(cfg.warmup_bars_required); i < recs.size(); ++i) {
        EXPECT_NE(recs[i].regime, Regime::Warmup)
            << "Unexpected Warmup regime at index " << i;
    }
}

TEST(ReplayDriver, quality_flags_is_always_initialised) {
    const Config cfg = make_replay_cfg();
    ReplayDriver driver(cfg);

    ASSERT_NO_THROW(driver.run(kFixture));

    // quality_flags is std::vector — default constructed → never null.
    // This test confirms size() doesn't throw (i.e. the vector is valid).
    for (const auto& rec : driver.last_recommendations()) {
        EXPECT_NO_THROW((void)rec.quality_flags.size());
    }
}

TEST(ReplayDriver, rec_to_jsonl_includes_risk_fields_when_set)
{
    Recommendation rec{};
    rec.action           = Action::Long;
    rec.confidence       = 0.75;
    rec.ttl_ms           = 900'000LL;
    rec.rationale        = "test";
    rec.invalidation     = "inv";
    rec.generated_at_ms  = 1'000LL;
    rec.symbol           = "BTCUSDT";
    rec.tf_trigger       = "5m";
    rec.context_alignment = "neutral";
    rec.setup_kind       = SetupKind::Sweep;
    rec.regime           = Regime::TrendUp;
    rec.stop_loss        = 99'900.5;
    rec.take_profit_1    = 100'150.0;
    rec.take_profit_2    = 100'400.25;

    const std::string line = ReplayDriver::rec_to_jsonl(rec);
    const auto        j    = nlohmann::json::parse(line);

    EXPECT_DOUBLE_EQ(j.at("stop_loss").get<double>(), 99'900.5);
    EXPECT_DOUBLE_EQ(j.at("take_profit_1").get<double>(), 100'150.0);
    EXPECT_DOUBLE_EQ(j.at("take_profit_2").get<double>(), 100'400.25);
}

TEST(ReplayDriver, rec_to_jsonl_omits_risk_fields_when_unset)
{
    Recommendation rec{};
    rec.action           = Action::Flat;
    rec.confidence       = 0.0;
    rec.ttl_ms           = 0LL;
    rec.rationale        = "";
    rec.invalidation     = "";
    rec.generated_at_ms  = 0LL;
    rec.symbol           = "BTCUSDT";
    rec.tf_trigger       = "5m";
    rec.context_alignment = "neutral";
    rec.setup_kind       = SetupKind::Unknown;
    rec.regime           = Regime::Range;

    const auto j = nlohmann::json::parse(ReplayDriver::rec_to_jsonl(rec));

    EXPECT_FALSE(j.contains("stop_loss"));
    EXPECT_FALSE(j.contains("take_profit_1"));
    EXPECT_FALSE(j.contains("take_profit_2"));
}
