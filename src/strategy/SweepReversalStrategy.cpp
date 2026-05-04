// Реализует: Rule R1, R2, R11; Pattern #1 (Liquidity Sweep)

#include "SweepReversalStrategy.h"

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

double SweepReversalStrategy::compute_confidence(int extra_confirmations)
{
    // base = 0.4 (минимальный сигнал: sweep + HTF bias)
    // +0.2 за каждое дополнительное подтверждение (FVG, LoE, доп. sweep)
    // cap = 1.0
    constexpr double kBase = 0.4;
    constexpr double kStep = 0.2;
    constexpr double kCap  = 1.0;
    return std::min(kBase + kStep * static_cast<double>(extra_confirmations), kCap);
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
            ctx.liquidity_levels, ctx.features, ctx.config);

        if (!swept_ssl.empty()) {
            // Подсчёт подтверждений
            int extra = 0;

            // Подтверждение: активная bullish FVG (Pattern #5 + R4)
            if (has_active_bull_fvg(ctx.active_zones)) ++extra;

            // Подтверждение: LoE pass (Rule R6/R25)
            if (ctx.features.loe_pass) ++extra;

            // Подтверждение: несколько снятых SSL уровней (Pattern #1)
            if (swept_ssl.size() > 1) ++extra;

            // Подтверждение: скрытая бычья дивергенция RSI (Rule R15)
            if (ctx.features.rsi_hidden_div_bull) ++extra;

            // Формирование rationale со ссылкой на правила (Самопроверка 4)
            std::ostringstream rationale;
            rationale << "Rule R1: SSL sweep confirmed";
            rationale << "; discount eq=" << ctx.features.eq_position;
            if (extra > 0) {
                rationale << "; extra_confirmations=" << extra;
                if (has_active_bull_fvg(ctx.active_zones)) rationale << " [FVG_Bull]";
                if (ctx.features.loe_pass)                 rationale << " [LoE]";
                if (ctx.features.rsi_hidden_div_bull)      rationale << " [HiddenDiv]";
            }

            StrategySignal sig{};
            sig.strategy_id       = id();
            sig.action            = Action::Long;
            sig.confidence        = compute_confidence(extra);
            sig.setup_kind        = SetupKind::Sweep;
            sig.tf_trigger        = ctx.config.timeframes.empty()
                                        ? "5m"
                                        : ctx.config.timeframes.back().tf;
            sig.rationale         = rationale.str();
            sig.generated_at_ms   = ctx.current_time_ms;

            for (const auto& lv : swept_ssl)
                sig.contributing_events.push_back("SSL@" + std::to_string(lv.price));

            return sig;
        }
    }

    if (ctx.structure.bearish_structure) {
        const auto swept_bsl = find_swept_bsl_premium(
            ctx.liquidity_levels, ctx.features, ctx.config);

        if (!swept_bsl.empty()) {
            int extra = 0;

            if (has_active_bear_fvg(ctx.active_zones)) ++extra;
            if (ctx.features.loe_pass)                 ++extra;
            if (swept_bsl.size() > 1)                  ++extra;
            if (ctx.features.rsi_hidden_div_bear)      ++extra;

            std::ostringstream rationale;
            rationale << "Rule R2: BSL sweep confirmed";
            rationale << "; premium eq=" << ctx.features.eq_position;
            if (extra > 0) {
                rationale << "; extra_confirmations=" << extra;
                if (has_active_bear_fvg(ctx.active_zones)) rationale << " [FVG_Bear]";
                if (ctx.features.loe_pass)                  rationale << " [LoE]";
                if (ctx.features.rsi_hidden_div_bear)       rationale << " [HiddenDiv]";
            }

            StrategySignal sig{};
            sig.strategy_id       = id();
            sig.action            = Action::Short;
            sig.confidence        = compute_confidence(extra);
            sig.setup_kind        = SetupKind::Sweep;
            sig.tf_trigger        = ctx.config.timeframes.empty()
                                        ? "5m"
                                        : ctx.config.timeframes.back().tf;
            sig.rationale         = rationale.str();
            sig.generated_at_ms   = ctx.current_time_ms;

            for (const auto& lv : swept_bsl)
                sig.contributing_events.push_back("BSL@" + std::to_string(lv.price));

            return sig;
        }
    }

    return std::nullopt;
}
