// Правила: Rule R27 (warmup gate), GAP_HANDLING.md (MAJOR threshold)

#include "CandleStore.h"

#include <algorithm>
#include <unordered_map>

namespace {

// Максимальное количество баров по роли (MULTIFRAME_STORE.md, таблица "Параметры по ролям")
constexpr size_t kMaxBarsContext   = 200;
constexpr size_t kMaxBarsDirection = 500;
constexpr size_t kMaxBarsTrigger   = 1000;
constexpr size_t kMaxBarsEntry     = 2000;
constexpr size_t kMaxBarsDefault   = 500;

// GAP_HANDLING.md: gap_size >= 10 → MAJOR → reset
constexpr int64_t kMajorGapThreshold = 10;

} // namespace

// -----------------------------------------------------------------------------
// Статические методы
// -----------------------------------------------------------------------------

int64_t CandleStore::tf_duration_ms(const std::string& tf)
{
    static const std::unordered_map<std::string, int64_t> kDurations = {
        {"1m",   60'000LL},
        {"3m",  180'000LL},
        {"5m",  300'000LL},
        {"15m", 900'000LL},
        {"30m", 1'800'000LL},
        {"1H",  3'600'000LL},
        {"2H",  7'200'000LL},
        {"4H",  14'400'000LL},
        {"6H",  21'600'000LL},
        {"12H", 43'200'000LL},
        {"1D",  86'400'000LL},
    };
    const auto it = kDurations.find(tf);
    return (it != kDurations.end()) ? it->second : 60'000LL;
}

size_t CandleStore::max_bars_for_role(const std::string& role)
{
    if (role == "context")   return kMaxBarsContext;
    if (role == "direction") return kMaxBarsDirection;
    if (role == "trigger")   return kMaxBarsTrigger;
    if (role == "entry")     return kMaxBarsEntry;
    return kMaxBarsDefault;
}

// -----------------------------------------------------------------------------
// CandleStore
// -----------------------------------------------------------------------------

CandleStore::CandleStore(const Config& cfg) : cfg_(cfg) {}

std::string CandleStore::role_for_tf(const std::string& tf) const
{
    for (const auto& te : cfg_.timeframes) {
        if (te.tf == tf) return te.role;
    }
    return {};
}

void CandleStore::push(const Candle& candle)
{
    auto& buf = buffers_[candle.timeframe];

    // INVARIANT: хронологический порядок; дубликаты и обратный ход игнорируются
    if (!buf.empty() && candle.open_time_ms <= buf.back().open_time_ms)
        return;

    buf.push_back(candle);

    // INVARIANT: размер не превышает max_bars для роли TF
    const std::string role     = role_for_tf(candle.timeframe);
    const size_t      max_bars = max_bars_for_role(role);
    while (buf.size() > max_bars)
        buf.pop_front();
}

std::vector<Candle> CandleStore::get_recent(const std::string& tf, size_t count) const
{
    const auto it = buffers_.find(tf);
    if (it == buffers_.end()) return {};
    const auto& buf = it->second;
    if (buf.empty()) return {};

    const size_t take  = std::min(count, buf.size());
    const size_t skip  = buf.size() - take;
    return std::vector<Candle>(buf.begin() + static_cast<std::ptrdiff_t>(skip), buf.end());
}

std::optional<Candle> CandleStore::get_last(const std::string& tf) const
{
    const auto it = buffers_.find(tf);
    if (it == buffers_.end() || it->second.empty()) return std::nullopt;
    return it->second.back();
}

size_t CandleStore::bar_count(const std::string& tf) const
{
    const auto it = buffers_.find(tf);
    if (it == buffers_.end()) return 0;
    return it->second.size();
}

bool CandleStore::is_warmed_up(const std::string& tf) const
{
    return bar_count(tf) >= static_cast<size_t>(cfg_.warmup_bars_required);
}

bool CandleStore::is_ready() const
{
    for (const auto& te : cfg_.timeframes) {
        if (!is_warmed_up(te.tf)) return false;
    }
    // Конфиг без TF считается неготовым
    return !cfg_.timeframes.empty();
}

std::vector<std::string> CandleStore::detect_gaps(int64_t current_time_ms) const
{
    std::vector<std::string> result;

    for (const auto& te : cfg_.timeframes) {
        const auto last = get_last(te.tf);
        if (!last.has_value()) continue;  // пустой буфер — ещё в warmup, не gap

        const int64_t duration = tf_duration_ms(te.tf);
        if (duration == 0) continue;

        // GAP_HANDLING.md: gap_size = (now - last.close_time_ms) / tf_duration_ms
        const int64_t elapsed  = current_time_ms - last->close_time_ms;
        const int64_t gap_size = elapsed / duration;

        if (gap_size >= kMajorGapThreshold)
            result.push_back(te.tf);
    }

    return result;
}

void CandleStore::reset_tf(const std::string& tf)
{
    buffers_[tf].clear();
}

void CandleStore::reset_all()
{
    buffers_.clear();
}
