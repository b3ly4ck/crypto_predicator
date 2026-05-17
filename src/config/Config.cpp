// Реализует: docs/contracts/CONFIG_SCHEMA.md
// Правила: R5–R12, R18–R27 (все числовые константы — только из Config, не захардкожены)

#include "Config.h"

#include <filesystem>
#include <iostream>

#include <yaml-cpp/yaml.h>

namespace {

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

// Дефолтные pattern_toggles (только первые три стратегии включены)
std::map<std::string, bool> default_pattern_toggles()
{
    return {{"sweep_reversal", true}};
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

    // --- TTL ---
    if (y["ttl"]) {
        const auto& t = y["ttl"];
        cfg.ttl.sweep_ttl_min  = t["sweep_ttl_min"].as<int>(30);
    }

    // --- Policy ---
    cfg.confidence_delta_for_flip  = y["confidence_delta_for_flip"].as<double>(0.15);
    cfg.entry_trigger_ttl_bars     = y["entry_trigger_ttl_bars"].as<int>(3);

    // --- Basic risk regime ---
    cfg.max_vol_ratio    = y["max_vol_ratio"].as<double>(3.0);
    cfg.min_spread_proxy = y["min_spread_proxy"].as<double>(0.0001);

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

    // --- Warm-up ---
    cfg.warmup_bars_required = y["warmup_bars_required"].as<int>(50);
    cfg.warmup_bars_by_role = y["warmup_bars"]
        ? parse_int_map(y["warmup_bars"])
        : default_warmup_bars();

    cfg.log_level     = y["log_level"].as<std::string>("info");

    // --- Pattern toggles ---
    cfg.pattern_toggles = y["pattern_toggles"]
        ? parse_bool_map(y["pattern_toggles"])
        : default_pattern_toggles();

    return cfg;
}
