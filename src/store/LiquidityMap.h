#pragma once


#include "config/Config.h"
#include "domain/Types.h"

#include <optional>
#include <string>
#include <vector>


class LiquidityMap {
public:
    explicit LiquidityMap(const Config& config);

    void clear_tf(const std::string& tf);

    void add_level(LiquidityLevel level);

    [[nodiscard]] std::vector<LiquidityLevel> get_levels(LiquidityType type,
                                                         const std::string& tf) const;

    
    [[nodiscard]] std::vector<LiquidityLevel> get_active_levels(const std::string& tf) const;

    
    [[nodiscard]] std::vector<LiquidityLevel> get_swept_levels(const std::string& tf) const;

    
    
    [[nodiscard]] std::vector<LiquiditySweepDetected> try_mark_sweeps(double      sweep_price,
                                                                     double      atr_14,
                                                                     const std::string& tf,
                                                                     int64_t     time_ms,
                                                                     bool closed_back = false);

private:
    const Config& cfg_;

    
    std::vector<LiquidityLevel> levels_;

    static bool is_high_side_pool(LiquidityType t);

    
    static std::optional<double> penetration_depth_atr(LiquidityType type,
                                                       double        level_price,
                                                       double        sweep_price,
                                                       double        atr_14);
};
