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

# 3. Cross-compile libsndfile (minimal static build: WAV/FLAC, no external codecs)
if [[ ! -f "${DEPS_PREFIX}/lib/libsndfile.a" ]]; then
  echo "==> Building libsndfile ${SNDFILE_VERSION} for WebAssembly..."
  fetch_and_extract "libsndfile-${SNDFILE_VERSION}" \
    "https://github.com/libsndfile/libsndfile/archive/refs/tags/${SNDFILE_VERSION}.tar.gz"
  emcmake cmake -S "${DEPS_SRC}/libsndfile-${SNDFILE_VERSION}" -B "${BUILD_DIR}/dep-sndfile" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="${DEPS_PREFIX}" \
    -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_PROGRAMS=OFF \
    -DBUILD_EXAMPLES=OFF \
    -DBUILD_TESTING=OFF \
    -DENABLE_EXTERNAL_LIBS=OFF \
    -DENABLE_MPEG=OFF
  cmake --build "${BUILD_DIR}/dep-sndfile" -j"${JOBS}"
  cmake --install "${BUILD_DIR}/dep-sndfile"
fi

# 4. Stage minimal runtime assets for Emscripten --preload-file
echo "==> Staging minimal assets into ${DATA_STAGE}..."
rm -rf "${DATA_STAGE}"
mkdir -p "${DATA_STAGE}/themes" "${DATA_STAGE}/presets" "${DATA_STAGE}/wavetables" "${DATA_STAGE}/projects/templates"
cp -R "${ROOT_DIR}/data/themes/default" "${DATA_STAGE}/themes/default"
if [[ -d "${ROOT_DIR}/data/presets/TripleOscillator" ]]; then
  cp -R "${ROOT_DIR}/data/presets/TripleOscillator" "${DATA_STAGE}/presets/TripleOscillator"
fi
cp "${ROOT_DIR}"/data/wavetables/*.bin "${DATA_STAGE}/wavetables/"
if [[ -f "${ROOT_DIR}/data/projects/templates/default.mpt" ]]; then
  cp "${ROOT_DIR}/data/projects/templates/default.mpt" "${DATA_STAGE}/projects/templates/"
fi

# 5. Configure and build LMMS for WebAssembly (single-threaded + SDL2 + minimal plugins)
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
  -DLMMS_MINIMAL=ON \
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
  -DWANT_OGGVORBIS=OFF \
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
