#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${BUILD_DIR:-${ROOT_DIR}/build-wasm}"
OUT_DIR="${OUT_DIR:-${ROOT_DIR}/web-dist}"
DEPS_PREFIX="${DEPS_PREFIX:-${BUILD_DIR}/deps}"
DEPS_SRC="${DEPS_SRC:-${BUILD_DIR}/deps-src}"
DATA_STAGE="${DATA_STAGE:-${BUILD_DIR}/wasm-data}"
JOBS="${JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}"

QT6_WASM_DIR="${QT6_WASM_DIR:-}"
QT6_HOST_PATH="${QT6_HOST_PATH:-}"

FFTW_VERSION="${FFTW_VERSION:-3.3.10}"
SAMPLERATE_VERSION="${SAMPLERATE_VERSION:-0.2.2}"
OGG_VERSION="${OGG_VERSION:-1.3.5}"
VORBIS_VERSION="${VORBIS_VERSION:-1.3.7}"
FLAC_VERSION="${FLAC_VERSION:-1.4.3}"
OPUS_VERSION="${OPUS_VERSION:-1.5.2}"
SNDFILE_VERSION="${SNDFILE_VERSION:-1.2.2}"

if ! command -v emcmake >/dev/null 2>&1; then
  echo "Error: emcmake not found in PATH. Source emsdk_env.sh first." >&2
  exit 1
fi

if [[ -z "${QT6_WASM_DIR}" ]]; then
  echo "Error: QT6_WASM_DIR is not set (path to Qt6 wasm_singlethread directory)." >&2
  exit 1
fi

if [[ -z "${QT6_HOST_PATH}" ]]; then
  echo "Error: QT6_HOST_PATH is not set (path to host Qt6 directory, e.g. gcc_64)." >&2
  exit 1
fi

mkdir -p "${BUILD_DIR}" "${DEPS_PREFIX}" "${DEPS_SRC}" "${DATA_STAGE}" "${OUT_DIR}"

fetch_and_extract() {
  local name="$1"
  local url="$2"
  local archive="${DEPS_SRC}/${name}.tar.gz"
  local extract_dir="${DEPS_SRC}/${name}"

  if [[ ! -d "${extract_dir}" ]]; then
    echo "==> Downloading ${name}..."
    curl -fSL "${url}" -o "${archive}"
    mkdir -p "${extract_dir}"
    tar -xzf "${archive}" -C "${extract_dir}" --strip-components=1
  fi
}

# 1. Cross-compile FFTW3F (single-precision, static)
if [[ ! -f "${DEPS_PREFIX}/lib/libfftw3f.a" ]]; then
  echo "==> Building fftw3f ${FFTW_VERSION} for WebAssembly..."
  fetch_and_extract "fftw-${FFTW_VERSION}" "https://www.fftw.org/fftw-${FFTW_VERSION}.tar.gz"
  emcmake cmake -S "${DEPS_SRC}/fftw-${FFTW_VERSION}" -B "${BUILD_DIR}/dep-fftw3f" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="${DEPS_PREFIX}" \
    -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_TESTS=OFF \
    -DENABLE_FLOAT=ON \
    -DENABLE_THREADS=OFF \
    -DENABLE_OPENMP=OFF \
    -DENABLE_SSE=OFF \
    -DENABLE_SSE2=OFF \
    -DENABLE_AVX=OFF \
    -DENABLE_AVX2=OFF
  cmake --build "${BUILD_DIR}/dep-fftw3f" -j"${JOBS}"
  cmake --install "${BUILD_DIR}/dep-fftw3f"
fi

# 2. Cross-compile libsamplerate (static)
if [[ ! -f "${DEPS_PREFIX}/lib/libsamplerate.a" ]]; then
  echo "==> Building libsamplerate ${SAMPLERATE_VERSION} for WebAssembly..."
  fetch_and_extract "libsamplerate-${SAMPLERATE_VERSION}" \
    "https://github.com/libsndfile/libsamplerate/archive/refs/tags/${SAMPLERATE_VERSION}.tar.gz"
  emcmake cmake -S "${DEPS_SRC}/libsamplerate-${SAMPLERATE_VERSION}" -B "${BUILD_DIR}/dep-samplerate" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="${DEPS_PREFIX}" \
    -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_TESTING=OFF \
    -DLIBSAMPLERATE_EXAMPLES=OFF
  cmake --build "${BUILD_DIR}/dep-samplerate" -j"${JOBS}"
  cmake --install "${BUILD_DIR}/dep-samplerate"
fi

# 3a. Cross-compile libogg (static)
if [[ ! -f "${DEPS_PREFIX}/lib/libogg.a" ]]; then
  echo "==> Building libogg ${OGG_VERSION} for WebAssembly..."
  fetch_and_extract "libogg-${OGG_VERSION}" \
    "https://github.com/xiph/ogg/releases/download/v${OGG_VERSION}/libogg-${OGG_VERSION}.tar.gz"
  emcmake cmake -S "${DEPS_SRC}/libogg-${OGG_VERSION}" -B "${BUILD_DIR}/dep-ogg" -G Ninja \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="${DEPS_PREFIX}" \
    -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_TESTING=OFF \
    -DINSTALL_DOCS=OFF \
    -DINSTALL_CMAKE_PACKAGE_MODULE=ON
  cmake --build "${BUILD_DIR}/dep-ogg" -j"${JOBS}"
  cmake --install "${BUILD_DIR}/dep-ogg"
fi

# 3b. Cross-compile libvorbis (static)
if [[ ! -f "${DEPS_PREFIX}/lib/libvorbis.a" ]]; then
  echo "==> Building libvorbis ${VORBIS_VERSION} for WebAssembly..."
  fetch_and_extract "libvorbis-${VORBIS_VERSION}" \
    "https://github.com/xiph/vorbis/releases/download/v${VORBIS_VERSION}/libvorbis-${VORBIS_VERSION}.tar.gz"
  emcmake cmake -S "${DEPS_SRC}/libvorbis-${VORBIS_VERSION}" -B "${BUILD_DIR}/dep-vorbis" -G Ninja \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="${DEPS_PREFIX}" \
    -DCMAKE_PREFIX_PATH="${DEPS_PREFIX}" \
    -DCMAKE_FIND_ROOT_PATH="${DEPS_PREFIX}" \
    -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH \
    -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=BOTH \
    -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=BOTH \
    -DBUILD_SHARED_LIBS=OFF
  cmake --build "${BUILD_DIR}/dep-vorbis" -j"${JOBS}"
  cmake --install "${BUILD_DIR}/dep-vorbis"
fi

# 3c. Cross-compile libflac (static, C only)
if [[ ! -f "${DEPS_PREFIX}/lib/libFLAC.a" ]]; then
  echo "==> Building libflac ${FLAC_VERSION} for WebAssembly..."
  fetch_and_extract "flac-${FLAC_VERSION}" \
    "https://github.com/xiph/flac/archive/refs/tags/${FLAC_VERSION}.tar.gz"
  emcmake cmake -S "${DEPS_SRC}/flac-${FLAC_VERSION}" -B "${BUILD_DIR}/dep-flac" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="${DEPS_PREFIX}" \
    -DCMAKE_PREFIX_PATH="${DEPS_PREFIX}" \
    -DCMAKE_FIND_ROOT_PATH="${DEPS_PREFIX}" \
    -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH \
    -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=BOTH \
    -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=BOTH \
    -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_CXXLIBS=OFF \
    -DBUILD_PROGRAMS=OFF \
    -DBUILD_EXAMPLES=OFF \
    -DBUILD_TESTING=OFF \
    -DBUILD_DOCS=OFF \
    -DINSTALL_MANPAGES=OFF \
    -DWITH_OGG=ON \
    -DWITH_ASM=OFF \
    -DENABLE_MULTITHREADING=OFF \
    -DWITH_STACK_PROTECTOR=OFF \
    -DWITH_FORTIFY_SOURCE=OFF
  cmake --build "${BUILD_DIR}/dep-flac" -j"${JOBS}"
  cmake --install "${BUILD_DIR}/dep-flac"
fi

# 3d. Cross-compile libopus (static, C only — required by libsndfile 1.2.2 when ENABLE_EXTERNAL_LIBS=ON)
if [[ ! -f "${DEPS_PREFIX}/lib/libopus.a" ]]; then
  echo "==> Building libopus ${OPUS_VERSION} for WebAssembly..."
  fetch_and_extract "opus-${OPUS_VERSION}" \
    "https://github.com/xiph/opus/releases/download/v${OPUS_VERSION}/opus-${OPUS_VERSION}.tar.gz"
  emcmake cmake -S "${DEPS_SRC}/opus-${OPUS_VERSION}" -B "${BUILD_DIR}/dep-opus" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="${DEPS_PREFIX}" \
    -DOPUS_BUILD_SHARED_LIBRARY=OFF \
    -DOPUS_BUILD_TESTING=OFF \
    -DOPUS_BUILD_PROGRAMS=OFF \
    -DOPUS_DISABLE_INTRINSICS=ON \
    -DOPUS_STACK_PROTECTOR=OFF \
    -DOPUS_INSTALL_CMAKE_CONFIG_MODULE=ON \
    -DOPUS_INSTALL_PKG_CONFIG_MODULE=ON
  cmake --build "${BUILD_DIR}/dep-opus" -j"${JOBS}"
  cmake --install "${BUILD_DIR}/dep-opus"
fi

# 4. Cross-compile libsndfile (static build with WAV/FLAC/OGG/Vorbis/Opus, no MPEG)
if [[ ! -f "${DEPS_PREFIX}/lib/libsndfile.a" ]]; then
  echo "==> Building libsndfile ${SNDFILE_VERSION} for WebAssembly..."
  fetch_and_extract "libsndfile-${SNDFILE_VERSION}" \
    "https://github.com/libsndfile/libsndfile/archive/refs/tags/${SNDFILE_VERSION}.tar.gz"
  emcmake cmake -S "${DEPS_SRC}/libsndfile-${SNDFILE_VERSION}" -B "${BUILD_DIR}/dep-sndfile" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="${DEPS_PREFIX}" \
    -DCMAKE_PREFIX_PATH="${DEPS_PREFIX}" \
    -DCMAKE_FIND_ROOT_PATH="${DEPS_PREFIX}" \
    -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH \
    -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=BOTH \
    -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=BOTH \
    -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_PROGRAMS=OFF \
    -DBUILD_EXAMPLES=OFF \
    -DBUILD_TESTING=OFF \
    -DENABLE_EXTERNAL_LIBS=ON \
    -DENABLE_MPEG=OFF
  cmake --build "${BUILD_DIR}/dep-sndfile" -j"${JOBS}"
  cmake --install "${BUILD_DIR}/dep-sndfile"
fi

# 5. Stage default LMMS runtime assets (all factory samples + presets for enabled synths)
echo "==> Staging default LMMS sound library into ${DATA_STAGE}..."
rm -rf "${DATA_STAGE}"
mkdir -p "${DATA_STAGE}/themes" "${DATA_STAGE}/presets" "${DATA_STAGE}/samples" "${DATA_STAGE}/wavetables" "${DATA_STAGE}/projects/templates"
cp -R "${ROOT_DIR}/data/themes/default" "${DATA_STAGE}/themes/default"

for sample_entry in "${ROOT_DIR}/data/samples"/*; do
  name="$(basename "${sample_entry}")"
  [[ "${name}" == "CMakeLists.txt" ]] && continue
  cp -R "${sample_entry}" "${DATA_STAGE}/samples/${name}"
done

for preset_dir in \
  AudioFileProcessor \
  BitInvader \
  Kicker \
  LB302 \
  Monstro \
  Nescaline \
  OpulenZ \
  Organic \
  TripleOscillator \
  Vibed \
  Watsyn; do
  if [[ -d "${ROOT_DIR}/data/presets/${preset_dir}" ]]; then
    cp -R "${ROOT_DIR}/data/presets/${preset_dir}" "${DATA_STAGE}/presets/${preset_dir}"
  fi
done

cp "${ROOT_DIR}"/data/wavetables/*.bin "${DATA_STAGE}/wavetables/"
if [[ -f "${ROOT_DIR}/data/projects/templates/default.mpt" ]]; then
  cp "${ROOT_DIR}/data/projects/templates/default.mpt" "${DATA_STAGE}/projects/templates/"
fi

WASM_PLUGINS="AudioFileProcessor BitInvader FreeBoy Kicker Lb302 Monstro Nes OpulenZ Organic Sfxr TripleOscillator Vibed Watsyn Amplifier BassBooster Bitcrush Compressor CrossoverEQ Delay Dispersion DualFilter DynamicsProcessor Eq Flanger MultitapEcho PeakControllerEffect ReverbSC StereoEnhancer StereoMatrix WaveShaper"

# 6. Configure and build LMMS for WebAssembly (single-threaded + SDL2 + full pure-C++ plugins)
echo "==> Configuring LMMS for WebAssembly..."
emcmake cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="${QT6_WASM_DIR};${DEPS_PREFIX}" \
  -DCMAKE_FIND_ROOT_PATH="${QT6_WASM_DIR};${DEPS_PREFIX}" \
  -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH \
  -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=BOTH \
  -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=BOTH \
  -DQt6_DIR="${QT6_WASM_DIR}/lib/cmake/Qt6" \
  -DQT_HOST_PATH="${QT6_HOST_PATH}" \
  -DQT_HOST_PATH_CMAKE_DIR="${QT6_HOST_PATH}/lib/cmake" \
  -DLMMS_WASM_PRELOAD_DIR="${DATA_STAGE}" \
  -DWANT_QT6=ON \
  -DLMMS_MINIMAL=OFF \
  -DPLUGIN_LIST="${WASM_PLUGINS}" \
  -DWANT_SDL=ON \
  -DWANT_ALSA=OFF \
  -DWANT_JACK=OFF \
  -DWANT_WEAKJACK=OFF \
  -DWANT_PULSEAUDIO=OFF \
  -DWANT_PORTAUDIO=OFF \
  -DWANT_SNDIO=OFF \
  -DWANT_WINMM=OFF \
  -DWANT_VST=OFF \
  -DWANT_VST_32=OFF \
  -DWANT_VST_64=OFF \
  -DWANT_CARLA=OFF \
  -DWANT_LV2=OFF \
  -DWANT_SUIL=OFF \
  -DWANT_CALF=OFF \
  -DWANT_CAPS=OFF \
  -DWANT_CMT=OFF \
  -DWANT_SWH=OFF \
  -DWANT_TAP=OFF \
  -DWANT_SF2=OFF \
  -DWANT_GIG=OFF \
  -DWANT_SID=OFF \
  -DWANT_STK=OFF \
  -DWANT_MP3LAME=OFF \
  -DWANT_OGGVORBIS=ON \
  -DVorbis_VERSION="${VORBIS_VERSION}" \
  -DBUILD_TESTING=OFF \
  -DTARGET_UARCH=none

echo "==> Building LMMS WebAssembly target..."
cmake --build "${BUILD_DIR}" --target lmms -j"${JOBS}"

# 6. Collect static bundle for GitHub Pages
echo "==> Copying static site artifacts to ${OUT_DIR}..."
rm -rf "${OUT_DIR}"
mkdir -p "${OUT_DIR}"
cp "${BUILD_DIR}/lmms.html" "${OUT_DIR}/index.html"
cp "${BUILD_DIR}/lmms.js" "${OUT_DIR}/"
cp "${BUILD_DIR}/lmms.wasm" "${OUT_DIR}/"
if [[ -f "${BUILD_DIR}/lmms.data" ]]; then
  cp "${BUILD_DIR}/lmms.data" "${OUT_DIR}/"
fi
if [[ -f "${ROOT_DIR}/web/touch-studio.js" ]]; then
  cp "${ROOT_DIR}/web/touch-studio.js" "${OUT_DIR}/touch-studio.js"
fi
GDRIVE_CLIENT_ID="${GDRIVE_CLIENT_ID:-}" OUT_INDEX="${OUT_DIR}/index.html" python3 - <<'PY'
import json, os, pathlib
p = pathlib.Path(os.environ["OUT_INDEX"])
cid = os.environ.get("GDRIVE_CLIENT_ID", "")
text = p.read_text(encoding="utf-8")
text = text.replace('"__LMMS_GDRIVE_CLIENT_ID__"', json.dumps(cid))
p.write_text(text, encoding="utf-8")
PY
touch "${OUT_DIR}/.nojekyll"

echo "==> Done! Static WASM output is in ${OUT_DIR}:"
ls -lh "${OUT_DIR}"
