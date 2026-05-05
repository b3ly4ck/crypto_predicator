#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include "quality/UserStateReader.h"

namespace fs = std::filesystem;

// ── Helpers ────────────────────────────────────────────────────────────────

namespace {

// Returns a temp path that is guaranteed to not exist yet.
fs::path tmp_journal(const std::string& suffix) {
    return fs::temp_directory_path() / ("user_state_test_" + suffix + ".jsonl");
}

Config make_cfg(const std::string& journal_path) {
    Config cfg{};
    cfg.user_state_journal = journal_path;
    return cfg;
}

// 2026-01-15T09:00:00Z  →  1768467600 s  →  1768467600000 ms
constexpr int64_t kTs1_ms = 1'768'467'600'000LL;
// 2026-01-15T10:00:00Z  →  kTs1 + 3600 s
constexpr int64_t kTs2_ms = kTs1_ms + 3'600'000LL;

}  // namespace

// ── Tests: UserStateReader ─────────────────────────────────────────────────

TEST(UserStateReader, reads_last_applicable_entry) {
    const auto path = tmp_journal("last_applicable");
    {
        std::ofstream f(path);
        // Entry 1: ts1
        f << R"({"ts":"2026-01-15T09:00:00Z","state":"normal","consecutive_losses":0,"override":""})" << '\n';
        // Entry 2: ts2
        f << R"({"ts":"2026-01-15T10:00:00Z","state":"drawdown_series","consecutive_losses":2,"override":"reduce_confidence"})" << '\n';
        // Entry 3: ts3 (after current_time → should NOT be selected)
        f << R"({"ts":"2026-01-15T11:00:00Z","state":"force_mode","consecutive_losses":3,"override":"force_flat"})" << '\n';
    }

    const Config         cfg    = make_cfg(path.string());
    const UserStateReader reader(cfg);

    // current_time is between ts2 and ts3
    const int64_t  current = kTs2_ms + 1'800'000LL;  // ts2 + 30 min
    const UserState result  = reader.read_current(current);

    EXPECT_EQ(result.state,            "drawdown_series");
    EXPECT_EQ(result.consecutive_losses, 2);
    EXPECT_EQ(result.override_action,  "reduce_confidence");

    fs::remove(path);
}

TEST(UserStateReader, fallback_on_missing_file) {
    const fs::path path = tmp_journal("missing_file");
    fs::remove(path);  // ensure it does not exist

    const Config         cfg    = make_cfg(path.string());
    const UserStateReader reader(cfg);

    const UserState result = reader.read_current(kTs1_ms);

    // Should return default (no override, no state)
    EXPECT_EQ(result.override_action, "");
    EXPECT_EQ(result.state,           "");
    EXPECT_EQ(result.consecutive_losses, 0);
}

TEST(UserStateReader, fallback_returns_cached_after_file_disappears) {
    const auto path = tmp_journal("fallback_cached");
    {
        std::ofstream f(path);
        f << R"({"ts":"2026-01-15T09:00:00Z","state":"drawdown_series","consecutive_losses":1,"override":"reduce_confidence"})" << '\n';
    }

    const Config         cfg    = make_cfg(path.string());
    const UserStateReader reader(cfg);

    // First read — populates cache
    const UserState first = reader.read_current(kTs1_ms + 60'000LL);
    EXPECT_EQ(first.override_action, "reduce_confidence");

    // Remove the file
    fs::remove(path);

    // Second read — file gone, should return cached
    const UserState second = reader.read_current(kTs1_ms + 120'000LL);
    EXPECT_EQ(second.override_action, "reduce_confidence");
}

TEST(UserStateReader, no_journal_configured_returns_default) {
    Config cfg{};
    // user_state_journal not set
    const UserStateReader reader(cfg);

    const UserState result = reader.read_current(kTs1_ms);
    EXPECT_EQ(result.override_action, "");
}

TEST(UserStateReader, skips_future_entries) {
    const auto path = tmp_journal("future_entries");
    {
        std::ofstream f(path);
        // Both entries are in the future relative to current_time
        f << R"({"ts":"2026-01-15T11:00:00Z","state":"future1","override":"force_flat"})" << '\n';
        f << R"({"ts":"2026-01-15T12:00:00Z","state":"future2","override":"force_flat"})" << '\n';
    }

    const Config         cfg    = make_cfg(path.string());
    const UserStateReader reader(cfg);

    const UserState result = reader.read_current(kTs1_ms);  // before both entries

    EXPECT_EQ(result.override_action, "");  // default

    fs::remove(path);
}

TEST(UserStateReader, ignores_malformed_lines) {
    const auto path = tmp_journal("malformed");
    {
        std::ofstream f(path);
        f << "not json at all\n";
        f << R"({"ts":"2026-01-15T09:00:00Z","state":"ok","override":"reduce_confidence"})" << '\n';
        f << "{broken json}\n";
    }

    const Config         cfg    = make_cfg(path.string());
    const UserStateReader reader(cfg);

    const UserState result = reader.read_current(kTs2_ms);

    EXPECT_EQ(result.override_action, "reduce_confidence");
    EXPECT_EQ(result.state, "ok");

    fs::remove(path);
}
