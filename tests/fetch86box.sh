#!/bin/bash
# Downloads 86Box 7.0-beta into .cache (for tests only). ROMs are separate, see PUPPET_ROMS in tests/emu.py.
set -euo pipefail
D="$(cd "$(dirname "$0")/.." && pwd)/.cache/86box-7.0-beta"; [ ! -d "$D/86Box.app" ] || { echo "Already in $D"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
curl -fL --retry 2 -o "$T/b.zip" https://github.com/86Box/86Box/releases/download/v7.0-beta/86Box-macOS-x86_64+arm64-b12316.zip
mkdir -p "$D"; ditto -xk "$T/b.zip" "$D"; ls "$D"
