#pragma once

#include "config/Config.h"
#include "domain/Types.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>

namespace signal_modifiers {

inline void append_tag(std::ostringstream& oss, const char* tag)
{
    oss << " [" << tag << "]";
}

inline double clamp_conf(double c)
{
    return std::clamp(c, 0.0, 1.0);
}

/// Модификаторы confidence из PA / объёма / VWAP / squeeze (конфигурируемые пороги).
inline double apply_context_confidence(Action              action,
                                       double              confidence,
                                       const FeatureSnapshot& features,
                                       const Config&       cfg,
                                       std::ostringstream& rationale)
{
    double       c    = confidence;
    const auto&  pa   = cfg.price_action;
    const auto&  cf   = cfg.context_filters;

    if (pa.enabled) {
        if (action == Action::Long && features.pa_confirmed_bull) {
            c += pa.confidence_boost;
            append_tag(rationale, "PA_Bull");
        }
        if (action == Action::Short && features.pa_confirmed_bear) {
            c += pa.confidence_boost;
            append_tag(rationale, "PA_Bear");
        }
    }

    if (cf.enabled) {
        if (features.volume_spike) {
            c += cf.volume_spike_boost;
            append_tag(rationale, "VolumeSpike");
        }
        if (features.squeeze_fired) {
            c += cf.squeeze_fired_boost;
            append_tag(rationale, "SqueezeFired");
        }
        if (cf.vwap_enabled && features.vwap_valid) {
            if (action == Action::Long && features.above_vwap) {
                c += cf.vwap_aligned_boost;
                append_tag(rationale, "AboveVWAP");
            } else if (action == Action::Long && features.below_vwap) {
                c -= cf.vwap_counter_penalty;
                append_tag(rationale, "VWAP_Counter_Long");
            } else if (action == Action::Short && features.below_vwap) {
                c += cf.vwap_aligned_boost;
                append_tag(rationale, "BelowVWAP");
            } else if (action == Action::Short && features.above_vwap) {
                c -= cf.vwap_counter_penalty;
                append_tag(rationale, "VWAP_Counter_Short");
            }
        }
    }

    return clamp_conf(c);
}

inline void fill_atr_risk_levels(Action            action,
                                 const Candle&     last,
                                 double            atr,
                                 const Config&     cfg,
                                 StrategySignal&   sig)
{
    if (!cfg.risk_levels.enabled || atr <= 1e-12) return;
    const auto& rl = cfg.risk_levels;
    if (action == Action::Long) {
        sig.stop_loss     = last.low - atr * rl.atr_sl_mult;
        sig.take_profit_1 = last.close + atr * rl.atr_tp1_mult;
        sig.take_profit_2 = last.close + atr * rl.atr_tp2_mult;
    } else if (action == Action::Short) {
        sig.stop_loss     = last.high + atr * rl.atr_sl_mult;
        sig.take_profit_1 = last.close - atr * rl.atr_tp1_mult;
        sig.take_profit_2 = last.close - atr * rl.atr_tp2_mult;
    }
}

}  // namespace signal_modifiers
