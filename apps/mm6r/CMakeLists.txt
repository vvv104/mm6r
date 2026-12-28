add_executable(mm6r main.cpp)
target_link_libraries(mm6r PRIVATE mm6r::options mm6r::app)
if(MSVC)
    # A program of windows: a double click opens no console (the log goes
    # into mm6r.log; a terminal it is started from, or --console, shows it,
    # platform/crash.h). main() stays the entry. The linker's own manifest
    # asks for no rights of an administrator (asInvoker), so Windows never
    # asks the player for them and redirects no writes (places.h).
    target_link_options(mm6r PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
endif()
