#pragma once
// Реализует: Rule R4, R23; Pattern #5; Glossary: FVG, FF

#include "config/Config.h"
#include "domain/Types.h"

#include <array>
#include <optional>
#include <string>

class FvgDetector {
public:
    explicit FvgDetector(const Config& config);

    // Проверить три последние свечи на наличие FVG.
    // Bullish FVG: candles[2].low > candles[0].high
    // Bearish FVG: candles[2].high < candles[0].low
    std::optional<Zone> detect(const std::array<Candle, 3>& candles,
                               const std::string& tf) const;

    // Обновить fill progress при новой свече.
    // Возвращает ZoneTouchDetected если цена вошла в зону.
    std::optional<ZoneTouchDetected> check_touch(const Zone&   zone,
                                                 const Candle& current) const;

    // Применить fvg_weights (Rule R23) к fill_pct.
    // fill_pct=0.0 → start, fill_pct=0.5 → mid, fill_pct=1.0 → full.
    // Линейная интерполяция между тремя якорными точками.
    double confidence_weight(double fill_pct, const Config& config) const;

private:
    // 50%-якорь шкалы заполнения FVG (структурная константа, не параметр конфига)
    static constexpr double kFvgMidFillLevel = 0.5;
};
