# Fatal Project - Static Recompilation Port (Original Xbox TitleID 0x4D530059)
# Targets: Windows x64 (PC, optimized for Skylake/Kaby Lake + Intel HD 620) & Android 10+ ARM64 (src/platform/android)

cmake_minimum_required(VERSION 3.25)
project(FatalProject LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Upstream XboxXBE-Recomp SDK in extern/xbox-xbe-recomp/
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/extern/xbox-xbe-recomp/cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/extern/xbox-xbe-recomp)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/sdk/cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
else()
    include(FetchContent)
    FetchContent_Declare(xbe_sdk GIT_REPOSITORY https://github.com/TGP482/XboxXBE-Recomp.git GIT_TAG main)
    FetchContent_MakeAvailable(xbe_sdk)
    set(SDK ${xbe_sdk_SOURCE_DIR})
endif()

# Clean layered layout paths
set(XBE_GEN_DIR     ${CMAKE_CURRENT_SOURCE_DIR}/src/recompiled/generated)
set(XBE_PATCHES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/recompiled/patches)

include(${SDK}/cmake/XbeRecomp.cmake)

# Desktop platform host sources (Windows UI, settings, controls, textures, icon resource)
file(GLOB XBE_HOST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/desktop/*.cpp)
if(WIN32 AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/desktop/resources/app.rc)
    list(APPEND XBE_HOST_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/desktop/resources/app.rc)
endif()

# Partitions from config/game.toml
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/game.toml)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/config/game.toml)
    file(STRINGS config/game.toml GAME_PARTITIONS REGEX "^partitions *=")
    string(REGEX MATCH "[0-9]+" GAME_PARTITIONS "${GAME_PARTITIONS}")
endif()
if(NOT GAME_PARTITIONS)
    set(GAME_PARTITIONS 32)
endif()

add_xbe_image(FatalProject default.xbe game.toml ${GAME_PARTITIONS} game)
