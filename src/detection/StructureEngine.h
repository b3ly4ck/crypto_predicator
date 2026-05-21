#pragma once










#include "config/Config.h"
#include "domain/Types.h"

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class StructureEngine {
public:
    explicit StructureEngine(const Config& config);

    
    struct StructureState {
        std::optional<double> last_hh;  
        std::optional<double> last_hl;  
        std::optional<double> last_ll;  
        std::optional<double> last_lh;  
        bool bullish_structure = false;  
        bool bearish_structure = false;  
        
        int64_t last_touch_bullish_ms = -1;
        
        int64_t last_touch_bearish_ms = -1;
    };

    
    
    std::vector<BosDetected> on_swing(const SwingPoint& swing, const std::string& tf);

    
    StructureState get_state(const std::string& tf) const;

    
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

    
    BosMode bos_mode_for_tf(const std::string& tf) const;

    
    static void check_invariant(const TfState& st);

    
    static void recompute_structure_flags(TfState& st);
};
