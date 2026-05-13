#pragma once
// Реализует: Rules R1, R2, R11; Glossary: BSL, SSL, PDH/PDL, PMH/PWH/PML/PWL, EQH/EQL

#include "config/Config.h"
#include "domain/Types.h"

#include <optional>
#include <string>
#include <vector>

/// Карта значимых уровней ликвидности (BSL/SSL, PDH/PDL, …) для детекции sweep (Rule R11).
class LiquidityMap {
public:
    explicit LiquidityMap(const Config& config);

    void clear_tf(const std::string& tf);

    void add_level(LiquidityLevel level);

    [[nodiscard]] std::vector<LiquidityLevel> get_levels(LiquidityType type,
                                                         const std::string& tf) const;

    /// Только неснятые уровни на данном TF.
    [[nodiscard]] std::vector<LiquidityLevel> get_active_levels(const std::string& tf) const;

    /// Уровни, помеченные как swept на данном TF (Rule R11 sweep-пайплайн).
    [[nodiscard]] std::vector<LiquidityLevel> get_swept_levels(const std::string& tf) const;

    /// Rule R11: прокол в правильном направлении для типа пула и глубина >= minor_sweep_atr_mult * ATR.
    /// Возвращает события по уровням, впервые помеченным как swept.
    [[nodiscard]] std::vector<LiquiditySweepDetected> try_mark_sweeps(double      sweep_price,
                                                                     double      atr_14,
                                                                     const std::string& tf,
                                                                     int64_t     time_ms,
                                                                     bool closed_back = false);

private:
    const Config& cfg_;

    // STL: vector — linear scan (MVP, десятки/сотни уровней)
    std::vector<LiquidityLevel> levels_;

    static bool is_high_side_pool(LiquidityType t);

    /// Глубина прокола в единицах ATR, если направление соответствует типу пула; иначе nullopt.
    static std::optional<double> penetration_depth_atr(LiquidityType type,
                                                       double        level_price,
                                                       double        sweep_price,
                                                       double        atr_14);
};
