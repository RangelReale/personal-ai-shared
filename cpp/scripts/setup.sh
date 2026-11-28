#!/bin/sh
# Downloads the prebuilt Qt that cpp/ builds and tests against. It goes into the folder named by
# the QT_ROOT environment variable, for a Qt folder that several projects share, or else into
# cpp/.qt/. Requires uv (https://docs.astral.sh/uv/). Keep QT_VERSION in step with
# setup.ps1 and CMakePresets.json.

set -eu

QT_VERSION=6.10.3
case "$(uname -s)" in
    Darwin) QT_HOST=mac; QT_ARCH=clang_64; QT_ARCH_DIR=macos ;;
    *) QT_HOST=linux; QT_ARCH=linux_gcc_64; QT_ARCH_DIR=gcc_64 ;;
esac

ROOT=$(cd "$(dirname "$0")/.." && pwd)
QT_INSTALL_ROOT=${QT_ROOT:-$ROOT/.qt}
QT_DIR="$QT_INSTALL_ROOT/$QT_VERSION/$QT_ARCH_DIR"

if [ -d "$QT_DIR/lib/cmake/Qt6" ]; then
    echo "Qt $QT_VERSION already installed at $QT_DIR"
    exit 0
fi

if ! command -v uvx >/dev/null 2>&1; then
    echo "uv is required. Install it from https://docs.astral.sh/uv/ and run this script again." >&2
    exit 1
fi

uvx --from aqtinstall aqt install-qt "$QT_HOST" desktop "$QT_VERSION" "$QT_ARCH" -O "$QT_INSTALL_ROOT" --archives qtbase

echo "Qt $QT_VERSION installed at $QT_DIR"
