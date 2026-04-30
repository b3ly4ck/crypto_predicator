#pragma once

// Реализует: SMC_GLOSSARY "Swing High / Swing Low", 3-bar и 5-bar modes
// Правила: Rule R27 (provisional flag во время warmup)
//
// Алгоритм 5-bar (swing_window = 5):
//   Swing High на [i]: high[i-2] < high[i] && high[i-1] < high[i]
//                    && high[i+1] < high[i] && high[i+2] < high[i]
//   Аналогично для Swing Low (low — строго минимальный среди окна).
//
// Алгоритм 3-bar (swing_window = 3):
//   Swing High на [i]: high[i-1] < high[i] && high[i+1] < high[i]
//
// Swing подтверждается, когда приходит candle[center + half], т.е. с задержкой half баров.
//
// INVARIANT: окно заполнено ровно swing_window свечами перед проверкой.
//
// Ограничения:
//   — is_synthetic candle в окне → пропустить весь цикл (MULTIFRAME_STORE.md).
//   — provisional = true, пока pushed[tf] < warmup_bars_required (Rule R27).
//   — Если центральная свеча одновременно и Swing High, и Swing Low (редкий крайний случай)
//     — приоритет за Swing High.

#include "config/Config.h"
#include "domain/Types.h"

#include <deque>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class SwingDetector {
public:
    explicit SwingDetector(const Config& config);

    // Передать закрытую свечу. Возвращает SwingPoint если он подтвердился.
    // Swing формируется на центральной свече окна (half = swing_window / 2 позиций назад).
    std::optional<SwingPoint> on_candle(const Candle& candle, const std::string& tf);

    // Последние count swing points для TF (от старых к новым)
    std::vector<SwingPoint> get_recent_swings(const std::string& tf, size_t count) const;

private:
    const Config& cfg_;

    struct TfState {
        std::deque<Candle>      buf;     // скользящее окно = swing_window последних свечей
        std::vector<SwingPoint> swings;  // накопленные swing points
        size_t                  pushed;  // всего свечей подано на этот TF (для R27)
    };

    std::unordered_map<std::string, TfState> states_;

    // Максимум хранимых swing points per TF
    static constexpr size_t kMaxStoredSwings = 200;
};
