


#include "PolicyAggregator.h"

#include <algorithm>
#include <cassert>
#include <climits>
#include <sstream>
#include <stdexcept>
#include <unordered_map>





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





PolicyAggregator::PolicyAggregator(const Config& config) : cfg_(config) {}





std::string PolicyAggregator::pattern_id_str(const StrategySignal& sig)
{
    const std::string kind = [&] {
        switch (sig.setup_kind) {
            case SetupKind::Sweep:   return std::string("Sweep");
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






int64_t PolicyAggregator::compute_ttl(const StrategySignal& signal,
                                      int64_t               current_time_ms) const
{
    constexpr int64_t kMsPerMin    = 60'000LL;
    constexpr int64_t kFallbackMin = 15;

    switch (signal.setup_kind) {
        case SetupKind::Sweep:
            return current_time_ms + static_cast<int64_t>(cfg_.ttl.sweep_ttl_min) * kMsPerMin;
        case SetupKind::Unknown:
        default:
            return current_time_ms + kFallbackMin * kMsPerMin;
    }
}





bool PolicyAggregator::should_flip(const Recommendation& last,
                                   Action                new_action,
                                   double                new_confidence) const
{
    
    if (last.action == Action::Flat) return true;
    
    if (new_action == last.action)   return true;
    
    return (new_confidence - last.confidence) >= cfg_.confidence_delta_for_flip;
}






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
            
            if (compute_ttl(s, current_time_ms) < compute_ttl(*best, current_time_ms))
                best = &s;
        }
    }
    return *best;
}





Recommendation PolicyAggregator::aggregate(
    const std::vector<StrategySignal>& signals,
    const FeatureSnapshot&             features,
    Regime                             regime,
    const Recommendation&              last_rec,
    int64_t                            current_time_ms)
{
    const int64_t kMsPerMin    = 60'000LL;
    
    const int64_t short_ttl_ms = current_time_ms +
                                 static_cast<int64_t>(cfg_.ttl.sweep_ttl_min) * kMsPerMin;

    
    
    

    
    if (regime == Regime::Warmup)
        return make_forced_flat({"warmup"},
                                "Rule R27: warmup — insufficient data on all TF",
                                features, regime, current_time_ms, 0);

    
    if (regime == Regime::LowLiq)
        return make_forced_flat({"low_liq"},
                                "Rule R8: forced FLAT — low liquidity",
                                features, regime, current_time_ms, short_ttl_ms);

    
    if (regime == Regime::HighVol)
        return make_forced_flat({"high_vol"},
                                "Rule R8: forced FLAT — high volatility",
                                features, regime, current_time_ms, short_ttl_ms);

    
    
    

    if (signals.empty())
        return make_forced_flat({},
                                "no strategy signals",
                                features, regime, current_time_ms, short_ttl_ms);

    
    
    

    std::vector<StrategySignal> adjusted_signals = signals;
    for (auto& signal : adjusted_signals) {
        const double mult = alignment_confidence_mult(signal.action, features.htf_bias);
        signal.confidence = std::min(signal.confidence * mult, 1.0);
    }

    const StrategySignal& best = resolve_best(adjusted_signals, current_time_ms);

    
    
    
    
    

    if (best.action == Action::Long && features.in_premium)
        return make_forced_flat({"ote_gate"},
                                "Rule R5: OTE gate — LONG blocked in premium zone",
                                features, regime, current_time_ms, short_ttl_ms);

    if (best.action == Action::Short && features.in_discount)
        return make_forced_flat({"ote_gate"},
                                "Rule R5: OTE gate — SHORT blocked in discount zone",
                                features, regime, current_time_ms, short_ttl_ms);

    
    
    

    if (!should_flip(last_rec, best.action, best.confidence))
        return last_rec;

    
    
    

    const int64_t ttl_ms = compute_ttl(best, current_time_ms);

    
    
    

    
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
    return rec;
}
