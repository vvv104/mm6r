add_executable(m6tool main.cpp)
target_link_libraries(m6tool PRIVATE mm6r::options mm6r::core mm6r::data mm6r::assets)
