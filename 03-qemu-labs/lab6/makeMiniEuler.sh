#!/bin/sh
set -eu
cd "$(dirname "$0")"
cmake -S src -B build
cmake --build build "$@"
