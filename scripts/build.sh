#!/usr/bin/env bash
# Build BSB-LAN + hpctl for an ESP32 NodeMCU (Joy-It) BSB-LAN adapter.
#
#   scripts/build.sh                 local build, version "dev" (never auto-updates)
#   scripts/build.sh flash [ip]      build, then push it to a board over BSB-LAN's web OTA
#   VERSION=2026.12.1 scripts/build.sh   release build: also writes hpctl.signed.bin
#                                        (needs SIGNING_KEY=<private pem>) and manifest.json
#
# Output in build/out/: hpctl.bin (app), hpctl.factory.bin (full image for a first USB flash),
# and for releases hpctl.signed.bin + manifest.json.
set -euo pipefail
cd "$(dirname "$0")/.."
VERSION=${VERSION:-dev}
CLI=${ARDUINO_CLI:-./tools/arduino-cli}
CLI_CFG=${ARDUINO_CLI_CONFIG:-tools/arduino-cli.yaml}

# Sketch copy: keeps the BSB-LAN submodule clean.
SK=build/sketch/BSB_LAN
rm -rf build/sketch && mkdir -p build/sketch
cp -r vendor/BSB-LAN/BSB_LAN "$SK"
cp defs/BSB_LAN_custom_defs.h src/*.h "$SK/"
cp "$SK/BSB_LAN_config.h.default" "$SK/BSB_LAN_config.h"
printf '#define HPCTL_FW_VERSION "%s"\n' "$VERSION" > "$SK/hpctl_version.h"
python3 scripts/config_defaults.py "$SK"

"$CLI" --config-file "$CLI_CFG" compile --fqbn esp32:esp32:esp32 \
  --board-options PartitionScheme=min_spiffs \
  --build-property "compiler.cpp.extra_flags=-DUPDATE_SIGN" \
  --libraries "$SK/libraries" --build-path build/esp32 "$SK"

mkdir -p build/out
cp build/esp32/BSB_LAN.ino.bin build/out/hpctl.bin
cp build/esp32/BSB_LAN.ino.merged.bin build/out/hpctl.factory.bin
if [ "$VERSION" != dev ]; then
  : "${SIGNING_KEY:?release builds need SIGNING_KEY=<private key pem>}"
  SIGN=$(ls tools/arduino-data/packages/esp32/hardware/esp32/*/tools/bin_signing.py 2>/dev/null | head -1 || true)
  SIGN=${BIN_SIGNING:-$SIGN}
  ${PYTHON:-.venv/bin/python} "$SIGN" --bin build/out/hpctl.bin --key "$SIGNING_KEY" --out build/out/hpctl.signed.bin
  printf '{"version":"%s","file":"hpctl.signed.bin","sha256":"%s"}\n' \
    "$VERSION" "$(sha256sum build/out/hpctl.signed.bin | cut -d' ' -f1)" > build/out/manifest.json
fi
sha256sum build/out/*.bin

if [ "${1:-}" = flash ]; then
  ip=${2:?usage: scripts/build.sh flash <board ip>}
  curl -sS --max-time 120 -F "update=@build/out/hpctl.bin" "http://$ip:8080/update"
  echo; echo "flashed $ip; it answers again after 1-2 minutes"
fi
