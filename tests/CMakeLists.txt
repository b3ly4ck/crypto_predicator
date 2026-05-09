enable_testing()

add_executable(recommender_tests
    store/CandleStoreTest.cpp
    store/LiquidityMapTest.cpp
    telemetry/TelemetryLoggerTest.cpp
    detection/SwingDetectorTest.cpp
    detection/StructureEngineTest.cpp
    detection/FvgDetectorTest.cpp
    detection/PremiumDiscountCalcTest.cpp
    features/FeatureEngineTest.cpp
    regime/RegimeDetectorTest.cpp
    session/SessionEngineTest.cpp
    strategy/FvgRebalanceStrategyTest.cpp
    strategy/SweepReversalStrategyTest.cpp
    strategy/TrendContinuationStrategyTest.cpp
    policy/PolicyAggregatorTest.cpp
    quality/UserStateReaderTest.cpp
    quality/RiskQualityGatesTest.cpp
    replay/ReplayDriverTest.cpp)

# Путь к fixtures доступен в тестах как макрос TEST_FIXTURES_DIR
target_compile_definitions(recommender_tests PRIVATE
    TEST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

target_link_libraries(recommender_tests PRIVATE
    recommender_core
    GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(recommender_tests)
