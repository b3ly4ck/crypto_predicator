#pragma once

// Логика R1 (LONG):
//   1. Не заблокированный режим (не Warmup/LowLiq/HighVol)
//   2. pattern_toggles["sweep_reversal"] == true
//   3. structure.bullish_structure == true (HTF bias bullish на direction TF)
//   4. Найти swept SSL/EQL/PDL в discount зоне (features.in_discount)
//   5. Sweep depth верифицирован: level.sweep_depth_atr >= config.minor_sweep_atr_mult
//   6. mBOS подтверждение опционально: без него сигнал остаётся допустимым
//   7. Confidence = 0.35 base +0.2 за mBOS +0.15 за FVG, cap 1.0
//
// Логика R2 (SHORT) — зеркально через BSL/EQH/PDH + premium + bearish_structure.

#include "IStrategy.h"

class SweepReversalStrategy final : public IStrategy {
public:
    std::string id() const override { return "sweep_reversal"; }

    std::optional<StrategySignal> evaluate(const StrategyContext& ctx) const override;

private:
    // --- вспомогательные методы ---

    // SSL-типы: ниже экстремумов (стопы лонгов)
    static bool is_ssl_type(LiquidityType t);
    // BSL-типы: выше экстремумов (стопы шортов)
    static bool is_bsl_type(LiquidityType t);

    // Swept SSL уровни в discount зоне (Rule R1)
    std::vector<LiquidityLevel> find_swept_ssl_discount(
        const std::vector<LiquidityLevel>& levels,
        const FeatureSnapshot&             features,
        const Config&                      config) const;

    // Swept BSL уровни в premium зоне (Rule R2)
    std::vector<LiquidityLevel> find_swept_bsl_premium(
        const std::vector<LiquidityLevel>& levels,
        const FeatureSnapshot&             features,
        const Config&                      config) const;

    // Есть ли активная (не заполненная полностью) bullish FVG в зонах
    static bool has_active_bull_fvg(const std::vector<Zone>& zones);
    // Есть ли активная bearish FVG
    static bool has_active_bear_fvg(const std::vector<Zone>& zones);

    static bool has_entry_mbos(const StrategyContext& ctx, StructureEventType type);

    // Confidence = min(0.35 + 0.2*mBOS + 0.15*FVG, 1.0)
    static double compute_confidence(bool has_mbos, bool has_fvg);
};
