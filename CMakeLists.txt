cmake_minimum_required(VERSION 3.22)
project(WaxStax VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE 9.0.7, pinned by commit so a moved tag cannot change what we build.
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a)
FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(WaxStax PRODUCT_NAME "WaxStax")

target_sources(WaxStax PRIVATE src/Main.cpp src/Song.cpp src/Synth.cpp src/Tab.cpp src/Notation.cpp src/Views.cpp src/Remote.cpp)

target_compile_definitions(WaxStax PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:WaxStax,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:WaxStax,JUCE_VERSION>")

# Music symbols (clefs, accidentals). SIL Open Font License, see fonts/OFL.txt.
juce_add_binary_data(WaxStaxFonts SOURCES fonts/NotoMusic-Regular.ttf)

# The page the app serves to the tablet.
juce_add_binary_data(WaxStaxWeb NAMESPACE WebData HEADER_NAME WebData.h SOURCES web/pad.html)

target_link_libraries(WaxStax
    PRIVATE WaxStaxFonts WaxStaxWeb juce::juce_audio_devices juce::juce_data_structures juce::juce_gui_basics
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_warning_flags)

enable_testing()
juce_add_console_app(WaxStaxTests)
target_sources(WaxStaxTests PRIVATE tests/Tests.cpp src/Song.cpp src/Synth.cpp src/Tab.cpp src/Notation.cpp src/Views.cpp src/Remote.cpp)
target_include_directories(WaxStaxTests PRIVATE src)
target_compile_definitions(WaxStaxTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(WaxStaxTests
    PRIVATE juce::juce_audio_devices juce::juce_data_structures
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_warning_flags)
add_test(NAME WaxStaxTests COMMAND WaxStaxTests)
