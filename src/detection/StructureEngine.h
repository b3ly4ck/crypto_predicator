#pragma once

// INVARIANT: last_hh > last_hl если bullish_structure == true.
//            Нарушение = программная ошибка (assert в debug).
//
// BOS strict (Rule R10): close центральной свечи пробивает уровень (SwingPoint.close_price).
// BOS loose  (Rule R10): high/low центральной свечи пробивает уровень (SwingPoint.price).
// loose-BOS → BosDetected.confirmed = false (Rule R26).
//
// Provisional swings (Rule R27) не обновляют структуру.

#include "config/Config.h"
#include "domain/Types.h"

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class StructureEngine {
public:
    explicit StructureEngine(const Config& config);

    // Структурные метки текущего состояния TF
    struct StructureState {
        std::optional<double> last_hh;  // последний Higher High
        std::optional<double> last_hl;  // последний Higher Low
        std::optional<double> last_ll;  // последний Lower Low
        std::optional<double> last_lh;  // последний Lower High
        bool bullish_structure = false;  // HH-HL паттерн активен (R3)
        bool bearish_structure = false;  // LL-LH паттерн активен (R3)
        /// Время последнего обновления бычьих меток (HH/HL); tie-break для HTF bias.
        int64_t last_touch_bullish_ms = -1;
        /// Время последнего обновления медвежьих меток (LL/LH).
        int64_t last_touch_bearish_ms = -1;
    };

    // Передать новый swing point; возвращает список структурных событий (BOS/mBOS).
    // Provisional swings игнорируются (Rule R27).
    std::vector<BosDetected> on_swing(const SwingPoint& swing, const std::string& tf);

    // Текущие структурные метки для TF
    StructureState get_state(const std::string& tf) const;

    // Полный сброс состояния TF (при MAJOR gap, MULTIFRAME_STORE.md)
    void reset(const std::string& tf);

private:
    const Config& cfg_;

    struct TfState {
        std::optional<double> last_hh;
        std::optional<double> last_hl;
        std::optional<double> last_ll;
        std::optional<double> last_lh;
        bool bullish_structure = false;
        bool bearish_structure = false;
        int64_t last_touch_bullish_ms = -1;
        int64_t last_touch_bearish_ms = -1;
    };

    std::unordered_map<std::string, TfState> states_;

    // BOS-режим для TF: ищем роль в Config, возвращаем BosMode
    BosMode bos_mode_for_tf(const std::string& tf) const;

    // Проверяет INVARIANT в debug-режиме
    static void check_invariant(const TfState& st);

    // Recompute directional flags from current structural labels.
    static void recompute_structure_flags(TfState& st);
};
