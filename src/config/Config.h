#pragma once

#include <map>
#include <string>
#include <vector>

struct TimeframeEntry {
    std::string tf;    
    std::string role;  
};

struct TtlConfig {
    int sweep_ttl_min  = 30;
};

struct OteRange {
    double low  = 0.62;  
    double high = 0.79;
};

struct Config {
    
    std::vector<std::string> symbols;

    
    std::vector<TimeframeEntry>              timeframes;        
    std::map<std::string, std::string>       bos_mode_by_role;  

    
    int swing_window = 5;                                       

    
    double minor_sweep_atr_mult = 0.2;                          

    
    TtlConfig ttl;                                              

    
    double confidence_delta_for_flip  = 0.15;                   
    
    int    entry_trigger_ttl_bars     = 3;

    
    double max_vol_ratio    = 3.0;                              
    double min_spread_proxy = 0.0001;                           

    
    OteRange ote_range;                                         

    
    std::string                        loe_mode           = "energy";   
    std::map<std::string, std::string> loe_mode_by_role;                

    
    int warmup_bars_required = 50;                              
    std::map<std::string, int> warmup_bars_by_role;             

    std::string log_level     = "info";

    
    std::map<std::string, bool> pattern_toggles;

    static Config load(const std::string& path);
};
