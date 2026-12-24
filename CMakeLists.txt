cmake_minimum_required(VERSION 3.20)
project(ReaNuage LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(REAPER_SDK_DIR "" CACHE PATH "Path to reaper-sdk/sdk")
if(NOT EXISTS "${REAPER_SDK_DIR}/reaper_plugin.h")
  message(FATAL_ERROR "Set REAPER_SDK_DIR to the REAPER SDK sdk/ folder containing reaper_plugin.h")
endif()
add_library(reaper_csurf_nuage SHARED src/nuage.cpp)
target_include_directories(reaper_csurf_nuage PRIVATE "${REAPER_SDK_DIR}")
target_compile_definitions(reaper_csurf_nuage PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(reaper_csurf_nuage PRIVATE user32 gdi32 gdiplus d2d1 dwrite ole32 msimg32 ws2_32)
set_target_properties(reaper_csurf_nuage PROPERTIES PREFIX "" OUTPUT_NAME "reaper_csurf_nuage")
if(MSVC)
 target_compile_options(reaper_csurf_nuage PRIVATE /W4 /EHsc)
endif()

# Map parser test does not require REAPER at runtime.
enable_testing()
add_executable(strip_xml_test tests/strip_xml_test.cpp)
add_test(NAME strip_xml_maps COMMAND strip_xml_test "${CMAKE_CURRENT_SOURCE_DIR}/maps/Channel Strip.xml")

# Native Control Room persistence lifecycle test (mock host; no REAPER runtime).
add_executable(control_room_persistence_test tests/control_room_persistence_test.cpp)
add_test(NAME control_room_persistence COMMAND control_room_persistence_test)

# Pure desktop viewport geometry test, no host runtime required.
add_executable(desktop_mixer_layout_test tests/desktop_mixer_layout_test.cpp)
add_test(NAME desktop_mixer_layout COMMAND desktop_mixer_layout_test)

add_executable(evo_inline_layout_test tests/evo_inline_layout_test.cpp)
add_test(NAME evo_inline_layout COMMAND evo_inline_layout_test)

add_executable(evo_selectors_test tests/evo_selectors_test.cpp)
add_test(NAME evo_selectors COMMAND evo_selectors_test)
add_executable(evo_channel_layout_test tests/evo_channel_layout_test.cpp)
add_test(NAME evo_channel_layout COMMAND evo_channel_layout_test)

add_executable(reavo_xynergi_layout_test tests/reavo_xynergi_layout_test.cpp)
add_test(NAME reavo_xynergi_layout COMMAND reavo_xynergi_layout_test)

if(WIN32)
 add_executable(reavo_pad_window_test tests/reavo_pad_window_test.cpp)
 target_compile_definitions(reavo_pad_window_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
 target_link_libraries(reavo_pad_window_test PRIVATE user32 gdi32)
 add_test(NAME reavo_pad_window COMMAND reavo_pad_window_test)
endif()

add_executable(evo_exclusive_test tests/evo_exclusive_test.cpp)
add_test(NAME evo_exclusive COMMAND evo_exclusive_test)

add_executable(evo_cr_layout_test tests/evo_cr_layout_test.cpp)
add_test(NAME evo_cr_layout COMMAND evo_cr_layout_test)

add_executable(compact_monitor_paint_test tests/compact_monitor_paint_test.cpp)
add_test(NAME compact_monitor_paint COMMAND compact_monitor_paint_test)

add_executable(reavo_pad_actions_test tests/reavo_pad_actions_test.cpp)
add_test(NAME reavo_pad_actions COMMAND reavo_pad_actions_test)

add_executable(reavo_edit_keys_test tests/reavo_edit_keys_test.cpp)
add_test(NAME reavo_edit_keys COMMAND reavo_edit_keys_test
 "${CMAKE_CURRENT_SOURCE_DIR}/keymaps/ReaVo-v0.19.ReaperKeyMap"
 "${CMAKE_CURRENT_SOURCE_DIR}/keymaps/ReaVo-v0.20.1.ReaperKeyMap")

add_executable(reavo_deck_test tests/reavo_deck_test.cpp)
if(WIN32)
 target_compile_definitions(reavo_deck_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
 target_link_libraries(reavo_deck_test PRIVATE ws2_32)
else()
 find_package(Threads REQUIRED)
 target_link_libraries(reavo_deck_test PRIVATE Threads::Threads)
endif()
add_test(NAME reavo_deck COMMAND reavo_deck_test)
