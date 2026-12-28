#!/bin/sh
# Install savagedrmkms into upstream/netbsd-src and the savage DRI2/GEM driver
# into upstream/mesa-amber.

set -eu

ROOT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
NETBSD_SRC="${NETBSD_SRC:-$ROOT_DIR/upstream/netbsd-src}"
MESA_AMBER="${MESA_AMBER:-$ROOT_DIR/upstream/mesa-amber}"

if [ -d "$NETBSD_SRC/sys/external/bsd/drm2" ]; then
    echo "==> Installing savagedrmkms into $NETBSD_SRC..."
    DST_K="$NETBSD_SRC/sys/external/bsd/drm2/savage"
    mkdir -p "$DST_K/include/hw" "$DST_K/include/uapi/drm"
    cp "$ROOT_DIR/kernel/netbsd-drm2-savage/"*.c "$DST_K/"
    cp "$ROOT_DIR/kernel/netbsd-drm2-savage/"*.h "$DST_K/"
    cp "$ROOT_DIR/kernel/netbsd-drm2-savage/files.savagedrmkms" "$DST_K/"
    cp "$ROOT_DIR/include/hw/"*.h "$DST_K/include/hw/"
    cp "$ROOT_DIR/include/uapi/drm/savage_kms_drm.h" "$DST_K/include/uapi/drm/"
    cp "$ROOT_DIR/kernel/netbsd-drm2-savage/SAVAGE_T23" \
        "$NETBSD_SRC/sys/arch/i386/conf/SAVAGE_T23"

    # Register files.savagedrmkms in sys/conf/files if not already present
    if ! grep -q "files.savagedrmkms" "$NETBSD_SRC/sys/conf/files"; then
        echo 'include "external/bsd/drm2/savage/files.savagedrmkms"' \
            >> "$NETBSD_SRC/sys/conf/files"
    fi
    echo "    NetBSD kernel driver installed."
else
    echo "Skipping NetBSD src (not found at $NETBSD_SRC)."
fi

if [ -d "$MESA_AMBER/src/mesa/drivers/dri" ]; then
    echo "==> Installing Mesa Amber savage DRI2 driver into $MESA_AMBER..."
    DST_M="$MESA_AMBER/src/mesa/drivers/dri/savage"
    mkdir -p "$DST_M/include/hw" "$DST_M/include/uapi/drm"
    cp "$ROOT_DIR/mesa-amber-savage/"*.c "$DST_M/"
    cp "$ROOT_DIR/mesa-amber-savage/"*.h "$DST_M/"
    cp "$ROOT_DIR/mesa-amber-savage/meson.build" "$DST_M/"
    cp "$ROOT_DIR/include/hw/"*.h "$DST_M/include/hw/"
    cp "$ROOT_DIR/include/uapi/drm/savage_kms_drm.h" "$DST_M/include/uapi/drm/"

    echo "    Apply mesa-amber-21.3-enable-savage.patch manually if fuzz occurs:"
    echo "      (cd $MESA_AMBER && git apply --check $ROOT_DIR/mesa-amber-savage/patches/mesa-amber-21.3-enable-savage.patch)"
else
    echo "Skipping Mesa Amber (not found at $MESA_AMBER)."
fi
