// Entry point: parses CLI args, initialises the full pipeline or runs ReplayDriver.
//
// Modes:
//   --config <path>                  — live event-loop stub (future: WebSocket ingestion)
//   --config <path> --replay <file>  — offline replay on a JSON candle fixture

#include "config/Config.h"

// ── Pipeline components ──────────────────────────────────────────────────────
#include "detection/FvgDetector.h"
#include "detection/StructureEngine.h"
#include "detection/SwingDetector.h"
#include "features/FeatureEngine.h"
#include "output/RecommendationPrinter.h"
#include "policy/PolicyAggregator.h"
#include "quality/RiskQualityGates.h"
#include "quality/UserStateReader.h"
#include "regime/RegimeDetector.h"
#include "replay/ReplayDriver.h"
#include "session/SessionEngine.h"
#include "store/CandleStore.h"
#include "store/LiquidityMap.h"
#include "strategy/SweepReversalStrategy.h"
#include "telemetry/TelemetryLogger.h"

#include <chrono>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

// ── Logger ────────────────────────────────────────────────────────────────────
// Minimal in-process logger; a proper async logger is Phase 7 scope.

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

// ── Argument helpers ──────────────────────────────────────────────────────────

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

// ── Replay mode ───────────────────────────────────────────────────────────────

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

// ── Live event-loop stub ──────────────────────────────────────────────────────

static int run_live(const Config& cfg)
{
    Logger::info("Mode: LIVE  (event-loop stub — WebSocket ingestion is Phase 7)");

    // Initialise all pipeline components (same as ReplayDriver wires them)
    CandleStore           store(cfg);
    SwingDetector         swing_det(cfg);
    StructureEngine       struct_eng(cfg);
    FvgDetector           fvg_det(cfg);
    LiquidityMap          liq_map(cfg);
    FeatureEngine         feat_eng(cfg);
    RegimeDetector        regime_det(cfg);
    SessionEngine         session_eng(cfg);
    PolicyAggregator      policy(cfg);
    RiskQualityGates      gates(cfg);
    UserStateReader       user_reader(cfg);
    SweepReversalStrategy sweep_strat;
    TelemetryLogger       telemetry(cfg.telemetry_dir);

    Recommendation last_rec{};
    last_rec.action = Action::Flat;

    Logger::info("Pipeline initialised. Waiting for market data…");
    Logger::debug("Components: CandleStore, SwingDetector, StructureEngine, "
                  "FvgDetector, LiquidityMap, FeatureEngine, RegimeDetector, "
                  "SessionEngine, PolicyAggregator, RiskQualityGates, "
                  "UserStateReader, SweepReversalStrategy, TelemetryLogger");

    // Stub tick: one iteration then exit.
    // Replace with Boost.Asio WebSocket loop in Phase 7.
    std::this_thread::sleep_for(std::chrono::seconds(1));
    Logger::info("tick — no market data yet; exiting stub loop.");

    (void)store; (void)swing_det; (void)struct_eng; (void)fvg_det;
    (void)liq_map; (void)feat_eng; (void)regime_det; (void)session_eng;
    (void)policy; (void)gates; (void)user_reader; (void)sweep_strat;
    (void)telemetry; (void)last_rec;

    return 0;
}

// ── main ──────────────────────────────────────────────────────────────────────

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
    return run_live(cfg);
}
