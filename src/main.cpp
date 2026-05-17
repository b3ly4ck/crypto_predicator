// Entry point: parses CLI args and runs offline replay.
//
// Modes:
//   --config <path> --replay <file>  — offline replay on a JSON candle fixture

#include "config/Config.h"

#include "output/RecommendationPrinter.h"
#include "replay/ReplayDriver.h"

#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace Logger {

static std::string g_level = "info";

void init(const std::string& level) { g_level = level; }

void info (const std::string& msg) { std::cout << "[INFO]  " << msg << '\n'; }
void warn (const std::string& msg) { std::cout << "[WARN]  " << msg << '\n'; }
void debug(const std::string& msg) {
    if (g_level == "debug") std::cout << "[DEBUG] " << msg << '\n';
}
void error(const std::string& msg) { std::cerr << "[ERROR] " << msg << '\n'; }

}  // namespace Logger

static std::string find_arg(int argc, char* argv[], const char* flag)
{
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], flag) == 0) return argv[i + 1];
    return {};
}

static std::string format_tf_stack(const std::vector<TimeframeEntry>& tfs)
{
    std::string s = "[";
    for (std::size_t i = 0; i < tfs.size(); ++i) {
        s += tfs[i].tf + "(" + tfs[i].role + ")";
        if (i + 1 < tfs.size()) s += ", ";
    }
    return s + "]";
}

static int run_replay(const Config& cfg, const std::string& candles_file)
{
    Logger::info("Mode: REPLAY  file=" + candles_file);

    ReplayDriver driver(cfg);
    driver.run(candles_file);

    const auto& recs = driver.last_recommendations();
    Logger::info("Replay complete. Recommendations: " + std::to_string(recs.size()));

    // Print last 5 recommendations (tail of replay)
    const std::size_t tail = std::min<std::size_t>(5, recs.size());
    for (std::size_t i = recs.size() - tail; i < recs.size(); ++i) {
        std::cout << "  [" << i << "] "
                  << RecommendationPrinter::format_line(recs[i]) << '\n';
    }

    return 0;
}

int main(int argc, char* argv[])
{
    // 1. --config is mandatory
    const std::string config_path = find_arg(argc, argv, "--config");
    if (config_path.empty()) {
        std::cerr << "[ERROR] Usage: " << argv[0]
                  << " --config <path> [--replay <candles.json>]\n";
        return 1;
    }

    // 2. Load + validate config (calls std::terminate on invalid config)
    const Config cfg = Config::load(config_path);
    Logger::init(cfg.log_level);

    // 3. Startup banner
    const std::string sym = cfg.symbols.empty() ? "<none>"
        : cfg.symbols[0] + (cfg.symbols.size() > 1
              ? " (+" + std::to_string(cfg.symbols.size() - 1) + " more)" : "");

    Logger::info("Futures Recommender  symbol=" + sym +
                 "  tfs=" + format_tf_stack(cfg.timeframes) +
                 "  warmup=" + std::to_string(cfg.warmup_bars_required) + " bars");

    // 4. Dispatch mode
    const std::string replay_file = find_arg(argc, argv, "--replay");
    if (!replay_file.empty()) {
        return run_replay(cfg, replay_file);
    }

    Logger::error("Replay file is required in the compact build.");
    std::cerr << "[ERROR] Usage: " << argv[0]
              << " --config <path> --replay <candles.json>\n";
    return 1;
}
