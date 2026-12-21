cmake_minimum_required(VERSION 3.22.1)
project(FatalProjectAndroid LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Project root: src/platform/android/app/src/main/cpp -> 7 levels up
get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../../.." ABSOLUTE)
set(SDK_RUNTIME   "${REPO_ROOT}/extern/xbox-xbe-recomp/runtime")
set(THIRD_PARTY   "${REPO_ROOT}/extern/third-party")
set(GEN_GAME      "${REPO_ROOT}/src/recompiled/generated")
set(PATCHES_DIR   "${REPO_ROOT}/src/recompiled/patches")
set(RT_DIR        "${REPO_ROOT}/src/runtime")
set(IMGUI_DIR     "${REPO_ROOT}/build/pc/release/_deps/imgui-src")
set(TOML_DIR      "${REPO_ROOT}/build/pc/release/_deps/tomlplusplus-src/include")
set(SHADERC_OUT   "${REPO_ROOT}/extern/toolchains/android/shaderc_out")

file(GLOB RECOMP_PARTITIONS CONFIGURE_DEPENDS "${GEN_GAME}/x86_recomp.*.cpp")
file(GLOB PATCH_SOURCES     CONFIGURE_DEPENDS "${PATCHES_DIR}/*.cpp")

add_library(FatalProject SHARED
    # Platform layer (Android lifecycle, JNI, mobile UI)
    main_android.cpp
    android_ui.cpp

    # Runtime layer: graphics, audio, input, os
    "${RT_DIR}/graphics/gpu_vulkan_android.cpp"
    "${RT_DIR}/graphics/spirv_android.cpp"
    "${RT_DIR}/graphics/texturedumper_android.cpp"
    "${RT_DIR}/graphics/vulkan_api_android.cpp"
    "${RT_DIR}/audio/audio_android.cpp"
    "${RT_DIR}/input/input_android.cpp"
    "${RT_DIR}/os/memory_android.cpp"
    "${RT_DIR}/os/threads_android.cpp"
    "${RT_DIR}/os/disc_android.cpp"
    "${RT_DIR}/os/dispatch_android.cpp"
    "${RT_DIR}/os/boot_android.cpp"
    "${RT_DIR}/os/xnet_android.cpp"

    # Upstream portable XboxXBE-Recomp runtime
    "${SDK_RUNTIME}/core/log.cpp"
    "${SDK_RUNTIME}/gpu/backend_common.cpp"
    "${SDK_RUNTIME}/gpu/render_thread.cpp"
    "${SDK_RUNTIME}/gpu/shaders.cpp"
    "${SDK_RUNTIME}/gpu/texture.cpp"
    "${SDK_RUNTIME}/gpu/vertex.cpp"
    "${SDK_RUNTIME}/kernel/crypto.cpp"
    "${SDK_RUNTIME}/kernel/files.cpp"
    "${SDK_RUNTIME}/kernel/objects.cpp"
    "${SDK_RUNTIME}/kernel/ordinals.cpp"
    "${SDK_RUNTIME}/kernel/rtl.cpp"
    "${SDK_RUNTIME}/kernel/xboxkrnl.cpp"
    "${SDK_RUNTIME}/xdk/bink.cpp"
    "${SDK_RUNTIME}/xdk/crt_math.cpp"
    "${SDK_RUNTIME}/xdk/d3d8.cpp"
    "${SDK_RUNTIME}/xdk/dsound.cpp"
    "${SDK_RUNTIME}/xdk/dsp_image.cpp"
    "${SDK_RUNTIME}/xdk/xapi.cpp"

    # Recompiled game code & manual patches
    ${PATCH_SOURCES}
    "${GEN_GAME}/x86_func_mapping.cpp"
    ${RECOMP_PARTITIONS}

    # Dear ImGui + Vulkan backend
    "${IMGUI_DIR}/imgui.cpp"
    "${IMGUI_DIR}/imgui_draw.cpp"
    "${IMGUI_DIR}/imgui_tables.cpp"
    "${IMGUI_DIR}/imgui_widgets.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp"
)

# Compat headers FIRST so Android non-Win32 shims win cleanly over shared SDK headers
target_include_directories(FatalProject PRIVATE
    "${RT_DIR}/os/compat"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${THIRD_PARTY}"
    "${SDK_RUNTIME}"
    "${GEN_GAME}"
    "${IMGUI_DIR}"
    "${TOML_DIR}"
    "${SHADERC_OUT}/include"
)

target_compile_definitions(FatalProject PRIVATE
    VK_USE_PLATFORM_ANDROID_KHR
    VK_NO_PROTOTYPES
    IMGUI_IMPL_VULKAN_NO_PROTOTYPES
    X86_GAME_CODE
    _fseeki64=fseeko64
    _ftelli64=ftello64
)

target_compile_options(FatalProject PRIVATE
    -O3
    -fno-strict-aliasing
    -Wno-unused-variable
    -Wno-unused-parameter
    -Wno-missing-field-initializers
    -Wno-switch
    -Wno-sign-compare
)

add_library(shaderc_combined STATIC IMPORTED)
set_target_properties(shaderc_combined PROPERTIES
    IMPORTED_LOCATION "${SHADERC_OUT}/libs/c++_shared/arm64-v8a/libshaderc.a"
)

target_link_libraries(FatalProject PRIVATE
    shaderc_combined
    android
    aaudio
    log
    dl
    m
)
