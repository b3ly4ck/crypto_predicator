#pragma once

// Реализует: Rule R5 (OTE gate), R7 (anti-churn), R8 (risk gate), R24 (TTL)
// Контракт: docs/contracts/POLICY_TTL_LOGIC.md
//
// Алгоритм aggregate():
//   0. Forced FLAT: Warmup (R27) → ttl=0; LowLiq/HighVol (R8) → ttl короткий
//   1. Пустые сигналы → FLAT
//   2. Разрешить конфликт: выбрать best signal (max confidence, при равенстве — min TTL)
//   3. OTE gate (R5): Long заблокирован в premium, Short — в discount
//   4. Anti-churn (R7): смена action только при дельте confidence >= порог
//   5. Compute TTL по setup_kind (R24)
//   6. Сформировать Recommendation

#include "config/Config.h"
#include "domain/Types.h"

#include <cstdint>
#include <string>
#include <vector>

class PolicyAggregator {
public:
    explicit PolicyAggregator(const Config& config);

    Recommendation aggregate(
        const std::vector<StrategySignal>& signals,
        const FeatureSnapshot&             features,
        Regime                             regime,
        const Recommendation&              last_recommendation,
        int64_t                            current_time_ms);

private:
    const Config& cfg_;

    // Rule R7: разрешить смену action?
    // true → менять; false → удерживать предыдущую рекомендацию
    bool should_flip(const Recommendation& last,
                     Action                new_action,
                     double                new_confidence) const;

    // Rule R24: вычислить TTL для сигнала
    int64_t compute_ttl(const StrategySignal& signal, int64_t current_time_ms) const;

    // Выбрать лучший сигнал: max confidence, при равенстве — min TTL (более консервативный)
    const StrategySignal& resolve_best(const std::vector<StrategySignal>& signals,
                                       int64_t                            current_time_ms) const;

    // Контекстная согласованность signal с текущим режимом
    static std::string context_alignment(Action action, Regime regime);

    // Строка вида "Sweep@5m" для pattern_ids
    static std::string pattern_id_str(const StrategySignal& sig);

    // Вспомогательная функция: построить принудительный FLAT
    Recommendation make_forced_flat(std::vector<std::string> quality_flags,
                                    const std::string&       rationale,
                                    const FeatureSnapshot&   features,
                                    Regime                   regime,
                                    int64_t                  current_time_ms,
                                    int64_t                  ttl_ms) const;

    // Длительность TF в мс (дублирует CandleStore::tf_duration_ms, без зависимости на store)
    static int64_t tf_duration_ms(const std::string& tf);
};
