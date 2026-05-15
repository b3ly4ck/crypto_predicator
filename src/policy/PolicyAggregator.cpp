// Реализует: Rule R5 (OTE gate), R7 (anti-churn), R8 (risk gate), R24 (TTL)
// Контракт: docs/contracts/POLICY_TTL_LOGIC.md

#include "PolicyAggregator.h"

#include <algorithm>
#include <cassert>
#include <climits>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

// ---------------------------------------------------------------------------
// tf_duration_ms — локальная копия (не зависим от store)
// ---------------------------------------------------------------------------

int64_t PolicyAggregator::tf_duration_ms(const std::string& tf)
{
    static const std::unordered_map<std::string, int64_t> kDur = {
        {"1m",   60'000LL},  {"3m",   180'000LL}, {"5m",   300'000LL},
        {"15m",  900'000LL}, {"30m",  1'800'000LL},
        {"1H",   3'600'000LL},{"2H",  7'200'000LL},{"4H",  14'400'000LL},
        {"6H",   21'600'000LL},{"12H", 43'200'000LL},{"1D", 86'400'000LL},
    };
    const auto it = kDur.find(tf);
    if (it == kDur.end())
        throw std::invalid_argument("PolicyAggregator: unknown timeframe: " + tf);
    return it->second;
}

// ---------------------------------------------------------------------------
// PolicyAggregator
// ---------------------------------------------------------------------------

PolicyAggregator::PolicyAggregator(const Config& config) : cfg_(config) {}

// ---------------------------------------------------------------------------
// Вспомогательные
// ---------------------------------------------------------------------------

std::string PolicyAggregator::pattern_id_str(const StrategySignal& sig)
{
    const std::string kind = [&] {
        switch (sig.setup_kind) {
            case SetupKind::OB:      return std::string("OB");
            case SetupKind::FVG:     return std::string("FVG");
            case SetupKind::BOS:     return std::string("BOS");
            case SetupKind::Sweep:   return std::string("Sweep");
            case SetupKind::PO3:     return std::string("PO3");
            case SetupKind::Range:   return std::string("Range");
            case SetupKind::Unknown: return std::string("Unknown");
        }
        return std::string("Unknown");
    }();
    return kind + "@" + sig.tf_trigger;
}

std::string PolicyAggregator::context_alignment(Action action, HtfBias htf_bias)
{
    if ((action == Action::Long  && htf_bias == HtfBias::Bullish) ||
        (action == Action::Short && htf_bias == HtfBias::Bearish))
        return "aligned";
    if ((action == Action::Long  && htf_bias == HtfBias::Bearish) ||
        (action == Action::Short && htf_bias == HtfBias::Bullish))
        return "counter";
    return "neutral";
}

double PolicyAggregator::alignment_confidence_mult(Action action, HtfBias htf_bias)
{
    const std::string alignment = context_alignment(action, htf_bias);
    if (alignment == "aligned") return 1.15;
    if (alignment == "counter") return 0.7;
    return 1.0;
}

Recommendation PolicyAggregator::make_forced_flat(
    std::vector<std::string> quality_flags,
    const std::string&       rationale,
    const FeatureSnapshot&   features,
    Regime                   regime,
    int64_t                  current_time_ms,
    int64_t                  ttl_ms) const
{
    Recommendation rec{};
    rec.action            = Action::Flat;
    rec.confidence        = 0.0;
    rec.ttl_ms            = ttl_ms;
    rec.rationale         = rationale;
    rec.invalidation      = {};
    rec.session_tag       = features.session_tag;
    rec.context_alignment = "neutral";
    rec.quality_flags     = std::move(quality_flags);
    rec.generated_at_ms   = current_time_ms;
    rec.regime            = regime;
    rec.symbol            = cfg_.symbols.empty() ? "" : cfg_.symbols.front();
    rec.tf_trigger        = cfg_.timeframes.empty() ? "" : cfg_.timeframes.back().tf;
    return rec;
}

// ---------------------------------------------------------------------------
// Rule R24: compute_ttl
// Числовые константы только через cfg_ — не захардкожены (Самопроверка 4)
// ---------------------------------------------------------------------------

int64_t PolicyAggregator::compute_ttl(const StrategySignal& signal,
                                      int64_t               current_time_ms) const
{
    constexpr int64_t kMsPerMin    = 60'000LL;
    constexpr int64_t kFallbackMin = 15;

    switch (signal.setup_kind) {

        case SetupKind::OB: {
            // До конца текущего бара + ob_extra_bars баров (POLICY_TTL_LOGIC.md)
            const int64_t dur            = tf_duration_ms(signal.tf_trigger);
            const int64_t bar_open       = (current_time_ms / dur) * dur;
            const int64_t bar_close      = bar_open + dur;
            const int64_t extra          = static_cast<int64_t>(cfg_.ttl.ob_extra_bars) * dur;
            return bar_close + extra;
        }

        case SetupKind::FVG:
            return current_time_ms + static_cast<int64_t>(cfg_.ttl.fvg_ttl_min) * kMsPerMin;

        case SetupKind::BOS:
            // Событийный TTL — рекомендация живёт до следующего BOS против сценария
            // В JSON/CLI output → "event_driven" (POLICY_TTL_LOGIC.md §Сериализация)
            return INT64_MAX;

        case SetupKind::Sweep:
            return current_time_ms + static_cast<int64_t>(cfg_.ttl.sweep_ttl_min) * kMsPerMin;

        case SetupKind::PO3:
            return current_time_ms + static_cast<int64_t>(cfg_.ttl.po3_ttl_min) * kMsPerMin;

        case SetupKind::Range:
            // POLICY_TTL_LOGIC.md зафиксировано: range_ttl_min — отдельный ключ, не fallback po3
            return current_time_ms + static_cast<int64_t>(cfg_.ttl.range_ttl_min) * kMsPerMin;

        case SetupKind::Unknown:
        default:
            return current_time_ms + kFallbackMin * kMsPerMin;
    }
}

// ---------------------------------------------------------------------------
// Rule R7: anti-churn
// ---------------------------------------------------------------------------

bool PolicyAggregator::should_flip(const Recommendation& last,
                                   Action                new_action,
                                   double                new_confidence) const
{
    // Если предыдущее — FLAT, всегда разрешаем переход в LONG/SHORT
    if (last.action == Action::Flat) return true;
    // Если новое — тот же action (обновление confidence), не anti-churn
    if (new_action == last.action)   return true;
    // Разные направления: проверяем порог (R7)
    return (new_confidence - last.confidence) >= cfg_.confidence_delta_for_flip;
}

// ---------------------------------------------------------------------------
// Выбор лучшего сигнала
// POLICY_TTL_LOGIC.md: max confidence → при равенстве → min TTL
// ---------------------------------------------------------------------------

const StrategySignal& PolicyAggregator::resolve_best(
    const std::vector<StrategySignal>& signals,
    int64_t                            current_time_ms) const
{
    assert(!signals.empty());

    const StrategySignal* best = &signals.front();
    for (const auto& s : signals) {
        if (s.confidence > best->confidence) {
            best = &s;
        } else if (s.confidence == best->confidence) {
            // При равном confidence — берём более консервативный (меньший TTL)
            if (compute_ttl(s, current_time_ms) < compute_ttl(*best, current_time_ms))
                best = &s;
        }
    }
    return *best;
}

// ---------------------------------------------------------------------------
// aggregate — главный метод
// ---------------------------------------------------------------------------

Recommendation PolicyAggregator::aggregate(
    const std::vector<StrategySignal>& signals,
    const FeatureSnapshot&             features,
    Regime                             regime,
    const Recommendation&              last_rec,
    int64_t                            current_time_ms)
{
    const int64_t kMsPerMin    = 60'000LL;
    // Absolute expiry for short-lived forced-FLAT states (absolute timestamp)
    const int64_t short_ttl_ms = current_time_ms +
                                 static_cast<int64_t>(cfg_.ttl.fvg_ttl_min) * kMsPerMin;

    // =========================================================================
    // 0. Forced FLAT (bypass anti-churn)
    // =========================================================================

    // Rule R27: Warmup — ttl_ms = 0
    if (regime == Regime::Warmup)
        return make_forced_flat({"warmup"},
                                "Rule R27: warmup — insufficient data on all TF",
                                features, regime, current_time_ms, /*ttl_ms=*/0);

    // Rule R8: LowLiq
    if (regime == Regime::LowLiq)
        return make_forced_flat({"low_liq"},
                                "Rule R8: forced FLAT — low liquidity",
                                features, regime, current_time_ms, short_ttl_ms);

    // Rule R8: HighVol
    if (regime == Regime::HighVol)
        return make_forced_flat({"high_vol"},
                                "Rule R8: forced FLAT — high volatility",
                                features, regime, current_time_ms, short_ttl_ms);

    // =========================================================================
    // 1. Нет сигналов → FLAT
    // =========================================================================

    if (signals.empty())
        return make_forced_flat({},
                                "no strategy signals",
                                features, regime, current_time_ms, short_ttl_ms);

    // =========================================================================
    // 2. Выбрать лучший сигнал
    // =========================================================================

    std::vector<StrategySignal> adjusted_signals = signals;
    for (auto& signal : adjusted_signals) {
        const double mult = alignment_confidence_mult(signal.action, features.htf_bias);
        signal.confidence = std::min(signal.confidence * mult, 1.0);
    }

    const StrategySignal& best = resolve_best(adjusted_signals, current_time_ms);

    // =========================================================================
    // 3. Rule R5: OTE gate
    // Используем features.in_premium / features.in_discount (вычислены через конфиг)
    // Числа 0.5 / 0.62 / 0.79 не используются здесь напрямую (Самопроверка 4)
    // =========================================================================

    // FVG rebalance часто тестирует зону выше/ниже EQ; OTE по rolling-range не применяем (Rule R4/R23).
    const bool ote_applies = (best.setup_kind != SetupKind::FVG);

    if (ote_applies && best.action == Action::Long && features.in_premium)
        return make_forced_flat({"ote_gate"},
                                "Rule R5: OTE gate — LONG blocked in premium zone",
                                features, regime, current_time_ms, short_ttl_ms);

    if (ote_applies && best.action == Action::Short && features.in_discount)
        return make_forced_flat({"ote_gate"},
                                "Rule R5: OTE gate — SHORT blocked in discount zone",
                                features, regime, current_time_ms, short_ttl_ms);

    // =========================================================================
    // 4. Rule R7: anti-churn
    // =========================================================================

    if (!should_flip(last_rec, best.action, best.confidence))
        return last_rec;

    // =========================================================================
    // 5. Rule R24: compute TTL
    // =========================================================================

    const int64_t ttl_ms = compute_ttl(best, current_time_ms);

    // =========================================================================
    // 6. Build Recommendation
    // =========================================================================

    // Собрать pattern_ids всех сигналов (POLICY_TTL_LOGIC.md)
    std::vector<std::string> pattern_ids;
    for (const auto& s : adjusted_signals)
        pattern_ids.push_back(pattern_id_str(s));

    Recommendation rec{};
    rec.action            = best.action;
    rec.confidence        = best.confidence;
    rec.ttl_ms            = ttl_ms;
    rec.invalidation      = best.rationale;
    rec.rationale         = best.rationale;
    rec.session_tag       = features.session_tag;
    rec.pattern_ids       = std::move(pattern_ids);
    rec.context_alignment = context_alignment(best.action, features.htf_bias);
    rec.quality_flags     = {};
    rec.generated_at_ms   = current_time_ms;
    rec.symbol            = cfg_.symbols.empty() ? "" : cfg_.symbols.front();
    rec.tf_trigger        = best.tf_trigger;
    rec.regime            = regime;
    rec.setup_kind        = best.setup_kind;
    rec.stop_loss         = best.stop_loss;
    rec.take_profit_1     = best.take_profit_1;
    rec.take_profit_2     = best.take_profit_2;
    return rec;
}
