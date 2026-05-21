#pragma once


#include "config/Config.h"
#include "domain/Types.h"
#include "detection/StructureEngine.h"

#include <string>

class RegimeDetector {
public:
    explicit RegimeDetector(const Config& config);

    
    
    
    
    
    
    
    
    Regime classify(const FeatureSnapshot&                  features,
                    const StructureEngine::StructureState&  structure,
                    const std::string&                      direction_tf) const;

private:
    const Config& cfg_;

    
    
    static constexpr double kAvgVolRatio = 1.0;
};
