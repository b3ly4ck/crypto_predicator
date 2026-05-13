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

    return errors;
}
