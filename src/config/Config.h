#pragma once

#include <map>
#include <string>
#include <vector>

struct TimeframeEntry {
    std::string tf;    // "4H", "1H", "15m", "5m"
    std::string role;  // "context" | "direction" | "trigger" | "entry"
};

struct TtlConfig {
    int sweep_ttl_min  = 30;
};

struct OteRange {
    double low  = 0.62;  // Rule R5
    double high = 0.79;
};

struct Config {
    // --- Instruments ---
    std::vector<std::string> symbols;

    // --- Timeframe stack ---
    std::vector<TimeframeEntry>              timeframes;        // Rule R9
    std::map<std::string, std::string>       bos_mode_by_role;  // Rule R10

    // --- Swing ---
    int swing_window = 5;                                       // 3 или 5

    // --- Sweep ---
    double minor_sweep_atr_mult = 0.2;                          // Rule R11

    // --- TTL ---
    TtlConfig ttl;                                              // Rule R24

    // --- Policy ---
    double confidence_delta_for_flip  = 0.15;                   // Rule R7
    /// Сколько баров entry TF действует loose-BOS как mBOS-триггер для стратегий (R3).
    int    entry_trigger_ttl_bars     = 3;

    // --- Quality gates ---
    double max_vol_ratio    = 3.0;                              // Rule R8
    double min_spread_proxy = 0.0001;                           // Rule R8

    // --- OTE filter ---
    OteRange ote_range;                                         // Rule R5

    // --- LoE gate ---
    std::string                        loe_mode           = "energy";   // Rule R6, R25
    std::map<std::string, std::string> loe_mode_by_role;                // Rule R25

    // --- Warm-up ---
    int warmup_bars_required = 50;                              // Legacy fallback for Rule R27
    std::map<std::string, int> warmup_bars_by_role;             // role -> min bars (Rule R27)

    std::string log_level     = "info";

    // --- Pattern toggles ---
    std::map<std::string, bool> pattern_toggles;

    static Config load(const std::string& path);
};
