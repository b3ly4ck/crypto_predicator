#pragma once

#include "../domain/Types.h"

#include <cstdint>
#include <sstream>
#include <string>

// Formats Recommendation for human-readable console / log output.
// Separate from TelemetryLogger (which writes machine-readable JSONL).
class RecommendationPrinter {
public:
    // Print one-line summary to stdout.
    static void print(const Recommendation& rec);

    // Return a compact single-line string:
    //   "[LONG|SHORT|FLAT] conf=0.72  ttl=+30m  regime=TrendUp  flags=[]  @ BTCUSDT/5m"
    [[nodiscard]] static std::string format_line(const Recommendation& rec);

private:
    static const char* action_str(Action a);
    static const char* regime_str(Regime r);
    static const char* setup_kind_str(SetupKind sk);
    static std::string ttl_str(int64_t ttl_ms, int64_t generated_at_ms);
    static std::string flags_str(const std::vector<std::string>& flags);
};

// ── Inline implementation ──────────────────────────────────────────────────
// Kept header-only to avoid a separate .cpp for a pure formatting utility.

#include <algorithm>
#include <climits>
#include <iostream>

inline const char* RecommendationPrinter::action_str(Action a) {
    switch (a) {
        case Action::Long:  return "LONG ";
        case Action::Short: return "SHORT";
        default:            return "FLAT ";
    }
}

inline const char* RecommendationPrinter::regime_str(Regime r) {
    switch (r) {
        case Regime::TrendUp:            return "TrendUp";
        case Regime::TrendDown:          return "TrendDown";
        case Regime::Range:              return "Range";
        case Regime::HighVol:            return "HighVol";
        case Regime::LowLiq:             return "LowLiq";
        case Regime::WyckoffAccumulation:return "WyckoffAcc";
        case Regime::WyckoffDistribution:return "WyckoffDist";
        case Regime::Warmup:             return "Warmup";
        default:                         return "Unknown";
    }
}

inline const char* RecommendationPrinter::setup_kind_str(SetupKind sk) {
    switch (sk) {
        case SetupKind::OB:      return "OB";
        case SetupKind::FVG:     return "FVG";
        case SetupKind::BOS:     return "BOS";
        case SetupKind::Sweep:   return "Sweep";
        case SetupKind::PO3:     return "PO3";
        case SetupKind::Range:   return "Range";
        case SetupKind::Unknown:
        default:                 return "Unknown";
    }
}

inline std::string RecommendationPrinter::ttl_str(int64_t ttl_ms,
                                                   int64_t generated_at_ms) {
    if (ttl_ms == 0)                          return "+0      ";
    if (ttl_ms == std::numeric_limits<int64_t>::max()) return "+evt_drv";
    const int64_t delta_ms = ttl_ms - generated_at_ms;
    const int     minutes  = static_cast<int>(delta_ms / 60'000LL);
    std::ostringstream s;
    s << "+" << minutes << "m";
    return s.str();
}

inline std::string RecommendationPrinter::flags_str(
    const std::vector<std::string>& flags) {
    if (flags.empty()) return "[]";
    std::string out = "[";
    for (size_t i = 0; i < flags.size(); ++i) {
        out += flags[i];
        if (i + 1 < flags.size()) out += ',';
    }
    out += ']';
    return out;
}

inline std::string RecommendationPrinter::format_line(const Recommendation& rec) {
    std::ostringstream s;
    s << '[' << action_str(rec.action) << ']'
      << " conf=" << std::fixed;
    s.precision(2);
    s << rec.confidence
      << "  ttl=" << ttl_str(rec.ttl_ms, rec.generated_at_ms)
      << "  regime=" << regime_str(rec.regime)
      << "  setup=" << setup_kind_str(rec.setup_kind)
      << "  align=" << rec.context_alignment
      << "  flags=" << flags_str(rec.quality_flags)
      << "  @ " << rec.symbol << '/' << rec.tf_trigger;
    return s.str();
}

inline void RecommendationPrinter::print(const Recommendation& rec) {
    std::cout << format_line(rec) << '\n';
}
