cmake_minimum_required(VERSION 3.16)
project(ZoolRecomp C CXX RC)

# Zool (Amiga, Gremlin 1992) - port nativo per ricompilazione statica.
#
# Catena di lavoro:
#   1. i dischi originali in originals/<uscita>/ (IPF di ECS e AGA, .cue dei CD32)
#   2. python tools/zool_disco.py "originals/Zool (1992)(Gremlin)[0893]" build/dischi       (tracce AGA)
#      python tools/zool_disco.py "originals/...[2426]" build/dischi_ecs                     (tracce ECS)
#   3. python game/prepara_immagine.py  e  --ecs                (build/zool_mem.bin, build/ecs_mem.bin)
#   4. cmake -S . -B build/cmake -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
#   5. cmake --build build/cmake
#
# Il formato 4:3 / 16:9 si sceglie nel menu, anche mentre si gioca (game/zool_spec.c).
# Il C generato non si modifica a mano.

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

set(ZOOL_SDL2_DIR "$ENV{SDL2_DIR}" CACHE PATH
    "SDL2 development package (include/ and lib/x64/): -DZOOL_SDL2_DIR=... or the SDL2_DIR environment variable")
if(NOT ZOOL_SDL2_DIR)
    message(FATAL_ERROR "Set ZOOL_SDL2_DIR (or SDL2_DIR) to the SDL2 development package (SDL2-devel-2.x-mingw or -VC)")
endif()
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

# --- il C generato, una libreria per versione del gioco ------------------------
# Ogni versione (AGA dai floppy IPF, ECS dagli ADF, CD32) ha la sua immagine, il suo game_<v>.toml
# e i suoi immediati automodificanti (game/immediati_<v>.txt).  Il C generato va in una libreria
# con tutti i simboli rinominati <v>_... (tools/rinomina_simboli.cmake): le versioni convivono
# nello stesso eseguibile e il runner sceglie quella del disco (amigarecomp/runner/amiga_codice.h).
find_program(ZOOL_NM llvm-nm REQUIRED)
find_program(ZOOL_OBJCOPY llvm-objcopy REQUIRED)
set(ZOOL_INCLUDE_GIOCO
    "${MUSASHI_DIR}" "${MUSASHI_GEN}"
    "${CMAKE_SOURCE_DIR}/amigarecomp/runner" "${CMAKE_SOURCE_DIR}/amigarecomp/runner/include"
    "${CMAKE_SOURCE_DIR}/game" "${CMAKE_SOURCE_DIR}/build")

function(zool_codice V IMMAGINE TOML IMMEDIATI SCOPERTE)
    set(GEN_DIR "${CMAKE_BINARY_DIR}/generato_${V}")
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
        COMMAND ${CMAKE_COMMAND} -E make_directory "${GEN_DIR}"
        COMMAND ${CMAKE_COMMAND} -E env "AMIGARECOMP_IMMEDIATI=${CMAKE_SOURCE_DIR}/game/${IMMEDIATI}"
                $<TARGET_FILE:AmigaRecomp> "${IMMAGINE_REL}" --game "${TOML}" --output-dir "${GEN_DIR_REL}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/game"
        DEPENDS AmigaRecomp "${IMMAGINE}" "${CMAKE_SOURCE_DIR}/game/${TOML}"
                "${CMAKE_SOURCE_DIR}/game/${IMMEDIATI}" "${CMAKE_SOURCE_DIR}/game/${SCOPERTE}"
        COMMENT "AmigaRecomp: 68000 -> C (${V})"
        VERBATIM)
    add_custom_command(
        OUTPUT "${GEN_DIR}/immagine_crc.h"
        COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/crc_immagine.py"
                "${IMMAGINE}" "${GEN_DIR}/immagine_crc.h"
        DEPENDS "${IMMAGINE}" "${CMAKE_SOURCE_DIR}/tools/crc_immagine.py"
        COMMENT "CRC dell'immagine (${V})"
        VERBATIM)

    add_library(codice_${V} STATIC ${GEN_FILES} "${GEN_DIR}/immagine_crc.h"
                amigarecomp/runner/amiga_codice_versione.c)
    target_compile_definitions(codice_${V} PRIVATE "AMIGA_CODICE_NOME=\"${V}\"")
    target_include_directories(codice_${V} PRIVATE ${ZOOL_INCLUDE_GIOCO} "${GEN_DIR}")
    # il gioco deve girare in tempo reale anche nelle build di sviluppo
    set_source_files_properties(${GEN_FILES} PROPERTIES COMPILE_OPTIONS "-w;-O1")

    set(USCITA "${CMAKE_BINARY_DIR}/libcodice_${V}_rinominata.a")
    add_custom_command(
        OUTPUT "${USCITA}"
        COMMAND ${CMAKE_COMMAND} "-DNM=${ZOOL_NM}" "-DOBJCOPY=${ZOOL_OBJCOPY}"
                "-DENTRATA=$<TARGET_FILE:codice_${V}>" "-DUSCITA=${USCITA}" "-DPREFISSO=${V}_"
                -P "${CMAKE_SOURCE_DIR}/tools/rinomina_simboli.cmake"
        DEPENDS codice_${V} "${CMAKE_SOURCE_DIR}/tools/rinomina_simboli.cmake"
        COMMENT "simboli della versione ${V} con il prefisso ${V}_"
        VERBATIM)
    add_custom_target(codice_${V}_rinominato DEPENDS "${USCITA}")
    set_property(GLOBAL APPEND PROPERTY ZOOL_VERSIONI ${V})
endfunction()

zool_codice(aga "${ZOOL_IMAGE}" game.toml immediati_aga.txt funzioni_scoperte.toml)

# La versione ECS (SPS 2426, "Award Winners Gold Edition"): l'immagine la fa game/prepara_immagine.py --ecs dalle
# tracce di tools/zool_disco.py (build/dischi_ecs), come l'AGA.  Senza l'immagine la versione non c'e'.
set(ZOOL_ECS_IMAGE "${CMAKE_SOURCE_DIR}/build/ecs_mem.bin" CACHE FILEPATH
    "Immagine di memoria ECS (game/prepara_immagine.py --ecs)")
if(EXISTS "${ZOOL_ECS_IMAGE}")
    zool_codice(ecs "${ZOOL_ECS_IMAGE}" game_ecs.toml immediati_ecs.txt funzioni_scoperte_ecs.toml)
else()
    message(STATUS "Senza ${ZOOL_ECS_IMAGE}: niente versione ECS")
endif()

# La versione CD32 (il .cue del CD europeo e le sue tracce): l'immagine la fa tools/cd32_immagine dalla
# traccia dati (game/zool_cd32_disco.c).  Senza il CD la versione non c'e'.
set(ZOOL_CD32_CUE "${CMAKE_SOURCE_DIR}/originals/Zool - Ninja of the Nth Dimension (Europe)/Zool - Ninja of the Nth Dimension (Europe).cue" CACHE FILEPATH
    "Il .cue della versione CD32")
if(EXISTS "${ZOOL_CD32_CUE}")
    add_executable(cd32_immagine tools/cd32_immagine.c game/zool_cd32_disco.c)
    target_compile_options(cd32_immagine PRIVATE -w)
    set(ZOOL_CD32_IMAGE "${CMAKE_SOURCE_DIR}/build/cd32_mem.bin")
    add_custom_command(
        OUTPUT "${ZOOL_CD32_IMAGE}"
        COMMAND cd32_immagine "${ZOOL_CD32_CUE}" "${ZOOL_CD32_IMAGE}"
        DEPENDS cd32_immagine "${ZOOL_CD32_CUE}"
        COMMENT "immagine CD32 dal CD"
        VERBATIM)
    zool_codice(cd32 "${ZOOL_CD32_IMAGE}" game_cd32.toml immediati_cd32.txt funzioni_scoperte_cd32.toml)
else()
    message(STATUS "Senza ${ZOOL_CD32_CUE}: niente versione CD32")
endif()

# La versione CD32 americana (NTSC): come quella europea, dal suo .cue (un solo .bin con tutte le tracce).
set(ZOOL_CD32US_CUE "${CMAKE_SOURCE_DIR}/originals/Zool - Ninja of the Nth Dimension (USA)/Zool - Ninja of the Nth Dimension (USA).cue" CACHE FILEPATH
    "Il .cue della versione CD32 americana")
if(EXISTS "${ZOOL_CD32US_CUE}" AND TARGET cd32_immagine)
    set(ZOOL_CD32US_IMAGE "${CMAKE_SOURCE_DIR}/build/cd32us_mem.bin")
    add_custom_command(
        OUTPUT "${ZOOL_CD32US_IMAGE}"
        COMMAND cd32_immagine "${ZOOL_CD32US_CUE}" "${ZOOL_CD32US_IMAGE}"
        DEPENDS cd32_immagine "${ZOOL_CD32US_CUE}"
        COMMENT "immagine CD32 NTSC dal CD"
        VERBATIM)
    zool_codice(cd32us "${ZOOL_CD32US_IMAGE}" game_cd32us.toml immediati_cd32us.txt funzioni_scoperte_cd32us.toml)
else()
    message(STATUS "Senza ${ZOOL_CD32US_CUE}: niente versione CD32 NTSC")
endif()

# l'elenco delle versioni compilate, per il runner
get_property(ZOOL_VERSIONI GLOBAL PROPERTY ZOOL_VERSIONI)
set(CODICI_C "/* generato da CMakeLists.txt: le versioni del gioco in questo eseguibile */\n#include \"amiga_codice.h\"\n")
set(CODICI_ELENCO "")
foreach(v ${ZOOL_VERSIONI})
    string(APPEND CODICI_C "extern const amiga_codice_t ${v}_amiga_codice;\n")
    string(APPEND CODICI_ELENCO "&${v}_amiga_codice, ")
endforeach()
string(APPEND CODICI_C "const amiga_codice_t *const g_amiga_codici[] = { ${CODICI_ELENCO}0 };\n")
file(WRITE "${CMAKE_BINARY_DIR}/codici_versioni.c.nuovo" "${CODICI_C}")
configure_file("${CMAKE_BINARY_DIR}/codici_versioni.c.nuovo" "${CMAKE_BINARY_DIR}/codici_versioni.c" COPYONLY)

add_executable(ZoolRecomp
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
    amigarecomp/runner/amiga_codice.c
    "${CMAKE_BINARY_DIR}/codici_versioni.c"
    game/zool.rc
    game/zool_spec.c
    game/zool_zoom.c
    game/zool_cielo.c
    game/zool_debug.c
    game/zool_kit.c
    game/zool_dischi.c
    game/zool_ecs.c
    game/zool_indirizzi.c
    game/zool_cd32.c
    game/zool_cd32_disco.c
    game/zool_trucchi.c
    game/zool_scritta.c
    game/zool_musica.c
    ${INTERPRETE_SOURCES})
target_include_directories(ZoolRecomp PRIVATE ${ZOOL_INCLUDE_GIOCO}
    external/recomp-ui/src "${ZOOL_SDL2_DIR}/include")
target_link_directories(ZoolRecomp PRIVATE "${ZOOL_SDL2_DIR}/lib/x64")
foreach(v ${ZOOL_VERSIONI})
    add_dependencies(ZoolRecomp codice_${v}_rinominato)
    target_link_libraries(ZoolRecomp PRIVATE "${CMAKE_BINARY_DIR}/libcodice_${v}_rinominata.a")
endforeach()
target_link_libraries(ZoolRecomp PRIVATE SDL2 opengl32)
if(MINGW OR CMAKE_C_COMPILER_ID STREQUAL "Clang")
    target_link_options(ZoolRecomp PRIVATE -static-libstdc++ -static-libgcc
                        "-Wl,-Bstatic" -lc++ -lunwind "-Wl,-Bdynamic"
                        $<$<CONFIG:Release>:-s>)
endif()
add_custom_command(TARGET ZoolRecomp POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ZOOL_SDL2_DIR}/lib/x64/SDL2.dll" "$<TARGET_FILE_DIR:ZoolRecomp>")
# le prove partono anche da un'immagine gia' pronta accanto all'eseguibile (zool_mem.bin: AGA)
add_custom_target(ZoolRecomp_immagine ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ZOOL_IMAGE}" "$<TARGET_FILE_DIR:ZoolRecomp>/zool_mem.bin"
    DEPENDS ZoolRecomp
    COMMENT "immagine della memoria accanto all'eseguibile")

set_source_files_properties(amigarecomp/runner/amiga_hw.c amigarecomp/runner/amiga_glue.c
    PROPERTIES COMPILE_OPTIONS "-O2")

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
