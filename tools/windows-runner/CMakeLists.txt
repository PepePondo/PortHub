cmake_minimum_required(VERSION 3.22)
project(porthub_windows C CXX)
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

# Use the same AdrenoTools checkout and hooks as tools/gpu-probe.
set(NS "${ADRENOTOOLS}/lib/linkernsbypass")
add_library(adrenotools STATIC "${ADRENOTOOLS}/src/driver.cpp" "${NS}/android_linker_ns.cpp" "${NS}/elf_soname_patcher.cpp")
target_compile_features(adrenotools PRIVATE cxx_std_20)
target_include_directories(adrenotools PUBLIC "${ADRENOTOOLS}/include" PRIVATE "${ADRENOTOOLS}" "${NS}")
target_compile_options(adrenotools PRIVATE -fPIC -fvisibility=hidden)

# Compile the shared surface code against the same loader as DXVK, only for this runner.
set_source_files_properties(${HADES}/bridge.c ${HADES}/wsi.c PROPERTIES
    COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/src/windows_vk.h")

set_source_files_properties(${HADES}/bridge.c PROPERTIES COMPILE_DEFINITIONS WINDOWS_VK_BRIDGE)

add_library(porthub_windows SHARED
    src/windows_vk.c src/vk_gaps.c
    src/activity.c src/probe.c src/input.c src/kd_shims.c src/kd_audio.c src/kd_crt.c src/kd_dxvk.c src/more_shims.c
    src/devblocks.c src/shim_core.c src/peload.c src/dispatch.c src/display.c src/stdio_win.c
    ${HADES}/bridge.c ${HADES}/wsi.c ${HADES}/bc_layer.c ${HADES}/textures.c ${HADES}/platform.c ${HADES}/crt.c ${HADES}/math_win.c ${HADES}/diagnostics.c
    ${BRIDGE}/embed.c ${BRIDGE}/shim_misc.c ${BRIDGE}/shim_extra.c
    ${BXOBJ})
target_include_directories(porthub_windows PRIVATE ${BRIDGE} src ${HADES})
option(PORT_HUB_I386 "Experimental PE32 runner" OFF)
if(PORT_HUB_I386)
    target_sources(porthub_windows PRIVATE src/crt32.c src/calendar32.c src/registry32.c src/basic32.c src/pe32.c src/memory32.c src/heap32.c src/startup32.c src/services32.c src/guest32.c src/wave32.c src/dx32.c src/gdi32.c src/modules32.c src/di32.c src/ds32.c src/ds_output.c)
    target_compile_definitions(porthub_windows PRIVATE PORT_HUB_I386)
    target_link_libraries(porthub_windows PRIVATE icu)
    # Keep the shared Box64 tree and the default runner untouched. Insert
    # our handoff after v0.4.4 has handled its own protection faults.
    set(signal_source "${BOX64}/src/libtools/signals.c")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${signal_source}")
    file(READ "${signal_source}" signal_text)
    set(marker "    old_code = info->si_code;\n    old_pc = pc;")
    string(FIND "${signal_text}" "${marker}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Unsupported Box64 signal handler for PE32")
    endif()
    string(REPLACE "${marker}" "#include \"fault32_hook.inc\"\n${marker}" patched "${signal_text}")
    set(local_signal "${CMAKE_CURRENT_BINARY_DIR}/pe32_signals.c")
    file(CONFIGURE OUTPUT "${local_signal}" CONTENT "${patched}" @ONLY)
    get_target_property(sources porthub_windows SOURCES)
    list(FILTER sources EXCLUDE REGEX "/libtools/signals[.]c[.]o$")
    set_property(TARGET porthub_windows PROPERTY SOURCES "${sources}")
    target_sources(porthub_windows PRIVATE "${local_signal}")
    set_source_files_properties("${local_signal}" PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src;${BOX64}/src/libtools;${BOX64}/src/include;${BOX64}/src;${BOX64}/src/wrapped/generated"
        COMPILE_DEFINITIONS "ANDROID;ARM64;CONFIG_64BIT;DYNAREC"
        COMPILE_OPTIONS "-O1;-fvisibility=hidden")
    target_link_options(porthub_windows PRIVATE -Wl,--wrap=Run)
endif()
set_source_files_properties(${BRIDGE}/embed.c src/guest32.c PROPERTIES
    INCLUDE_DIRECTORIES "${BOX64}/src/include;${BOX64}/src;${BOX64}/src/wrapped/generated"
    COMPILE_DEFINITIONS "ANDROID;ARM64;CONFIG_64BIT;DYNAREC" COMPILE_OPTIONS "-O1")
target_link_options(porthub_windows PRIVATE -Wl,--wrap=shim_lookup -Wl,--wrap=bx_import_bridge -Wl,--gc-sections -Wl,-z,max-page-size=16384)
target_link_libraries(porthub_windows PRIVATE "${BLD}/libdynarec.a" android adrenotools mediandk aaudio m dl log)
