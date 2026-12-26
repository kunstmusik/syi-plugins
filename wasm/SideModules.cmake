# SPDX-License-Identifier: Apache-2.0
# Included instead of native SDK discovery and the host plugin installer.
set(BUILD_TESTING OFF)
if(NOT EXISTS "${CSOUND_INCLUDE_DIR}/csdl.h" OR NOT EXISTS "${WASI_PIC_LIBC}"
   OR NOT WASM_MAX_MEMORY)
  message(FATAL_ERROR "Use the pinned browser SDK and WASI build in wasm/README.md")
endif()
execute_process(COMMAND "${CMAKE_C_COMPILER}" --print-libgcc-file-name
  OUTPUT_VARIABLE builtins OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT EXISTS "${builtins}")
  message(FATAL_ERROR "Missing WASI compiler builtins: ${builtins}")
endif()

function(syi_add_plugin name component)
  add_executable(${name} ${ARGN} "${PROJECT_SOURCE_DIR}/wasm/tls.c")
  set_target_properties(${name} PROPERTIES SUFFIX ".wasm")
  target_include_directories(${name} SYSTEM PRIVATE "${CSOUND_INCLUDE_DIR}")
  target_compile_definitions(${name} PRIVATE USE_DOUBLE=1 _WASI_EMULATED_SIGNAL _WASI_EMULATED_MMAN)
  # csoundCore.h includes WASI setjmp.h even for plugins that never jump.
  target_compile_options(${name} PRIVATE -std=gnu11 -fPIC -pthread -Wall -Wextra
    "SHELL:-mllvm -wasm-enable-sjlj" "SHELL:-mllvm -wasm-use-legacy-eh=false")
  target_link_options(${name} PRIVATE
    -shared -nostdlib -nostartfiles
    "LINKER:--no-entry,--experimental-pic,-Bsymbolic,--allow-undefined"
    "LINKER:--import-memory,--import-table,--shared-memory,--max-memory=${WASM_MAX_MEMORY}"
    "LINKER:--export=__wasm_init_tls,--export=__tls_size,--export=__tls_align"
    "LINKER:--export=__wasm_call_ctors,--export-if-defined=__wasm_apply_data_relocs"
    "LINKER:--export=csoundModuleInfo"
    "LINKER:--why-extract=${CMAKE_CURRENT_BINARY_DIR}/${name}.members")
  if(name STREQUAL "juno60vcf")
    target_link_options(${name} PRIVATE "LINKER:--export=csound_opcode_init")
  else()
    target_link_options(${name} PRIVATE "LINKER:--export=csoundModuleCreate,--export=csoundModuleInit")
  endif()
  target_link_libraries(${name} PRIVATE "${WASI_PIC_LIBC}" "${builtins}")
  install(TARGETS ${name} RUNTIME DESTINATION lib COMPONENT ${component})
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${name}.members" DESTINATION build-info)
endfunction()

add_subdirectory(juno60vcf)
if(NOT SYI_JUNO_ONLY)
  add_subdirectory(reverb)
  add_subdirectory(spatial)
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/version.txt" "${PROJECT_VERSION}\n")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/version.txt" DESTINATION build-info)
