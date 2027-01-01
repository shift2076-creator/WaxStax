#!/usr/bin/env bash
# Builds WaxStax inside the container. Use --run to start it afterwards.
set -euo pipefail

cd "$(dirname "$0")/.."

# Re-run inside the Distrobox container when started on the host.
if [[ -z "${CONTAINER_ID:-}" ]] && command -v distrobox >/dev/null; then
    exec distrobox enter waxstax -- "$PWD/scripts/build.sh" "$@"
fi

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build

if [[ "${1:-}" == "--run" ]]; then
    exec build/WaxStax_artefacts/Release/WaxStax
fi
