#!/bin/sh
# Configure and build Mesa Amber 21.3 with only the classic savage DRI2 driver
# on NetBSD 11.1 i386 (or cross-build environment).

set -eu

ROOT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
MESA_AMBER="${MESA_AMBER:-$ROOT_DIR/upstream/mesa-amber}"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build/mesa-amber-netbsd}"
PREFIX="${PREFIX:-/usr/local/mesa-amber-savage}"

if [ ! -f "$MESA_AMBER/meson.build" ]; then
    echo "Mesa Amber tree not found at $MESA_AMBER. Run scripts/fetch-upstreams.sh first." >&2
    exit 1
fi

meson setup "$BUILD_DIR" "$MESA_AMBER" \
    --prefix="$PREFIX" \
    --buildtype=release \
    -Damber=true \
    -Ddri-drivers=savage \
    -Dgallium-drivers= \
    -Dvulkan-drivers= \
    -Dplatforms=x11 \
    -Dglx=dri \
    -Degl=disabled \
    -Dgles1=disabled \
    -Dgles2=disabled \
    -Dllvm=disabled \
    -Dshared-glapi=enabled \
    -Ddri-drivers-path="$PREFIX/lib/dri"

ninja -C "$BUILD_DIR"
echo "Build complete. Install with: sudo ninja -C $BUILD_DIR install"
echo "Test native NetBSD OpenGL with:"
echo "  LIBGL_DRIVERS_PATH=$PREFIX/lib/dri LD_LIBRARY_PATH=$PREFIX/lib glxinfo | head -n 30"
