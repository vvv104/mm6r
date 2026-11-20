add_executable(viewer main.cpp)
target_link_libraries(viewer PRIVATE mm6r::options mm6r::core mm6r::data mm6r::assets mm6r::render)
