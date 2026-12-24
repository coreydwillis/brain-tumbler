#!/bin/sh
# Builds the converter for leftover levels. It has no dependencies, so it runs on any distribution.
set -eu
cd "$(dirname "$0")/.."
mkdir -p brain_tumbler/native
g++ -std=c++17 -O2 -Wall -Wextra -static -o brain_tumbler/native/cut-levels native/levels/cut-levels.cpp
