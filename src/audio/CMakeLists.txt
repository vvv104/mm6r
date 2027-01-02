find_package(miniaudio REQUIRED CONFIG)
find_package(stb REQUIRED CONFIG)

mm6r_add_module(audio
    SOURCES
        miniaudio.cpp
        mixer.cpp
        sound_bank.cpp
    DEPS
        mm6r::core
        mm6r::data
        mm6r::platform
)

# miniaudio stays an implementation detail of the mixer.
target_link_libraries(mm6r_audio PRIVATE miniaudio::miniaudio stb::stb)
