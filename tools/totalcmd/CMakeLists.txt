# Packer plugin of Total Commander (Windows only); mm6r-totalcmd.zip beside it
# installs itself when opened there.
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(wcx_suffix .wcx64)
else()
    set(wcx_suffix .wcx)
endif()
set(MM6R_WCX_NAME mm6r${wcx_suffix})

add_library(mm6r_wcx MODULE mm6r_wcx.cpp mm6r.def)
target_link_libraries(mm6r_wcx PRIVATE mm6r::options mm6tool_lib)
set_target_properties(mm6r_wcx PROPERTIES PREFIX "" OUTPUT_NAME mm6r SUFFIX ${wcx_suffix})

configure_file(pluginst.inf.in pluginst.inf @ONLY)
add_custom_command(TARGET mm6r_wcx POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E tar cf mm6r-totalcmd.zip --format=zip pluginst.inf ${MM6R_WCX_NAME}
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    VERBATIM)
