# Guest-memory interpreter for private TU3 listings (research differential only).
add_executable(skate3_vbr_differential interpreter.cpp vbr_differential.cpp)
target_link_libraries(skate3_vbr_differential PRIVATE skate3_core)
# Stock differential (private inputs only): TU3 code under the Rust host
# arithmetic must reproduce the unchanged Rust VBR decoder word for word.
set(SKATE3_VBR_TU3 "${PROJECT_SOURCE_DIR}/research/private/tu3")
set(SKATE3_VBR_BANK "${PROJECT_SOURCE_DIR}/../recomp build/data/installations/eca3010fa39e4723a617c970ef0e0190/assets/private/stock/data/anim/OnBoard.abin")
if(EXISTS "${SKATE3_VBR_TU3}/evidence/anim-vbr-closure.asm" AND EXISTS "${SKATE3_VBR_BANK}" AND EXISTS "${PROJECT_SOURCE_DIR}/private/vbr-rust-viewer.txt")
  add_test(NAME vbr_decode_tu3_vs_rust COMMAND skate3_vbr_differential "${SKATE3_VBR_TU3}" "${SKATE3_VBR_TU3}/evidence/anim-vbr-closure.asm"
           "${SKATE3_VBR_BANK}" "${PROJECT_SOURCE_DIR}/private/vbr-rust-viewer.txt" --rust-policy)
endif()
