#!/bin/sh
# Build KLP Darkvave. fm1-base lives in base/, felucca-bsp in base/bsp/.
# See README.md for the toolchain and the SDK.
exec python3 base/tools/build.py app "$@"
