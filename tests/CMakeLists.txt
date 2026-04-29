enable_testing()

add_executable(recommender_tests
    store/CandleStoreTest.cpp
    telemetry/TelemetryLoggerTest.cpp)

target_link_libraries(recommender_tests PRIVATE
    recommender_core
    GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(recommender_tests)
