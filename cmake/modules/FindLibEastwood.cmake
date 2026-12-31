# Both pre- and post-map-generator releases report 1.0.0. Check the target
# that the game will actually use, including its configuration-specific paths.
include(CheckCXXSourceCompiles)
include(CMakePushCheckState)
include(FindPackageHandleStandardArgs)

if(NOT TARGET LibEastwood::LibEastwood)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(PC_LibEastwood QUIET IMPORTED_TARGET libeastwood)
    endif()

    # A private prefix or .pc file may have no CMake package. Don't let an
    # unrelated system config take precedence over the selected library.
    find_library(LIBEASTWOOD_LIBRARY NAMES eastwood libeastwood
        HINTS ${PC_LibEastwood_LIBDIR} ${PC_LibEastwood_LIBRARY_DIRS})
    if(LIBEASTWOOD_LIBRARY)
        get_filename_component(LIBEASTWOOD_LIBRARY_DIRS "${LIBEASTWOOD_LIBRARY}" DIRECTORY)
        find_package(LibEastwood CONFIG QUIET
            HINTS "${LIBEASTWOOD_LIBRARY_DIRS}/cmake/LibEastwood"
            PATH_SUFFIXES lib64/cmake/LibEastwood
            NO_SYSTEM_ENVIRONMENT_PATH NO_CMAKE_SYSTEM_PATH
            NO_CMAKE_PACKAGE_REGISTRY NO_CMAKE_SYSTEM_PACKAGE_REGISTRY)
    else()
        find_package(LibEastwood CONFIG QUIET)
    endif()

    if(NOT TARGET LibEastwood::LibEastwood AND LIBEASTWOOD_LIBRARY)
        # Keep pkg-config's usage requirements only for the matching install.
        if(TARGET PkgConfig::PC_LibEastwood AND LIBEASTWOOD_LIBRARY IN_LIST PC_LibEastwood_LINK_LIBRARIES)
            add_library(LibEastwood::LibEastwood INTERFACE IMPORTED)
            target_link_libraries(LibEastwood::LibEastwood INTERFACE PkgConfig::PC_LibEastwood)
        else()
            find_path(LIBEASTWOOD_INCLUDE_DIR eastwood/DuneMapSeed.h
                HINTS ${PC_LibEastwood_INCLUDEDIR} ${PC_LibEastwood_INCLUDE_DIRS})
            if(LIBEASTWOOD_INCLUDE_DIR)
                add_library(LibEastwood::LibEastwood UNKNOWN IMPORTED)
                set_target_properties(LibEastwood::LibEastwood PROPERTIES
                    IMPORTED_LOCATION "${LIBEASTWOOD_LIBRARY}"
                    INTERFACE_INCLUDE_DIRECTORIES "${LIBEASTWOOD_INCLUDE_DIR}")
            endif()
        endif()
    endif()
    mark_as_advanced(LIBEASTWOOD_INCLUDE_DIR LIBEASTWOOD_LIBRARY)
endif()

function(_libeastwood_check_map)
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_QUIET "${LibEastwood_FIND_QUIETLY}")
    set(CMAKE_REQUIRED_LIBRARIES LibEastwood::LibEastwood)
    # Some cross toolchains default to STATIC_LIBRARY, which skips linking.
    set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
    check_cxx_source_compiles([=[
        #include <eastwood/DuneMapSeed.h>
        #include <array>
        #include <cstdint>
        int main() {
            const std::array<uint16_t, 64 * 64> map = eastwood::generateDune2Map(1u);
            return map[0];
        }
    ]=] LIBEASTWOOD_HAS_DUNE_MAP)
    cmake_pop_check_state()
endfunction()

# Recheck after in-place SDK upgrades, even when the version is unchanged.
unset(LIBEASTWOOD_HAS_DUNE_MAP CACHE)
if(TARGET LibEastwood::LibEastwood)
    set(LIBEASTWOOD_LIBRARIES LibEastwood::LibEastwood)
    get_target_property(LIBEASTWOOD_INCLUDE_DIRS LibEastwood::LibEastwood INTERFACE_INCLUDE_DIRECTORIES)
    if(NOT LIBEASTWOOD_INCLUDE_DIRS AND TARGET PkgConfig::PC_LibEastwood)
        set(LIBEASTWOOD_INCLUDE_DIRS "${PC_LibEastwood_INCLUDE_DIRS}")
    endif()
    _libeastwood_check_map()
endif()

find_package_handle_standard_args(LibEastwood
    REQUIRED_VARS LIBEASTWOOD_LIBRARIES LIBEASTWOOD_HAS_DUNE_MAP
    REASON_FAILURE_MESSAGE
        "Doon Lunacy requires <eastwood/DuneMapSeed.h> and a linkable eastwood::generateDune2Map in the core library. Older 1.0.0 builds lack this API. Check LibEastwood_DIR, CMAKE_PREFIX_PATH or PKG_CONFIG_PATH.")
