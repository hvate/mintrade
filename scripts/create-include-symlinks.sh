#!/usr/bin/env bash
# Create include/ploutus/<module>/ symlinks → src/core/<module>/
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CORE="${ROOT}/src/core"
INC="${ROOT}/include/ploutus"

modules=(time interface log exchange signal trade protobuf utils pricer bridge conf)

mkdir -p "${INC}"
for mod in "${modules[@]}"; do
    src="${CORE}/${mod}"
    link="${INC}/${mod}"
    if [[ ! -d "${src}" ]]; then
        echo "skip: src/core/${mod}/ missing" >&2
        continue
    fi
    if [[ -e "${link}" && ! -L "${link}" ]]; then
        echo "error: ${link} exists and is not a symlink" >&2
        exit 1
    fi
    rel="$(realpath --relative-to="${INC}" "${src}")"
    ln -sfn "${rel}" "${link}"
    echo "include/ploutus/${mod} -> ${rel}"
done

echo "Done. Configure with CMake also runs ploutus_ensure_public_include_symlinks()."
