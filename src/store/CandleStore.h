#pragma once

// INVARIANT: buffers_[tf][0] — самая старая свеча, buffers_[tf][back] — самая новая
// INVARIANT: все свечи в deque[tf] строго упорядочены по open_time_ms (возрастание)
// INVARIANT: size(tf) <= max_bars[role(tf)]

#include "config/Config.h"
#include "domain/Types.h"

#include <deque>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class CandleStore {
public:
    explicit CandleStore(const Config& cfg);

    // Добавить свечу; TF определяется из candle.timeframe
    void push(const Candle& candle);

    // Последние count свечей для данного TF (от старых к новым)
    std::vector<Candle> get_recent(const std::string& tf, size_t count) const;

    // Последняя свеча для TF
    std::optional<Candle> get_last(const std::string& tf) const;

    // Количество накопленных свечей для TF
    size_t bar_count(const std::string& tf) const;

    // Прогрев конкретного TF: size(tf) >= min_bars для роли TF (Rule R27)
    bool is_warmed_up(const std::string& tf) const;

    // Все сконфигурированные TF прошли прогрев (используется Policy)
    bool is_ready() const;

    // Вернуть TF с MAJOR gap (10+ пропущенных свечей) на момент current_time_ms
    // GAP_HANDLING.md: MAJOR = gap_size >= 10
    std::vector<std::string> detect_gaps(int64_t current_time_ms) const;

    // Полный сброс буфера одного TF (при MAJOR gap, GAP_HANDLING.md)
    void reset_tf(const std::string& tf);

    // Полный сброс всех TF
    void reset_all();

    // Длительность TF в миллисекундах (публичный, нужен в тестах и GAP_HANDLING)
    static int64_t tf_duration_ms(const std::string& tf);

private:
    const Config& cfg_;
    std::unordered_map<std::string, std::deque<Candle>> buffers_;

    // Максимальное количество баров для роли (MULTIFRAME_STORE.md)
    static size_t max_bars_for_role(const std::string& role);

    // Роль TF из конфига (пустая строка если TF не в списке)
    std::string role_for_tf(const std::string& tf) const;

    // Минимум свечей для warmup по роли; fallback — legacy warmup_bars_required.
    int warmup_bars_for_role(const std::string& role) const;
};
