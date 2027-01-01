#!/usr/bin/env bash
# ==============================================================================
# Build QEMU for Windows on ARM (WoA / Qualcomm Snapdragon Laptops)
# ==============================================================================
# Run from MSYS2 CLANGARM64 shell on Snapdragon X Elite / 8cx laptops.
# Feature flags enable WHPX. Inferno stays on TCG.
#
# Usage:
#   ./scripts/build_qemu_win_arm64.sh [TARGET] [PREFIX]
#
# Examples:
#   ./scripts/build_qemu_win_arm64.sh                  # Builds ALL softmmu targets
#   ./scripts/build_qemu_win_arm64.sh aarch64          # Builds qemu-system-aarch64 only
#   ./scripts/build_qemu_win_arm64.sh x86_64           # Builds qemu-system-x86_64 only
# ==============================================================================
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# shellcheck source=msys_prefix.sh
source "$(cd "$(dirname "$0")" && pwd)/msys_prefix.sh"
MSYS_ROOT="$(aqemu_resolve_msys_root)"
QEMU_QUALCOMM_URL="https://github.com/qualcomm/qemu.git"
# Latest qualcomm/qemu master confirmed 2027-01-01: 096b0687, VERSION 11.2.50.
# Qualcomm publishes source, not Windows ARM64 binaries. Override with
# AQEMU_QEMU_QUALCOMM_REF only when intentionally moving the pin.
QEMU_QUALCOMM_REF="${AQEMU_QEMU_QUALCOMM_REF:-096b0687e608d8b29fb16768af27c46bb4a44da1}"
QEMU_SRC="${AQEMU_QEMU_SRC:-${ROOT}/third_party/qemu-qualcomm}"
TARGET_ARG="${1:-all}"
PREFIX="${2:-${ROOT}/third_party/qemu-install-arm64}"
BUILD_DIR="${ROOT}/third_party/qemu-build-win-arm64"

export MSYSTEM=CLANGARM64
export PATH="/clangarm64/bin:/usr/bin:${PATH}"
local_msys_bin="/clangarm64/bin"
if command -v cygpath >/dev/null 2>&1; then
  WIN_BIN="$(cygpath -m /clangarm64/bin)"
else
  WIN_BIN="${MSYS_ROOT}/clangarm64/bin"
fi

# Meson runs under Win32 Python — tool paths must be Windows-style (C:/...)
export CC="clang"
export CXX="clang++"
export PKG_CONFIG="${WIN_BIN}/pkg-config.exe"
export PKG_CONFIG_PATH="${WIN_BIN}/../lib/pkgconfig"
unset PKG_CONFIG_LIBDIR || true

deploy_qemu_dlls() {
  local prefix="$1"
  local bin_dir="${prefix}/bin"
  [[ -d "${bin_dir}" ]] || bin_dir="${prefix}"
  echo "=== Deploying QEMU runtime DLLs into ${bin_dir} ==="

  local sys_bin="${local_msys_bin}"
  local copied=0
  local pass
  for pass in 1 2 3 4; do
    local added=0
    for bin in "${bin_dir}"/*.exe "${bin_dir}"/*.dll; do
      [[ -f "$bin" ]] || continue
      local dep_name
      for dep_name in $("${sys_bin}/objdump" -p "$bin" 2>/dev/null | awk '/DLL Name:/{ print $3 }'); do
        if [[ -f "${sys_bin}/${dep_name}" && ! -f "${bin_dir}/${dep_name}" ]]; then
          cp -f "${sys_bin}/${dep_name}" "${bin_dir}/"
          added=$((added + 1))
        fi
      done
    done
    copied=$((copied + added))
    [[ "${added}" -eq 0 ]] && break
  done
  echo "Deployed ${copied} runtime DLLs to ${bin_dir}"

  # If AQEMU build_woa directory exists, synchronize QEMU executables and runtime DLLs into it
  if [[ -d "${ROOT}/build_woa" ]]; then
    echo "Synchronizing QEMU executables and runtime DLLs to ${ROOT}/build_woa/..."
    cp -f "${bin_dir}"/*.exe "${ROOT}/build_woa/" 2>/dev/null || true
    cp -f "${bin_dir}"/*.dll "${ROOT}/build_woa/" 2>/dev/null || true
  fi
}

if [[ "${TARGET_ARG}" == "--dlls-only" || "${TARGET_ARG}" == "--deploy-only" ]]; then
  deploy_qemu_dlls "${PREFIX}"
  echo "QEMU runtime DLL deployment completed successfully!"
  exit 0
fi

echo "=== Building QEMU for Windows on ARM (CLANGARM64 / Target: ${TARGET_ARG}) ==="
echo "Using compiler: $(which clang 2>/dev/null || echo clang)"
echo "Using PKG_CONFIG: ${PKG_CONFIG}"

# Ensure required QEMU build dependencies are installed
QEMU_BUILD_DEPS=(
  diffutils
  git
  mingw-w64-clang-aarch64-glib2
  mingw-w64-clang-aarch64-pixman
  mingw-w64-clang-aarch64-libslirp
  mingw-w64-clang-aarch64-spice
  mingw-w64-clang-aarch64-libusb
  mingw-w64-clang-aarch64-usbredir
  mingw-w64-clang-aarch64-curl
  mingw-w64-clang-aarch64-zstd
  mingw-w64-clang-aarch64-brotli
  mingw-w64-clang-aarch64-gnutls
  mingw-w64-clang-aarch64-nettle
  mingw-w64-clang-aarch64-gmp
  mingw-w64-clang-aarch64-libpng
  mingw-w64-clang-aarch64-libjpeg-turbo
  mingw-w64-clang-aarch64-lzo2
  mingw-w64-clang-aarch64-bzip2
  mingw-w64-clang-aarch64-snappy
  mingw-w64-clang-aarch64-libssh
  mingw-w64-clang-aarch64-libnfs
  mingw-w64-clang-aarch64-ninja
  mingw-w64-clang-aarch64-zlib
  mingw-w64-clang-aarch64-meson
  mingw-w64-clang-aarch64-python
  mingw-w64-clang-aarch64-dtc
  mingw-w64-clang-aarch64-rust
)
for dep in "${QEMU_BUILD_DEPS[@]}"; do
  if ! pacman -Q "$dep" >/dev/null 2>&1; then
    echo "Installing required dependency: $dep"
    pacman -S --needed --noconfirm "$dep"
  fi
done

ensure_qualcomm_checkout() {
  echo "Fetching Qualcomm QEMU ${QEMU_QUALCOMM_URL} at ${QEMU_QUALCOMM_REF} -> ${QEMU_SRC}"
  mkdir -p "${QEMU_SRC}"
  # A failed fetch or checkout leaves this directory behind. Reuse the repo
  # and remote so the next run can fetch again instead of stopping on origin.
  if [[ ! -d "${QEMU_SRC}/.git" ]]; then
    git -C "${QEMU_SRC}" init
  fi
  if git -C "${QEMU_SRC}" remote get-url origin >/dev/null 2>&1; then
    git -C "${QEMU_SRC}" remote set-url origin "${QEMU_QUALCOMM_URL}"
  else
    git -C "${QEMU_SRC}" remote add origin "${QEMU_QUALCOMM_URL}"
  fi
  git -C "${QEMU_SRC}" fetch --depth 1 origin "${QEMU_QUALCOMM_REF}"
  # Windows checkouts can fail on optional skill symlinks even after HEAD moves.
  if ! git -C "${QEMU_SRC}" checkout --detach --force FETCH_HEAD; then
    actual_ref="$(git -C "${QEMU_SRC}" rev-parse HEAD 2>/dev/null || true)"
    if [[ "${actual_ref}" != "${QEMU_QUALCOMM_REF}" ]]; then
      echo "ERROR: Qualcomm checkout failed; HEAD is ${actual_ref:-missing}" >&2
      return 1
    fi
    echo "WARN: Qualcomm checkout reported symlink errors; HEAD is ${actual_ref}"
  fi
  if [[ -f "${QEMU_SRC}/.gitmodules" ]]; then
    git -C "${QEMU_SRC}" submodule update --init --depth 1
  fi
}

if [[ "${QEMU_SRC}" == "${ROOT}/third_party/qemu-qualcomm" ]]; then
  current_ref=""
  if [[ -d "${QEMU_SRC}/.git" ]]; then
    current_ref="$(git -C "${QEMU_SRC}" rev-parse HEAD 2>/dev/null || true)"
  fi
  if [[ "${current_ref}" != "${QEMU_QUALCOMM_REF}" || ! -f "${QEMU_SRC}/configure" ]]; then
    ensure_qualcomm_checkout
  fi
elif [[ ! -f "${QEMU_SRC}/configure" && ! -f "${QEMU_SRC}/meson.build" ]]; then
  echo "QEMU sources missing. Running: git submodule update --init --depth 1 third_party/qemu"
  git -C "${ROOT}" submodule update --init --depth 1 third_party/qemu
fi

# Ensure diff is on PATH for Meson
export PATH="${local_msys_bin}:/usr/bin:${PATH}"
if [[ -x /usr/bin/diff.exe && ! -e "${local_msys_bin}/diff.exe" ]]; then
  cp -f /usr/bin/diff.exe "${local_msys_bin}/diff.exe" 2>/dev/null || true
fi

mkdir -p "${BUILD_DIR}" "${PREFIX}"
cd "${BUILD_DIR}"

# libiscsi is not an MSYS2 package. Build it into this MinGW prefix first.
# shellcheck source=build_libiscsi_mingw.sh
source "${ROOT}/scripts/build_libiscsi_mingw.sh"
aqemu_build_libiscsi

# Feature flags
# shellcheck source=qemu_feature_flags.sh
source "${ROOT}/scripts/qemu_feature_flags.sh"
aqemu_qemu_feature_flags

# shellcheck source=qemu_special_targets.sh
source "${ROOT}/scripts/qemu_special_targets.sh"

JOBS="$(nproc 2>/dev/null || echo 4)"

# Check if an individual special target was requested (applesoc / reims)
if aqemu_is_special_target "${TARGET_ARG}"; then
  echo "Special target requested: ${TARGET_ARG}"
  aqemu_build_special_target "${TARGET_ARG}" "${PREFIX}" "${JOBS}"
  deploy_qemu_dlls "${PREFIX}"
  echo "Special target '${TARGET_ARG}' built and deployed successfully!"
  exit 0
fi

# Determine target list for upstream QEMU
# shellcheck source=qemu_softmmu_targets.sh
source "${ROOT}/scripts/qemu_softmmu_targets.sh"

if [[ "${TARGET_ARG}" == "all" || "${TARGET_ARG}" == "ALL" ]]; then
  TARGETS="$(qemu_softmmu_target_list "${QEMU_SRC}")"
  VERIFY_TARGET=""
else
  TARGET_CLEAN="$(echo "${TARGET_ARG}" | sed 's/-softmmu$//')"
  TARGETS="${TARGET_CLEAN}-softmmu"
  VERIFY_TARGET="${TARGET_CLEAN}"
fi

echo "Configuring targets: ${TARGETS}"

"${QEMU_SRC}/configure" \
  --prefix="${PREFIX}" \
  --bindir="${PREFIX}/bin" \
  --cc=clang \
  --cxx=clang++ \
  --extra-cflags="-fno-vectorize -fno-slp-vectorize" \
  --extra-cxxflags="-fno-vectorize -fno-slp-vectorize" \
  --target-list="${TARGETS}" \
  "${AQEMU_QEMU_EXTRA_CONFIGURE[@]}"

echo "Building with ${JOBS} parallel jobs..."
ninja -C "${BUILD_DIR}" -j"${JOBS}"
ninja -C "${BUILD_DIR}" install

# Ensure all QEMU executables are consolidated strictly in PREFIX/bin
mkdir -p "${PREFIX}/bin"
for exe in "${PREFIX}"/*.exe; do
  if [[ -f "$exe" ]]; then
    mv -f "$exe" "${PREFIX}/bin/" 2>/dev/null || true
  fi
done

# Build special targets when building 'all'.
# AQEMU_SKIP_SPECIAL_TARGETS=1 rebuilds every upstream softmmu target
# and leaves the existing Reims and Inferno binaries alone.
if [[ "${AQEMU_SKIP_SPECIAL_TARGETS:-0}" != "1" && ( "${TARGET_ARG}" == "all" || "${TARGET_ARG}" == "ALL" ) ]]; then
  echo "=== Building special target: applesoc (ChefKiss Inferno) ==="
  aqemu_build_applesoc "${PREFIX}" "${JOBS}" || echo "WARN: applesoc build failed"

  echo "=== Building special target: reims (steelbrain Reims vGPU) ==="
  aqemu_build_reims "${PREFIX}" "${JOBS}" || echo "WARN: reims build failed"
fi

# Ensure applesoc executables in root (if any) are also in PREFIX/bin
for exe in "${PREFIX}"/*.exe; do
  if [[ -f "$exe" ]]; then
    mv -f "$exe" "${PREFIX}/bin/" 2>/dev/null || true
  fi
done

echo "Installed QEMU bundle to ${PREFIX}/bin"
ls -la "${PREFIX}"/bin/qemu-system-* "${PREFIX}"/bin/qemu-img* 2>/dev/null || true

aqemu_qemu_verify_install "${PREFIX}" "${VERIFY_TARGET}"
deploy_qemu_dlls "${PREFIX}"
echo "Windows on ARM QEMU build and runtime DLL deployment completed successfully!"
