add_library(recommender_core
    config/Config.cpp
    store/CandleStore.cpp
    store/LiquidityMap.cpp
    telemetry/TelemetryLogger.cpp
    detection/SwingDetector.cpp
    detection/StructureEngine.cpp
    detection/FvgDetector.cpp
    detection/PremiumDiscountCalc.cpp
    session/SessionEngine.cpp
    features/ATRCalculator.cpp
    features/FeatureEngine.cpp
    regime/RegimeDetector.cpp
    strategy/FvgRebalanceStrategy.cpp
    strategy/SweepReversalStrategy.cpp
    strategy/TrendContinuationStrategy.cpp
    policy/PolicyAggregator.cpp
    quality/UserStateReader.cpp
    quality/RiskQualityGates.cpp
    replay/ReplayDriver.cpp)

target_include_directories(recommender_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(recommender_core PUBLIC
    nlohmann_json::nlohmann_json
    yaml-cpp::yaml-cpp
    date::date-tz)

if(TARGET Boost::system)
    target_link_libraries(recommender_core PUBLIC Boost::system)
endif()

add_executable(futures_recommender main.cpp)
target_link_libraries(futures_recommender PRIVATE recommender_core)
