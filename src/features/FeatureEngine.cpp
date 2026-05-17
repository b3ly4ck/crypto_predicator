// Реализует: Rules R6 (LoE bars), R25 (LoE energy)

#include "FeatureEngine.h"
#include "ATRCalculator.h"
#include "detection/PremiumDiscountCalc.h"

#include <algorithm>
#include <cmath>

FeatureEngine::FeatureEngine(const Config& config) : cfg_(config) {}

HtfBias FeatureEngine::htf_bias_from_structure(
    const StructureEngine::StructureState& structure)
{
    if (structure.bullish_structure && !structure.bearish_structure)
        return HtfBias::Bullish;
    if (structure.bearish_structure && !structure.bullish_structure)
        return HtfBias::Bearish;
    if (structure.bullish_structure && structure.bearish_structure) {
        const int64_t tb = structure.last_touch_bullish_ms;
        const int64_t te = structure.last_touch_bearish_ms;
        if (tb < 0 && te < 0)
            return HtfBias::Neutral;
        if (tb < 0)
            return HtfBias::Bearish;
        if (te < 0)
            return HtfBias::Bullish;
        if (tb > te)
            return HtfBias::Bullish;
        if (te > tb)
            return HtfBias::Bearish;
    }
    return HtfBias::Neutral;
}

// ── Internal helpers ───────────────────────────────────────────────────────

double FeatureEngine::compute_atr(const std::vector<Candle>& candles, int period) const {
    return ATRCalculator::compute(candles, period);
}

// Rule R6 / R25: phases —————————————————————————————————————————————————————

// A candle is bullish if close >= open, bearish otherwise.
// The most recent contiguous run = correction phase.
// The run before that (opposite direction) = impulse phase.

int FeatureEngine::count_correction_bars(const std::vector<Candle>& candles) const {
    if (candles.empty()) return 0;
    const bool last_bull = (candles.back().close >= candles.back().open);
    int count = 0;
    for (int i = static_cast<int>(candles.size()) - 1; i >= 0; --i) {
        if ((candles[i].close >= candles[i].open) != last_bull) break;
        ++count;
    }
    return count;
}

int FeatureEngine::count_impulse_bars(const std::vector<Candle>& candles) const {
    if (candles.empty()) return 0;
    const bool correction_bull = (candles.back().close >= candles.back().open);

    // Skip the correction phase
    int i = static_cast<int>(candles.size()) - 1;
    while (i >= 0 && (candles[i].close >= candles[i].open) == correction_bull) --i;

    // Count the impulse phase (opposite direction)
    int count = 0;
    while (i >= 0 && (candles[i].close >= candles[i].open) != correction_bull) {
        ++count;
        --i;
    }
    return count;
}

void FeatureEngine::compute_loe_metrics(const std::vector<Candle>& candles,
                                        FeatureSnapshot& snap) const {
    snap.correction_bars  = count_correction_bars(candles);
    snap.impulse_bars     = count_impulse_bars(candles);

    // Energy = Σ(high − low) per phase (Rule R25: energy = bars * avg_range = Σ range)
    const int n           = static_cast<int>(candles.size());
    snap.correction_energy = 0.0;
    for (int i = n - snap.correction_bars; i < n; ++i) {
        snap.correction_energy += candles[i].high - candles[i].low;
    }

    snap.impulse_energy = 0.0;
    const int imp_start = n - snap.correction_bars - snap.impulse_bars;
    if (imp_start >= 0) {
        for (int i = imp_start; i < imp_start + snap.impulse_bars; ++i) {
            snap.impulse_energy += candles[i].high - candles[i].low;
        }
    }
}

std::string FeatureEngine::effective_loe_mode(const std::string& entry_tf) const {
    for (const auto& tfe : cfg_.timeframes) {
        if (tfe.tf == entry_tf) {
            const auto it = cfg_.loe_mode_by_role.find(tfe.role);
            if (it != cfg_.loe_mode_by_role.end()) return it->second;
            break;
        }
    }
    return cfg_.loe_mode;
}

// ── compute() ──────────────────────────────────────────────────────────────

FeatureSnapshot FeatureEngine::compute(const CandleStore&   store,
                                       const std::string&   entry_tf,
                                       const StructureEngine::StructureState*
                                           direction_structure_for_pd) const {
    FeatureSnapshot snap{};

    const auto candles = store.get_recent(entry_tf, kMaxLookback);
    if (candles.empty()) return snap;

    const Candle& last = candles.back();
    snap.computed_at_ms    = last.close_time_ms;
    snap.data_staleness_ms = 0;
    snap.is_warmed_up      = store.is_ready(); // Rule R27

    // ── ATR (Rule R6, R25) ────────────────────────────────────────────────
    snap.atr_14 = compute_atr(candles, kAtrPeriod);

    // ── Volume ratio ──────────────────────────────────────────────────────
    if (last.volume > 0.0) {
        const int vol_start = std::max(0, static_cast<int>(candles.size()) - kVolWindow);
        double sum_vol = 0.0;
        for (int i = vol_start; i < static_cast<int>(candles.size()); ++i)
            sum_vol += candles[i].volume;
        const double avg_vol = sum_vol / static_cast<double>(candles.size() - vol_start);
        snap.vol_ratio = (avg_vol > 0.0) ? last.volume / avg_vol : 1.0;
    } else {
        snap.vol_ratio = 1.0;
    }

    // ── Spread proxy ──────────────────────────────────────────────────────
    snap.spread_proxy = (last.close > 0.0) ? (last.high - last.low) / last.close : 0.0;

    // ── LoE metrics (Rules R6, R25) ───────────────────────────────────────
    compute_loe_metrics(candles, snap);
    const std::string loe_mode = effective_loe_mode(entry_tf);
    if (loe_mode == "energy") {
        snap.loe_pass = (snap.impulse_energy >= snap.correction_energy);
    } else {
        // bars mode: impulse took at least as many bars as correction (R6)
        snap.loe_pass = (snap.impulse_bars >= snap.correction_bars);
    }

    // ── Premium / Discount (Rule R5) ──────────────────────────────────────
    double rng_low;
    double rng_high;
    bool   used_structure_pd = false;

    if (direction_structure_for_pd != nullptr) {
        const auto& st = *direction_structure_for_pd;
        if (st.bullish_structure && st.last_hl.has_value() && st.last_hh.has_value()) {
            rng_low  = std::min(st.last_hl.value(), st.last_hh.value());
            rng_high = std::max(st.last_hl.value(), st.last_hh.value());
            used_structure_pd = (rng_high > rng_low);
        } else if (st.bearish_structure && st.last_ll.has_value() && st.last_lh.has_value()) {
            rng_low  = std::min(st.last_ll.value(), st.last_lh.value());
            rng_high = std::max(st.last_ll.value(), st.last_lh.value());
            used_structure_pd = (rng_high > rng_low);
        }
    }

    if (!used_structure_pd) {
        rng_low  = last.low;
        rng_high = last.high;
        for (const auto& c : candles) {
            if (c.low < rng_low)
                rng_low = c.low;
            if (c.high > rng_high)
                rng_high = c.high;
        }
    }

    if (rng_high > rng_low) {
        snap.eq_position = PremiumDiscountCalc::compute_eq_position(
            last.close, rng_low, rng_high);
    }
    snap.in_discount = PremiumDiscountCalc::is_in_discount(snap.eq_position);
    snap.in_premium  = PremiumDiscountCalc::is_in_premium(snap.eq_position);
    snap.in_ote      = PremiumDiscountCalc::is_in_ote(snap.eq_position, cfg_);

    return snap;
}
