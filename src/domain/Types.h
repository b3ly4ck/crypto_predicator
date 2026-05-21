#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

enum class Regime {
    TrendUp,
    TrendDown,
    Range,
    HighVol,
    LowLiq,
    WyckoffAccumulation,   
    WyckoffDistribution,   
    Warmup,                
    Unknown
};

enum class Action {
    Long,
    Short,
    Flat
};

enum class StructureEventType {
    SwingHighFormed,
    SwingLowFormed,
    BOS_Up,        
    BOS_Down,
    mBOS_Up,       
    mBOS_Down,
    CHOCH_Up,      
    CHOCH_Down,
    HH,            
    HL,
    LL,
    LH
};

enum class LiquidityType {
    BSL,   
    SSL,   
    EQH,   
    EQL,   
    PDH,   
    PDL,   
    PWH,   
    PWL,   
    PMH,   
    PML    
};

enum class SetupKind {
    Sweep,   
    Unknown  
};

enum class BosMode {
    Strict,  
    Loose    
};

enum class LoEMode {
    Bars,    
    Energy   
};

enum class SessionTag {
    AsianOpen,     
    LondonOpen,    
    NewYorkOpen,   
    LondonClose,   
    OffSession     
};

enum class HtfBias {
    Bullish,
    Bearish,
    Neutral
};

struct Candle {
    int64_t     open_time_ms;
    int64_t     close_time_ms;
    double      open;
    double      high;
    double      low;
    double      close;
    double      volume;
    std::string symbol;
    std::string timeframe;    
    bool        is_synthetic; 
};

struct SwingPoint {
    int64_t     time_ms;
    double      price;        
    double      close_price;  
    bool        is_high;      
    int         mode;         
    std::string timeframe;
    bool        provisional;  
};

struct LiquidityLevel {
    LiquidityType type;
    double        price;
    int64_t       formed_time_ms;
    bool          swept;
    double        sweep_depth_atr;   
    std::string   timeframe;
};

struct FeatureSnapshot {
    
    double atr_14;              
    double vol_ratio;           

    
    double spread_proxy;        

    
    int    impulse_bars;        
    int    correction_bars;     
    double impulse_energy;      
    double correction_energy;   

    
    double eq_position;         
    bool   in_discount;         
    bool   in_premium;          
    bool   in_ote;              

    
    bool   loe_pass;            

    
    SessionTag  session_tag;
    bool        in_killzone;

    
    int64_t computed_at_ms;
    int64_t data_staleness_ms;  

    
    bool    is_warmed_up;       

    
    HtfBias htf_bias = HtfBias::Neutral;

};

struct StrategySignal {
    std::string              strategy_id;
    Action                   action;
    double                   confidence;           
    SetupKind                setup_kind;           
    std::string              tf_trigger;           
    std::string              rationale;
    std::vector<std::string> contributing_events;  
    int64_t                  generated_at_ms;

};

struct Recommendation {
    Action                   action;
    double                   confidence;           
    int64_t                  ttl_ms;              
    std::string              invalidation;         
    std::string              rationale;
    SessionTag               session_tag;
    std::vector<std::string> pattern_ids;          
    std::string              context_alignment;    
    std::vector<std::string> quality_flags;        
    int64_t                  generated_at_ms;
    std::string              symbol;
    std::string              tf_trigger;           
    Regime                   regime;               
    
    SetupKind setup_kind = SetupKind::Unknown;

};

struct LiquiditySweepDetected {
    LiquidityLevel level;
    double         sweep_depth_atr;
    bool           closed_back;   
    std::string    timeframe;
};

struct BosDetected {
    StructureEventType type;
    double             broken_level;
    BosMode            mode;       
    bool               confirmed;  
    std::string        timeframe;
    int64_t            time_ms;
};

