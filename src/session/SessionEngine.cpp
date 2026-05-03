// Реализует: Rules R12 (session gate), R22 (IANA timezone — not system locale)

#include "SessionEngine.h"

#include <date/date.h>
#include <date/tz.h>

#include <chrono>
#include <stdexcept>

SessionEngine::SessionEngine(const Config& config) : cfg_(config) {}

// ── helpers ────────────────────────────────────────────────────────────────

std::pair<int, int> SessionEngine::parse_hhmm(const std::string& hhmm) {
    // Expected format: "HH:MM"
    if (hhmm.size() < 5 || hhmm[2] != ':') return {0, 0};
    return {std::stoi(hhmm.substr(0, 2)),
            std::stoi(hhmm.substr(3, 2))};
}

int SessionEngine::local_minutes_since_midnight(int64_t time_ms) const {
    using namespace std::chrono;

    const auto sys =
        date::sys_time<milliseconds>{milliseconds{time_ms}};

    // Rule R22: use IANA TZ from config, never localtime() or system TZ
    const std::string tz_name =
        cfg_.timezone.empty() ? "UTC" : cfg_.timezone;
    const date::time_zone* tz = date::locate_zone(tz_name);

    const date::zoned_time<milliseconds> zt{tz, sys};
    const auto lt      = zt.get_local_time();
    const auto midnight = date::floor<date::days>(lt);
    const auto tod     = lt - midnight;

    return static_cast<int>(duration_cast<minutes>(tod).count());
}

// ── public API ─────────────────────────────────────────────────────────────

std::string SessionEngine::current_session(int64_t time_ms) const {
    try {
        const int local_min = local_minutes_since_midnight(time_ms);

        for (const auto& [name, window] : cfg_.session_windows) {
            if (!window.enabled) continue;

            const auto [sh, sm] = parse_hhmm(window.start);
            const auto [eh, em] = parse_hhmm(window.end);
            const int start_min = sh * 60 + sm;
            const int end_min   = eh * 60 + em;

            // [start, end) half-open interval
            if (local_min >= start_min && local_min < end_min) {
                return name;
            }
        }
    } catch (const std::exception&) {
        // Timezone lookup failure → safe fallback
    }
    return "OFF";
}

bool SessionEngine::is_in_killzone(int64_t time_ms) const {
    return current_session(time_ms) != "OFF";
}
