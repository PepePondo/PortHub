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
file(STRINGS "${BOX64}/src/dynarec/dynarec_helper.h" UNPATCHED REGEX "define STRONGMEM_LEVEL.*box64_wine")
if(UNPATCHED)
    message(WARNING "Box64 lacks box64-volatile.patch: large games will run slower (see README.md)")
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

# Assemble Win64 leaf imports with the NDK and embed their bytes as read-only
# data in the ARM64 library. No extra player files or build tools are needed.
add_custom_command(OUTPUT leaves.o
    COMMAND "${CMAKE_C_COMPILER}" --target=x86_64-linux-android31 -c
            "${CMAKE_CURRENT_SOURCE_DIR}/src/leaf_imports.S" -o leaves-x64.o
    COMMAND "${CMAKE_OBJCOPY}" -O binary -j .text leaves-x64.o leaves.bin
    COMMAND "${CMAKE_OBJCOPY}" -I binary -O elf64-littleaarch64 -B aarch64
            --rename-section .data=.rodata,alloc,load,readonly,data,contents leaves.bin leaves.o
    DEPENDS src/leaf_imports.S src/leaf_imports.inc
    BYPRODUCTS leaves-x64.o leaves.bin VERBATIM)

add_library(porthub_windows SHARED
    src/leaf_imports.c leaves.o
    src/windows_vk.c src/vk_gaps.c
    src/activity.c src/probe.c src/input.c src/kd_shims.c src/kd_audio.c src/kd_crt.c src/kd_dxvk.c src/more_shims.c
    src/devblocks.c src/shim_core.c src/peload.c src/dispatch.c src/display.c src/stdio_win.c
    ${HADES}/bridge.c ${HADES}/wsi.c ${HADES}/bc_layer.c ${HADES}/textures.c ${HADES}/platform.c ${HADES}/crt.c ${HADES}/math_win.c ${HADES}/diagnostics.c
    ${BRIDGE}/embed.c ${BRIDGE}/shim_misc.c ${BRIDGE}/shim_extra.c
    ${BXOBJ})
target_sources(porthub_windows PRIVATE
    src/startup.c src/game_dll.c src/msvc_runtime.c src/msvc_rtti.c src/msvc_cast.c src/threadpool.c src/win_memory.c src/wide.c
    src/media_foundation.c src/xaudio.c)
target_include_directories(porthub_windows PRIVATE ${BRIDGE} src ${HADES})
set_source_files_properties(${BRIDGE}/shim_misc.c PROPERTIES COMPILE_DEFINITIONS PORTHUB_WINDOWS)
set_source_files_properties(${BRIDGE}/embed.c PROPERTIES
    INCLUDE_DIRECTORIES "${BOX64}/src/include;${BOX64}/src;${BOX64}/src/wrapped/generated"
    COMPILE_DEFINITIONS "ANDROID;ARM64;CONFIG_64BIT;DYNAREC" COMPILE_OPTIONS "-O1")
target_link_options(porthub_windows PRIVATE -Wl,--wrap=shim_lookup -Wl,--wrap=bx_import_bridge -Wl,--gc-sections -Wl,-z,max-page-size=16384)
target_link_libraries(porthub_windows PRIVATE "${BLD}/libdynarec.a" android adrenotools mediandk aaudio m dl log)

option(WINDOWS_PROFILE_JIT "Measure Box64 work during long frames" OFF)
if(WINDOWS_PROFILE_JIT)
    target_sources(porthub_windows PRIVATE src/jit_profile.c)
    target_compile_definitions(porthub_windows PRIVATE WINDOWS_PROFILE_JIT)
    target_link_options(porthub_windows PRIVATE -Wl,--wrap=FillBlock64 -Wl,--wrap=DBGetBlock)
endif()
