add_executable(mm6viewer main.cpp)
target_link_libraries(mm6viewer PRIVATE mm6r::options mm6r::assets mm6r::game mm6r::rules mm6r::platform mm6r::render)
# mm6viewer is a development tool: it reads the rules of the source tree.
target_compile_definitions(mm6viewer PRIVATE MM6R_RULES_DIR="${PROJECT_SOURCE_DIR}/rules")
