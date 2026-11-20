# Asset access is a library so that tests can call it directly.
add_library(mm6viewer_lib STATIC asset_catalog.cpp)
target_include_directories(mm6viewer_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mm6viewer_lib PUBLIC mm6r::options mm6r::core mm6r::data)

add_executable(mm6viewer main.cpp)
target_link_libraries(mm6viewer PRIVATE mm6r::options mm6viewer_lib mm6r::platform mm6r::render)
