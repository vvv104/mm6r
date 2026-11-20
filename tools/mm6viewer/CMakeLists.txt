add_executable(mm6viewer main.cpp)
target_link_libraries(mm6viewer PRIVATE mm6r::options mm6r::core mm6r::data mm6r::assets mm6r::render)
