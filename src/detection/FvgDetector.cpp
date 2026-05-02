// Реализует: Rule R4, R23; Pattern #5; Glossary: FVG, FF

#include "FvgDetector.h"

#include <algorithm>
#include <stdexcept>

FvgDetector::FvgDetector(const Config& /*config*/) {}

std::optional<Zone> FvgDetector::detect(const std::array<Candle, 3>& candles,
                                        const std::string& tf) const {
    const Candle& c0 = candles[0];
    const Candle& c1 = candles[1];
    const Candle& c2 = candles[2];

    Zone zone{};
    zone.timeframe      = tf;
    zone.formed_time_ms = c1.open_time_ms;  // имбаланс формируется на средней свече
    zone.touch_count    = 0;
    zone.fresh          = true;
    zone.fill_pct       = 0.0;
    zone.setup_kind     = SetupKind::FVG;
    zone.last_touch_ms  = 0;

    if (c2.low > c0.high) {
        // Bullish FVG: разрыв между high[0] и low[2]
        zone.type         = ZoneType::FVG_Bull;
        zone.price_bottom = c0.high;
        zone.price_top    = c2.low;
        zone.price_mid    = (zone.price_bottom + zone.price_top) / 2.0;
        return zone;
    }

    if (c2.high < c0.low) {
        // Bearish FVG: разрыв между high[2] и low[0]
        zone.type         = ZoneType::FVG_Bear;
        zone.price_bottom = c2.high;
        zone.price_top    = c0.low;
        zone.price_mid    = (zone.price_bottom + zone.price_top) / 2.0;
        return zone;
    }

    return std::nullopt;
}

std::optional<ZoneTouchDetected> FvgDetector::check_touch(const Zone&   zone,
                                                          const Candle& current) const {
    const double zone_size = zone.price_top - zone.price_bottom;
    if (zone_size <= 0.0) return std::nullopt;

    bool   touched     = false;
    double fill_pct    = 0.0;
    double touch_price = 0.0;

    if (zone.type == ZoneType::FVG_Bull) {
        // Цена входит в зону сверху (current.low пробивает price_top вниз)
        if (current.low < zone.price_top) {
            touched     = true;
            touch_price = current.low;
            fill_pct    = std::clamp(
                (zone.price_top - current.low) / zone_size, 0.0, 1.0);
        }
    } else if (zone.type == ZoneType::FVG_Bear) {
        // Цена входит в зону снизу (current.high пробивает price_bottom вверх)
        if (current.high > zone.price_bottom) {
            touched     = true;
            touch_price = current.high;
            fill_pct    = std::clamp(
                (current.high - zone.price_bottom) / zone_size, 0.0, 1.0);
        }
    }

    if (!touched) return std::nullopt;

    ZoneTouchDetected ev{};
    ev.zone            = zone;
    ev.zone.fill_pct   = fill_pct;
    ev.touch_price     = touch_price;
    ev.fill_pct        = fill_pct;
    ev.time_ms         = current.open_time_ms;
    return ev;
}

double FvgDetector::confidence_weight(double fill_pct, const Config& config) const {
    const double start_w = config.fvg_weights.start;
    const double mid_w   = config.fvg_weights.mid;
    const double full_w  = config.fvg_weights.full;

    const double fp = std::clamp(fill_pct, 0.0, 1.0);

    // Линейная интерполяция: [0 .. mid_anchor] → start..mid; [mid_anchor .. 1] → mid..full
    if (fp <= kFvgMidFillLevel) {
        const double t = fp / kFvgMidFillLevel;
        return start_w + t * (mid_w - start_w);
    } else {
        const double t = (fp - kFvgMidFillLevel) / kFvgMidFillLevel;
        return mid_w + t * (full_w - mid_w);
    }
}
