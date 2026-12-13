#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Independent, firmware-free protocol regression tests; no Android SDK needed.
set -eu
cd "$(dirname "$0")/.."
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
P=app/src/dev/idroid/panel
javac -Xlint:all -Werror -d "$OUT" \
    "$P/DuoFrameState.java" "$P/DuoHingeState.java" "$P/FoldDisplayState.java" \
    "$P/DuoGpuPolicy.java" "$P/DuoInstallLayout.java" "$P/DiagnosticCommand.java" \
    scripts/tests/DuoFrameStateTest.java scripts/tests/DuoHingeStateTest.java \
    scripts/tests/FoldDisplayStateTest.java scripts/tests/DuoGpuPolicyTest.java \
    scripts/tests/DuoInstallLayoutTest.java scripts/tests/DiagnosticCommandTest.java
for test in DuoFrameStateTest DuoHingeStateTest FoldDisplayStateTest DuoGpuPolicyTest DuoInstallLayoutTest DiagnosticCommandTest; do
    java -cp "$OUT" "dev.idroid.panel.$test"
done
for test in formatter_trace bsd_disk duo_host_display duo_display_route duo_hinge duo_touch duo_gpu_mode duo_scanout duo_lr_compat duo_cssc duo_cache_text duo_macho duo_fixups; do
    "${CXX_HOST:-c++}" -std=c++20 -Wall -Wextra -Werror -fno-exceptions -fno-rtti \
        -fsanitize=undefined -fno-sanitize-recover=all "tests/host/${test}_test.cpp" -o "$OUT/$test"
    "$OUT/$test"
done
# Private mapping/slide diagnostics, including transactional failure.
"${CXX_HOST:-c++}" -std=c++20 -Wall -Wextra -Werror -fno-exceptions -fno-rtti \
    -fsanitize=undefined -fno-sanitize-recover=all tests/host/duo_mapping_test.cpp kernel/duo_mapping.cpp -o "$OUT/duo_mapping"
"$OUT/duo_mapping"
# Exercise placement diagnostics, rollback and anonymous fallback under fault injection.
"${CXX_HOST:-c++}" -std=c++20 -Wall -Wextra -Werror -fno-exceptions -fno-rtti \
    -fsanitize=undefined -fno-sanitize-recover=all tests/host/duo_placement_test.cpp kernel/duo_mapping.cpp kernel/duo_placement.cpp \
    -Wl,--wrap=mremap -Wl,--wrap=mprotect -o "$OUT/duo_placement"
"$OUT/duo_placement"
