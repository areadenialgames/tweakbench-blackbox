#!/bin/sh
# Build the effects for the pedal and pack them with the presets:  ./build.sh [effect names]
# Needs Docker on x86-64 Linux, Node, and a COMPUTE checkout with its compiler (its tools/setup-toolchain.sh). See README.md.
set -e; cd "$(dirname "$0")"; . ./paths.sh; mkdir -p out dist
docker run --rm -u "$(id -u):$(id -g)" -v "$COMPUTE":/w/compute -v "$TOOLCHAIN":/w/jieli/toolchain -v "$PWD":/w/tb rust:1-bookworm python3 /w/tb/tools/compile.py "$@"
if command -v node >/dev/null; then node --no-warnings tools/pack.mjs "$COMPUTE" out dist; fi
