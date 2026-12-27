# SPDX-License-Identifier: Apache-2.0
syi_add_plugin(reverb NonSpatial src/scatterverb.c src/dvn.c src/tank.c src/halls.c
               src/spectral.c src/spring.c)
target_sources(reverb PRIVATE ../common/stereo_convolution.c)
target_include_directories(reverb PRIVATE ../common)

if(BUILD_TESTING)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  find_program(CSOUND_EXECUTABLE csound REQUIRED)
  add_test(NAME reverb
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_reverb.py"
            "$<TARGET_FILE:reverb>" "${CSOUND_EXECUTABLE}")
  foreach(test dvn bdvn ambience levels spectral spring)
    add_test(NAME reverb_${test}
      COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_${test}.py"
              "$<TARGET_FILE:reverb>" "${CSOUND_EXECUTABLE}")
  endforeach()
  foreach(example Compare DVN EDVN BDVN BDVNWidth)
    add_test(NAME reverb_example_${example}
      COMMAND "${CSOUND_EXECUTABLE}" -n "--opcode-lib=$<TARGET_FILE:reverb>"
              "${CMAKE_CURRENT_SOURCE_DIR}/examples/${example}.csd")
  endforeach()
endif()
