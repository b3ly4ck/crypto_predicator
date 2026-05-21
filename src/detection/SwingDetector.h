#pragma once



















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

    
    
    std::optional<SwingPoint> on_candle(const Candle& candle, const std::string& tf);

    
    std::vector<SwingPoint> get_recent_swings(const std::string& tf, size_t count) const;

private:
    const Config& cfg_;

    struct TfState {
        std::deque<Candle>      buf;     
        std::vector<SwingPoint> swings;  
        size_t                  pushed;  
    };

    std::unordered_map<std::string, TfState> states_;

    
    static constexpr size_t kMaxStoredSwings = 200;
};
