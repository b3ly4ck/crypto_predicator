

#include "SwingDetector.h"

#include <algorithm>

SwingDetector::SwingDetector(const Config& config) : cfg_(config) {}

std::optional<SwingPoint> SwingDetector::on_candle(const Candle& candle,
                                                    const std::string& tf)
{
    auto& st = states_[tf];

    st.buf.push_back(candle);
    ++st.pushed;

    const size_t window = static_cast<size_t>(cfg_.swing_window);

    
    if (st.buf.size() > window) st.buf.pop_front();

    
    if (st.buf.size() < window) return std::nullopt;

    
    for (const auto& c : st.buf)
        if (c.is_synthetic) return std::nullopt;

    const size_t   half   = window / 2;
    const Candle&  center = st.buf[half];

    
    bool is_sh = true;
    
    bool is_sl = true;

    for (size_t j = 0; j < window; ++j) {
        if (j == half) continue;
        if (st.buf[j].high >= center.high) is_sh = false;
        if (st.buf[j].low  <= center.low)  is_sl = false;
    }

    if (!is_sh && !is_sl) return std::nullopt;

    
    const bool provisional =
        (st.pushed < static_cast<size_t>(cfg_.warmup_bars_required));

    SwingPoint sp;
    sp.time_ms    = center.open_time_ms;
    
    sp.is_high    = is_sh;
    sp.price      = is_sh ? center.high : center.low;
    sp.close_price = center.close;  
    sp.mode       = cfg_.swing_window;
    sp.timeframe  = tf;
    sp.provisional = provisional;

    st.swings.push_back(sp);
    
    if (st.swings.size() > kMaxStoredSwings)
        st.swings.erase(st.swings.begin());

    return sp;
}

std::vector<SwingPoint> SwingDetector::get_recent_swings(const std::string& tf,
                                                          size_t count) const
{
    const auto it = states_.find(tf);
    if (it == states_.end()) return {};
    const auto& sw = it->second.swings;
    if (sw.empty()) return {};

    const size_t take = std::min(count, sw.size());
    const size_t skip = sw.size() - take;
    return std::vector<SwingPoint>(
        sw.begin() + static_cast<std::ptrdiff_t>(skip), sw.end());
}
