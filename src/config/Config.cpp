// Реализует: docs/contracts/CONFIG_SCHEMA.md
// Правила: R5–R12, R18–R27 (все числовые константы — только из Config, не захардкожены)

#include "Config.h"

#include <filesystem>
#include <iostream>
#include <set>

#include <yaml-cpp/yaml.h>

namespace {

// Допустимые TF (Rule R9)
const std::set<std::string> kValidTimeframes = {
    "1m","3m","5m","15m","30m","1H","2H","4H","6H","12H","1D"
};

const std::set<std::string> kValidRoles = {
    "context","direction","trigger","entry"
};

const std::set<std::string> kValidLogLevels = {
    "debug","info","warn","error"
};

// Вспомогательный парсинг map<string, SessionWindow>
std::map<std::string, SessionWindow> parse_session_windows(const YAML::Node& node)
{
    std::map<std::string, SessionWindow> result;
    for (auto it = node.begin(); it != node.end(); ++it) {
        const std::string name = it->first.as<std::string>();
        const YAML::Node  v    = it->second;
        SessionWindow sw;
        sw.start   = v["start"].as<std::string>("09:00");
        sw.end     = v["end"].as<std::string>("12:00");
        sw.enabled = v["enabled"].as<bool>(true);
        result[name] = sw;
    }
    return result;
}

// Вспомогательный парсинг map<string, string>
std::map<std::string, std::string> parse_string_map(const YAML::Node& node)
{
    std::map<std::string, std::string> result;
    for (auto it = node.begin(); it != node.end(); ++it)
        result[it->first.as<std::string>()] = it->second.as<std::string>();
    return result;
}

// Вспомогательный парсинг map<string, bool>
std::map<std::string, bool> parse_bool_map(const YAML::Node& node)
{
    std::map<std::string, bool> result;
    for (auto it = node.begin(); it != node.end(); ++it)
        result[it->first.as<std::string>()] = it->second.as<bool>(false);
    return result;
}

// Вспомогательный парсинг map<string, int>
std::map<std::string, int> parse_int_map(const YAML::Node& node)
{
    std::map<std::string, int> result;
    for (auto it = node.begin(); it != node.end(); ++it)
        result[it->first.as<std::string>()] = it->second.as<int>(0);
    return result;
}

// Дефолтные bos_mode_by_role (Rule R10)
std::map<std::string, std::string> default_bos_mode()
{
    return {{"context","strict"},{"direction","strict"},
            {"trigger","strict"},{"entry","loose"}};
}

// Дефолтные loe_mode_by_role (Rule R25)
std::map<std::string, std::string> default_loe_mode()
{
    return {{"context","bars"},{"direction","bars"},
            {"trigger","energy"},{"entry","energy"}};
}

// Дефолтные session_windows (Rule R12)
std::map<std::string, SessionWindow> default_session_windows()
{
    return {
        {"AO",  {"02:00","07:00",true}},
        {"LO",  {"09:00","12:00",true}},
        {"NYO", {"14:00","17:00",true}},
        {"LC",  {"17:00","19:00",false}}
    };
}

// Дефолтные pattern_toggles (только первые три стратегии включены)
std::map<std::string, bool> default_pattern_toggles()
{
    return {
        {"sweep_reversal",     true},
        {"trend_continuation", true},
        {"fvg_rebalance",      true},
        {"po3",                false},
        {"range_deviation",    false},
        {"divergence",         false},
        {"three_drives",       false},
        {"three_tap",          false},
        {"stop_hunt",          false},
        {"turtle_soup",        false}
    };
}

std::map<std::string, int> default_warmup_bars()
{
    return {
        {"context",   20},
        {"direction", 30},
        {"trigger",   40},
        {"entry",     50}
    };
}

} // namespace

// -----------------------------------------------------------------------------
// Config::load
// -----------------------------------------------------------------------------

Config Config::load(const std::string& path)
{
    if (!std::filesystem::exists(path)) {
        std::cerr << "[Config] File not found: " << path << "\n";
        std::terminate();
    }

    YAML::Node y;
    try {
        y = YAML::LoadFile(path);
    } catch (const YAML::Exception& e) {
        std::cerr << "[Config] YAML parse error in '" << path << "': " << e.what() << "\n";
        std::terminate();
    }

    Config cfg;

    // --- Instruments ---
    if (y["symbols"])
        cfg.symbols = y["symbols"].as<std::vector<std::string>>();
    cfg.max_symbols = y["max_symbols"].as<int>(3);

    // --- Timeframe stack ---
    if (y["timeframes"]) {
        for (const auto& entry : y["timeframes"]) {
            TimeframeEntry te;
            te.tf   = entry["tf"].as<std::string>();
            te.role = entry["role"].as<std::string>();
            cfg.timeframes.push_back(std::move(te));
        }
    }
    cfg.bos_mode_by_role = y["bos_mode_by_role"]
        ? parse_string_map(y["bos_mode_by_role"])
        : default_bos_mode();

    // --- Swing ---
    cfg.swing_window = y["swing_window"].as<int>(5);

    // --- Sweep ---
    cfg.minor_sweep_atr_mult = y["minor_sweep_atr_mult"].as<double>(0.2);

    // --- Sessions ---
    cfg.timezone        = y["timezone"].as<std::string>("");
    cfg.session_windows = y["session_windows"]
        ? parse_session_windows(y["session_windows"])
        : default_session_windows();
    cfg.outside_kz_mode = y["outside_kz_mode"].as<std::string>("reduce_confidence");

    // --- FVG weights ---
    if (y["fvg_weights"]) {
        const auto& fw = y["fvg_weights"];
        cfg.fvg_weights.start = fw["start"].as<double>(0.6);
        cfg.fvg_weights.mid   = fw["mid"].as<double>(1.0);
        cfg.fvg_weights.full  = fw["full"].as<double>(0.4);
    }

    // --- TTL ---
    if (y["ttl"]) {
        const auto& t = y["ttl"];
        cfg.ttl.ob_extra_bars  = t["ob_extra_bars"].as<int>(1);
        cfg.ttl.fvg_ttl_min    = t["fvg_ttl_min"].as<int>(15);
        cfg.ttl.sweep_ttl_min  = t["sweep_ttl_min"].as<int>(30);
        cfg.ttl.po3_ttl_min    = t["po3_ttl_min"].as<int>(240);
        cfg.ttl.range_ttl_min  = t["range_ttl_min"].as<int>(60);
    }

    // --- Policy ---
    cfg.confidence_delta_for_flip  = y["confidence_delta_for_flip"].as<double>(0.15);
    cfg.no_structure_window_min    = y["no_structure_window_min"].as<int>(120);
    cfg.boredom_signal_burst_count = y["boredom_signal_burst_count"].as<int>(3);
    cfg.recalc_interval_ms         = y["recalc_interval_ms"].as<int>(5000);
    cfg.entry_trigger_ttl_bars     = y["entry_trigger_ttl_bars"].as<int>(3);

    // --- Quality gates ---
    cfg.max_vol_ratio    = y["max_vol_ratio"].as<double>(3.0);
    cfg.min_spread_proxy = y["min_spread_proxy"].as<double>(0.0001);
    cfg.max_staleness_ms = y["max_staleness_ms"].as<int>(60000);

    // --- OTE ---
    if (y["ote_range"]) {
        cfg.ote_range.low  = y["ote_range"]["low"].as<double>(0.62);
        cfg.ote_range.high = y["ote_range"]["high"].as<double>(0.79);
    }

    // --- LoE ---
    cfg.loe_mode           = y["loe_mode"].as<std::string>("energy");
    cfg.loe_mode_by_role   = y["loe_mode_by_role"]
        ? parse_string_map(y["loe_mode_by_role"])
        : default_loe_mode();
    cfg.loe_action_on_fail = y["loe_action_on_fail"].as<std::string>("reduce");

    // --- User state ---
    if (y["user_state_journal"] && !y["user_state_journal"].IsNull())
        cfg.user_state_journal = y["user_state_journal"].as<std::string>();
    cfg.user_state_confidence_mult = y["user_state_confidence_mult"].as<double>(0.6);

    // --- Warm-up ---
    cfg.warmup_bars_required = y["warmup_bars_required"].as<int>(50);
    cfg.warmup_bars_by_role = y["warmup_bars"]
        ? parse_int_map(y["warmup_bars"])
        : default_warmup_bars();

    // --- Exchange ---
    if (y["exchange"]) {
        const auto& ex = y["exchange"];
        cfg.exchange.name                   = ex["name"].as<std::string>("");
        cfg.exchange.websocket_url          = ex["websocket_url"].as<std::string>("");
        cfg.exchange.rest_url               = ex["rest_url"].as<std::string>("");
        cfg.exchange.kline_stream_type      = ex["kline_stream_type"].as<std::string>("continuous_kline");
        cfg.exchange.reconnect_delay_ms     = ex["reconnect_delay_ms"].as<int>(2000);
        cfg.exchange.max_reconnect_attempts = ex["max_reconnect_attempts"].as<int>(10);
        cfg.exchange.max_reconnect_gap_min  = ex["max_reconnect_gap_min"].as<int>(30);
    }

    // --- Telemetry ---
    cfg.telemetry_dir = y["telemetry_dir"].as<std::string>("artifacts/sessions/");
    cfg.log_level     = y["log_level"].as<std::string>("info");

    // --- Pattern toggles ---
    cfg.pattern_toggles = y["pattern_toggles"]
        ? parse_bool_map(y["pattern_toggles"])
        : default_pattern_toggles();

    // --- Price action ---
    if (y["price_action"]) {
        const auto& pa = y["price_action"];
        cfg.price_action.enabled                 = pa["enabled"].as<bool>(true);
        cfg.price_action.min_wick_ratio          = pa["min_wick_ratio"].as<double>(0.55);
        cfg.price_action.max_body_to_range     = pa["max_body_to_range"].as<double>(0.25);
        cfg.price_action.opposite_wick_cap     = pa["opposite_wick_cap"].as<double>(0.20);
        cfg.price_action.rejection_strength_bars = pa["rejection_strength_bars"].as<int>(2);
        cfg.price_action.pa_confirm_threshold  = pa["pa_confirm_threshold"].as<int>(2);
        cfg.price_action.weight_pin              = pa["weight_pin"].as<int>(2);
        cfg.price_action.weight_inside_breakout  = pa["weight_inside_breakout"].as<int>(2);
        cfg.price_action.weight_three_bar        = pa["weight_three_bar"].as<int>(2);
        cfg.price_action.weight_rejection        = pa["weight_rejection"].as<int>(3);
        cfg.price_action.confidence_boost        = pa["confidence_boost"].as<double>(0.05);
    }

    // --- Context filters (volume / VWAP / squeeze) ---
    if (y["context_filters"]) {
        const auto& cf                         = y["context_filters"];
        cfg.context_filters.enabled            = cf["enabled"].as<bool>(true);
        cfg.context_filters.volume_ma_period   = cf["volume_ma_period"].as<int>(20);
        cfg.context_filters.volume_spike_threshold =
            cf["volume_spike_threshold"].as<double>(1.3);
        cfg.context_filters.volume_spike_boost = cf["volume_spike_boost"].as<double>(0.03);
        cfg.context_filters.vwap_enabled       = cf["vwap_enabled"].as<bool>(true);
        cfg.context_filters.vwap_window_bars   = cf["vwap_window_bars"].as<int>(20);
        cfg.context_filters.vwap_aligned_boost = cf["vwap_aligned_boost"].as<double>(0.03);
        cfg.context_filters.vwap_counter_penalty =
            cf["vwap_counter_penalty"].as<double>(0.05);
        cfg.context_filters.squeeze_enabled    = cf["squeeze_enabled"].as<bool>(true);
        cfg.context_filters.bb_length          = cf["bb_length"].as<int>(20);
        cfg.context_filters.bb_mult            = cf["bb_mult"].as<double>(2.0);
        cfg.context_filters.kc_length          = cf["kc_length"].as<int>(20);
        cfg.context_filters.kc_mult            = cf["kc_mult"].as<double>(1.5);
        cfg.context_filters.squeeze_fired_boost =
            cf["squeeze_fired_boost"].as<double>(0.02);
    }

    // --- Risk levels (ATR SL/TP на выходе рекомендации) ---
    if (y["risk_levels"]) {
        const auto& rl                   = y["risk_levels"];
        cfg.risk_levels.enabled          = rl["enabled"].as<bool>(true);
        cfg.risk_levels.atr_sl_mult      = rl["atr_sl_mult"].as<double>(1.5);
        cfg.risk_levels.atr_tp1_mult     = rl["atr_tp1_mult"].as<double>(3.0);
        cfg.risk_levels.atr_tp2_mult     = rl["atr_tp2_mult"].as<double>(6.0);
    }

    // Валидация — fail-fast (Rule: PHASE2_DEV принцип 5)
    const auto errors = cfg.validate();
    if (!errors.empty()) {
        for (const auto& e : errors)
            std::cerr << "[Config] " << e << "\n";
        std::terminate();
    }

    return cfg;
}

// -----------------------------------------------------------------------------
// Config::validate
// Возвращает список ошибок (пустой = конфиг валиден).
// Все числовые пороги — только через поля Config, не захардкожены.
// -----------------------------------------------------------------------------

std::vector<std::string> Config::validate() const
{
    std::vector<std::string> errors;

    // 1. symbols не пустой
    if (symbols.empty())
        errors.emplace_back("Config error: symbols list is empty");

    // 2. symbols.size() <= max_symbols
    if (!symbols.empty() && static_cast<int>(symbols.size()) > max_symbols)
        errors.emplace_back("Config error: symbols count exceeds max_symbols");

    // 3. Каждый tf в timeframes из допустимого множества
    for (const auto& entry : timeframes) {
        if (kValidTimeframes.find(entry.tf) == kValidTimeframes.end())
            errors.push_back("Config error: unsupported timeframe: " + entry.tf);
        if (kValidRoles.find(entry.role) == kValidRoles.end())
            errors.push_back("Config error: unsupported role: " + entry.role);
    }

    // 4. Ровно один TF с role="entry"
    {
        int entry_count = 0;
        for (const auto& te : timeframes)
            if (te.role == "entry") ++entry_count;
        if (entry_count != 1)
            errors.emplace_back("Config error: exactly one 'entry' role required");
    }

    // 5. minor_sweep_atr_mult в [0.05, 0.5]
    if (minor_sweep_atr_mult < 0.05 || minor_sweep_atr_mult > 0.5)
        errors.emplace_back("Config error: minor_sweep_atr_mult out of range [0.05, 0.5]");

    // 6. fvg_weights инвариант: mid >= start >= full
    if (!(fvg_weights.mid >= fvg_weights.start && fvg_weights.start >= fvg_weights.full))
        errors.emplace_back("Config error: fvg_weights invariant violated (mid >= start >= full)");

    // 7. user_state_journal — директория существует, если задан
    if (user_state_journal.has_value()) {
        const std::filesystem::path journal_path(*user_state_journal);
        const auto dir = journal_path.parent_path();
        if (!dir.empty() && !std::filesystem::exists(dir))
            errors.emplace_back("Config error: user_state_journal directory not found");
    }

    // 8. timezone не пустой (IANA-проверку делает date::locate_zone при старте Rule R22)
    if (timezone.empty())
        errors.emplace_back("Config error: timezone is required (IANA string, e.g. Europe/Kyiv)");

    // 9. ote_range валиден
    if (!(ote_range.low > 0.0 && ote_range.high < 1.0 && ote_range.low < ote_range.high))
        errors.emplace_back("Config error: ote_range invalid");

    // 10. warmup_bars_required >= 10
    if (warmup_bars_required < 10)
        errors.emplace_back("Config error: warmup_bars_required must be >= 10");

    for (const auto& [role, bars] : warmup_bars_by_role) {
        if (kValidRoles.find(role) == kValidRoles.end())
            errors.push_back("Config error: unsupported warmup role: " + role);
        if (bars < 10)
            errors.push_back("Config error: warmup_bars." + role + " must be >= 10");
    }

    // 11. confidence_delta_for_flip в [0.0, 1.0]
    if (confidence_delta_for_flip < 0.0 || confidence_delta_for_flip > 1.0)
        errors.emplace_back("Config error: confidence_delta_for_flip out of [0.0, 1.0]");

    // --- Дополнительные разумные проверки ---
    if (log_level.find("debug") == std::string::npos &&
        log_level.find("info")  == std::string::npos &&
        log_level.find("warn")  == std::string::npos &&
        log_level.find("error") == std::string::npos)
        errors.push_back("Config error: unknown log_level: " + log_level);

    if (recalc_interval_ms < 1000)
        errors.emplace_back("Config error: recalc_interval_ms must be >= 1000");

    if (entry_trigger_ttl_bars < 1)
        errors.emplace_back("Config error: entry_trigger_ttl_bars must be >= 1");

    if (no_structure_window_min < 1)
        errors.emplace_back("Config error: no_structure_window_min must be >= 1");

    // --- price_action ---
    if (price_action.min_wick_ratio <= 0.0 || price_action.min_wick_ratio > 1.0)
        errors.emplace_back(
            "Config error: price_action.min_wick_ratio must be in (0, 1]");
    if (price_action.max_body_to_range <= 0.0 ||
        price_action.max_body_to_range > 1.0)
        errors.emplace_back(
            "Config error: price_action.max_body_to_range must be in (0, 1]");
    if (price_action.opposite_wick_cap < 0.0 ||
        price_action.opposite_wick_cap > 1.0)
        errors.emplace_back(
            "Config error: price_action.opposite_wick_cap must be in [0, 1]");
    if (price_action.rejection_strength_bars < 1 ||
        price_action.rejection_strength_bars > 20)
        errors.emplace_back(
            "Config error: price_action.rejection_strength_bars must be in [1, 20]");
    if (price_action.pa_confirm_threshold < 1 ||
        price_action.pa_confirm_threshold > 20)
        errors.emplace_back(
            "Config error: price_action.pa_confirm_threshold must be in [1, 20]");
    if (price_action.weight_pin < 0 || price_action.weight_inside_breakout < 0 ||
        price_action.weight_three_bar < 0 || price_action.weight_rejection < 0)
        errors.emplace_back("Config error: price_action weights must be >= 0");
    if (price_action.confidence_boost < 0.0 || price_action.confidence_boost > 0.5)
        errors.emplace_back(
            "Config error: price_action.confidence_boost must be in [0, 0.5]");

    // --- context_filters ---
    if (context_filters.volume_ma_period < 2)
        errors.emplace_back(
            "Config error: context_filters.volume_ma_period must be >= 2");
    if (context_filters.volume_spike_threshold < 1.0 ||
        context_filters.volume_spike_threshold > 10.0)
        errors.emplace_back(
            "Config error: context_filters.volume_spike_threshold must be in [1, 10]");
    if (context_filters.volume_spike_boost < 0.0 ||
        context_filters.volume_spike_boost > 0.5)
        errors.emplace_back(
            "Config error: context_filters.volume_spike_boost must be in [0, 0.5]");
    if (context_filters.vwap_window_bars < 2)
        errors.emplace_back(
            "Config error: context_filters.vwap_window_bars must be >= 2");
    if (context_filters.vwap_aligned_boost < 0.0 ||
        context_filters.vwap_aligned_boost > 0.5)
        errors.emplace_back(
            "Config error: context_filters.vwap_aligned_boost must be in [0, 0.5]");
    if (context_filters.vwap_counter_penalty < 0.0 ||
        context_filters.vwap_counter_penalty > 0.5)
        errors.emplace_back(
            "Config error: context_filters.vwap_counter_penalty must be in [0, 0.5]");
    if (context_filters.bb_length < 2 || context_filters.kc_length < 2)
        errors.emplace_back(
            "Config error: BB/KC lengths must be >= 2");
    if (context_filters.bb_mult <= 0.0 || context_filters.kc_mult <= 0.0)
        errors.emplace_back(
            "Config error: BB/KC multipliers must be > 0");
    if (context_filters.squeeze_fired_boost < 0.0 ||
        context_filters.squeeze_fired_boost > 0.5)
        errors.emplace_back(
            "Config error: context_filters.squeeze_fired_boost must be in [0, 0.5]");

    // --- risk_levels ---
    if (risk_levels.atr_sl_mult <= 0.0 || risk_levels.atr_tp1_mult <= 0.0 ||
        risk_levels.atr_tp2_mult <= 0.0)
        errors.emplace_back(
            "Config error: risk_levels ATR multipliers must be > 0");

    return errors;
}
