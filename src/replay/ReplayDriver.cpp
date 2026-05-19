#include "ReplayDriver.h"

#include "../detection/PremiumDiscountCalc.h"
#include "../detection/StructureEngine.h"
#include "../detection/SwingDetector.h"
#include "../features/FeatureEngine.h"
#include "../policy/PolicyAggregator.h"
#include "../regime/RegimeDetector.h"
#include "../store/CandleStore.h"
#include "../store/LiquidityMap.h"
#include "../strategy/IStrategy.h"
#include "../strategy/SweepReversalStrategy.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace {

// ── JSON helpers ────────────────────────────────────────────────────────────

const char* action_to_str(Action action) {
    switch (action) {
        case Action::Long:  return "LONG";
        case Action::Short: return "SHORT";
        case Action::Flat:  return "FLAT";
    }
    return "UNKNOWN";
}

const char* setup_kind_to_str(SetupKind setup) {
    switch (setup) {
        case SetupKind::Sweep:   return "Sweep";
        case SetupKind::Unknown: return "Unknown";
    }
    return "Unknown";
}

Candle candle_from_json(const nlohmann::json& j) {
    Candle c{};
    c.open_time_ms  = j.at("open_time_ms").get<int64_t>();
    c.close_time_ms = j.at("close_time_ms").get<int64_t>();
    c.open          = j.at("open").get<double>();
    c.high          = j.at("high").get<double>();
    c.low           = j.at("low").get<double>();
    c.close         = j.at("close").get<double>();
    c.volume        = j.at("volume").get<double>();
    c.symbol        = j.value("symbol",    "UNKNOWN");
    c.timeframe     = j.value("timeframe", "5m");
    c.is_synthetic  = j.value("is_synthetic", false);
    return c;
}

std::string make_output_path() {
    const std::time_t ts = std::time(nullptr);
    return "artifacts/replay_" + std::to_string(ts) + ".jsonl";
}

std::string rec_to_jsonl(const Recommendation& rec) {
    nlohmann::json j;
    j["action"] = action_to_str(rec.action);
    j["confidence"] = rec.confidence;
    j["ttl_ms"] = rec.ttl_ms == std::numeric_limits<int64_t>::max()
        ? nlohmann::json("event_driven")
        : nlohmann::json(rec.ttl_ms);
    j["rationale"] = rec.rationale;
    j["invalidation"] = rec.invalidation;
    j["pattern_ids"] = rec.pattern_ids;
    j["quality_flags"] = rec.quality_flags;
    j["generated_at_ms"] = rec.generated_at_ms;
    j["symbol"] = rec.symbol;
    j["tf_trigger"] = rec.tf_trigger;
    j["context_alignment"] = rec.context_alignment;
    j["setup_kind"] = setup_kind_to_str(rec.setup_kind);
    return j.dump();
}

}  // namespace

// ── Ctor ────────────────────────────────────────────────────────────────────

ReplayDriver::ReplayDriver(const Config& config) : cfg_(config) {}

// ── Public API ──────────────────────────────────────────────────────────────

const std::vector<Recommendation>& ReplayDriver::last_recommendations() const {
    return last_recs_;
}

void ReplayDriver::run(const std::string& candles_file) {
    last_recs_.clear();

    // Determine TF roles
    const std::string e_tf = entry_tf();
    const std::string c_tf = context_tf();
    const std::string d_tf = direction_tf();

    // Initialise all pipeline components
    CandleStore            store(cfg_);
    SwingDetector          swing_det(cfg_);
    StructureEngine        struct_eng(cfg_);
    LiquidityMap           liq_map(cfg_);
    FeatureEngine          feat_eng(cfg_);
    RegimeDetector         regime_det(cfg_);
    PolicyAggregator       policy(cfg_);
    SweepReversalStrategy       sweep_strat;  // stateless — config comes via StrategyContext
    const std::array<const IStrategy*, 1> strategies = {
        &sweep_strat
    };

    // Seed boredom gate so it doesn't block from t=0 (no structure event yet)
    // Sentinel (-1) means "never" — gate inactive until first event.

    // State persisted across candles
    Recommendation   last_rec{};
    last_rec.action = Action::Flat;

    int64_t last_entry_mbos_up_ms   = -1;
    int64_t last_entry_mbos_down_ms = -1;

    // ── Load candles ────────────────────────────────────────────────────────
    auto candles = load_candles(candles_file);
    if (candles.empty()) return;

    std::sort(candles.begin(), candles.end(),
              [](const Candle& a, const Candle& b) {
                  return a.open_time_ms < b.open_time_ms;
              });

    const std::string out_path = make_output_path();
    std::filesystem::create_directories(std::filesystem::path(out_path).parent_path());
    std::ofstream out(out_path, std::ios::trunc);
    if (!out.is_open()) {
        std::cerr << "[ReplayDriver] Cannot open output file: " << out_path << '\n';
        return;
    }
    std::cout << "[ReplayDriver] Writing recommendations to " << out_path << '\n';

    // ── Main loop ────────────────────────────────────────────────────────────
    for (const auto& candle : candles) {
        const std::string& tf = candle.timeframe;

        // 1. Ingest candle into store (push uses candle.timeframe internally)
        store.push(candle);

        // 2. Swing detection
        auto swing = swing_det.on_candle(candle, tf);

        // 3. If swing: update structure + liquidity map
        if (swing) {
            // Add as BSL (buy-side liquidity) if swing high, SSL if swing low
            LiquidityLevel level{};
            level.type           = swing->is_high ? LiquidityType::BSL : LiquidityType::SSL;
            level.price          = swing->price;
            level.formed_time_ms = swing->time_ms;
            level.swept          = false;
            level.sweep_depth_atr = 0.0;
            level.timeframe      = tf;
            liq_map.add_level(level);

            // StructureEngine processes provisional swings too (it filters internally)
            const auto bos_events = struct_eng.on_swing(*swing, tf);
            for (const auto& bos : bos_events) {
                if (tf == e_tf && bos.mode == BosMode::Loose) {
                    if (bos.type == StructureEventType::BOS_Up)
                        last_entry_mbos_up_ms = candle.open_time_ms;
                    else if (bos.type == StructureEventType::BOS_Down)
                        last_entry_mbos_down_ms = candle.open_time_ms;
                }
            }
        }

        // 5. Produce recommendation only on entry-TF candles
        if (tf != e_tf) continue;

        const auto struct_state = struct_eng.get_state(d_tf);

        FeatureSnapshot features =
            feat_eng.compute(store, e_tf, &struct_state);
        features.htf_bias = FeatureEngine::htf_bias_from_structure(
            struct_eng.get_state(c_tf));

        // 7. Sweep detection — mark levels in LiquidityMap using current ATR
        (void)liq_map.try_mark_sweeps(candle.high, features.atr_14, tf,
                                       candle.open_time_ms, false);
        (void)liq_map.try_mark_sweeps(candle.low,  features.atr_14, tf,
                                       candle.open_time_ms, false);

        // 8. Active / swept liquidity levels on entry TF
        const auto active_levels = liq_map.get_active_levels(tf);
        const auto swept_levels  = liq_map.get_swept_levels(tf);

        // 9. Regime classification
        const Regime regime = regime_det.classify(features, struct_state, d_tf);

        const std::string session_tag = "OFF";

        std::optional<StructureEventType> entry_structure_trigger;
        {
            const int64_t entry_bar_ms = PolicyAggregator::tf_duration_ms(e_tf);
            const int64_t trig_ttl_ms =
                static_cast<int64_t>(cfg_.entry_trigger_ttl_bars) * entry_bar_ms;
            const int64_t now_ms = candle.open_time_ms;

            const bool up_fresh =
                last_entry_mbos_up_ms >= 0 &&
                (now_ms - last_entry_mbos_up_ms) <= trig_ttl_ms;
            const bool dn_fresh =
                last_entry_mbos_down_ms >= 0 &&
                (now_ms - last_entry_mbos_down_ms) <= trig_ttl_ms;

            if (up_fresh && dn_fresh) {
                if (last_entry_mbos_up_ms >= last_entry_mbos_down_ms)
                    entry_structure_trigger = StructureEventType::mBOS_Up;
                else
                    entry_structure_trigger = StructureEventType::mBOS_Down;
            } else if (up_fresh) {
                entry_structure_trigger = StructureEventType::mBOS_Up;
            } else if (dn_fresh) {
                entry_structure_trigger = StructureEventType::mBOS_Down;
            }
        }

        // 11. Collect strategy signals (polymorphic IStrategy calls)
        StrategyContext ctx{
            store,
            features,
            regime,
            struct_state,
            active_levels,
            swept_levels,
            session_tag,
            candle.open_time_ms,
            cfg_,
            entry_structure_trigger
        };

        std::vector<StrategySignal> signals;
        for (const IStrategy* strategy : strategies) {
            if (auto sig = strategy->evaluate(ctx)) {
                signals.push_back(std::move(*sig));
            }
        }

        // 12. Policy aggregation
        Recommendation rec = policy.aggregate(
            signals, features, regime, last_rec, candle.open_time_ms);

        last_recs_.push_back(rec);
        last_rec = rec;

        out << rec_to_jsonl(rec) << '\n';
    }
}

// ── Private helpers ──────────────────────────────────────────────────────────

std::vector<Candle> ReplayDriver::load_candles(const std::string& path) const {
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "[ReplayDriver] Cannot open candle file: " << path << '\n';
        return {};
    }
    try {
        const auto j = nlohmann::json::parse(file);
        std::vector<Candle> result;
        result.reserve(j.size());
        for (const auto& item : j) {
            result.push_back(candle_from_json(item));
        }
        return result;
    } catch (const std::exception& e) {
        std::cerr << "[ReplayDriver] JSON parse error: " << e.what() << '\n';
        return {};
    }
}

std::string ReplayDriver::entry_tf() const {
    for (const auto& tfe : cfg_.timeframes) {
        if (tfe.role == "entry") return tfe.tf;
    }
    if (!cfg_.timeframes.empty()) return cfg_.timeframes.back().tf;
    return "5m";
}

std::string ReplayDriver::context_tf() const {
    for (const auto& tfe : cfg_.timeframes) {
        if (tfe.role == "context") return tfe.tf;
    }
    if (!cfg_.timeframes.empty()) return cfg_.timeframes.front().tf;
    return "4H";
}

std::string ReplayDriver::direction_tf() const {
    for (const auto& tfe : cfg_.timeframes) {
        if (tfe.role == "direction") return tfe.tf;
    }
    // Fallback: use entry TF for structure state if no explicit direction TF
    return entry_tf();
}

