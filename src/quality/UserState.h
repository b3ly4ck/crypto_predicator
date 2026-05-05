#pragma once

#include <string>

// Rule R19: User psychological state read from JSONL journal
struct UserState {
    std::string ts;                // ISO-8601 timestamp of the entry
    std::string state;             // arbitrary label, e.g. "drawdown_series"
    int         consecutive_losses = 0;
    std::string override_action;   // "reduce_confidence" | "force_flat" | ""
};
