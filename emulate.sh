#!/bin/sh
# Check the built effects on the real firmware in COMPUTE's emulator:  ./emulate.sh effects|presets|startup [names or numbers]
set -e; cd "$(dirname "$0")"; . ./paths.sh; mkdir -p out/home
docker run --rm -u "$(id -u):$(id -g)" -v "$COMPUTE":/w/compute -v "$PWD/out/home":/w/home -v "$PWD":/w/tb rust:1-bookworm python3 /w/tb/tools/emulate.py "$@"
