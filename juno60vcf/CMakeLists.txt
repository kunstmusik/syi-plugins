# SPDX-License-Identifier: Apache-2.0
syi_add_plugin(juno60vcf NonSpatial src/juno60vcf.c)

if(BUILD_TESTING)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  find_program(CSOUND_EXECUTABLE csound REQUIRED)
  add_test(NAME juno60vcf
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_juno60vcf.py"
            "$<TARGET_FILE:juno60vcf>" "${CSOUND_EXECUTABLE}")
  add_test(NAME juno60vcf_research
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_research.py"
            "$<TARGET_FILE:juno60vcf>")
endif()
