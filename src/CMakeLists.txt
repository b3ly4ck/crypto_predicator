add_executable(futures_recommender
    main.cpp
    config/Config.cpp)

target_include_directories(futures_recommender PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(futures_recommender PRIVATE
    nlohmann_json::nlohmann_json
    yaml-cpp::yaml-cpp
    date::date-tz)

if(TARGET Boost::system)
    target_link_libraries(futures_recommender PRIVATE Boost::system)
endif()
