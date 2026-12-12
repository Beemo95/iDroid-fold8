#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
cd "$(dirname "$0")/../.."
SDK=${ANDROID_HOME:-$HOME/dev/env/android-sdk}
NDK=${ANDROID_NDK:-$SDK/ndk/29.0.14206865}
set -- "$NDK"/toolchains/llvm/prebuilt/*/bin/aarch64-linux-android29-clang
CC=$1
[ -x "$CC" ] || { echo "Android NDK compiler not found: $CC" >&2; exit 1; }
mkdir -p build/android
"$CC" -std=c11 -O2 -Wall -Wextra -Werror -fPIE -pie tools/duo-probe/main.c tools/duo-probe/fixtures.S -o build/android/duo-probe
printf '%s\n' 'Built build/android/duo-probe; native execution requires an arm64 Android device.'
