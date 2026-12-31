# Explicit development targets for the pinned wasm32 CPython 3.13.7 SDK.
# Do not invoke a host interpreter or claim NumPy support. The link probe is
# required on each configure; a native archive or unusable target must fail.
include(CheckCXXSourceCompiles)

function(doon_import_wasm_python prefix)
  if(NOT EMSCRIPTEN OR NOT CMAKE_CROSSCOMPILING OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "CPython target SDK requires a wasm32 Emscripten toolchain")
  endif()
  get_filename_component(prefix "${prefix}" ABSOLUTE)
  set(headers "${prefix}/include/python3.13")
  set(archive "${prefix}/lib/libpython3.13.a")
  foreach(path IN ITEMS "${headers}/Python.h" "${headers}/pyconfig.h" "${archive}")
    if(NOT EXISTS "${path}")
      message(FATAL_ERROR "Missing CPython target input: ${path}")
    endif()
  endforeach()
  if(TARGET Python::Python OR TARGET Python::Module)
    message(FATAL_ERROR "Python development targets already exist; refusing mixed host/target SDK")
  endif()

  set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
  set(CMAKE_REQUIRED_FLAGS "-pthread -fexceptions")
  set(CMAKE_REQUIRED_INCLUDES "${headers}")
  set(CMAKE_REQUIRED_LIBRARIES "${archive}")
  set(CMAKE_REQUIRED_LINK_OPTIONS "-pthread;-fexceptions;-sUSE_ZLIB=1")
  unset(DOON_WASM_PYTHON_LINK CACHE)
  unset(DOON_WASM_PYTHON_LINK)
  check_cxx_source_compiles([=[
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
]=] DOON_WASM_PYTHON_LINK)
  if(NOT DOON_WASM_PYTHON_LINK)
    message(FATAL_ERROR "Cannot link pinned wasm32 CPython 3.13.7: ${archive}")
  endif()

  add_library(Python::Python STATIC IMPORTED GLOBAL)
  set_target_properties(Python::Python PROPERTIES
    IMPORTED_LOCATION "${archive}"
    INTERFACE_INCLUDE_DIRECTORIES "${headers}")
  add_library(Python::Module INTERFACE IMPORTED GLOBAL)
  set_target_properties(Python::Module PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${headers}")
  set(Python_VERSION "3.13.7" PARENT_SCOPE)
  set(Python_VERSION_MAJOR 3 PARENT_SCOPE)
  set(Python_VERSION_MINOR 13 PARENT_SCOPE)
  set(Python_VERSION_PATCH 7 PARENT_SCOPE)
  set(Python_NumPy_FOUND FALSE PARENT_SCOPE)
  message(STATUS "Verified linkable wasm32 CPython 3.13.7: ${archive}")
endfunction()
