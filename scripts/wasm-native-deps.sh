#!/usr/bin/env bash
# Build the target SDK used by the real SDL3 client. No native host libraries
# are allowed in the target prefix. All inputs are pinned to existing revisions.
set -euo pipefail
mode=${1:?graphics, python or client}
root=${2:?absolute build root}
src="$(cd "$(dirname "$0")/.." && pwd)"
prefix="$root/prefix"
mkdir -p "$root" "$prefix"
cd "$root"
: "${EMSDK:?source emsdk_env.sh first}"
sysroot="$EMSDK/upstream/emscripten/cache/sysroot"
export PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig:$prefix/share/pkgconfig"
unset PKG_CONFIG_PATH
jobs=${BUILD_JOBS:-3}

source "$src/scripts/wasm-native-git.sh"
release() {
    local directory="$1" url="$2" sha="$3"
    curl -fLsS --retry 3 "$url" -o "$directory.tar.gz"
    echo "$sha  $directory.tar.gz" | sha256sum -c -
    mkdir -p "$directory"
    tar -xzf "$directory.tar.gz" -C "$directory" --strip-components=1
}
configure_target() {
    local directory="$1" build="$2"
    shift 2
    emcmake cmake -S "$directory" -B "$build" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF \
        -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH="$prefix" -DCMAKE_FIND_ROOT_PATH="$prefix;$sysroot" \
        -DCMAKE_C_FLAGS="-pthread" -DCMAKE_CXX_FLAGS="-pthread -fexceptions" \
        -DCMAKE_EXE_LINKER_FLAGS="-pthread -fexceptions" "$@"
}
build_dep() {
    local directory="$1"; shift
    configure_target "$directory" "$directory-build" "$@"
    cmake --build "$directory-build" --parallel "$jobs"
    cmake --install "$directory-build"
}
verify_archive() {
    local archive="$1"
    if [[ ! -s "$archive" ]]; then
        echo "Required target archive missing or empty: $archive" >&2
        return 1
    fi
    "$EMSDK/upstream/bin/llvm-readobj" --file-headers "$archive" > "$archive.headers"
    if ! grep -q 'Format: WASM' "$archive.headers"; then
        echo "No WebAssembly objects in $archive" >&2
        return 1
    fi
    # Reject mixed-architecture archives rather than trusting file extensions.
    if grep -E 'Format:' "$archive.headers" | grep -v 'Format: WASM'; then
        echo "non-WebAssembly object in $archive" >&2; return 1
    fi
    rm "$archive.headers"
    echo "Verified wasm32 archive: $archive"
}

case "$mode" in
graphics)
    release sdl https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz \
        60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
    build_dep sdl -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF
    release mixer https://github.com/libsdl-org/SDL_mixer/releases/download/release-3.2.6/SDL3_mixer-3.2.6.tar.gz \
        21ae2d101350e0aae075383c01a51aa5a66f18bf87181fd83df1707926b50569
    # Use the same PCM/VOC and built-in music decoders; avoid optional host
    # codec packages. Native libeastwood remains the OPL renderer.
    build_dep mixer -DSDLMIXER_VENDORED=OFF -DSDLMIXER_EXAMPLES=OFF -DSDLMIXER_TESTS=OFF \
        -DSDLMIXER_GME=OFF -DSDLMIXER_MOD=OFF -DSDLMIXER_OPUS=OFF -DSDLMIXER_WAVPACK=OFF \
        -DSDLMIXER_FLAC_LIBFLAC=OFF -DSDLMIXER_MP3_MPG123=OFF -DSDLMIXER_MIDI_FLUIDSYNTH=OFF \
        -DSDLMIXER_VORBIS_VORBISFILE=OFF -DSDLMIXER_MIDI_TIMIDITY=ON
    fetch_git pp https://github.com/talesm/SDL3pp.git 848ac64b87c3f8ce47195966a9a1aa077df2f7bb
    build_dep pp -DSDL3PP_ENABLE_IMAGE=OFF -DSDL3PP_ENABLE_MIXER=ON
    fetch_git samplerate https://github.com/libsndfile/libsamplerate.git c96f5e3de9c4488f4e6c97f59f5245f22fda22f7
    build_dep samplerate -DLIBSAMPLERATE_EXAMPLES=OFF -DLIBSAMPLERATE_INSTALL=ON
    fetch_git eastwood https://github.com/libeastwood/libeastwood.git ffdf5d9d60bb10a178c7c2242424c1602a458fc0
    # The pinned upstream explicitly declares a shared target. Only change its
    # linkage for this Web SDK, not its codecs, map generator or renderer.
    python3 - <<'PY'
from pathlib import Path
p = Path("eastwood/src/CMakeLists.txt")
s = p.read_text()
old = "ADD_LIBRARY( eastwood SHARED ${LIBEASTWOOD_SRCS} )"
assert s.count(old) == 1, "libeastwood linkage adaptation no longer applies"
p.write_text(s.replace(old, old.replace("SHARED", "STATIC")))
PY
    build_dep eastwood -DLIBEASTWOOD_BUILD_PYTHON=OFF -DLIBEASTWOOD_USE_CPUINFO=OFF -DBUILD_STATIC_LIBS=OFF
    for archive in "$prefix/lib/libSDL3.a" "$prefix/lib/libSDL3_mixer.a" \
        "$prefix/lib/libsamplerate.a" "$prefix/lib/libeastwood.a"; do
        verify_archive "$archive"
    done
    ;;
python)
    fetch_git cpython https://github.com/python/cpython.git bcee1c322115c581da27600f2ae55e5439c027eb
    mkdir -p python-host python-wasm
    (cd python-host; ../cpython/configure --without-ensurepip; make -j"$jobs")
    # Keep the CPython ABI and thread configuration identical to the client.
    (cd python-wasm
        CONFIG_SITE="$root/cpython/Tools/wasm/config.site-wasm32-emscripten" \
        CFLAGS="-pthread -O2" LDFLAGS="-pthread -sUSE_ZLIB=1" \
        emconfigure ../cpython/configure --host=wasm32-unknown-emscripten \
            --build="$("$root/cpython/config.guess")" \
            --with-build-python="$root/python-host/python" --with-emscripten-target=browser \
            --enable-wasm-pthreads --disable-wasm-dynamic-linking --disable-test-modules \
            --without-system-libmpdec --without-system-expat \
            --without-ensurepip --disable-shared --prefix=/usr/local
        emmake make -j"$jobs" libpython3.13.a
    )
    mkdir -p "$prefix/include/python3.13" "$prefix/lib/python3.13"
    cp -a cpython/Include/. "$prefix/include/python3.13/"
    cp python-wasm/pyconfig.h "$prefix/include/python3.13/"
    cp python-wasm/libpython3.13.a "$prefix/lib/"
    # CPython's Makefile builds these target archives beside libpython,
    # rather than incorporating their symbols into libpython itself.
    # Use distinct names so the graphics SDK cannot overwrite them.
    cp python-wasm/Modules/_decimal/libmpdec/libmpdec.a "$prefix/lib/libdoon_python_mpdec.a"
    cp python-wasm/Modules/_hacl/libHacl_Hash_SHA2.a "$prefix/lib/libdoon_python_hacl_sha2.a"
    cp python-wasm/Modules/expat/libexpat.a "$prefix/lib/libdoon_python_expat.a"
    cp -a cpython/Lib/. "$prefix/lib/python3.13/"
    # Only stdlib source, not host extensions/test data.
    find "$prefix/lib/python3.13" -type d -name __pycache__ -prune -exec rm -rf {} +
    rm -rf "$prefix/lib/python3.13/test" "$prefix/lib/python3.13/idlelib"
    cp cpython/LICENSE "$prefix/lib/python3.13/LICENSE"
    for archive in libpython3.13.a libdoon_python_mpdec.a libdoon_python_hacl_sha2.a libdoon_python_expat.a; do
        verify_archive "$prefix/lib/$archive"
    done
    fetch_git boost https://github.com/boostorg/boost.git 199ef13d6034c85232431130142159af3adfce22
    git -C boost submodule update --init --recursive --depth 1 --jobs 4
    # Boost's generic FindPython Development/NumPy discovery fails for the
    # pinned wasm32 SDK. Select the explicit target ABI, never the host Python.
    # Keep the adaptation scoped to this exact upstream CMake call.
    python3 - <<'PY'
from pathlib import Path
p = Path("boost/libs/python/CMakeLists.txt")
s = p.read_text()
old = "find_package(Python REQUIRED COMPONENTS Development OPTIONAL_COMPONENTS NumPy)"
assert s.count(old) == 1, "Boost.Python target discovery adaptation no longer applies"
p.write_text(s.replace(old, 'include("\x24{DOON_WASM_PYTHON_TARGETS}")\ndoon_import_wasm_python("\x24{Python_ROOT_DIR}")'))
PY
    build_dep boost '-DBOOST_INCLUDE_LIBRARIES=filesystem;python;signals2' \
        -DBOOST_ENABLE_CMAKE=ON -DBOOST_ENABLE_PYTHON=ON \
        -DPython_ROOT_DIR="$prefix" \
        -DDOON_WASM_PYTHON_TARGETS="$src/cmake/WasmPythonTargets.cmake"
    test -s "$prefix/include/boost/signals2.hpp"
    verify_archive "$prefix/lib/libboost_filesystem.a"
    verify_archive "$prefix/lib/libboost_python313.a"
    ;;
client)
    # Paths to target libraries are explicit. Python3_EXECUTABLE remains the
    # build-host tool used only for generation of the original art geometry.
    configure_target "$src" "$root/client-build" \
        -DCMAKE_INSTALL_PREFIX=/usr/local -DPython3_EXECUTABLE=/usr/bin/python3 \
        -DDOONLUNACY_WASM_SDK="$prefix" -DBUILD_UTIL=OFF
    cmake --build "$root/client-build" --target doonlunacy --parallel "$jobs"
    test -s "$root/client-build/src/doonlunacy.wasm"
    test -s "$root/client-build/src/doonlunacy.js"
    ;;
*) echo "unknown build mode: $mode" >&2; exit 2 ;;
esac
