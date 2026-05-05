#pragma once

#include "UserState.h"
#include "../config/Config.h"

#include <optional>

class UserStateReader {
public:
    explicit UserStateReader(const Config& config);

    // Returns the last applicable UserState (ts <= current_time_ms).
    // On missing / unreadable file, returns cached result or default UserState{}.
    [[nodiscard]] UserState read_current(int64_t current_time_ms) const;

private:
    const Config&              cfg_;
    mutable std::optional<UserState> cached_;

    static std::optional<UserState> parse_line(const std::string& line);
    static int64_t                  parse_ts_ms(const std::string& ts);
};
