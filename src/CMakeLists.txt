# ppsspp-pogue: the program in this folder around PPSSPP's core and pogue-overlay (POGUE_OVERLAY). PPSSPP's own CMakeLists.txt adds
# this folder (HOST) in place of its own program; scripts/build.sh gives the folders.
cmake_minimum_required(VERSION 3.22)
project(ppsspp-pogue C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)
find_package(SDL3 REQUIRED CONFIG)

# ---- the menu and the title bar
set(POGUE_OVERLAY_DEMO OFF)
add_subdirectory(${POGUE_OVERLAY} pogue-overlay)

# ---- the files PPSSPP reads, put into the program: a name for each under its folder
set(assets compat.ini knownfuncs.ini)
foreach(language en_US ja_JP fr_FR es_ES de_DE it_IT nl_NL pt_PT ru_RU ko_KR zh_TW zh_CN pt_BR pl_PL uk_UA tr_TR id_ID)
  list(APPEND assets lang/${language}.ini)
endforeach()
file(GLOB own RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/assets CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/assets/font/*.pgf ${CMAKE_CURRENT_SOURCE_DIR}/assets/ppge_atlas.*
  ${CMAKE_CURRENT_SOURCE_DIR}/assets/lang/*.ini)
set(files)
set(text "    .section .rodata\n")
set(table "    .section .data.rel.ro, \"aw\"\n    .balign 8\n    .globl pogue_assets\npogue_assets:\n")
set(number 0)
foreach(asset ${assets} ${own})
  set(file ${CMAKE_SOURCE_DIR}/assets/${asset})
  if(asset IN_LIST own)
    set(file ${CMAKE_CURRENT_SOURCE_DIR}/assets/${asset})
  endif()
  string(REGEX REPLACE "^font/" "flash0/font/" asset ${asset})
  list(APPEND files ${file})
  string(APPEND text "name${number}: .asciz \"${asset}\"\n    .balign 16\nfile${number}: .incbin \"${file}\"\nend${number}:\n")
  string(APPEND table "    .quad name${number}, file${number}, end${number}\n")
  math(EXPR number "${number} + 1")
endforeach()
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/assets.S.new "${text}${table}    .quad 0, 0, 0\n    .section .note.GNU-stack, \"\", %progbits\n")
file(COPY_FILE ${CMAKE_CURRENT_BINARY_DIR}/assets.S.new ${CMAKE_CURRENT_BINARY_DIR}/assets.S ONLY_IF_DIFFERENT)
set_property(SOURCE ${CMAKE_CURRENT_BINARY_DIR}/assets.S PROPERTY OBJECT_DEPENDS "${files}")

# ---- the program
add_executable(ppsspp-pogue main.cpp assets.cpp audio.cpp content.cpp core.cpp crash.cpp game.cpp games.cpp graphics.cpp input.cpp mesh.cpp net.cpp peers.c saves.cpp
  script.cpp settings.cpp states.cpp system.cpp text.cpp video.cpp watch.cpp names.c ${CMAKE_CURRENT_BINARY_DIR}/assets.S ${POGUE_OVERLAY}/examples/pogue_overlay_gl.c)
set_property(SOURCE peers.c PROPERTY COMPILE_DEFINITIONS _GNU_SOURCE)
set_source_files_properties(names.c PROPERTIES COMPILE_DEFINITIONS "NAMES_LIST=\"${CMAKE_CURRENT_SOURCE_DIR}/player_names.txt\""
  COMPILE_OPTIONS -Wno-macro-redefined OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/player_names.txt)
target_compile_definitions(ppsspp-pogue PRIVATE PPSSPP_POGUE_VERSION="${PPSSPP_POGUE_VERSION}")
target_compile_options(ppsspp-pogue PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wno-unused-parameter -Wno-unused-function>)
target_include_directories(ppsspp-pogue PRIVATE ${POGUE_OVERLAY}/examples ${CMAKE_SOURCE_DIR}/ext/xxhash)
target_link_libraries(ppsspp-pogue PRIVATE Core Common pogue-overlay-sdl3 pogue-update SDL3::SDL3 Threads::Threads)
target_link_options(ppsspp-pogue PRIVATE -static-libstdc++ -static-libgcc -Wl,--gc-sections -Wl,-z,relro,-z,now)
