# The Sitting Room audio engine. Plain C++17, no JUCE, no plugin code.
# Later plugins can reuse this folder (the one-bit delay chip and its breakdowns, the row of nine, the room resonance, the slow-light movement).

add_library(sittingroom_engine STATIC
    src/Engine.cpp
    src/Resampling.cpp
)

target_include_directories(sittingroom_engine PUBLIC include)
target_compile_features(sittingroom_engine PUBLIC cxx_std_17)

if(SITTINGROOM_BUILD_TESTS)
    add_executable(sittingroom_engine_test tests/engine_test.cpp)
    target_link_libraries(sittingroom_engine_test PRIVATE sittingroom_engine)
    add_test(NAME engine COMMAND sittingroom_engine_test)
endif()
