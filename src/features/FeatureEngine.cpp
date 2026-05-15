// Реализует: Rules R6 (LoE bars), R25 (LoE energy), R15 (divergence modifier)

#include "FeatureEngine.h"
#include "ATRCalculator.h"
#include "detection/PremiumDiscountCalc.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <numeric>
#include <stdexcept>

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

// Wilder's RSI for the LAST candle using std::deque as rolling window (R25 STL req)
double FeatureEngine::compute_rsi(const std::vector<Candle>& candles, int period) const {
    if (static_cast<int>(candles.size()) < period + 1) return kRsiNeutral;

    // STL: std::deque as rolling window for Wilder's smoothing state
    std::deque<double> gains, losses;

    double avg_gain = 0.0, avg_loss = 0.0;
    for (int i = 1; i <= period; ++i) {
        const double d = candles[i].close - candles[i - 1].close;
        const double g = d > 0.0 ? d : 0.0;
        const double l = d < 0.0 ? -d : 0.0;
        gains.push_back(g);
        losses.push_back(l);
        avg_gain += g;
        avg_loss += l;
    }
    avg_gain /= static_cast<double>(period);
    avg_loss /= static_cast<double>(period);

    for (size_t i = static_cast<size_t>(period + 1); i < candles.size(); ++i) {
        const double d = candles[i].close - candles[i - 1].close;
        avg_gain = (avg_gain * (period - 1) + (d > 0.0 ? d : 0.0)) / period;
        avg_loss = (avg_loss * (period - 1) + (d < 0.0 ? -d : 0.0)) / period;
    }

    if (avg_loss < 1e-12) return 100.0;
    return 100.0 - 100.0 / (1.0 + avg_gain / avg_loss);
}

// Per-candle RSI series — needed for divergence detection
std::vector<double> FeatureEngine::compute_rsi_series(const std::vector<Candle>& candles,
                                                      int period) const {
    std::vector<double> result(candles.size(), kRsiNeutral);
    if (static_cast<int>(candles.size()) < period + 1) return result;

    // STL: std::deque as rolling window for Wilder's state
    std::deque<double> gains, losses;

    double avg_gain = 0.0, avg_loss = 0.0;
    for (int i = 1; i <= period; ++i) {
        const double d = candles[i].close - candles[i - 1].close;
        const double g = d > 0.0 ? d : 0.0;
        const double l = d < 0.0 ? -d : 0.0;
        gains.push_back(g);
        losses.push_back(l);
        avg_gain += g;
        avg_loss += l;
    }
    avg_gain /= static_cast<double>(period);
    avg_loss /= static_cast<double>(period);

    const auto rsi_val = [](double ag, double al) {
        if (al < 1e-12) return 100.0;
        return 100.0 - 100.0 / (1.0 + ag / al);
    };
    result[period] = rsi_val(avg_gain, avg_loss);

    for (size_t i = static_cast<size_t>(period + 1); i < candles.size(); ++i) {
        const double d = candles[i].close - candles[i - 1].close;
        avg_gain = (avg_gain * (period - 1) + (d > 0.0 ? d : 0.0)) / period;
        avg_loss = (avg_loss * (period - 1) + (d < 0.0 ? -d : 0.0)) / period;
        result[i] = rsi_val(avg_gain, avg_loss);
    }
    return result;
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

// Rule R15: divergence ──────────────────────────────────────────────────────
// Uses a half-window comparison of price extrema vs RSI at those points.
// Never used as standalone entry trigger (R15).

bool FeatureEngine::detect_hidden_divergence_bull(const std::vector<Candle>& candles,
                                                  double /*rsi_current*/) const {
    if (static_cast<int>(candles.size()) < kDivergenceLookback) return false;
    const std::vector<Candle> win(candles.end() - kDivergenceLookback, candles.end());
    const auto rsi = compute_rsi_series(win, kRsiPeriod);
    const size_t half = static_cast<size_t>(kDivergenceLookback) / 2;

    // Find low-price index in each half
    size_t i1 = 0;
    for (size_t i = 1; i < half; ++i)
        if (win[i].low < win[i1].low) i1 = i;
    size_t i2 = half;
    for (size_t i = half + 1; i < win.size(); ++i)
        if (win[i].low < win[i2].low) i2 = i;

    // Hidden bull: price higher low + RSI lower low (R15)
    return (win[i2].low > win[i1].low) && (rsi[i2] < rsi[i1]);
}

bool FeatureEngine::detect_hidden_divergence_bear(const std::vector<Candle>& candles,
                                                  double /*rsi_current*/) const {
    if (static_cast<int>(candles.size()) < kDivergenceLookback) return false;
    const std::vector<Candle> win(candles.end() - kDivergenceLookback, candles.end());
    const auto rsi = compute_rsi_series(win, kRsiPeriod);
    const size_t half = static_cast<size_t>(kDivergenceLookback) / 2;

    size_t i1 = 0;
    for (size_t i = 1; i < half; ++i)
        if (win[i].high > win[i1].high) i1 = i;
    size_t i2 = half;
    for (size_t i = half + 1; i < win.size(); ++i)
        if (win[i].high > win[i2].high) i2 = i;

    // Hidden bear: price lower high + RSI higher high (R15)
    return (win[i2].high < win[i1].high) && (rsi[i2] > rsi[i1]);
}

bool FeatureEngine::detect_classic_divergence_bull(const std::vector<Candle>& candles,
                                                   double /*rsi_current*/) const {
    if (static_cast<int>(candles.size()) < kDivergenceLookback) return false;
    const std::vector<Candle> win(candles.end() - kDivergenceLookback, candles.end());
    const auto rsi = compute_rsi_series(win, kRsiPeriod);
    const size_t half = static_cast<size_t>(kDivergenceLookback) / 2;

    size_t i1 = 0;
    for (size_t i = 1; i < half; ++i)
        if (win[i].low < win[i1].low) i1 = i;
    size_t i2 = half;
    for (size_t i = half + 1; i < win.size(); ++i)
        if (win[i].low < win[i2].low) i2 = i;

    // Classic bull: price lower low + RSI higher low (R15)
    return (win[i2].low < win[i1].low) && (rsi[i2] > rsi[i1]);
}

bool FeatureEngine::detect_classic_divergence_bear(const std::vector<Candle>& candles,
                                                   double /*rsi_current*/) const {
    if (static_cast<int>(candles.size()) < kDivergenceLookback) return false;
    const std::vector<Candle> win(candles.end() - kDivergenceLookback, candles.end());
    const auto rsi = compute_rsi_series(win, kRsiPeriod);
    const size_t half = static_cast<size_t>(kDivergenceLookback) / 2;

    size_t i1 = 0;
    for (size_t i = 1; i < half; ++i)
        if (win[i].high > win[i1].high) i1 = i;
    size_t i2 = half;
    for (size_t i = half + 1; i < win.size(); ++i)
        if (win[i].high > win[i2].high) i2 = i;

    // Classic bear: price higher high + RSI lower high (R15)
    return (win[i2].high > win[i1].high) && (rsi[i2] < rsi[i1]);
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

SessionTag FeatureEngine::session_tag_from_string(const std::string& s) {
    if (s == "AO")  return SessionTag::AsianOpen;
    if (s == "LO")  return SessionTag::LondonOpen;
    if (s == "NYO") return SessionTag::NewYorkOpen;
    if (s == "LC")  return SessionTag::LondonClose;
    return SessionTag::OffSession;
}

// ── compute() ──────────────────────────────────────────────────────────────

FeatureSnapshot FeatureEngine::compute(const CandleStore&   store,
                                       const std::string&   entry_tf,
                                       const SessionEngine& session,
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

    // ── RSI (Rule R15 base) ───────────────────────────────────────────────
    snap.rsi_14 = compute_rsi(candles, kRsiPeriod);

    // ── Divergence (Rule R15) ─────────────────────────────────────────────
    snap.rsi_hidden_div_bull  = detect_hidden_divergence_bull(candles, snap.rsi_14);
    snap.rsi_hidden_div_bear  = detect_hidden_divergence_bear(candles, snap.rsi_14);
    snap.rsi_classic_div_bull = detect_classic_divergence_bull(candles, snap.rsi_14);
    snap.rsi_classic_div_bear = detect_classic_divergence_bear(candles, snap.rsi_14);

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

    // ── Session (Rule R12) ────────────────────────────────────────────────
    snap.in_killzone = session.is_in_killzone(last.close_time_ms);
    snap.session_tag = session_tag_from_string(session.current_session(last.close_time_ms));

    compute_pa_and_context(candles, snap);

    return snap;
}

namespace {

double sma_close_segment(const std::vector<Candle>& c, int end_inclusive, int len)
{
    if (len < 1 || end_inclusive - len + 1 < 0) return 0.0;
    double s = 0.0;
    for (int i = end_inclusive - len + 1; i <= end_inclusive; ++i)
        s += c[static_cast<size_t>(i)].close;
    return s / static_cast<double>(len);
}

double stdev_close_segment(const std::vector<Candle>& c, int end_inclusive, int len)
{
    if (len < 2 || end_inclusive - len + 1 < 0) return 0.0;
    const double mean = sma_close_segment(c, end_inclusive, len);
    double acc = 0.0;
    for (int i = end_inclusive - len + 1; i <= end_inclusive; ++i) {
        const double d = c[static_cast<size_t>(i)].close - mean;
        acc += d * d;
    }
    return std::sqrt(acc / static_cast<double>(len - 1));
}

double sma_volume_segment(const std::vector<Candle>& c, int end_inclusive, int len)
{
    if (len < 1 || end_inclusive - len + 1 < 0) return 0.0;
    double s = 0.0;
    for (int i = end_inclusive - len + 1; i <= end_inclusive; ++i)
        s += c[static_cast<size_t>(i)].volume;
    return s / static_cast<double>(len);
}

double ema_close_through(const std::vector<Candle>& c, int period, int end_inclusive)
{
    if (c.empty() || end_inclusive < 0) return 0.0;
    const double alpha = 2.0 / (static_cast<double>(period) + 1.0);
    double ema = c[0].close;
    for (int i = 1; i <= end_inclusive; ++i)
        ema = alpha * c[static_cast<size_t>(i)].close + (1.0 - alpha) * ema;
    return ema;
}

double typical_price(const Candle& x)
{
    return (x.high + x.low + x.close) / 3.0;
}

bool bb_kc_squeeze_at_last(const std::vector<Candle>& c,
                           int                    end_inclusive,
                           const ContextFiltersConfig& cf)
{
    const int bb_len = cf.bb_length;
    const int kc_len = cf.kc_length;
    if (end_inclusive < std::max(bb_len, kc_len)) return false;

    const double bb_mid =
        sma_close_segment(c, end_inclusive, bb_len);
    const double bb_sd = stdev_close_segment(c, end_inclusive, bb_len);
    const double bb_upper = bb_mid + cf.bb_mult * bb_sd;
    const double bb_lower = bb_mid - cf.bb_mult * bb_sd;

    std::vector<Candle> prefix(c.begin(), c.begin() + static_cast<size_t>(end_inclusive) + 1);
    const double atr_kc = ATRCalculator::compute(prefix, kc_len);
    if (atr_kc <= 0.0) return false;

    const double kc_mid = ema_close_through(c, kc_len, end_inclusive);
    const double kc_upper = kc_mid + cf.kc_mult * atr_kc;
    const double kc_lower = kc_mid - cf.kc_mult * atr_kc;

    return bb_lower > kc_lower && bb_upper < kc_upper;
}

}  // namespace

void FeatureEngine::compute_pa_and_context(const std::vector<Candle>& candles,
                                           FeatureSnapshot&         snap) const
{
    const int n = static_cast<int>(candles.size());
    if (n < 1) return;

    const int li = n - 1;
    const Candle& last = candles[static_cast<size_t>(li)];

    // ── Price action ─────────────────────────────────────────────────────
    if (cfg_.price_action.enabled && n >= 2) {
        const auto& pa = cfg_.price_action;

        const double body      = std::abs(last.close - last.open);
        const double range     = last.high - last.low;
        const double upper_wick =
            last.high - std::max(last.open, last.close);
        const double lower_wick =
            std::min(last.open, last.close) - last.low;

        const double body_to_range =
            range > 1e-12 ? body / range : 0.0;
        const double upper_ratio =
            range > 1e-12 ? upper_wick / range : 0.0;
        const double lower_ratio =
            range > 1e-12 ? lower_wick / range : 0.0;

        if (body > 1e-12 && range > 1e-12) {
            if (lower_ratio >= pa.min_wick_ratio &&
                body_to_range <= pa.max_body_to_range &&
                upper_ratio <= pa.opposite_wick_cap &&
                last.close > last.open) {
                snap.bullish_pin_bar = true;
            }
            if (upper_ratio >= pa.min_wick_ratio &&
                body_to_range <= pa.max_body_to_range &&
                lower_ratio <= pa.opposite_wick_cap &&
                last.close < last.open) {
                snap.bearish_pin_bar = true;
            }
        }

        // Rejection (окно заканчивается на предыдущем баре)
        if (n >= pa.rejection_strength_bars + 2) {
            const int prev_end = li - 1;
            const int w        = pa.rejection_strength_bars;
            double min_low_prev = candles[static_cast<size_t>(prev_end - w + 1)].low;
            double max_high_prev = candles[static_cast<size_t>(prev_end - w + 1)].high;
            for (int i = prev_end - w + 2; i <= prev_end; ++i) {
                min_low_prev =
                    std::min(min_low_prev, candles[static_cast<size_t>(i)].low);
                max_high_prev =
                    std::max(max_high_prev, candles[static_cast<size_t>(i)].high);
            }
            const double mid = (last.high + last.low) * 0.5;
            if (last.low <= min_low_prev && last.close > last.open &&
                lower_wick > upper_wick * 1.5 && last.close > mid) {
                snap.bullish_rejection = true;
            }
            if (last.high >= max_high_prev && last.close < last.open &&
                upper_wick > lower_wick * 1.5 && last.close < mid) {
                snap.bearish_rejection = true;
            }
        }

        // Inside bar breakout (нужны три бара)
        if (n >= 3) {
            const Candle& before = candles[static_cast<size_t>(li - 2)];
            const Candle& prev   = candles[static_cast<size_t>(li - 1)];
            const bool inside_bull =
                prev.high < before.high && prev.low > before.low &&
                prev.close > before.close;
            const bool inside_bear =
                prev.high < before.high && prev.low > before.low &&
                prev.close < before.close;
            if (inside_bull && last.close > before.high)
                snap.inside_breakout_bull = true;
            if (inside_bear && last.close < before.low)
                snap.inside_breakout_bear = true;

            const Candle& c0 = before;
            const Candle& c1 = prev;
            if (c0.low < c1.low && c1.low < last.low && last.close > last.open &&
                last.close > (c0.high + c0.low) * 0.5) {
                snap.three_bar_reversal_bull = true;
            }
            if (c0.high > c1.high && c1.high > last.high && last.close < last.open &&
                last.close < (c0.high + c0.low) * 0.5) {
                snap.three_bar_reversal_bear = true;
            }
        }

        int bull_score = 0;
        int bear_score = 0;
        if (snap.bullish_pin_bar) bull_score += pa.weight_pin;
        if (snap.inside_breakout_bull) bull_score += pa.weight_inside_breakout;
        if (snap.three_bar_reversal_bull) bull_score += pa.weight_three_bar;
        if (snap.bullish_rejection) bull_score += pa.weight_rejection;

        if (snap.bearish_pin_bar) bear_score += pa.weight_pin;
        if (snap.inside_breakout_bear) bear_score += pa.weight_inside_breakout;
        if (snap.three_bar_reversal_bear) bear_score += pa.weight_three_bar;
        if (snap.bearish_rejection) bear_score += pa.weight_rejection;

        snap.pa_confirmed_bull = bull_score >= pa.pa_confirm_threshold;
        snap.pa_confirmed_bear = bear_score >= pa.pa_confirm_threshold;
    }

    // ── Context: volume / VWAP / squeeze ─────────────────────────────────
    if (!cfg_.context_filters.enabled) return;

    const auto& cf = cfg_.context_filters;

    if (n >= cf.volume_ma_period) {
        const double vol_ma =
            sma_volume_segment(candles, li, cf.volume_ma_period);
        if (vol_ma > 1e-12 &&
            last.volume > vol_ma * cf.volume_spike_threshold)
            snap.volume_spike = true;
    }

    if (cf.vwap_enabled && n >= cf.vwap_window_bars) {
        double num = 0.0;
        double den = 0.0;
        const int start = li - cf.vwap_window_bars + 1;
        for (int i = start; i <= li; ++i) {
            const Candle& x = candles[static_cast<size_t>(i)];
            if (x.volume <= 0.0) continue;
            num += typical_price(x) * x.volume;
            den += x.volume;
        }
        if (den > 1e-12) {
            snap.vwap_valid   = true;
            snap.rolling_vwap = num / den;
            snap.above_vwap   = last.close > snap.rolling_vwap;
            snap.below_vwap   = last.close < snap.rolling_vwap;
        }
    }

    if (cf.squeeze_enabled) {
        const int need = std::max(cf.bb_length, cf.kc_length) + 2;
        if (n >= need) {
            snap.squeeze =
                bb_kc_squeeze_at_last(candles, li, cf);
            const bool prev_sq =
                bb_kc_squeeze_at_last(candles, li - 1, cf);
            snap.squeeze_fired = (!snap.squeeze && prev_sq);
        }
    }
}
