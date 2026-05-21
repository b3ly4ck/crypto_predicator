#pragma once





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

    
    void push(const Candle& candle);

    
    std::vector<Candle> get_recent(const std::string& tf, size_t count) const;

    
    std::optional<Candle> get_last(const std::string& tf) const;

    
    size_t bar_count(const std::string& tf) const;

    
    bool is_warmed_up(const std::string& tf) const;

    
    bool is_ready() const;

    
    
    std::vector<std::string> detect_gaps(int64_t current_time_ms) const;

    
    void reset_tf(const std::string& tf);

    
    void reset_all();

    
    static int64_t tf_duration_ms(const std::string& tf);

private:
    const Config& cfg_;
    std::unordered_map<std::string, std::deque<Candle>> buffers_;

    
    static size_t max_bars_for_role(const std::string& role);

    
    std::string role_for_tf(const std::string& tf) const;

    
    int warmup_bars_for_role(const std::string& role) const;
};
