cmake_minimum_required(VERSION 3.16)
project(ThemeHospi9 C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

if(CMAKE_SYSTEM_NAME MATCHES "Retro")
    set(THEMEHOSPI9_MACOS9 ON)
    set(AURA_MACOS9 ON)
    set(AURA_UA_KIND 0)
else()
    set(THEMEHOSPI9_MACOS9 OFF)
    set(AURA_MACOS9 OFF)
    set(AURA_UA_KIND 2)
endif()

# Aura HTTPS/TLS engine (from mac9tube) for GitHub Releases updater & version picker
file(GLOB AURA_ENGINE_SOURCES CONFIGURE_DEPENDS
    src/core/*.c
    src/url/*.c
    src/codec/*.c
    src/net/*.c
)
add_library(aura_engine STATIC ${AURA_ENGINE_SOURCES})
target_include_directories(aura_engine PUBLIC src)
target_compile_definitions(aura_engine PUBLIC AU_UA_KIND=${AURA_UA_KIND})
set_property(SOURCE ${AURA_ENGINE_SOURCES} APPEND PROPERTY COMPILE_DEFINITIONS AU_HEAP_ZONE=1)
include(third_party/mbedtls.cmake)

set(LUA_SOURCES
    vendor/lua/lapi.c
    vendor/lua/lauxlib.c
    vendor/lua/lbaselib.c
    vendor/lua/lcode.c
    vendor/lua/ldblib.c
    vendor/lua/ldebug.c
    vendor/lua/ldo.c
    vendor/lua/ldump.c
    vendor/lua/lfunc.c
    vendor/lua/lgc.c
    vendor/lua/linit.c
    vendor/lua/liolib.c
    vendor/lua/llex.c
    vendor/lua/lmathlib.c
    vendor/lua/lmem.c
    vendor/lua/loadlib.c
    vendor/lua/lobject.c
    vendor/lua/lopcodes.c
    vendor/lua/loslib.c
    vendor/lua/lparser.c
    vendor/lua/lstate.c
    vendor/lua/lstring.c
    vendor/lua/lstrlib.c
    vendor/lua/ltable.c
    vendor/lua/ltablib.c
    vendor/lua/ltm.c
    vendor/lua/lundump.c
    vendor/lua/lvm.c
    vendor/lua/lzio.c
)

set(SMACKER_SOURCES
    vendor/libsmacker/smacker.c
)

set(CORSIXTH_CORE_SOURCES
    CorsixTH/Src/bootstrap.cpp
    CorsixTH/Src/iso_fs.cpp
    CorsixTH/Src/main.cpp
    CorsixTH/Src/persist_lua.cpp
    CorsixTH/Src/random.c
    CorsixTH/Src/rnc.cpp
    CorsixTH/Src/run_length_encoder.cpp
    CorsixTH/Src/th.cpp
    CorsixTH/Src/th_gfx.cpp
    CorsixTH/Src/th_gfx_font.cpp
    CorsixTH/Src/th_lua.cpp
    CorsixTH/Src/th_lua_anims.cpp
    CorsixTH/Src/th_lua_gfx.cpp
    CorsixTH/Src/th_lua_map.cpp
    CorsixTH/Src/th_lua_movie.cpp
    CorsixTH/Src/th_lua_sound.cpp
    CorsixTH/Src/th_lua_strings.cpp
    CorsixTH/Src/th_lua_ui.cpp
    CorsixTH/Src/th_map.cpp
    CorsixTH/Src/th_map_overlays.cpp
    CorsixTH/Src/th_pathfind.cpp
    CorsixTH/Src/xmi2mid.cpp
    LPEG/lpeg.c
)

if(THEMEHOSPI9_MACOS9)
    file(STRINGS ${CMAKE_SOURCE_DIR}/src/macos9/version.h th9_ver_line REGEX "^#define THEMEHOSPI9_VERSION ")
    string(REGEX REPLACE "^#define THEMEHOSPI9_VERSION \"([^\"]*)\".*$" "\\1" TH9_VERSION "${th9_ver_line}")
    if(NOT TH9_VERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)$")
        message(FATAL_ERROR "THEMEHOSPI9_VERSION \"${TH9_VERSION}\" is not MAJOR.MINOR.FIX")
    endif()
    set(TH9_VERS_MAJOR ${CMAKE_MATCH_1})
    set(th9_minor ${CMAKE_MATCH_2})
    set(th9_fix ${CMAKE_MATCH_3})
    if(th9_minor GREATER 9)
        set(th9_minor 9)
        set(th9_fix 9)
    elseif(th9_fix GREATER 9)
        set(th9_fix 9)
    endif()
    set(TH9_VERS_MINOR ${th9_minor}${th9_fix})
    if(TH9_VERS_MAJOR LESS 10)
        set(TH9_VERS_MAJOR 0${TH9_VERS_MAJOR})
    endif()
    if(TH9_VERSION MATCHES "^0\\.")
        set(TH9_VERS_STAGE development)
    else()
        set(TH9_VERS_STAGE release)
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/macos9/version.h)
    configure_file(src/macos9/themehospi9_vers.r.in ${CMAKE_CURRENT_BINARY_DIR}/themehospi9_vers.r @ONLY)

    set(MAC9_SOURCES
        src/macos9/mac9_sys.cpp
        src/macos9/mac9_audio.c
        src/macos9/mac9_lfs.c
        src/macos9/mac9_main.cpp
        src/macos9/mac9_sdl_core.cpp
        src/macos9/mac9_net_glue.c
        src/macos9/updater_parse.c
        src/macos9/updater_mac.c
        src/macos9/th_gfx_mac9.cpp
        src/macos9/th_movie_smk.cpp
        src/macos9/th_sound_mac9.cpp
        src/platform/macos9/net_ot.c
        src/platform/macos9/entropy.c
        src/platform/macos9/clock_mac.c
    )

    add_application(ThemeHospi9
        ${LUA_SOURCES}
        ${SMACKER_SOURCES}
        ${CORSIXTH_CORE_SOURCES}
        ${MAC9_SOURCES}
        src/macos9/themehospi9.r
        ${CMAKE_CURRENT_BINARY_DIR}/themehospi9_vers.r
        CREATOR TH9P
    )
    set_source_files_properties(${CMAKE_SOURCE_DIR}/src/macos9/mac9_net_glue.c PROPERTIES
        OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/assets/aura-roots.bin)
    target_include_directories(ThemeHospi9 PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/CorsixTH/Src
        ${CMAKE_SOURCE_DIR}/src/macos9
        ${CMAKE_SOURCE_DIR}/vendor/lua
        ${CMAKE_SOURCE_DIR}/vendor/libsmacker
        ${CMAKE_SOURCE_DIR}/LFS
        ${CMAKE_SOURCE_DIR}/LPEG
    )
    target_compile_options(ThemeHospi9 PRIVATE
        -O2 -Wall
        -Wno-unused-parameter -Wno-unused-variable -Wno-sign-compare
        -Wno-missing-field-initializers -Wno-unused-but-set-variable
    )
    target_compile_definitions(ThemeHospi9 PRIVATE
        CORSIX_TH_MACOS9=1
        CORSIX_TH_USE_MAC9_RENDERER=1
        CORSIX_TH_USE_LIBSMACKER=1
        AU_HEAP_ZONE=1
    )
    target_link_libraries(ThemeHospi9
        aura_engine
        AppearanceLib
        OpenTransportLib
        OpenTptInternetLib
        m
    )

    add_application(ThemeHospi9SEA
        installer/sea.c
        installer/sea_archive.c
        installer/inflate.c
        installer/sea.r
        ${CMAKE_CURRENT_BINARY_DIR}/themehospi9_vers.r
        CREATOR TH9X
    )
    target_include_directories(ThemeHospi9SEA PRIVATE ${CMAKE_SOURCE_DIR}/installer)
    target_compile_options(ThemeHospi9SEA PRIVATE -O2 -Wall -Wno-unused-parameter)
else()
    add_executable(test_themehospi9
        tests/test_themehospi9.cpp
        ${LUA_SOURCES}
        ${SMACKER_SOURCES}
        CorsixTH/Src/rnc.cpp
        CorsixTH/Src/th.cpp
        CorsixTH/Src/xmi2mid.cpp
        LPEG/lpeg.c
        src/macos9/updater_parse.c
        installer/sea_archive.c
        installer/inflate.c
    )
    target_include_directories(test_themehospi9 PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/CorsixTH/Src
        ${CMAKE_SOURCE_DIR}/src/macos9
        ${CMAKE_SOURCE_DIR}/vendor/lua
        ${CMAKE_SOURCE_DIR}/vendor/libsmacker
        ${CMAKE_SOURCE_DIR}/installer
    )
    target_compile_options(test_themehospi9 PRIVATE -Wall -Wno-unused-parameter -Wno-sign-compare)
    target_link_libraries(test_themehospi9 aura_engine m)
endif()
