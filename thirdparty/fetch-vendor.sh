#!/usr/bin/env bash
# Download third-party sources for ploutus under thirdparty/ (repo root).
#
# Run from repo root:
#   bash thirdparty/fetch-vendor.sh [options]
#
# Creates gitignored versioned trees (e.g. jsoncpp-1.9.5/) and symlinks
# (e.g. jsoncpp -> jsoncpp-1.9.5/) expected by cmake/PloutusThirdparty.cmake
# and thirdparty/CMakeLists.txt.
#
# When to run:
#   - Fresh clone: --spdlog-only (required for every build; spdlog is always bundled)
#   - Vendored build (-DPLOUTUS_USE_THIRDPARTY=ON -DPLOUTUS_USE_SYSTEM_LIBS=OFF):
#       --vendored-only or default (includes Catch2 header)
#   - Unit tests (-DPLOUTUS_BUILD_TESTS=ON): --catch-only
#   - Single missing library: --jsoncpp-only, --zeromq-only, etc.
#
# Idempotent: skips download when the versioned source tree already exists.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
FETCH_DIR="${ROOT}/.fetch"
CACHE="${FETCH_DIR}/cache"

# Pinned versions (must match thirdparty/CMakeLists.txt and cmake/PloutusThirdparty.cmake).
JSONCPP_VERSION="1.9.5"
ZEROMQ_VERSION="4.1.6"
PROTOBUF_VERSION="2.6.1"
RABBITMQ_C_VERSION="0.14.0"
SPDLOG_VERSION="1.15.0"
CATCH_VERSION="1.12.2"

JSONCPP_DIR="jsoncpp-${JSONCPP_VERSION}"
ZEROMQ_DIR="zeromq-${ZEROMQ_VERSION}"
PROTOBUF_DIR="protobuf-${PROTOBUF_VERSION}"
RABBITMQ_C_DIR="rabbitmq-c-${RABBITMQ_C_VERSION}"
SPDLOG_DIR="spdlog-${SPDLOG_VERSION}"
CATCH_DIR="catch-${CATCH_VERSION}"

JSONCPP_URL="https://github.com/open-source-parsers/jsoncpp/archive/${JSONCPP_VERSION}.tar.gz"
ZEROMQ_URL="https://github.com/zeromq/libzmq/releases/download/v${ZEROMQ_VERSION}/zeromq-${ZEROMQ_VERSION}.tar.gz"
PROTOBUF_URL="https://github.com/google/protobuf/archive/v${PROTOBUF_VERSION}.tar.gz"
RABBITMQ_C_URL="https://github.com/alanxz/rabbitmq-c/archive/v${RABBITMQ_C_VERSION}.tar.gz"
SPDLOG_URL="https://github.com/gabime/spdlog/archive/v${SPDLOG_VERSION}.tar.gz"
CATCH_URL="https://raw.githubusercontent.com/catchorg/Catch2/v${CATCH_VERSION}/single_include/catch.hpp"

need_cmd() {
    command -v "$1" >/dev/null 2>&1 || {
        echo "Missing required command: $1" >&2
        exit 1
    }
}

download_to() {
    local url="$1"
    local dest="$2"
    if command -v curl >/dev/null 2>&1; then
        curl -fsSL -o "${dest}" "${url}"
    elif command -v wget >/dev/null 2>&1; then
        wget -q -O "${dest}" "${url}"
    else
        echo "Need curl or wget to download vendor sources." >&2
        exit 1
    fi
}

fetch_and_extract() {
    local name="$1"
    local version="$2"
    local url="$3"
    local out_dir="$4"
    local archive="${CACHE}/${name}-${version}.tar.gz"

    if [[ -d "${ROOT}/${out_dir}" ]]; then
        echo "==> ${out_dir}/ already present — skip download"
        return 0
    fi

    mkdir -p "${CACHE}"
    if [[ ! -f "${archive}" ]]; then
        echo "==> Downloading ${name} ${version}..."
        download_to "${url}" "${archive}"
    else
        echo "==> Using cached ${archive}"
    fi

    echo "==> Extracting ${name} ${version}..."
    mkdir -p "${FETCH_DIR}/unpack"
    rm -rf "${FETCH_DIR}/unpack"/*
    tar -xzf "${archive}" -C "${FETCH_DIR}/unpack"

    local extracted=""
    extracted="$(find "${FETCH_DIR}/unpack" -mindepth 1 -maxdepth 1 -type d | head -1)"
    if [[ -z "${extracted}" ]]; then
        echo "ERROR: could not find extracted directory for ${name}" >&2
        exit 1
    fi
    mv "${extracted}" "${ROOT}/${out_dir}"
}

link_vendor_tree() {
    local versioned="$1"
    local link_name="$2"
    local target="${ROOT}/${versioned}"
    local link="${ROOT}/${link_name}"

    if [[ ! -d "${target}" ]]; then
        echo "ERROR: expected source tree ${versioned}/" >&2
        exit 1
    fi

    if [[ -L "${link}" ]]; then
        local current
        current="$(readlink "${link}")"
        if [[ "${current}" == "${versioned}" ]]; then
            echo "==> ${link_name}/ -> ${versioned}/ (ok)"
            return 0
        fi
        rm -f "${link}"
    elif [[ -e "${link}" ]]; then
        echo "ERROR: ${link} exists and is not a symlink to ${versioned}" >&2
        exit 1
    fi

    ln -sfn "${versioned}" "${link}"
    echo "==> ${link_name}/ -> ${versioned}/"
}

fetch_catch_header() {
    local dest="${ROOT}/${CATCH_DIR}/catch.hpp"

    if [[ -f "${dest}" ]]; then
        echo "==> ${CATCH_DIR}/catch.hpp already present — skip download"
        return 0
    fi

    mkdir -p "${ROOT}/${CATCH_DIR}"
    echo "==> Downloading Catch2 v${CATCH_VERSION} single header..."
    download_to "${CATCH_URL}" "${dest}"
}

fetch_jsoncpp() {
    need_cmd tar
    mkdir -p "${FETCH_DIR}" "${CACHE}"
    fetch_and_extract "jsoncpp" "${JSONCPP_VERSION}" "${JSONCPP_URL}" "${JSONCPP_DIR}"
    link_vendor_tree "${JSONCPP_DIR}" "jsoncpp"
}

fetch_zeromq() {
    need_cmd tar
    mkdir -p "${FETCH_DIR}" "${CACHE}"
    fetch_and_extract "zeromq" "${ZEROMQ_VERSION}" "${ZEROMQ_URL}" "${ZEROMQ_DIR}"
    link_vendor_tree "${ZEROMQ_DIR}" "zeromq"
}

fetch_protobuf() {
    need_cmd tar
    mkdir -p "${FETCH_DIR}" "${CACHE}"
    fetch_and_extract "protobuf" "${PROTOBUF_VERSION}" "${PROTOBUF_URL}" "${PROTOBUF_DIR}"
    link_vendor_tree "${PROTOBUF_DIR}" "protobuf"
}

fetch_rabbitmq_c() {
    need_cmd tar
    mkdir -p "${FETCH_DIR}" "${CACHE}"
    fetch_and_extract "rabbitmq-c" "${RABBITMQ_C_VERSION}" "${RABBITMQ_C_URL}" "${RABBITMQ_C_DIR}"
    link_vendor_tree "${RABBITMQ_C_DIR}" "rabbitmq-c"
}

fetch_spdlog() {
    need_cmd tar
    mkdir -p "${FETCH_DIR}" "${CACHE}"
    fetch_and_extract "spdlog" "${SPDLOG_VERSION}" "${SPDLOG_URL}" "${SPDLOG_DIR}"
    link_vendor_tree "${SPDLOG_DIR}" "spdlog"
}

fetch_vendored_libs() {
    fetch_spdlog
    fetch_jsoncpp
    fetch_zeromq
    fetch_protobuf
    fetch_rabbitmq_c
}

usage() {
    cat <<EOF
Usage: $(basename "$0") [options]

Download sources into thirdparty/ (versioned dirs + symlinks for CMake).

Options (combine only one selective group, or use default):
  (default)        All vendored libs (spdlog, jsoncpp, zeromq, protobuf, rabbitmq-c)
                   plus Catch2 v${CATCH_VERSION} single header.
  --vendored-only  Same as default but skip Catch2 (for offline / vendored builds only).
  --spdlog-only    spdlog v${SPDLOG_VERSION} only (required on every fresh clone).
  --jsoncpp-only   jsoncpp v${JSONCPP_VERSION} only.
  --zeromq-only    zeromq v${ZEROMQ_VERSION} only.
  --protobuf-only  protobuf v${PROTOBUF_VERSION} only.
  --rabbitmq-only  rabbitmq-c v${RABBITMQ_C_VERSION} only.
  --catch-only     Catch2 v${CATCH_VERSION} single header (for -DPLOUTUS_BUILD_TESTS=ON).

When to run:
  Fresh clone (any build):
    bash thirdparty/fetch-vendor.sh --spdlog-only

  Switch to vendored libs (jsoncpp / zeromq / rabbitmq-c / protobuf together):
    bash thirdparty/fetch-vendor.sh --vendored-only
    cmake .. -DPLOUTUS_USE_THIRDPARTY=ON -DPLOUTUS_USE_SYSTEM_LIBS=OFF

  Unit tests only (system libs + bundled spdlog):
    bash thirdparty/fetch-vendor.sh --catch-only

Pinned versions match thirdparty/CMakeLists.txt:
  jsoncpp ${JSONCPP_VERSION}, zeromq ${ZEROMQ_VERSION}, protobuf ${PROTOBUF_VERSION},
  rabbitmq-c ${RABBITMQ_C_VERSION}, spdlog ${SPDLOG_VERSION}, Catch ${CATCH_VERSION}.

Notes:
  - spdlog is always bundled; system spdlog-devel is not used.
  - rabbitmq-c ${RABBITMQ_C_VERSION} requires CMake >= 3.22 when building vendored.
  - protobuf ${PROTOBUF_VERSION} uses the CMake wrapper under ${PROTOBUF_DIR}/.
  - Downloads are cached under thirdparty/ (repo root).fetch/cache/ (gitignored).
EOF
}

main() {
    local catch_only=0
    local spdlog_only=0
    local jsoncpp_only=0
    local zeromq_only=0
    local protobuf_only=0
    local rabbitmq_only=0
    local vendored_only=0
    local selective=0

    for arg in "$@"; do
        case "${arg}" in
            --catch-only) catch_only=1; selective=1 ;;
            --spdlog-only) spdlog_only=1; selective=1 ;;
            --jsoncpp-only) jsoncpp_only=1; selective=1 ;;
            --zeromq-only) zeromq_only=1; selective=1 ;;
            --protobuf-only) protobuf_only=1; selective=1 ;;
            --rabbitmq-only) rabbitmq_only=1; selective=1 ;;
            --vendored-only) vendored_only=1; selective=1 ;;
            -h|--help) usage; exit 0 ;;
            *)
                echo "Unknown argument: ${arg}" >&2
                usage >&2
                exit 1
                ;;
        esac
    done

    local flag_count=$((catch_only + spdlog_only + jsoncpp_only + zeromq_only + protobuf_only + rabbitmq_only + vendored_only))
    if [[ "${flag_count}" -gt 1 ]]; then
        echo "Use at most one of --catch-only, --spdlog-only, --jsoncpp-only, --zeromq-only," >&2
        echo "--protobuf-only, --rabbitmq-only, --vendored-only." >&2
        exit 1
    fi

    if [[ "${catch_only}" -eq 1 ]]; then
        fetch_catch_header
        echo ""
        echo "Catch2 v${CATCH_VERSION} header ready: ${ROOT}/${CATCH_DIR}/catch.hpp"
        echo "Configure tests: cmake .. -DPLOUTUS_BUILD_TESTS=ON && cmake --build . --target ut && ctest -R ploutus_ut"
        return 0
    fi

    if [[ "${spdlog_only}" -eq 1 ]]; then
        fetch_spdlog
        echo ""
        echo "spdlog v${SPDLOG_VERSION} ready: ${ROOT}/${SPDLOG_DIR}/"
        echo "  symlink: spdlog/ -> ${SPDLOG_DIR}/"
        return 0
    fi

    if [[ "${jsoncpp_only}" -eq 1 ]]; then
        fetch_jsoncpp
        echo ""
        echo "jsoncpp v${JSONCPP_VERSION} ready: ${ROOT}/${JSONCPP_DIR}/"
        echo "  symlink: jsoncpp/ -> ${JSONCPP_DIR}/"
        echo "Use with: cmake .. -DPLOUTUS_USE_THIRDPARTY=ON -DPLOUTUS_USE_SYSTEM_LIBS=OFF"
        return 0
    fi

    if [[ "${zeromq_only}" -eq 1 ]]; then
        fetch_zeromq
        echo ""
        echo "zeromq v${ZEROMQ_VERSION} ready: ${ROOT}/${ZEROMQ_DIR}/"
        echo "  symlink: zeromq/ -> ${ZEROMQ_DIR}/"
        return 0
    fi

    if [[ "${protobuf_only}" -eq 1 ]]; then
        fetch_protobuf
        echo ""
        echo "protobuf v${PROTOBUF_VERSION} ready: ${ROOT}/${PROTOBUF_DIR}/"
        echo "  symlink: protobuf/ -> ${PROTOBUF_DIR}/"
        return 0
    fi

    if [[ "${rabbitmq_only}" -eq 1 ]]; then
        fetch_rabbitmq_c
        echo ""
        echo "rabbitmq-c v${RABBITMQ_C_VERSION} ready: ${ROOT}/${RABBITMQ_C_DIR}/"
        echo "  symlink: rabbitmq-c/ -> ${RABBITMQ_C_DIR}/"
        echo "Requires CMake >= 3.22 when building vendored."
        return 0
    fi

    if [[ "${vendored_only}" -eq 1 ]] || [[ "${selective}" -eq 0 ]]; then
        fetch_vendored_libs
        if [[ "${vendored_only}" -eq 0 ]]; then
            fetch_catch_header
        fi

        echo ""
        echo "Vendor sources ready under ${ROOT}/"
        echo "  ${JSONCPP_DIR}/  ${ZEROMQ_DIR}/  ${PROTOBUF_DIR}/  ${RABBITMQ_C_DIR}/  ${SPDLOG_DIR}/"
        if [[ "${vendored_only}" -eq 0 ]]; then
            echo "  ${CATCH_DIR}/"
        fi
        echo "  symlinks: jsoncpp/ zeromq/ protobuf/ rabbitmq-c/ spdlog/"
        echo ""
        echo "Configure with vendored libs:"
        echo "  cmake .. -DPLOUTUS_USE_THIRDPARTY=ON -DPLOUTUS_USE_SYSTEM_LIBS=OFF"
        echo ""
        echo "protobuf ${PROTOBUF_VERSION} is built via CMake wrapper in thirdparty/${PROTOBUF_DIR}/."
        echo "rabbitmq-c ${RABBITMQ_C_VERSION} requires CMake >= 3.22 when building."
        if [[ "${vendored_only}" -eq 0 ]]; then
            echo "Catch2 header: ${ROOT}/${CATCH_DIR}/catch.hpp (tests: -DPLOUTUS_BUILD_TESTS=ON)"
        fi
        return 0
    fi
}

main "$@"
