// Реализует: SMC_GLOSSARY "Swing High / Swing Low", 3-bar и 5-bar modes
// Правила: Rule R27 (provisional), MULTIFRAME_STORE.md (synthetic skip)

#include "SwingDetector.h"

#include <algorithm>

SwingDetector::SwingDetector(const Config& config) : cfg_(config) {}

// -----------------------------------------------------------------------------
// on_candle
// -----------------------------------------------------------------------------

std::optional<SwingPoint> SwingDetector::on_candle(const Candle& candle,
                                                    const std::string& tf)
{
    auto& st = states_[tf];

    st.buf.push_back(candle);
    ++st.pushed;

    const size_t window = static_cast<size_t>(cfg_.swing_window);

    // Обрезаем буфер до размера окна
    if (st.buf.size() > window) st.buf.pop_front();

    // Ждём полного окна
    if (st.buf.size() < window) return std::nullopt;

    // MULTIFRAME_STORE.md: synthetic candle в окне → пропустить (искусственные данные)
    for (const auto& c : st.buf)
        if (c.is_synthetic) return std::nullopt;

    const size_t   half   = window / 2;
    const Candle&  center = st.buf[half];

    // Проверка Swing High: center.high строго больше всех соседей
    bool is_sh = true;
    // Проверка Swing Low: center.low строго меньше всех соседей
    bool is_sl = true;

    for (size_t j = 0; j < window; ++j) {
        if (j == half) continue;
        if (st.buf[j].high >= center.high) is_sh = false;
        if (st.buf[j].low  <= center.low)  is_sl = false;
    }

    if (!is_sh && !is_sl) return std::nullopt;

    // Rule R27: provisional = true пока TF не прогрет
    const bool provisional =
        (st.pushed < static_cast<size_t>(cfg_.warmup_bars_required));

    SwingPoint sp;
    sp.time_ms    = center.open_time_ms;
    // Приоритет: Swing High над Swing Low (если вдруг оба — редкий крайний случай)
    sp.is_high    = is_sh;
    sp.price      = is_sh ? center.high : center.low;
    sp.close_price = center.close;  // нужен StructureEngine для BOS strict mode (Rule R10)
    sp.mode       = cfg_.swing_window;
    sp.timeframe  = tf;
    sp.provisional = provisional;

    st.swings.push_back(sp);
    // Кольцевой буфер: удаляем самый старый при переполнении
    if (st.swings.size() > kMaxStoredSwings)
        st.swings.erase(st.swings.begin());

    return sp;
}

// -----------------------------------------------------------------------------
// get_recent_swings
// -----------------------------------------------------------------------------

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
