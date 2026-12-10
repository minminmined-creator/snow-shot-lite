set(SNOW_DIAGNOSTICS_NATIVE_DIR "${SNOW_SHOT_CAPTURE_CRATES_DIR}/crates/snow-ocr-process/native")

add_library(snow_shot_crash_bridge STATIC "${SNOW_DIAGNOSTICS_NATIVE_DIR}/diagnosticsbridge.cpp")
set_target_properties(snow_shot_crash_bridge PROPERTIES AUTOMOC OFF)
target_include_directories(snow_shot_crash_bridge PUBLIC "${SNOW_DIAGNOSTICS_NATIVE_DIR}")

execute_process(COMMAND git rev-parse --short=12 HEAD
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" OUTPUT_VARIABLE SNOW_DIAGNOSTICS_REVISION
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT SNOW_DIAGNOSTICS_REVISION)
    set(SNOW_DIAGNOSTICS_REVISION unknown)
endif()
target_compile_definitions(snow_shot_crash_bridge PRIVATE
    SNOW_DIAGNOSTICS_BUILD="$<CONFIG>" SNOW_DIAGNOSTICS_REVISION="${SNOW_DIAGNOSTICS_REVISION}")

add_library(snow_shot_diagnostics STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include/snow_shot/diagnostics/diagnostics.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/diagnostics/diagnostics.cpp")
target_include_directories(snow_shot_diagnostics PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(snow_shot_diagnostics PUBLIC Qt6::Core
    PRIVATE snow_shot_crash_bridge MINIZIP::minizip-ng)
if(WIN32)
    target_sources(snow_shot_diagnostics PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/diagnostics/windowsevents.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/diagnostics/windowssession.cpp")
    target_link_libraries(snow_shot_diagnostics PRIVATE wevtapi)
endif()
if(APPLE)
    target_sources(snow_shot_diagnostics PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/macos/applicationqos.cpp")
    target_link_libraries(snow_shot_diagnostics PRIVATE snow_shot_rust_ffi_selector)
endif()
target_compile_definitions(snow_shot_diagnostics PUBLIC QT_MESSAGELOGCONTEXT)
target_compile_definitions(snow_shot_diagnostics PRIVATE
    SNOW_DIAGNOSTICS_VERSION="${SNOW_SHOT_VERSION}"
    SNOW_DIAGNOSTICS_REVISION="${SNOW_DIAGNOSTICS_REVISION}")
if(MSVC)
    target_compile_options(snow_shot_diagnostics PRIVATE $<$<CONFIG:Release>:/Z7>)
    target_compile_options(snow_shot_crash_bridge PRIVATE $<$<CONFIG:Release>:/Z7>)
endif()
