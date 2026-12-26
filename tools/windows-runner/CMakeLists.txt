cmake_minimum_required(VERSION 3.22)
project(porthub_windows C)
set(CMAKE_C_STANDARD 11)

# BOX64: Box64 v0.4.4's source tree with its Android build in build-a64 (see ../unity-runner/il2cpp/build.sh).
set(BLD "${BOX64}/build-a64")
set(BRIDGE "${CMAKE_CURRENT_SOURCE_DIR}/../unity-runner/il2cpp/src")
set(HADES "${CMAKE_CURRENT_SOURCE_DIR}/../hades-runner")
file(GLOB_RECURSE BXOBJ "${BLD}/CMakeFiles/mainobj.dir/*.o" "${BLD}/CMakeFiles/interpreter.dir/*.o")
list(FILTER BXOBJ EXCLUDE REGEX "/main[.]c[.]o$")
if(NOT BXOBJ OR NOT EXISTS "${BLD}/libdynarec.a")
    message(FATAL_ERROR "Build Box64 for Android arm64 first")
endif()

add_library(porthub_windows SHARED
    src/activity.c src/probe.c src/input.c src/kd_shims.c src/kd_audio.c src/kd_crt.c src/kd_dxvk.c src/more_shims.c
    src/devblocks.c src/shim_core.c src/peload.c src/dispatch.c src/display.c src/stdio_win.c
    ${HADES}/bridge.c ${HADES}/wsi.c ${HADES}/platform.c ${HADES}/crt.c ${HADES}/math_win.c ${HADES}/diagnostics.c
    ${BRIDGE}/embed.c ${BRIDGE}/shim_misc.c ${BRIDGE}/shim_extra.c
    ${BXOBJ})
target_include_directories(porthub_windows PRIVATE ${BRIDGE} src ${HADES})
set_source_files_properties(${BRIDGE}/embed.c PROPERTIES
    INCLUDE_DIRECTORIES "${BOX64}/src/include;${BOX64}/src;${BOX64}/src/wrapped/generated"
    COMPILE_DEFINITIONS "ANDROID;ARM64;CONFIG_64BIT;DYNAREC" COMPILE_OPTIONS "-O1")
target_link_options(porthub_windows PRIVATE -Wl,--wrap=shim_lookup -Wl,--wrap=bx_import_bridge -Wl,--gc-sections -Wl,-z,max-page-size=16384)
target_link_libraries(porthub_windows PRIVATE "${BLD}/libdynarec.a" android vulkan mediandk aaudio m dl log)
