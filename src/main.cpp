// Итерация 0.4: точка входа с парсингом конфига и стартовым выводом.

#include "config/Config.h"
#include "domain/Events.h"

#include <chrono>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>

// -----------------------------------------------------------------------------
// Минимальный Logger (итерация 1 заменит на полноценный модуль)
// -----------------------------------------------------------------------------

namespace Logger {

static std::string g_level = "info";

void init(const std::string& level) { g_level = level; }

void info(const std::string& msg)  { std::cout << "[INFO]  " << msg << "\n"; }
void warn(const std::string& msg)  { std::cout << "[WARN]  " << msg << "\n"; }
void debug(const std::string& msg) { if (g_level == "debug") std::cout << "[DEBUG] " << msg << "\n"; }

} // namespace Logger

// -----------------------------------------------------------------------------
// Утилита: форматирование списка TF для стартовой строки
// -----------------------------------------------------------------------------

static std::string format_tf_stack(const std::vector<TimeframeEntry>& tfs)
{
    std::string result = "[";
    for (std::size_t i = 0; i < tfs.size(); ++i) {
        result += tfs[i].tf + "(" + tfs[i].role + ")";
        if (i + 1 < tfs.size()) result += ", ";
    }
    result += "]";
    return result;
}

// -----------------------------------------------------------------------------
// Парсинг аргументов: ищем --config <path>
// -----------------------------------------------------------------------------

static std::string parse_config_path(int argc, char* argv[])
{
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--config") == 0)
            return argv[i + 1];
    }
    return {};
}

// -----------------------------------------------------------------------------
// main
// -----------------------------------------------------------------------------

int main(int argc, char* argv[])
{
    // 1. Парсинг --config path
    const std::string config_path = parse_config_path(argc, argv);
    if (config_path.empty()) {
        std::cerr << "[ERROR] Usage: " << argv[0] << " --config <path>\n";
        return 1;
    }

    // 2. Config::load(path) с validate() — при ошибке вызывает std::terminate()
    const Config cfg = Config::load(config_path);

    // 3. Logger::init
    Logger::init(cfg.log_level);

    // 4. Стартовая строка
    //    "Futures Recommender started. Symbol: X, TF stack: [...]"
    const std::string symbol_list = cfg.symbols.empty()
        ? "<none>"
        : cfg.symbols[0] + (cfg.symbols.size() > 1
              ? " (+" + std::to_string(cfg.symbols.size() - 1) + " more)"
              : "");

    Logger::info("Futures Recommender started. Symbol: " + symbol_list +
                 ", TF stack: " + format_tf_stack(cfg.timeframes));

    Logger::debug("log_level=" + cfg.log_level +
                  " warmup_bars=" + std::to_string(cfg.warmup_bars_required));

    // 5. Заглушка event loop — sleep 1s, вывод "tick", exit
    Logger::info("Event loop stub: 1 tick then exit.");
    std::this_thread::sleep_for(std::chrono::seconds(1));
    Logger::info("tick");

    return 0;
}
