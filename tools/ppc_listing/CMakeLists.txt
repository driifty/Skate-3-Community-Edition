# Standalone build of the TU3 listing tool (kept out of the main build).
#   cmake -S tools/ppc_listing -B work/ppc-listing-build -DPPC_DISASM_DIR=<rexglue source>/thirdparty/disasm
#   cmake --build work/ppc-listing-build --config Release
# PPC_DISASM_DIR is ReXGlue's binutils-derived disassembler (GPL; not vendored here), from the
# rexglue-skate3 fork commit 7eb0faf7787f5e01333c228b8e3f03c32f7295ea used for the original listings.
cmake_minimum_required(VERSION 3.24)
project(skate3_ppc_listing LANGUAGES C)
if(NOT PPC_DISASM_DIR OR NOT EXISTS "${PPC_DISASM_DIR}/dis-asm.h")
  message(FATAL_ERROR "Set PPC_DISASM_DIR to ReXGlue's thirdparty/disasm source folder")
endif()
add_subdirectory("${PPC_DISASM_DIR}" disasm)
add_executable(skate3_ppc_listing ppc_listing.c)
target_link_libraries(skate3_ppc_listing PRIVATE disasm)
