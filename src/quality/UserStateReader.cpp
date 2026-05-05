#include "UserStateReader.h"

#include <ctime>
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

UserStateReader::UserStateReader(const Config& config) : cfg_(config) {}

// ────────────────────────────────────────────────────────────
// Public API
// ────────────────────────────────────────────────────────────

UserState UserStateReader::read_current(int64_t current_time_ms) const {
    if (!cfg_.user_state_journal.has_value() || cfg_.user_state_journal->empty()) {
        return {};
    }

    std::ifstream file(*cfg_.user_state_journal);
    if (!file.is_open()) {
        return cached_.value_or(UserState{});
    }

    std::optional<UserState> best;
    std::string              line;

    while (std::getline(file, line)) {
        if (line.empty()) continue;

        auto us = parse_line(line);
        if (!us) continue;

        if (us->ts.empty()) {
            // No timestamp — treat as always-applicable fallback
            best = us;
            continue;
        }

        const int64_t ts_ms = parse_ts_ms(us->ts);
        if (ts_ms <= current_time_ms) {
            best = us;
        }
    }

    if (best) {
        cached_ = best;
        return *best;
    }
    return cached_.value_or(UserState{});
}

// ────────────────────────────────────────────────────────────
// Private helpers
// ────────────────────────────────────────────────────────────

std::optional<UserState> UserStateReader::parse_line(const std::string& line) {
    try {
        const auto j = nlohmann::json::parse(line);
        UserState us;
        us.ts                = j.value("ts", "");
        us.state             = j.value("state", "");
        us.consecutive_losses = j.value("consecutive_losses", 0);
        us.override_action   = j.value("override", "");
        return us;
    } catch (...) {
        return std::nullopt;
    }
}

int64_t UserStateReader::parse_ts_ms(const std::string& ts) {
    if (ts.empty()) return 0;
    struct tm t{};
    // "YYYY-MM-DDTHH:MM:SSZ"
    const char* end = strptime(ts.c_str(), "%Y-%m-%dT%H:%M:%SZ", &t);
    if (!end || *end != '\0') return 0;
    // timegm treats tm as UTC (POSIX; available on macOS and Linux)
    const time_t sec = timegm(&t);
    return static_cast<int64_t>(sec) * 1'000LL;
}
