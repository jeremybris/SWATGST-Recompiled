# Game Title (original Xbox), statically recompiled

cmake_minimum_required(VERSION 3.25)
project(swat_gst LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# the SDK: sdk/ here, two folders up inside the SDK's templates, a checkout beside this repository, else downloaded
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/sdk/cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../..)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../XboxXBE-Recomp/cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../XboxXBE-Recomp)
else()
    include(FetchContent)
    FetchContent_Declare(xbe_sdk GIT_REPOSITORY https://github.com/TGP482/XboxXBE-Recomp.git GIT_TAG main)
    FetchContent_MakeAvailable(xbe_sdk)
    set(SDK ${xbe_sdk_SOURCE_DIR})
endif()
include(${SDK}/cmake/XbeRecomp.cmake)

file(GLOB XBE_HOST_SOURCES CONFIGURE_DEPENDS src/common/*.cpp)

# partitions as xbe_symbols wrote them into the config; no config yet: tools/symbols.bat writes it
function(config_partitions out config)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/${config})
    set(n 8)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/config/${config})
        file(STRINGS config/${config} line REGEX "^partitions *=")
        string(REGEX MATCH "[0-9]+" n "${line}")
    endif()
    set(${out} ${n} PARENT_SCOPE)
endfunction()

# the disc has two programs that start each other: swat.xbe is the game, default.xbe plays the videos
config_partitions(GAME_PARTITIONS game.toml)
add_xbe_image(SWATGST swat.xbe game.toml ${GAME_PARTITIONS} game)
config_partitions(VIDEO_PARTITIONS videos.toml)
add_xbe_image(SWATGST_Videos default.xbe videos.toml ${VIDEO_PARTITIONS} videos)
