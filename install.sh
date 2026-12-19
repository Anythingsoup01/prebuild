#!/bin/sh
# Builds Prebuild from this folder and installs it to ~/.local/bin
#
#   ./install.sh            Build and install the code as it is now
#   ./install.sh --update   Get the latest changes with git first
#
# To install somewhere else: PREFIX=/usr/local ./install.sh
set -e
cd "$(dirname "$0")"

case "$1" in
  "") ;;
  --update)
    # Stops here if your branch has commits of its own that don't fit the latest changes
    git pull --ff-only
    # Start over, since the update can change this script too
    exec ./install.sh
    ;;
  *)
    echo "Usage: ./install.sh [--update]" >&2
    exit 1
    ;;
esac

bin="${PREFIX:-$HOME/.local}/bin"

cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release -j

mkdir -p "$bin"
install -m 755 build/release/prebuild "$bin/prebuild"
echo "Installed to $bin/prebuild"

case ":$PATH:" in
  *":$bin:"*) ;;
  *) echo "Note: $bin is not on your PATH" ;;
esac
