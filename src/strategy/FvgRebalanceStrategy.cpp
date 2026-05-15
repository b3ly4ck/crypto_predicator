// Реализует: Rule R4, R23; Pattern #5 (FVG rebalance).

#include "FvgRebalanceStrategy.h"
#include "strategy/SignalModifiers.h"

#include <algorithm>
#include <sstream>
#include <string>
#include <utility>

namespace {

constexpr double kBaseConfidence = 0.4;
constexpr double kFvgMidFillLevel = 0.5;

}  // namespace

bool FvgRebalanceStrategy::is_blocked_regime(Regime regime)
{
    return regime == Regime::Warmup ||
           regime == Regime::LowLiq ||
           regime == Regime::HighVol;
}

bool FvgRebalanceStrategy::is_enabled(const Config& config)
{
    const auto it = config.pattern_toggles.find("fvg_rebalance");
    return it == config.pattern_toggles.end() || it->second;
}

std::string FvgRebalanceStrategy::entry_tf(const Config& config)
{
    for (const auto& tfe : config.timeframes) {
        if (tfe.role == "entry") return tfe.tf;
    }
    if (!config.timeframes.empty()) return config.timeframes.back().tf;
    return "5m";
}

double FvgRebalanceStrategy::confidence_weight(double fill_pct, const Config& config)
{
    const double fp = std::clamp(fill_pct, 0.0, 1.0);
    if (fp <= kFvgMidFillLevel) {
        const double t = fp / kFvgMidFillLevel;
        return config.fvg_weights.start +
               t * (config.fvg_weights.mid - config.fvg_weights.start);
    }

    const double t = (fp - kFvgMidFillLevel) / kFvgMidFillLevel;
    return config.fvg_weights.mid +
           t * (config.fvg_weights.full - config.fvg_weights.mid);
}

std::optional<FvgRebalanceStrategy::FvgTouch> FvgRebalanceStrategy::touch_fvg(
    const Zone&   zone,
    const Candle& current,
    const Config& config)
{
    const double zone_size = zone.price_top - zone.price_bottom;
    if (zone_size <= 0.0) return std::nullopt;
    if (zone.setup_kind != SetupKind::FVG) return std::nullopt;
    if (!zone.fresh) return std::nullopt;

    FvgTouch touch{};
    touch.zone = zone;

    if (zone.type == ZoneType::FVG_Bull) {
        // Та же модель, что в FvgDetector::check_touch(): вход сверху вниз.
        if (current.low >= zone.price_top) return std::nullopt;
        touch.touch_price = current.low;
        touch.fill_pct = std::clamp((zone.price_top - current.low) / zone_size,
                                    0.0,
                                    1.0);
    } else if (zone.type == ZoneType::FVG_Bear) {
        // Bearish FVG тестируется снизу вверх.
        if (current.high <= zone.price_bottom) return std::nullopt;
        touch.touch_price = current.high;
        touch.fill_pct = std::clamp((current.high - zone.price_bottom) / zone_size,
                                    0.0,
                                    1.0);
    } else {
        return std::nullopt;
    }

    touch.confidence = kBaseConfidence * confidence_weight(touch.fill_pct, config);
    return touch;
}

std::optional<FvgRebalanceStrategy::FvgTouch> FvgRebalanceStrategy::best_touched_fvg(
    const std::vector<Zone>& zones,
    const Candle&            current,
    ZoneType                 type,
    const Config&            config)
{
    std::optional<FvgTouch> best;
    for (const auto& zone : zones) {
        if (zone.type != type) continue;
        auto touch = touch_fvg(zone, current, config);
        if (!touch.has_value()) continue;
        if (!best.has_value() || touch->confidence > best->confidence) {
            best = std::move(touch);
        }
    }
    return best;
}

std::optional<StrategySignal> FvgRebalanceStrategy::evaluate(
    const StrategyContext& ctx) const
{
    if (is_blocked_regime(ctx.regime)) return std::nullopt;
    if (!is_enabled(ctx.config)) return std::nullopt;

    const auto current = ctx.store.get_last(entry_tf(ctx.config));
    if (!current.has_value()) return std::nullopt;

    const auto build_signal = [&](Action action, const FvgTouch& touch) {
        std::ostringstream rationale;
        rationale << "Rule R4/R23: FVG rebalance";
        rationale << "; fill_pct=" << touch.fill_pct;
        rationale << "; weight=" << confidence_weight(touch.fill_pct, ctx.config);

        StrategySignal sig{};
        sig.strategy_id     = id();
        sig.action          = action;
        sig.confidence      = touch.confidence;
        sig.setup_kind      = SetupKind::FVG;
        sig.tf_trigger      = entry_tf(ctx.config);
        sig.rationale       = rationale.str();
        sig.generated_at_ms = ctx.current_time_ms;
        const std::string event_prefix =
            touch.zone.type == ZoneType::FVG_Bull ? "FVG_Bull@" : "FVG_Bear@";
        sig.contributing_events.push_back(event_prefix +
                                          std::to_string(touch.zone.price_bottom) +
                                          "-" +
                                          std::to_string(touch.zone.price_top));

        {
            std::ostringstream ctx_tags;
            sig.confidence = signal_modifiers::apply_context_confidence(
                sig.action, sig.confidence, ctx.features, ctx.config, ctx_tags);
            sig.rationale += ctx_tags.str();
        }
        signal_modifiers::fill_atr_risk_levels(
            sig.action, *current, ctx.features.atr_14, ctx.config, sig);
        return sig;
    };

    if (ctx.structure.bullish_structure) {
        const auto touch = best_touched_fvg(ctx.active_zones,
                                            *current,
                                            ZoneType::FVG_Bull,
                                            ctx.config);
        if (touch.has_value()) {
            return build_signal(Action::Long, *touch);
        }
    }

    if (ctx.structure.bearish_structure) {
        const auto touch = best_touched_fvg(ctx.active_zones,
                                            *current,
                                            ZoneType::FVG_Bear,
                                            ctx.config);
        if (touch.has_value()) {
            return build_signal(Action::Short, *touch);
        }
    }

    return std::nullopt;
}
