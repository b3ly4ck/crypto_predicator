// Реализует: Rule R1, R2, R11; Pattern #1 (Liquidity Sweep)

#include "SweepReversalStrategy.h"
#include "strategy/SignalModifiers.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>

bool SweepReversalStrategy::is_ssl_type(LiquidityType t)
{
    // SSL — ликвидность под экстремумами (стопы лонгов): цель для LONG sweep
    return t == LiquidityType::SSL || t == LiquidityType::EQL ||
           t == LiquidityType::PDL || t == LiquidityType::PWL ||
           t == LiquidityType::PML;
}

bool SweepReversalStrategy::is_bsl_type(LiquidityType t)
{
    // BSL — ликвидность над экстремумами (стопы шортов): цель для SHORT sweep
    return t == LiquidityType::BSL || t == LiquidityType::EQH ||
           t == LiquidityType::PDH || t == LiquidityType::PWH ||
           t == LiquidityType::PMH;
}

std::vector<LiquidityLevel> SweepReversalStrategy::find_swept_ssl_discount(
    const std::vector<LiquidityLevel>& levels,
    const FeatureSnapshot&             features,
    const Config&                      config) const
{
    std::vector<LiquidityLevel> result;
    for (const auto& lv : levels) {
        if (!lv.swept) continue;
        if (!is_ssl_type(lv.type)) continue;
        // Rule R11: глубина прокола должна быть валидной (уже проверена в LiquidityMap)
        if (lv.sweep_depth_atr < config.minor_sweep_atr_mult) continue;
        // Rule R1: sweep должен быть в discount зоне (eq_position <= 0.5)
        if (!features.in_discount) continue;
        result.push_back(lv);
    }
    return result;
}

std::vector<LiquidityLevel> SweepReversalStrategy::find_swept_bsl_premium(
    const std::vector<LiquidityLevel>& levels,
    const FeatureSnapshot&             features,
    const Config&                      config) const
{
    std::vector<LiquidityLevel> result;
    for (const auto& lv : levels) {
        if (!lv.swept) continue;
        if (!is_bsl_type(lv.type)) continue;
        // Rule R11
        if (lv.sweep_depth_atr < config.minor_sweep_atr_mult) continue;
        // Rule R2: sweep должен быть в premium зоне (eq_position >= 0.5)
        if (!features.in_premium) continue;
        result.push_back(lv);
    }
    return result;
}

bool SweepReversalStrategy::has_active_bull_fvg(const std::vector<Zone>& zones)
{
    return std::any_of(zones.begin(), zones.end(), [](const Zone& z) {
        return z.type == ZoneType::FVG_Bull && z.fill_pct < 1.0 && z.fresh;
    });
}

bool SweepReversalStrategy::has_active_bear_fvg(const std::vector<Zone>& zones)
{
    return std::any_of(zones.begin(), zones.end(), [](const Zone& z) {
        return z.type == ZoneType::FVG_Bear && z.fill_pct < 1.0 && z.fresh;
    });
}

bool SweepReversalStrategy::has_entry_mbos(const StrategyContext& ctx,
                                           StructureEventType     type)
{
    return ctx.entry_structure_trigger.has_value() &&
           ctx.entry_structure_trigger.value() == type;
}

double SweepReversalStrategy::compute_confidence(bool has_mbos, bool has_fvg)
{
    constexpr double kBase = 0.35;
    constexpr double kMbos = 0.2;
    constexpr double kFvg  = 0.15;
    constexpr double kCap  = 1.0;

    double confidence = kBase;
    if (has_mbos) confidence += kMbos;
    if (has_fvg)  confidence += kFvg;
    return std::min(confidence, kCap);
}

std::optional<StrategySignal> SweepReversalStrategy::evaluate(const StrategyContext& ctx) const
{
    // Обязательный guard: запрещённые режимы (IStrategy rule)
    if (ctx.regime == Regime::Warmup ||
        ctx.regime == Regime::LowLiq ||
        ctx.regime == Regime::HighVol)
        return std::nullopt;

    // Проверка pattern_toggles
    const auto it = ctx.config.pattern_toggles.find("sweep_reversal");
    if (it != ctx.config.pattern_toggles.end() && !it->second)
        return std::nullopt;

    if (ctx.structure.bullish_structure) {
        const auto swept_ssl = find_swept_ssl_discount(
            ctx.swept_levels, ctx.features, ctx.config);

        if (!swept_ssl.empty()) {
            const bool has_mbos = has_entry_mbos(ctx, StructureEventType::mBOS_Up);
            const bool has_fvg  = has_active_bull_fvg(ctx.active_zones);

            // Формирование rationale со ссылкой на правила (Самопроверка 4)
            std::ostringstream rationale;
            rationale << "Rule R1: SSL sweep confirmed";
            rationale << "; discount eq=" << ctx.features.eq_position;
            if (has_mbos || has_fvg) {
                rationale << "; confirmations";
                if (has_mbos) rationale << " [mBOS_Up]";
                if (has_fvg)  rationale << " [FVG_Bull]";
            }

            StrategySignal sig{};
            sig.strategy_id       = id();
            sig.action            = Action::Long;
            sig.confidence        = compute_confidence(has_mbos, has_fvg);
            sig.setup_kind        = SetupKind::Sweep;
            sig.tf_trigger        = ctx.config.timeframes.empty()
                                        ? "5m"
                                        : ctx.config.timeframes.back().tf;
            sig.rationale         = rationale.str();
            sig.generated_at_ms   = ctx.current_time_ms;

            for (const auto& lv : swept_ssl)
                sig.contributing_events.push_back("SSL@" + std::to_string(lv.price));

            {
                std::ostringstream ctx_tags;
                sig.confidence = signal_modifiers::apply_context_confidence(
                    sig.action, sig.confidence, ctx.features, ctx.config, ctx_tags);
                sig.rationale += ctx_tags.str();
            }
            const auto cur_l = ctx.store.get_last(sig.tf_trigger);
            if (cur_l.has_value())
                signal_modifiers::fill_atr_risk_levels(
                    sig.action, *cur_l, ctx.features.atr_14, ctx.config, sig);

            return sig;
        }
    }

    if (ctx.structure.bearish_structure) {
        const auto swept_bsl = find_swept_bsl_premium(
            ctx.swept_levels, ctx.features, ctx.config);

        if (!swept_bsl.empty()) {
            const bool has_mbos = has_entry_mbos(ctx, StructureEventType::mBOS_Down);
            const bool has_fvg  = has_active_bear_fvg(ctx.active_zones);

            std::ostringstream rationale;
            rationale << "Rule R2: BSL sweep confirmed";
            rationale << "; premium eq=" << ctx.features.eq_position;
            if (has_mbos || has_fvg) {
                rationale << "; confirmations";
                if (has_mbos) rationale << " [mBOS_Down]";
                if (has_fvg)  rationale << " [FVG_Bear]";
            }

            StrategySignal sig{};
            sig.strategy_id       = id();
            sig.action            = Action::Short;
            sig.confidence        = compute_confidence(has_mbos, has_fvg);
            sig.setup_kind        = SetupKind::Sweep;
            sig.tf_trigger        = ctx.config.timeframes.empty()
                                        ? "5m"
                                        : ctx.config.timeframes.back().tf;
            sig.rationale         = rationale.str();
            sig.generated_at_ms   = ctx.current_time_ms;

            for (const auto& lv : swept_bsl)
                sig.contributing_events.push_back("BSL@" + std::to_string(lv.price));

            {
                std::ostringstream ctx_tags;
                sig.confidence = signal_modifiers::apply_context_confidence(
                    sig.action, sig.confidence, ctx.features, ctx.config, ctx_tags);
                sig.rationale += ctx_tags.str();
            }
            const auto cur_s = ctx.store.get_last(sig.tf_trigger);
            if (cur_s.has_value())
                signal_modifiers::fill_atr_risk_levels(
                    sig.action, *cur_s, ctx.features.atr_14, ctx.config, sig);

            return sig;
        }
    }

    return std::nullopt;
}
