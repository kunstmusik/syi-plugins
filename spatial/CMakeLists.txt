add_library(spatial MODULE
  src/spatial.c src/reverb.c src/matrix.c src/reflections.c src/coordinates.c
  src/doppler.c src/vdelay.c src/distance.c src/output.c src/binaural.c)
target_compile_features(spatial PRIVATE c_std_99)
target_include_directories(spatial SYSTEM PRIVATE "${CSOUND_INCLUDE_DIR}")
if(NOT MSVC)
  target_compile_options(spatial PRIVATE -Wall -Wextra -Wpedantic)
  target_link_libraries(spatial PRIVATE m)
endif()
set_target_properties(spatial PROPERTIES PREFIX "")
if(APPLE)
  set_target_properties(spatial PROPERTIES SUFFIX ".dylib")
endif()

install(TARGETS spatial
  LIBRARY DESTINATION "${PLUGIN_INSTALL_DIR}"
  RUNTIME DESTINATION "${PLUGIN_INSTALL_DIR}")

if(BUILD_TESTING)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  find_program(CSOUND_EXECUTABLE csound REQUIRED)
  add_test(NAME spatial
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_spatial.py"
            "$<TARGET_FILE:spatial>" "${CSOUND_EXECUTABLE}")
  add_test(NAME spatial_reverb
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_reverb.py"
            "$<TARGET_FILE:spatial>" "${CSOUND_EXECUTABLE}")
  add_test(NAME spatial_reflections
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_reflections.py"
            "$<TARGET_FILE:spatial>" "${CSOUND_EXECUTABLE}")
  add_test(NAME spatial_decoders
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_decoders.py"
            "$<TARGET_FILE:spatial>" "${CSOUND_EXECUTABLE}")
  add_test(NAME spatial_coordinates
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_coordinates.py"
            "$<TARGET_FILE:spatial>" "${CSOUND_EXECUTABLE}")
  add_test(NAME spatial_doppler
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_doppler.py"
            "$<TARGET_FILE:spatial>" "${CSOUND_EXECUTABLE}")
  add_test(NAME spatial_distance
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_distance.py"
            "$<TARGET_FILE:spatial>" "${CSOUND_EXECUTABLE}")
  add_test(NAME spatial_output
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_output.py"
            "$<TARGET_FILE:spatial>" "${CSOUND_EXECUTABLE}")
  add_test(NAME spatial_phase4
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_phase4.py"
            "$<TARGET_FILE:spatial>" "${CSOUND_EXECUTABLE}")
  add_test(NAME spatial_dense_bus
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_dense.py"
            "$<TARGET_FILE:spatial>" "${CSOUND_EXECUTABLE}" --bus-smoke)
  add_test(NAME spatial_binaural
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_binaural.py"
            "$<TARGET_FILE:spatial>" "${CSOUND_EXECUTABLE}")
endif()
