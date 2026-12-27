#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

if [ "$#" -eq 0 ]; then
  CMD="make -j\$(nproc)"
else
  CMD="$*"
fi

TTY_FLAG=""
if [ -t 0 ] && [ -t 1 ]; then
  TTY_FLAG="-it"
fi

podman run --rm $TTY_FLAG \
  -v "$ROOT_DIR:/work:Z" \
  -w /work \
  localhost/godfield-3ds-builder:latest \
  bash -c "$CMD"
