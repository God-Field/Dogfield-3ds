#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

podman build -t localhost/godfield-3ds-builder:latest -f "$ROOT_DIR/docker/Containerfile" "$ROOT_DIR/docker"
