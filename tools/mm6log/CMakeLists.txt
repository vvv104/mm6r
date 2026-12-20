find_package(nlohmann_json REQUIRED CONFIG)

# The logic is a library so that tests can call it directly.
add_library(mm6log_lib STATIC mm6log.cpp)
target_include_directories(mm6log_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mm6log_lib
    PUBLIC mm6r::core mm6r::game
    PRIVATE mm6r::rules mm6r::data mm6r::assets nlohmann_json::nlohmann_json)
# The texts of the actions, beside the sources (a tool of the developers).
target_compile_definitions(mm6log_lib PUBLIC MM6R_LOG_TEXTS="${CMAKE_CURRENT_SOURCE_DIR}/actions.json"
    PRIVATE MM6R_RULES_DIR="${PROJECT_SOURCE_DIR}/rules")

add_executable(mm6log main.cpp)
target_link_libraries(mm6log PRIVATE mm6log_lib)
