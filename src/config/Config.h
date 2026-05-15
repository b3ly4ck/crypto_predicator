#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

struct TimeframeEntry {
    std::string tf;    // "4H", "1H", "15m", "5m"
    std::string role;  // "context" | "direction" | "trigger" | "entry"
};

struct SessionWindow {
    std::string start;    // "HH:MM"
    std::string end;      // "HH:MM"
    bool        enabled;
};

struct FvgWeights {
    double start = 0.6;  // Rule R23
    double mid   = 1.0;
    double full  = 0.4;
};

struct TtlConfig {
    int ob_extra_bars  = 1;    // Rule R24
    int fvg_ttl_min    = 15;
    int sweep_ttl_min  = 30;
    int po3_ttl_min    = 240;
    int range_ttl_min  = 60;
};

struct OteRange {
    double low  = 0.62;  // Rule R5
    double high = 0.79;
};

struct ExchangeConfig {
    std::string name;
    std::string websocket_url;
    std::string rest_url;
    std::string kline_stream_type;
    int         reconnect_delay_ms     = 2000;
    int         max_reconnect_attempts = 10;
    int         max_reconnect_gap_min  = 30;
};

/// Price-action признаки для модификаторов confidence (не отдельная стратегия).
struct PriceActionConfig {
    bool   enabled               = true;
    double min_wick_ratio        = 0.55;   // доля диапазона в доминирующем фитиле (pin)
    double max_body_to_range     = 0.25;   // тело / range для pin
    double opposite_wick_cap     = 0.20;   // второй фитиль не больше этой доли range
    int    rejection_strength_bars = 2;    // окно для lowest(high) в rejection
    int    pa_confirm_threshold  = 2;      // сумма весов >= этого → pa_confirmed_*
    int    weight_pin            = 2;
    int    weight_inside_breakout = 2;
    int    weight_three_bar      = 2;
    int    weight_rejection      = 3;
    double confidence_boost      = 0.05;   // если PA совпал с направлением сигнала
};

struct ContextFiltersConfig {
    bool   enabled                  = true;
    int    volume_ma_period         = 20;
    double volume_spike_threshold   = 1.3;   // volume > MA * threshold
    double volume_spike_boost       = 0.03;
    bool   vwap_enabled             = true;
    int    vwap_window_bars         = 20;    // rolling VWAP по typical price * volume
    double vwap_aligned_boost       = 0.03;
    double vwap_counter_penalty     = 0.05;
    bool   squeeze_enabled          = true;
    int    bb_length                = 20;
    double bb_mult                  = 2.0;
    int    kc_length                = 20;
    double kc_mult                  = 1.5;
    double squeeze_fired_boost      = 0.02;
};

struct RiskLevelsConfig {
    bool   enabled        = true;
    double atr_sl_mult    = 1.5;
    double atr_tp1_mult   = 3.0;
    double atr_tp2_mult   = 6.0;
};

struct Config {
    // --- Instruments ---
    std::vector<std::string> symbols;
    int                      max_symbols = 3;                   // Rule R18

    // --- Timeframe stack ---
    std::vector<TimeframeEntry>              timeframes;        // Rule R9
    std::map<std::string, std::string>       bos_mode_by_role;  // Rule R10

    // --- Swing ---
    int swing_window = 5;                                       // 3 или 5

    // --- Sweep ---
    double minor_sweep_atr_mult = 0.2;                          // Rule R11

    // --- Sessions ---
    std::string                              timezone;           // Rule R22
    std::map<std::string, SessionWindow>     session_windows;    // Rule R12
    std::string                              outside_kz_mode = "reduce_confidence"; // Rule R12

    // --- FVG weights ---
    FvgWeights fvg_weights;                                     // Rule R23

    // --- TTL ---
    TtlConfig ttl;                                              // Rule R24

    // --- Policy ---
    double confidence_delta_for_flip  = 0.15;                   // Rule R7
    int    no_structure_window_min    = 120;                    // Rule R20
    int    boredom_signal_burst_count = 3;                       // Rule R21
    int    recalc_interval_ms         = 5000;
    /// Сколько баров entry TF действует loose-BOS как mBOS-триггер для стратегий (R3).
    int    entry_trigger_ttl_bars     = 3;

    // --- Quality gates ---
    double max_vol_ratio    = 3.0;                              // Rule R8
    double min_spread_proxy = 0.0001;                           // Rule R8
    int    max_staleness_ms = 60000;

    // --- OTE filter ---
    OteRange ote_range;                                         // Rule R5

    // --- LoE gate ---
    std::string                        loe_mode           = "energy";   // Rule R6, R25
    std::map<std::string, std::string> loe_mode_by_role;                // Rule R25
    std::string                        loe_action_on_fail = "reduce";   // Rule R6

    // --- User state ---
    std::optional<std::string> user_state_journal;              // Rule R19
    double                     user_state_confidence_mult = 0.6;

    // --- Warm-up ---
    int warmup_bars_required = 50;                              // Legacy fallback for Rule R27
    std::map<std::string, int> warmup_bars_by_role;             // role -> min bars (Rule R27)

    // --- Exchange ---
    ExchangeConfig exchange;

    // --- Telemetry ---
    std::string telemetry_dir = "artifacts/sessions/";
    std::string log_level     = "info";

    // --- Pattern toggles ---
    std::map<std::string, bool> pattern_toggles;

    // --- Price action / context / ATR risk (модификаторы стратегий) ---
    PriceActionConfig    price_action;
    ContextFiltersConfig context_filters;
    RiskLevelsConfig     risk_levels;

    static Config load(const std::string& path);

    // Возвращает список строк-ошибок (пустой = конфиг валиден).
    [[nodiscard]] std::vector<std::string> validate() const;
};
