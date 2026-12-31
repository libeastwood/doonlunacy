# Explicit development targets for the pinned wasm32 CPython 3.13.7 SDK.
# Do not invoke a host interpreter or claim NumPy support. The link probe is
# required on each configure; a native archive or unusable target must fail.
function(doon_import_wasm_python prefix)
  if(NOT EMSCRIPTEN OR NOT CMAKE_CROSSCOMPILING OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "CPython target SDK requires a wasm32 Emscripten toolchain")
  endif()
  get_filename_component(prefix "${prefix}" ABSOLUTE)
  set(headers "${prefix}/include/python3.13")
  set(archive "${prefix}/lib/libpython3.13.a")
  set(runtime_archives
    "${prefix}/lib/libdoon_python_mpdec.a"
    "${prefix}/lib/libdoon_python_hacl_sha2.a"
    "${prefix}/lib/libdoon_python_expat.a")
  foreach(path IN ITEMS "${headers}/Python.h" "${headers}/pyconfig.h" "${archive}" ${runtime_archives})
    if(NOT EXISTS "${path}")
      message(FATAL_ERROR "Missing CPython target input: ${path}")
    endif()
  endforeach()
  if(TARGET Python::Python OR TARGET Python::Module)
    message(FATAL_ERROR "Python development targets already exist; refusing mixed host/target SDK")
  endif()

  # The pinned CPython archive includes the built-in zlib and _bz2
  # modules. Carry both Emscripten port dependencies to every consumer,
  # including the final client and the executable ABI probe.
  # CPython also emits three separate static archives for its bundled
  # decimal, SHA2 and XML modules. Link them after libpython.
  add_library(Python::Python STATIC IMPORTED GLOBAL)
  set_target_properties(Python::Python PROPERTIES
    IMPORTED_LOCATION "${archive}"
    INTERFACE_INCLUDE_DIRECTORIES "${headers}"
    INTERFACE_COMPILE_OPTIONS "-pthread;-fexceptions"
    INTERFACE_LINK_LIBRARIES "${runtime_archives}"
    INTERFACE_LINK_OPTIONS "-pthread;-fexceptions;-sUSE_ZLIB=1;-sUSE_BZIP2=1")
  add_library(Python::Module INTERFACE IMPORTED GLOBAL)
  set_target_properties(Python::Module PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${headers}"
    INTERFACE_COMPILE_OPTIONS "-pthread;-fexceptions")

  set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
  set(probe "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/doon-wasm-python-link.cpp")
  file(WRITE "${probe}" [=[
#include <Python.h>
#if !defined(__EMSCRIPTEN__) || PY_MAJOR_VERSION != 3 || PY_MINOR_VERSION != 13 || PY_MICRO_VERSION != 7
#error Incorrect CPython SDK
#endif
static_assert(sizeof(void*) == 4 && SIZEOF_VOID_P == 4);
int main() {
    Py_Initialize();
    if (!Py_IsInitialized()) return 1;
    return Py_FinalizeEx();
}
]=])
  unset(DOON_WASM_PYTHON_LINK CACHE)
  unset(DOON_WASM_PYTHON_LINK)
  try_compile(DOON_WASM_PYTHON_LINK
    "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/doon-wasm-python-link"
    "${probe}"
    LINK_LIBRARIES Python::Python
    LINK_OPTIONS "-Wl,--error-limit=0"
    OUTPUT_VARIABLE probe_output)
  if(NOT DOON_WASM_PYTHON_LINK)
    message(FATAL_ERROR "Cannot link pinned wasm32 CPython 3.13.7: ${archive}\n${probe_output}")
  endif()

  set(Python_VERSION "3.13.7" PARENT_SCOPE)
  set(Python_VERSION_MAJOR 3 PARENT_SCOPE)
  set(Python_VERSION_MINOR 13 PARENT_SCOPE)
  set(Python_VERSION_PATCH 7 PARENT_SCOPE)
  set(Python_NumPy_FOUND FALSE PARENT_SCOPE)
  message(STATUS "Verified linkable wasm32 CPython 3.13.7: ${archive}")
endfunction()
