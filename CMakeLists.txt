cmake_minimum_required(VERSION 3.16)
project(ZoolRecomp C CXX RC)

# Zool (Amiga, Gremlin 1992) - port nativo per ricompilazione statica.
#
# Catena di lavoro:
#   1. i floppy originali in Dischi_Originali/*.ipf
#   2. python tools/zool_disco.py Dischi_Originali build/dischi   (tracce decodificate)
#   3. python game/prepara_immagine.py                            (build/zool_mem.bin)
#   4. cmake -S . -B build/cmake -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
#   5. cmake --build build/cmake
#
# Il formato 4:3 / 16:9 si sceglie nel menu, anche mentre si gioca (game/zool_spec.c).
# Il C generato non si modifica a mano.

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

set(ZOOL_SDL2_DIR "$ENV{SDL2_DIR}" CACHE PATH
    "Pacchetto di sviluppo SDL2 (include/ e lib/x64/)")
option(ZOOL_LAUNCHER "Launcher recomp-ui all'avvio" ON)
set(ZOOL_IMAGE "${CMAKE_SOURCE_DIR}/build/zool_mem.bin" CACHE FILEPATH
    "Immagine di memoria preparata da game/prepara_immagine.py")

# --- ricompilatore ----------------------------------------------------------
add_subdirectory(amigarecomp/recompiler)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

# Il codice che manca lo esegue l'interprete Musashi, che lo aggiunge a
# game/funzioni_scoperte.toml per la build dopo (game/zool_musashi.c).
set(MUSASHI_DIR "${CMAKE_SOURCE_DIR}/external/musashi")
add_executable(m68kmake "${MUSASHI_DIR}/m68kmake.c")
set(MUSASHI_GEN "${CMAKE_BINARY_DIR}/musashi")
add_custom_command(
    OUTPUT "${MUSASHI_GEN}/m68kops.c" "${MUSASHI_GEN}/m68kops.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${MUSASHI_GEN}"
    COMMAND m68kmake "${MUSASHI_GEN}" "${MUSASHI_DIR}/m68k_in.c"
    DEPENDS m68kmake "${MUSASHI_DIR}/m68k_in.c"
    COMMENT "Musashi: m68kops.c"
    VERBATIM)
set(INTERPRETE_SOURCES game/zool_musashi.c "${MUSASHI_DIR}/m68kcpu.c" "${MUSASHI_GEN}/m68kops.c"
                       "${MUSASHI_DIR}/softfloat/softfloat.c")

# Un eseguibile: nome, immagine, cartella del C generato, nome del file immagine accanto
# all'eseguibile
function(zool_eseguibile NOME IMMAGINE GEN_DIR FILE_IMMAGINE)
    set(GEN_FILES "${GEN_DIR}/zool_decls.h" "${GEN_DIR}/zool_dispatch.c"
                  "${GEN_DIR}/zool_layout.c" "${GEN_DIR}/zool_cycles.c")
    # N. di "part" da tenere allineato a GENESIS_SPLIT_PART_COUNT del ricompilatore
    foreach(i RANGE 0 31)
        if(i LESS 10)
            set(i "0${i}")
        endif()
        list(APPEND GEN_FILES "${GEN_DIR}/zool_part${i}.c")
    endforeach()
    # percorsi relativi per il ricompilatore (gli eseguibili C su Windows e i caratteri non ASCII)
    file(RELATIVE_PATH IMMAGINE_REL "${CMAKE_SOURCE_DIR}/game" "${IMMAGINE}")
    file(RELATIVE_PATH GEN_DIR_REL "${CMAKE_SOURCE_DIR}/game" "${GEN_DIR}")
    add_custom_command(
        OUTPUT ${GEN_FILES}
        COMMAND AmigaRecomp "${IMMAGINE_REL}" --game game.toml --output-dir "${GEN_DIR_REL}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/game"
        DEPENDS AmigaRecomp "${IMMAGINE}" "${CMAKE_SOURCE_DIR}/game/game.toml"
                "${CMAKE_SOURCE_DIR}/game/funzioni_scoperte.toml"
        COMMENT "AmigaRecomp: 68000 -> C (${NOME})"
        VERBATIM)
    add_custom_command(
        OUTPUT "${GEN_DIR}/immagine_crc.h"
        COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/crc_immagine.py"
                "${IMMAGINE}" "${GEN_DIR}/immagine_crc.h"
        DEPENDS "${IMMAGINE}" "${CMAKE_SOURCE_DIR}/tools/crc_immagine.py"
        COMMENT "CRC dell'immagine (${NOME})"
        VERBATIM)
    list(APPEND GEN_FILES "${GEN_DIR}/immagine_crc.h")

    add_executable(${NOME}
        amigarecomp/runner/amiga_glue.c
        amigarecomp/runner/amiga_hw.c
        amigarecomp/runner/amiga_cia.c
        amigarecomp/runner/amiga_debug.c
        amigarecomp/runner/amiga_crash.c
        amigarecomp/runner/amiga_paula.c
        amigarecomp/runner/amiga_video_gl.c
        amigarecomp/runner/amiga_ingressi.c
        amigarecomp/runner/amiga_console.c
        amigarecomp/runner/amiga_menu.c
        amigarecomp/runner/amiga_stato.c
        game/zool.rc
        game/zool_spec.c
        game/zool_debug.c
        game/zool_kit.c
        game/zool_dischi.c
        game/zool_trucchi.c
        game/zool_scritta.c
        game/zool_musica.c
        ${GEN_FILES}
        ${INTERPRETE_SOURCES})
    target_compile_definitions(${NOME} PRIVATE "AMIGA_IMMAGINE_FILE=\"${FILE_IMMAGINE}\"")
    target_include_directories(${NOME} PRIVATE
        "${MUSASHI_DIR}"
        "${MUSASHI_GEN}"
        amigarecomp/runner
        amigarecomp/runner/include
        game
        "${GEN_DIR}"
        "${CMAKE_SOURCE_DIR}/build"
        external/recomp-ui/src
        "${ZOOL_SDL2_DIR}/include")
    target_link_directories(${NOME} PRIVATE "${ZOOL_SDL2_DIR}/lib/x64")
    target_link_libraries(${NOME} PRIVATE SDL2 opengl32)
    if(MINGW OR CMAKE_C_COMPILER_ID STREQUAL "Clang")
        target_link_options(${NOME} PRIVATE -static-libstdc++ -static-libgcc
                            "-Wl,-Bstatic" -lc++ -lunwind "-Wl,-Bdynamic"
                            $<$<CONFIG:Release>:-s>)
    endif()
    # il gioco deve girare in tempo reale anche nelle build di sviluppo
    set_source_files_properties(${GEN_FILES} PROPERTIES COMPILE_OPTIONS "-w;-O1")
    add_custom_command(TARGET ${NOME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${ZOOL_SDL2_DIR}/lib/x64/SDL2.dll" "$<TARGET_FILE_DIR:${NOME}>")
    # l'eseguibile carica l'immagine che gli sta accanto
    add_custom_target(${NOME}_immagine ALL
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${IMMAGINE}" "$<TARGET_FILE_DIR:${NOME}>/${FILE_IMMAGINE}"
        DEPENDS ${NOME}
        COMMENT "immagine della memoria accanto all'eseguibile (${NOME})")
endfunction()

set_source_files_properties(amigarecomp/runner/amiga_hw.c amigarecomp/runner/amiga_glue.c
    PROPERTIES COMPILE_OPTIONS "-O2")
zool_eseguibile(ZoolRecomp "${ZOOL_IMAGE}" "${CMAKE_BINARY_DIR}/generated" "zool_mem.bin")

# Il launcher recomp-ui (sottomodulo external/recomp-ui, ramo amiga): scelta dei dischi,
# formato 4:3/16:9, comandi, video e audio.  game/zool_profilo.h prende il posto di
# consoles/amiga/amiga_profile.h del sottomodulo (le azioni e i dischi di Zool).
if(ZOOL_LAUNCHER)
    set(RECOMP_UI_SDL3 OFF CACHE BOOL "" FORCE)
    if(NOT DEFINED RECOMP_UI_ENABLE_MODS)
        set(RECOMP_UI_ENABLE_MODS ON CACHE BOOL "" FORCE)
    endif()
    include("${CMAKE_SOURCE_DIR}/external/recomp-ui/recomp_ui.cmake")
    recomp_target_launcher_ui(ZoolRecomp CONSOLE amiga)
    target_include_directories(ZoolRecomp PRIVATE "${CMAKE_SOURCE_DIR}/external/recomp-ui/src")
    get_target_property(ZOOL_SORGENTI ZoolRecomp SOURCES)
    foreach(f ${ZOOL_SORGENTI})
        if(f MATCHES "(launcher_model\.c|launcher_binds\.c|launcher_imgui\.cpp|amiga_glue\.c)$")
            set_property(SOURCE "${f}" APPEND PROPERTY COMPILE_OPTIONS
                         -include "${CMAKE_SOURCE_DIR}/game/zool_profilo.h")
        endif()
    endforeach()
endif()
