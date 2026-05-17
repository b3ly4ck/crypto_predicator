add_library(recommender_core
    config/Config.cpp
    store/CandleStore.cpp
    store/LiquidityMap.cpp
    detection/SwingDetector.cpp
    detection/StructureEngine.cpp
    detection/PremiumDiscountCalc.cpp
    features/ATRCalculator.cpp
    features/FeatureEngine.cpp
    regime/RegimeDetector.cpp
    strategy/SweepReversalStrategy.cpp
    policy/PolicyAggregator.cpp
    replay/ReplayDriver.cpp)

target_include_directories(recommender_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(recommender_core PUBLIC
    nlohmann_json::nlohmann_json
    yaml-cpp::yaml-cpp)

add_executable(futures_recommender main.cpp)
target_link_libraries(futures_recommender PRIVATE recommender_core)
