#pragma once

// Интерфейс стратегии и контекст вызова.
// ПРАВИЛО: каждая стратегия в evaluate() обязана вернуть nullopt если:
//   ctx.regime == Regime::Warmup  (недостаточно данных)
//   ctx.regime == Regime::LowLiq  (Rule R8)
//   ctx.regime == Regime::HighVol (Rule R8, если не переопределено конфигом)

#include "config/Config.h"
#include "detection/StructureEngine.h"
#include "domain/Types.h"
#include "store/CandleStore.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct StrategyContext {
    const CandleStore&                     store;
    const FeatureSnapshot&                 features;
    const Regime                           regime;
    // Структурное состояние TF с ролью "direction" (HTF bias для стратегий)
    const StructureEngine::StructureState& structure;
    const std::vector<Zone>&               active_zones;
    /// Несвипнутые уровни (LiquidityMap::get_active_levels).
    const std::vector<LiquidityLevel>&     liquidity_levels;
    /// Свипнутые уровни (LiquidityMap::get_swept_levels); нужны SweepReversalStrategy (Rule R1/R2).
    const std::vector<LiquidityLevel>&     swept_levels;
    const std::string&                     session_tag;
    int64_t                                current_time_ms;
    const Config&                          config;
    // Последний локальный entry-триггер структуры для текущего recalculation tick.
    // В replay loose BOS на entry TF маппится в mBOS_Up/mBOS_Down (Rule R3/R10/R26).
    std::optional<StructureEventType>      entry_structure_trigger = std::nullopt;
};

class IStrategy {
public:
    virtual ~IStrategy() = default;

    // Идентификатор стратегии (совпадает с ключом в pattern_toggles)
    virtual std::string id() const = 0;

    // Оценить текущий контекст.
    // Возвращает nullopt если условия стратегии не выполнены.
    virtual std::optional<StrategySignal> evaluate(const StrategyContext& ctx) const = 0;
};
