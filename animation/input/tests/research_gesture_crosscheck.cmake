# Out-of-process cross-check of the input recogniser against the existing
# skate3::research recogniser (src/gesture.cpp in skate3_core). That source
# cannot be compiled in here: it depends on skate3_core's triangle_feature /
# physics_probe numerical backends. Both sides evaluate the same SK3GST01
# corpus (exported by the research binary from PAT) and the SK3GSO01 logs are
# compared word for word.
# Inputs: RESEARCH_EXE INPUT_EXE PAT WORK
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
function(run)
  execute_process(COMMAND ${ARGN} RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(result)
    message(FATAL_ERROR "${ARGN} failed (${result}): ${out}${err}")
  endif()
  set(last_output "${out}" PARENT_SCOPE)
endfunction()
run("${RESEARCH_EXE}" --export-corpus "${PAT}" "${WORK}/corpus.bin")
run("${RESEARCH_EXE}" --evaluate-corpus-rust-policy "${WORK}/corpus.bin" "${WORK}/research-host.bin")
run("${RESEARCH_EXE}" --evaluate-corpus "${WORK}/corpus.bin" "${WORK}/research-native.bin")
run("${INPUT_EXE}" --evaluate-gesture-corpus "${WORK}/corpus.bin" "${WORK}/input.bin")
message(STATUS "input recogniser: ${last_output}")
run("${INPUT_EXE}" --compare-gesture-logs "${WORK}/input.bin" "${WORK}/research-host.bin")
message(STATUS "vs research rust_policy_gesture_candidate: ${last_output}")
execute_process(COMMAND "${INPUT_EXE}" --compare-gesture-logs "${WORK}/input.bin" "${WORK}/research-native.bin"
  RESULT_VARIABLE native_result OUTPUT_VARIABLE native_out)
message(STATUS "vs research reference_gesture_candidate (VMX FTZ distances; report only): ${native_out}")
