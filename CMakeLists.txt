cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Version minimale de macOS")
project(LNtune VERSION 0.5.0 LANGUAGES C CXX)

option(LNTUNE_BUILD_PLUGIN "Compiler le plugin (necessite JUCE)" ON)
option(LNTUNE_BUILD_CLAP "Compiler aussi le CLAP" ON)
option(LNTUNE_BUILD_TESTS "Compiler les tests et le banc de comparaison" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Runtime statique : rien a installer a cote du plugin sous Windows.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

add_library(lntune_warnings INTERFACE)
if(MSVC)
  target_compile_options(lntune_warnings INTERFACE /W4 /utf-8 /permissive-)
else()
  target_compile_options(lntune_warnings INTERFACE -Wall -Wextra)
endif()

file(GLOB LNTUNE_DSP_SOURCES CONFIGURE_DEPENDS dsp/src/*.cpp)
add_library(lntune_dsp STATIC ${LNTUNE_DSP_SOURCES})
target_include_directories(lntune_dsp PUBLIC dsp/include)
target_link_libraries(lntune_dsp PRIVATE lntune_warnings)

add_executable(lntune-cli tools/cli/main.cpp)
target_link_libraries(lntune-cli PRIVATE lntune_dsp lntune_warnings)

if(LNTUNE_BUILD_TESTS)
  enable_testing()
  add_executable(lntune-tests tests/tests.cpp)
  target_link_libraries(lntune-tests PRIVATE lntune_dsp lntune_warnings)
  target_compile_definitions(lntune-tests PRIVATE _CRT_SECURE_NO_WARNINGS LNTUNE_TEST_AUDIO_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test-audio")
  # Suites independantes : ctest -j les execute en parallele.
  foreach(suite passthrough blocks realtime detection robot natural formants clicks phrases vibrato robustness cpu)
    add_test(NAME ${suite} COMMAND lntune-tests ${suite})
    set_tests_properties(${suite} PROPERTIES TIMEOUT 120)
  endforeach()
  # Vraies voix de test-audio/, reparties en 8 parts independantes. Ignore si le dossier est vide.
  foreach(shard RANGE 0 7)
    add_test(NAME voices-${shard} COMMAND lntune-tests voices ${shard} 8)
    set_tests_properties(voices-${shard} PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  endforeach()
  set_tests_properties(cpu PROPERTIES RUN_SERIAL TRUE)   # mesure de temps : jamais en concurrence

  find_package(Threads REQUIRED)
  add_executable(lntune-detector-bench bench/DetectorBench.cpp)
  target_link_libraries(lntune-detector-bench PRIVATE lntune_dsp lntune_warnings Threads::Threads)
  add_executable(lntune-tracker-tuning bench/TrackerTuning.cpp)
  target_link_libraries(lntune-tracker-tuning PRIVATE lntune_dsp lntune_warnings Threads::Threads)
  add_executable(lntune-pitch bench/PitchCsv.cpp)
  target_link_libraries(lntune-pitch PRIVATE lntune_dsp lntune_warnings)
  add_executable(lntune-make-voice bench/MakeVoice.cpp)
  target_link_libraries(lntune-make-voice PRIVATE lntune_warnings)
endif()

if(LNTUNE_BUILD_PLUGIN)
  include(FetchContent)
  # JUCE 9.0.7, epingle par empreinte. Copie locale : -DFETCHCONTENT_SOURCE_DIR_JUCE=chemin
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a)
  FetchContent_MakeAvailable(JUCE)
  if(LNTUNE_BUILD_CLAP)
    # Branche principale epinglee : la derniere etiquette (0.26.0, 2022) est anterieure a CLAP 1.0.
    FetchContent_Declare(clap-juce-extensions
      GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
      GIT_TAG b37119e4ddf7da3cc386370ae51831c6b37c0333)
    FetchContent_MakeAvailable(clap-juce-extensions)
  endif()

  set(LNTUNE_FORMATS VST3 Standalone)
  if(APPLE)
    list(APPEND LNTUNE_FORMATS AU)
  endif()
  if(UNIX AND NOT APPLE)
    set(LNTUNE_LV2_DEFAULT ON)
  else()
    set(LNTUNE_LV2_DEFAULT OFF)
  endif()
  option(LNTUNE_BUILD_LV2 "Compiler aussi le LV2" ${LNTUNE_LV2_DEFAULT})
  if(LNTUNE_BUILD_LV2)
    list(APPEND LNTUNE_FORMATS LV2)
  endif()

  juce_add_plugin(LNtune
    PRODUCT_NAME "LNtune"
    COMPANY_NAME "Lnkhey"
    BUNDLE_ID com.lnkhey.lntune
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/plugin/icon.png"
    # Ces deux codes forment l'identifiant du plugin : les changer casserait les projets existants.
    PLUGIN_MANUFACTURER_CODE Lntu
    PLUGIN_CODE Lnt1
    FORMATS ${LNTUNE_FORMATS}
    VST3_CATEGORIES Fx "Pitch Shift"
    AU_MAIN_TYPE kAudioUnitType_Effect
    LV2URI "urn:lnkhey:lntune"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "LNtune needs the microphone to tune your voice."
    COPY_PLUGIN_AFTER_BUILD FALSE)
  juce_add_binary_data(lntune_assets SOURCES plugin/fonts/Inter-Medium.ttf plugin/fonts/Inter-SemiBold.ttf)
  target_sources(LNtune PRIVATE plugin/PluginProcessor.cpp plugin/PluginEditor.cpp plugin/Theme.cpp)
  target_compile_definitions(LNtune PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_ASIO=$<BOOL:${WIN32}>              # en-tetes fournis par JUCE, licence GPLv3
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
    JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(LNtune
    PRIVATE lntune_dsp lntune_assets juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
  set(LNTUNE_STANDALONE_SOURCES plugin/AudioHost.cpp plugin/AudioSettings.cpp)
  target_sources(LNtune_Standalone PRIVATE plugin/Standalone.cpp ${LNTUNE_STANDALONE_SOURCES})
  if(LNTUNE_BUILD_CLAP)
    clap_juce_extensions_plugin(TARGET LNtune
      CLAP_ID "com.lnkhey.lntune"
      CLAP_FEATURES audio-effect pitch-correction mono stereo)
  endif()

  if(LNTUNE_BUILD_TESTS)
    juce_add_console_app(lntune-plugin-tests PRODUCT_NAME "lntune-plugin-tests")
    target_sources(lntune-plugin-tests PRIVATE tests/plugin_tests.cpp ${LNTUNE_STANDALONE_SOURCES})
    target_include_directories(lntune-plugin-tests PRIVATE plugin)
    target_compile_definitions(lntune-plugin-tests PRIVATE LNTUNE_PROJECTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/projects")
    target_link_libraries(lntune-plugin-tests PRIVATE LNtune lntune_dsp juce::juce_audio_utils)
    add_test(NAME plugin COMMAND lntune-plugin-tests)
    set_tests_properties(plugin PROPERTIES TIMEOUT 120)
  endif()
endif()
