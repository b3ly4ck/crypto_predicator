#pragma once
// Реализует: Rules R12 (session gate), R22 (IANA timezone — not system locale)

#include "config/Config.h"

#include <cstdint>
#include <string>

class SessionEngine {
public:
    explicit SessionEngine(const Config& config);

    // Возвращает "AO" | "LO" | "NYO" | "LC" | "OFF" для заданного UTC timestamp.
    // Конвертация делается в cfg_.timezone (IANA name, Rule R22).
    std::string current_session(int64_t time_ms) const;

    // true если current_session(time_ms) != "OFF"
    bool is_in_killzone(int64_t time_ms) const;

private:
    const Config& cfg_;

    // Минуты с полуночи в локальном времени cfg_.timezone.
    int local_minutes_since_midnight(int64_t time_ms) const;

    // Разобрать "HH:MM" → {hour, minute}
    static std::pair<int, int> parse_hhmm(const std::string& hhmm);
};
