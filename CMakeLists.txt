cmake_minimum_required(VERSION 3.20)
project(MM3RecompVita C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(NESRECOMP_GAME_VERSION "0.2.0" CACHE STRING "Game release version")

set(NESRECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/nesrecomp" CACHE PATH "NESRecomp engine checkout")
option(NESRECOMP_AUTO_FETCH_SUBMODULES "Automatically fetch missing git submodules during configure" ON)

# nesrecomp/ and recomp-ui/ are git submodules (see .gitmodules); the pinned
# commit is the gitlink recorded in this repo. Clone with --recursive, or run
# git submodule update --init --recursive (or python3 tools/fetch_submodules.py).
find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)

get_filename_component(_nesrecomp_root_abs "${NESRECOMP_ROOT}" ABSOLUTE)
get_filename_component(_default_nesrecomp_root "${CMAKE_CURRENT_SOURCE_DIR}/nesrecomp" ABSOLUTE)
if(_nesrecomp_root_abs STREQUAL _default_nesrecomp_root)
    if(NOT EXISTS "${NESRECOMP_ROOT}/tools/verify_usa_rom.py"
       OR NOT EXISTS "${NESRECOMP_ROOT}/runner/cyc/project.cmake"
       OR NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/recomp-ui/recomp_ui.cmake")
        if(NESRECOMP_AUTO_FETCH_SUBMODULES AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/fetch_submodules.py")
            message(STATUS "Missing git submodules detected; running tools/fetch_submodules.py...")
            execute_process(
                COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/fetch_submodules.py"
                RESULT_VARIABLE _fetch_submodules_rc)
            if(NOT _fetch_submodules_rc EQUAL 0)
                message(FATAL_ERROR
                    "Required git submodules (nesrecomp, recomp-ui) are missing and could not be fetched automatically.\n"
                    "GitHub Release source archives (zip/tar.gz) do not include git submodules.\n"
                    "Please clone recursively instead:\n"
                    "  git clone --recursive https://github.com/martinmagic/MM3RecompVita.git\n"
                    "Or inside an existing git clone, run:\n"
                    "  git submodule update --init --recursive")
            endif()
        endif()
    endif()
endif()

if(NOT EXISTS "${NESRECOMP_ROOT}/tools/verify_usa_rom.py"
   OR NOT EXISTS "${NESRECOMP_ROOT}/runner/cyc/project.cmake")
    message(FATAL_ERROR
        "NESRecomp engine submodule was not found at '${NESRECOMP_ROOT}'.\n"
        "GitHub Release source archives (zip/tar.gz) do not include git submodules.\n"
        "Clone recursively with:\n"
        "  git clone --recursive https://github.com/martinmagic/MM3RecompVita.git\n"
        "Or run 'git submodule update --init --recursive' (or 'python3 tools/fetch_submodules.py').")
endif()

# The cycle backend generates its C into the build directory at configure time.
set(NESRECOMP_ROM "" CACHE FILEPATH "ROM image to recompile (not distributed)")
set(NESRECOMP_CYCLE_SEEDS "${CMAKE_CURRENT_SOURCE_DIR}/cyc_seeds.txt" CACHE FILEPATH "Cycle coverage seeds")
set(NESRECOMP_HOST_COMPILER "" CACHE FILEPATH "Optional prebuilt host NESRecomp compiler")
if(NOT EXISTS "${NESRECOMP_ROM}")
    message(FATAL_ERROR "Set NESRECOMP_ROM to the original ROM image for this title")
endif()
set(_proto_assets "${CMAKE_CURRENT_SOURCE_DIR}/mods/preloaded/packages/mm3-usa.character.protoman/1.0.0/assets")
if(EXISTS "${_proto_assets}/protoman.png" AND EXISTS "${_proto_assets}/jump-open.png")
    file(READ "${_proto_assets}/protoman.png" MM3_PROTO_PNG_BYTES HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1,\n" MM3_PROTO_PNG_BYTES "${MM3_PROTO_PNG_BYTES}")
    file(READ "${_proto_assets}/jump-open.png" MM3_PROTO_JUMP_PNG_BYTES HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1,\n" MM3_PROTO_JUMP_PNG_BYTES "${MM3_PROTO_JUMP_PNG_BYTES}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${_proto_assets}/protoman.png" "${_proto_assets}/jump-open.png")
else()
    set(MM3_PROTO_PNG_BYTES "0")
    set(MM3_PROTO_JUMP_PNG_BYTES "0")
endif()
configure_file(mm3_proto_sheet.h.in "${CMAKE_CURRENT_BINARY_DIR}/mm3_proto_sheet.h" @ONLY)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${NESRECOMP_ROOT}/tools/verify_usa_rom.py"
    --rom "${NESRECOMP_ROM}" --crc 603AAA57 --mapper 4 --title "MM3"
    RESULT_VARIABLE _usa_rom_result
    OUTPUT_VARIABLE _usa_rom_stdout
    ERROR_VARIABLE _usa_rom_stderr)
if(_usa_rom_stdout)
    string(STRIP "${_usa_rom_stdout}" _usa_rom_stdout)
    message(STATUS "${_usa_rom_stdout}")
endif()
if(NOT _usa_rom_result EQUAL 0)
    string(STRIP "${_usa_rom_stderr}" _usa_rom_stderr)
    message(FATAL_ERROR "The North American ROM profile is required for this build.\n${_usa_rom_stderr}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${NESRECOMP_ROOT}/tools/verify_usa_rom.py" "${NESRECOMP_ROM}")
include("${NESRECOMP_ROOT}/runner/cyc/project.cmake")
nesrecomp_add_cycle_game(MM3RecompVita
    ROM "${NESRECOMP_ROM}"
    GAME_CONFIG "${CMAKE_CURRENT_SOURCE_DIR}/game.toml"
    RECOMPILER "${NESRECOMP_HOST_COMPILER}"
    SEED_FILE "${NESRECOMP_CYCLE_SEEDS}"
    GAME_ID "mm3-usa"
    PLAYERS 2
    HOST_EXTRAS "${CMAKE_CURRENT_SOURCE_DIR}/cycle_extras.c" "${CMAKE_CURRENT_SOURCE_DIR}/mm3_widescreen.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/mm3_mods.c" "${CMAKE_CURRENT_SOURCE_DIR}/mm3_proto.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/mm3_charge.c" "${CMAKE_CURRENT_SOURCE_DIR}/mm3_coop.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/mm3_coop_menu.c" "${CMAKE_CURRENT_SOURCE_DIR}/mm3_world.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/mm3_net.c"
    WIDESCREEN)
# Shared content modules (optional character atlas and MM4 backports).
include("${NESRECOMP_ROOT}/content/megaman/megaman.cmake")
nesrecomp_megaman_content(MM3RecompVita PROTOMAN_ATLAS MM4_BACKPORTS)
target_include_directories(MM3RecompVita PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${NESRECOMP_ROOT}/runner/src")
# Online co-op: this title opts in to the engine's netplay (disabled by default on PS Vita).
option(NESRECOMP_VITA_NETPLAY "Enable experimental online netplay on PS Vita" OFF)
option(NESRECOMP_VITA_BUNDLE_ROM "Bundle NESRECOMP_ROM as app0:/rom.nes in the Vita VPK (personal builds only)" OFF)
if(NOT VITA OR NESRECOMP_VITA_NETPLAY)
    nesrecomp_enable_recomp_net(MM3RecompVita)
endif()
add_custom_command(TARGET MM3RecompVita POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/mods/preloaded" "$<TARGET_FILE_DIR:MM3RecompVita>/mods")

if(VITA)
    target_compile_definitions(MM3RecompVita PRIVATE CYC_VITA_DATA_DIR="ux0:/data/MM3RecompVita")
    target_link_options(MM3RecompVita PRIVATE -Wl,--gc-sections)
    include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

    set(_vita_livearea_dir "${CMAKE_CURRENT_BINARY_DIR}/vita_livearea")
    set(_vita_fonts_dir "${CMAKE_CURRENT_SOURCE_DIR}/recomp-ui/assets/common/fonts")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_vita_livearea.py"
                --font-bold "${_vita_fonts_dir}/LatoLatin-Bold.ttf"
                --font-regular "${_vita_fonts_dir}/LatoLatin-Regular.ttf"
                --out "${_vita_livearea_dir}"
        RESULT_VARIABLE _vita_art_rc)
    if(NOT _vita_art_rc EQUAL 0)
        message(FATAL_ERROR "Failed to generate PS Vita LiveArea assets")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_vita_livearea.py")

    set(_vita_vpk_files
        FILE "${_vita_livearea_dir}/sce_sys/icon0.png" sce_sys/icon0.png
        FILE "${_vita_livearea_dir}/sce_sys/livearea/contents/bg.png" sce_sys/livearea/contents/bg.png
        FILE "${_vita_livearea_dir}/sce_sys/livearea/contents/startup.png" sce_sys/livearea/contents/startup.png
        FILE "${CMAKE_CURRENT_SOURCE_DIR}/vita/sce_sys/livearea/contents/template.xml" sce_sys/livearea/contents/template.xml
    )

    # Bundle Lato + NotoSansSymbols2 (PlayStation button glyphs) into app0:/assets/fonts/.
    foreach(_font LatoLatin-Regular.ttf LatoLatin-Bold.ttf NotoSansSymbols2-Regular.ttf)
        if(EXISTS "${_vita_fonts_dir}/${_font}")
            list(APPEND _vita_vpk_files FILE "${_vita_fonts_dir}/${_font}" "assets/fonts/${_font}")
        endif()
    endforeach()

    # Bundle all preloaded mod packages into app0:/mods/.
    file(GLOB_RECURSE _vita_preloaded_mods RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/mods/preloaded"
        "${CMAKE_CURRENT_SOURCE_DIR}/mods/preloaded/*")
    foreach(_rel IN LISTS _vita_preloaded_mods)
        list(APPEND _vita_vpk_files FILE "${CMAKE_CURRENT_SOURCE_DIR}/mods/preloaded/${_rel}" "mods/${_rel}")
    endforeach()

    # Bundle engine-generated Widescreen and Replay manifests into app0:/mods/.
    list(APPEND _vita_vpk_files
        FILE "${CMAKE_CURRENT_BINARY_DIR}/mods/packages/nesrecomp.widescreen/1.0.0/manifest.toml"
             "mods/packages/nesrecomp.widescreen/1.0.0/manifest.toml"
        FILE "${CMAKE_CURRENT_BINARY_DIR}/mods/packages/nesrecomp.developer.replay/1.0.0/manifest.toml"
             "mods/packages/nesrecomp.developer.replay/1.0.0/manifest.toml"
    )

    if(NESRECOMP_VITA_BUNDLE_ROM)
        list(APPEND _vita_vpk_files FILE "${NESRECOMP_ROM}" "rom.nes")
    endif()

    vita_create_self(eboot.bin MM3RecompVita STRIPPED)
    vita_create_vpk(MM3RecompVita.vpk "MM3R00001" eboot.bin
        VERSION "01.00"
        NAME "MM3 Recomp"
        ${_vita_vpk_files}
    )
endif()
