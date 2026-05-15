// Реализует: Rule R3; использует entry loose BOS как локальный mBOS-триггер.

#include "TrendContinuationStrategy.h"
#include "strategy/SignalModifiers.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace {

constexpr double kBaseConfidence = 0.4;
constexpr double kConfirmationStep = 0.15;
constexpr double kMaxConfidence = 1.0;
constexpr double kFallbackLevelTolerancePct = 0.001;
constexpr double kMinTolerance = 1e-9;

double level_tolerance(double level, double atr)
{
    if (atr > 0.0) return atr;
    return std::max(std::abs(level) * kFallbackLevelTolerancePct, kMinTolerance);
}

}  // namespace

bool TrendContinuationStrategy::is_blocked_regime(Regime regime)
{
    return regime == Regime::Warmup ||
           regime == Regime::LowLiq ||
           regime == Regime::HighVol;
}

bool TrendContinuationStrategy::is_enabled(const Config& config)
{
    const auto it = config.pattern_toggles.find("trend_continuation");
    return it == config.pattern_toggles.end() || it->second;
}

std::string TrendContinuationStrategy::entry_tf(const Config& config)
{
    for (const auto& tfe : config.timeframes) {
        if (tfe.role == "entry") return tfe.tf;
    }
    if (!config.timeframes.empty()) return config.timeframes.back().tf;
    return "5m";
}

bool TrendContinuationStrategy::has_entry_trigger(const StrategyContext& ctx,
                                                  StructureEventType     type)
{
    return ctx.entry_structure_trigger.has_value() &&
           ctx.entry_structure_trigger.value() == type;
}

bool TrendContinuationStrategy::correction_touched_level(const Candle& candle,
                                                         double        level,
                                                         double        atr,
                                                         bool          long_side)
{
    const double tolerance = level_tolerance(level, atr);
    const bool overlaps_level_zone =
        candle.low <= level + tolerance && candle.high >= level - tolerance;
    if (!overlaps_level_zone) return false;

    // Для продолжения нужен отбой от support/resistance, а не закрытие за уровнем.
    return long_side ? candle.close >= level : candle.close <= level;
}

bool TrendContinuationStrategy::has_fvg_in_level_zone(const std::vector<Zone>& zones,
                                                      ZoneType                 type,
                                                      double                   level,
                                                      double                   atr)
{
    const double tolerance = level_tolerance(level, atr);
    return std::any_of(zones.begin(), zones.end(), [&](const Zone& z) {
        if (z.type != type) return false;
        if (z.setup_kind != SetupKind::FVG) return false;
        if (!z.fresh || z.fill_pct >= 1.0) return false;
        return z.price_bottom <= level + tolerance &&
               z.price_top >= level - tolerance;
    });
}

double TrendContinuationStrategy::compute_confidence(int confirmations)
{
    return std::min(kBaseConfidence +
                        kConfirmationStep * static_cast<double>(confirmations),
                    kMaxConfidence);
}

std::optional<StrategySignal> TrendContinuationStrategy::evaluate(
    const StrategyContext& ctx) const
{
    if (is_blocked_regime(ctx.regime)) return std::nullopt;
    if (!is_enabled(ctx.config)) return std::nullopt;

    const auto current = ctx.store.get_last(entry_tf(ctx.config));
    if (!current.has_value()) return std::nullopt;

    if (ctx.structure.bullish_structure &&
        ctx.structure.last_hl.has_value() &&
        has_entry_trigger(ctx, StructureEventType::mBOS_Up) &&
        correction_touched_level(*current,
                                 ctx.structure.last_hl.value(),
                                 ctx.features.atr_14,
                                 /*long_side=*/true)) {

        const bool fvg_confirmed = has_fvg_in_level_zone(ctx.active_zones,
                                                         ZoneType::FVG_Bull,
                                                         ctx.structure.last_hl.value(),
                                                         ctx.features.atr_14);
        int confirmations = 0;
        if (ctx.features.loe_pass)    ++confirmations;
        if (fvg_confirmed)            ++confirmations;
        if (ctx.features.in_killzone) ++confirmations;

        std::ostringstream rationale;
        rationale << "Rule R3: bullish trend continuation";
        rationale << "; last_hl=" << ctx.structure.last_hl.value();
        rationale << "; entry mBOS up";
        if (confirmations > 0) {
            rationale << "; confirmations=" << confirmations;
            if (ctx.features.loe_pass)    rationale << " [LoE]";
            if (fvg_confirmed)            rationale << " [FVG_Bull]";
            if (ctx.features.in_killzone) rationale << " [KZ]";
        }

        StrategySignal sig{};
        sig.strategy_id     = id();
        sig.action          = Action::Long;
        sig.confidence      = compute_confidence(confirmations);
        sig.setup_kind      = SetupKind::BOS;
        sig.tf_trigger      = entry_tf(ctx.config);
        sig.rationale       = rationale.str();
        sig.generated_at_ms = ctx.current_time_ms;
        sig.contributing_events.push_back("mBOS_Up@" + sig.tf_trigger);
        sig.contributing_events.push_back("HL@" +
                                          std::to_string(ctx.structure.last_hl.value()));

        {
            std::ostringstream ctx_tags;
            sig.confidence = signal_modifiers::apply_context_confidence(
                sig.action, sig.confidence, ctx.features, ctx.config, ctx_tags);
            sig.rationale += ctx_tags.str();
        }
        signal_modifiers::fill_atr_risk_levels(
            sig.action, *current, ctx.features.atr_14, ctx.config, sig);
        return sig;
    }

    if (ctx.structure.bearish_structure &&
        ctx.structure.last_lh.has_value() &&
        has_entry_trigger(ctx, StructureEventType::mBOS_Down) &&
        correction_touched_level(*current,
                                 ctx.structure.last_lh.value(),
                                 ctx.features.atr_14,
                                 /*long_side=*/false)) {

        const bool fvg_confirmed = has_fvg_in_level_zone(ctx.active_zones,
                                                         ZoneType::FVG_Bear,
                                                         ctx.structure.last_lh.value(),
                                                         ctx.features.atr_14);
        int confirmations = 0;
        if (ctx.features.loe_pass)    ++confirmations;
        if (fvg_confirmed)            ++confirmations;
        if (ctx.features.in_killzone) ++confirmations;

        std::ostringstream rationale;
        rationale << "Rule R3: bearish trend continuation";
        rationale << "; last_lh=" << ctx.structure.last_lh.value();
        rationale << "; entry mBOS down";
        if (confirmations > 0) {
            rationale << "; confirmations=" << confirmations;
            if (ctx.features.loe_pass)    rationale << " [LoE]";
            if (fvg_confirmed)            rationale << " [FVG_Bear]";
            if (ctx.features.in_killzone) rationale << " [KZ]";
        }

        StrategySignal sig{};
        sig.strategy_id     = id();
        sig.action          = Action::Short;
        sig.confidence      = compute_confidence(confirmations);
        sig.setup_kind      = SetupKind::BOS;
        sig.tf_trigger      = entry_tf(ctx.config);
        sig.rationale       = rationale.str();
        sig.generated_at_ms = ctx.current_time_ms;
        sig.contributing_events.push_back("mBOS_Down@" + sig.tf_trigger);
        sig.contributing_events.push_back("LH@" +
                                          std::to_string(ctx.structure.last_lh.value()));

        {
            std::ostringstream ctx_tags;
            sig.confidence = signal_modifiers::apply_context_confidence(
                sig.action, sig.confidence, ctx.features, ctx.config, ctx_tags);
            sig.rationale += ctx_tags.str();
        }
        signal_modifiers::fill_atr_risk_levels(
            sig.action, *current, ctx.features.atr_14, ctx.config, sig);
        return sig;
    }

    return std::nullopt;
}
