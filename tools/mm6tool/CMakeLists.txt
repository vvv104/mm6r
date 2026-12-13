find_package(nlohmann_json REQUIRED CONFIG)

# Command logic is a library so that tests can call it directly.
add_library(mm6tool_lib STATIC mm6tool.cpp game_container.cpp)
target_include_directories(mm6tool_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mm6tool_lib
    PUBLIC mm6r::options mm6r::core mm6r::data mm6r::assets
    PRIVATE nlohmann_json::nlohmann_json)

add_executable(mm6tool main.cpp)
target_link_libraries(mm6tool PRIVATE mm6r::options mm6tool_lib)
