# Fold8 delivery phases

Goal: a real V68AP iPhone19,4 guest on Galaxy Z Fold8, without root, with hardware rendering and native guest folding. Preserve upstream phone/Watch paths. Use fold8/dev; keep main clean. Reference Duo work is pinned at 6997d45, not evidence of successful Duo boot.

| Phase | Work | Exit criterion | Current state |
| --- | --- | --- | --- |
| 00 | Upstream baseline and reproducible APK | Build and launch stock guest on Fold8 | Source baseline only |
| 01 | Host continuity | Cover/inner presentation and touch across folds without guest restart | Initial code, device untested |
| 02 | Raw firmware staging | Actual pinned IPSW, identity, x1 cache and original words verified | Initial code, actual firmware untested |
| 03A | ISA hardware diagnosis | Native scalar CPA and PAuth_LR probe results on Fold8 | Probe source added |
| 03B | ISA compatibility | Unsupported instructions handled with verified semantics, including authentication failure; guest-mode PAC configuration accounted for | Partial scalar fallback; native address PAC policy and PAuth_LR decoder/probe implemented; native compatibility unverified |
| 04A | Read-only x1 cache and image analysis | Selected family, mappings, slide tables and image bounds validated on real cache | Partial: cache catalog/mapping/v5 chains and QuartzCore image ownership implemented; real input pending |
| 04B | x1 loader | Correct mappings and relocations, no legacy offsets; isolated guest executable starts | Partial: x1 staging and reserved VM placement diagnostics wired; native device checks and guest entry pending |
| 05A | Device identity and IOKit | Separate V68AP root/data; correct sysctl and registry; launchd runs | Partial: separate System/Cryptex, identity, registry and Data directory layout implemented; disk formatting and launchd pending |
| 05B | CPU-rendered guest | backboardd and SpringBoard render and accept input | Pending |
| 06 | GPU | Adreno/Vulkan draws real Duo guest frames | Pending |
| 07 | Guest folding | Separate display services, hinge state, native guest layout and touch, no restart | Pending |
| 08 | Release | Signed APK; Fold8 boot/app/fold test; regression checks | Pending |

Implementation does not mean acceptance. Keep the V68AP boot restriction until the dependent phases are actually ready. Do not treat native host capability as proof that guest-mode behavior is identical. Do not copy legacy hardcoded cache offsets into V68AP. No firmware binaries in git.

## Phase 03A — native probe

```sh
sh tools/duo-probe/build.sh
adb push build/android/duo-probe /data/local/tmp/duo-probe
adb shell chmod 755 /data/local/tmp/duo-probe
adb shell /data/local/tmp/duo-probe
```

The executable probes ADDPT, SUBPT, MADDPT, MSUBPT and valid/wrong-PC-modifier PAuth_LR returns for keys A and B. Each case is isolated in a child, with a timeout and no core dumps. It does not change PAC settings or open firmware. A positive PAC verdict requires valid returns and a fault on both wrong signing-site cases; unsupported or ambiguous signals remain not proven. This is a deliberately narrow native test, not full ISA coverage or proof of in-app behavior under ikernel's guest settings.

Reference: Arm DDI0487 RETAASPPC/RETABSPPC, DDI0602 PACIASPPC/PACIBSPPC; compare the reference fork's tools/v68-probe/return.S and pac-lr-darwin.c. The reference software PAC format does not authenticate native signatures. Do not mix those formats or simply skip authentication.

Local build checks for this change: host C compilation with warnings as errors, AArch64 assembly compilation and ELF symbols, shell syntax. Full Android NDK link and real device execution remain untested.

## Phase 04A — raw cache layout

`fwprep duo-inspect CACHE_DIR` runs the pinned UUID, catalog, per-subcache UUID/VM offset, mapping bounds, v5 page-chain and original instruction word checks without re-extracting the IPSW. Staging now calls the same inspector. The parser uses bounded reads and does not rewrite or map the guest. It is based on Apple's [dyld_cache_format.h](https://github.com/apple-oss-distributions/dyld/blob/main/include/mach-o/dyld_cache_format.h) and the existing v5 decoder. Synthetic tests cover correct layout, unchanged input, wrong UUID, out-of-page chain, missing/unlisted subcache. Actual 24B91034 cache, image text ownership and entire fwprep build are not yet validated. This does not enable the V68AP loader or apply relocations.

The layout inspector now supplies a sorted VM-to-file index to the QuartzCore image inspector. The latter checks the main image-text catalog, exact Mach-O install name, ARM64 dylib load commands, executable __TEXT and instruction-section ownership of all candidate sites before original-word checks. It does not validate every image or make the cache executable. Tests are provided for image identity, section bounds, address lookup and invalid catalogs; real firmware and full build remain unverified.

## Phase 04B-1 — v5 relocation core

`kernel/duo_fixups.h` decodes ordinary and authenticated shared-cache pointers using the [Apple dyld fixup-chains header](https://github.com/apple-oss-distributions/dyld/blob/main/include/mach-o/fixup-chains.h), preserves high8 and signing metadata, and applies a v5 slide table to private memory. A real signer must supply authenticated results; no production signer is selected. A failed page remains unchanged; a mapping failure requires discarding that private mapping. This is not yet wired to `map_shared_cache`. The host C++20 test was executed with UBSan and warnings as errors; the signing callback in the test is a mock, not evidence of valid PAC. Actual firmware and Android execution remain unverified. Next: private file-backed mapping, lifetime and rollback, then guest signer integration before enabling boot.

## Phase 04B-2 — transactional private mappings

`duo_mapping::Set` validates a batch of borrowed read-only regular-file descriptors and guest ranges, stages file-backed MAP_PRIVATE views, applies the existing v5 relocation core, and makes the staged views read-only. Overlap, invalid file bounds, alignment, writable/executable protection and failed fixups reject the batch; RAII releases new views without replacing the previous batch. No fixed guest mapping or execution is enabled. The caller must keep source files stable while views exist. The host C++20 test used actual temporary files and mmap with UBSan, warnings-as-errors, -fno-exceptions and -fno-rtti; it passed. Android NDK, real firmware and PAC signer remain unverified.

## Phase 04B-3 — x1 catalog to staging

The native loader reads the pinned main UUID, subcache catalog and mapping/slide tables, validates guest range, dynamic region and dyld header/entry, then calls the transactional staging core. `ikernel --duo-cache-stage-check CACHE_DIR` is a standalone diagnostic; it has no PAC signer, so authenticated chains are rejected. No fixed-address mapping, guest initialization, legacy patches or execution is enabled. Source files must remain stable during the call. Android build, actual firmware and signer integration remain unverified. The boot gate is unchanged.

Host integration test `tests/host/duo_loader_test.cpp` passed with C++20, UBSan, -Wall -Wextra -Werror, -fno-exceptions and -fno-rtti. It uses synthetic main/subcache files, actual private mmap, v5 fixups and rejects bad UUID, missing signer, non-executable entry, overlapping dynamic region and invalid suffix without replacing previous views. It does not prove real cache compatibility or guest execution.

## Phase 04B-3b — reserved guest placement

The staging set can now transfer its file-backed views to already reserved, unused guest addresses with mremap, apply final protections and publish allocator marks only after every move succeeds. If a move fails, both prior destinations and the failed destination are restored to PROT_NONE before staging views are discarded. The VM adapter requires exclusive initialization after reserve_all; it is compiled but not called by the active boot path. Host placement and existing loader integration tests passed (C++20, UBSan, warnings as errors, no exceptions/RTTI). The placement test injects a second move failure after removing its destination, verifies both reservations are restored, and checks source file integrity after successful placement. Guest adapter compiled to a host object; full Android linkage and real firmware remain unverified. No production PAC signer or actual guest entry yet.

## Phase 04B-4a — native IA/DA signer

Implemented arm64e diversity blending (per [LLVM Pointer Authentication](https://llvm.org/docs/PointerAuth.html)), native PACIA/PACDA signing and AUTIA/AUTDA positive round-trip checks. `ikernel --duo-pac-check` checks HWCAP and the enabled-key mask without changing any key. `ikernel --duo-cache-pac-stage-check CACHE_DIR` uses the checked thread's native signer in private staging only. The unsigned stage-check retains its original behavior. No guest boot, key reset or legacy policy changes. The native signing context must remain stable; shared-cache signing, fork/thread key lifecycle, guest-mode PAC and PAuth_LR compatibility still require Android testing. Host modifier/non-ARM rejection test passed using the matching Pointer declaration in a minimal test header, and AArch64 assembly compiled with four function symbols. Native ARM C++ path, Android linkage and PAC instructions were NOT executed. See Linux PR_PAC_GET_ENABLED_KEYS and arm64e ABI docs. This is not a complete PAuth_LR implementation.

## Phase 04B-4b — guest PAC domain policy

V68AP/iPhone19,4 selects a separate native address-PAC policy; partial identity matches fail closed. Initial capture requires enabled IA, IB, DA and DB keys and successful native round trips. Guest threads, fork boundaries and guest exec check the domain against diagnostic signatures held in process memory. No key material is logged, no keys are reset, and legacy phone/Watch key handling remains in place. The legacy unsigned address-PAC SIGILL fallback is disabled for Duo. Linux documents keys shared by threads and inherited across fork, while real host exec creates a new key domain: https://docs.kernel.org/arch/arm64/pointer-authentication.html . iDroid guest exec does not call host exec. `ikernel --duo-pac-lifecycle-check` probes the real fork and pthread paths on a native device, but it has not been run on Android. The x86 policy test passed with C++20, UBSan and warnings-as-errors; AArch64 assembly compiled and eight PAC function symbols were inspected. Native ARM policy execution, Android integration build, PAuth_LR and actual Duo boot remain unverified. Keep the V68AP loader restriction.

## Phase 04B-4c — explicit PAuth_LR instruction coverage

Added decoding of 16 explicit signing/authentication/return forms plus PACM, including register and immediate operands and A/B keys. The Duo SIGILL path now identifies trapped explicit instructions and reports the missing compatible fallback without changing guest registers or bypassing authentication. The standalone ARM64 probe covers ten additional positive paths: immediate authentication, non-branch sign plus register authentication, register return, PACM with legacy signing hints, and X17/X16/X15 sign/auth for both keys. Existing wrong-site return tests remain required. ARM's published instruction semantics (https://www.scs.stanford.edu/~zyedidia/arm64/retasppc_imm.html and related PAuth_LR forms) require two independent modifiers. The reference fork's software signatures are not interchangeable with native signatures; PACM can also be a NOP on older CPUs, so a trap-only substitution is insufficient. No unsupported-host emulation is enabled. Host decoder test passed with C++20 and UBSan; probe C compiled and AArch64 object disassembly checked. Full Android link and native probe execution have not been performed. If Fold8 lacks PAuth_LR or PACM behavior, a consistent translation strategy across all affected images and hints is required before boot. The V68AP loader gate is retained.

## Cross-phase device diagnostics — final user handoff

The existing Settings log ZIP exporter now has a separate **Duo diagnostics and logs** action. It runs the packaged CPU probe, native PAC and fork/thread checks in the Android app sandbox with bounded waits, adds display modes and hinge-sensor availability, then attaches `fold8-diagnostics.txt` to the standard boot/GPU/fwprep/crash/logcat ZIP. The setup screen links to Settings even before firmware installation. No firmware files are collected by the new probe, no upload occurs automatically, and the existing logs may contain personal details (review before sharing). This is intentionally user-initiated, not run at every boot. The Java command runner test passed on a host with real subprocesses; APK integration and Android execution are not verified. Native results and actual firmware/boot logs remain acceptance gates; the user will test once the final test APK is ready.

## Phase 05A-1 — isolated Duo root preparation

`fwprep duo-prepare-root -ipsw FILE -out NEW_DIR` shares the pinned IPSW/manifest/device-tree validation with `duo-stage`, extracts System and OS Cryptex to a fresh separate root, verifies x1 cache and launchd presence, checks the extracted SystemVersion and emits the V68AP identity for ikernel. The new path checks do not follow symlinks at the host paths used for subsequent extraction and metadata writes; if the real firmware uses aliases there, explicit guest-aware resolution will be needed. The existing general APFS extractor is reused. The new command does not create a registry, disk image or boot marker, run legacy cache preparation or start any guest executable. Failed or incomplete output is retained for diagnosis; no existing installation is removed. The reference profile provides the initial cover geometry and kernel string, not independently validated on actual IPSW here. Host `TestDuoRootPaths` and `TestDuoIdentityText` passed with the pinned profile; full Go/Android build and actual IPSW extraction remain NOT RUN. V68AP boot gate remains in place.

## Phase 05A-2 — V68 registry profile

Added a distinct V68 registry selection and stamp, validated model/board pair, profile-backed chip/board placeholder fills, and preservation of the original dual-panel device tree. Duo does not inherit D27-specific placeholder serial, regulatory model, fuse overrides or camera service. Only the existing disp0 framebuffer shim is published; dispsec is retained as device-tree metadata until the second display runtime exists. Common virtual storage identifiers remain unchanged for compatibility with the existing storage code; they are not device identifiers measured from Duo hardware. The fresh-root preparation command now writes the registry and retained device tree after validation. Registry refresh preserves the pinned Duo identity and rejects mixed model/board pairs. The two standalone Go profile tests passed; the complete registry integration, real IPSW and Android build remain unverified. Data preparation and boot are still gated.

## Phase 05A-3 — Data directories and reserved VM diagnostic

Fresh Duo root preparation now creates the runtime Data directory layout using the existing checked directory walker, applies tmp/keybag directory permissions, and adds a guest UTC timezone symlink only if absent. It preserves existing user files and timezone settings. No disk formatting, APFS marker, completed setup state, launchd edits or guest executable launch is performed. Two host Go tests passed with the actual existing path helpers and pinned profile (directory modes, repeated preparation, preserved data, symlink rejection). `ikernel --duo-cache-placement-check CACHE_DIR` separately reserves the guest VM before staging, uses the existing checked native IA/DA signer and transfers the mappings into the VM allocator, reporting the dyld entry without executing it. This new command is source-integrated only: Android linkage, native placement on the real cache, dynamic-region ABI and executable entry remain unverified. Keep the normal V68AP boot restriction.

## Phase 05A-4a — dynamic region and runtime preparation

Added a separate v3 dynamic-region builder with x1 cache and Cryptex paths, guest filesystem ID, main-cache inode, zero baseline variant flags and read-only VM placement. Layout follows Apple's public `DynamicRegion` declaration (https://github.com/apple-oss-distributions/dyld/blob/main/common/DyldSharedCache.h) and the existing reference loader; actual V68 dyld ABI consumption remains unverified. The root-based `ikernel --duo-runtime-check ROOT` diagnostic validates the pinned identity, stages the x1 cache with native IA/DA signing, compares the main file identity against the opened cache descriptor, places cache mappings, creates the dynamic region, and publishes SharedCache metadata including the dyld entry. It does not execute dyld, apply legacy patches or enable normal V68 boot. The caller must abandon/reset guest VM after a runtime preparation failure; source firmware must remain stable. Host C++20/UBSan test of the dynamic-region encoder and actual reserved-page placement passed with warnings-as-errors, no exceptions/RTTI. Full runtime adapter linkage, real firmware and Android execution remain NOT RUN. Standalone dyld/executable loading and guest entry require further work.

## Phase 05A-4b — standalone Mach-O preparation

Added bounded thin ARM64 MH_EXECUTE/MH_DYLINKER load-command parsing, segment bounds, overlap, alignment, protection and dyld thread-entry checks. The separate image mapper populates the exclusive reserved VM only after preflight, applies final protections without simultaneous write/execute, and publishes file identity and Mach-O metadata. On mapping failure the caller must terminate or reset the VM. `ikernel --duo-image-check ROOT` prepares the pinned x1 runtime and maps raw launchd and standalone dyld, without running either. Raw executable bytes have not yet undergone TLS instruction handling or guest stack/entry setup. Host parser test passed with C++20, warnings-as-errors and UBSan; the actual mapper and Android integration have not been compiled or executed. The legacy boot path and V68 boot restriction are unchanged.

## Phase 05A-4c — initial stack and standalone-image TLS reads

Added bounded KernelArgs packing with aligned guest pointers, argument/environment/apple arrays, checked entropy, and an 8 MiB initial stack with a reserved guard page. Standalone Mach-O loader now checks file-backed instruction-section bounds and rewrites only marked code sections' TPIDRRO_EL0 and TPIDR_EL0 reads to the existing iDroid x18/zero convention before final protections. The standalone dyld placement search avoids the initial stack range. `ikernel --duo-entry-check ROOT` extends the image check with stack construction and reports candidate PC/SP without entering guest code (diagnostic thread port is zero, not a real allocated port). Host `duo_entry_test` and expanded `duo_macho_test` actually passed under C++20, UBSan, warnings-as-errors, no exceptions/RTTI. Tests cover exact TLS word transformations, non-matching instructions, bounded stack encoding, argument pointers, alignment, failure preservation, and instruction-section offset validation. The VM adapter, full Android linkage, actual V68 dyld ABI and native execution are not verified. Cache-wide TLS processing, commpage compatibility, real Mach thread initialization and PAuth_LR support remain required for actual guest entry. Normal V68 boot remains gated.

## Phase 05A-4d — cache TLS and conservative commpage

The root-based runtime diagnostic now reads the x1 image text catalog and in-cache dyld Mach-O headers, selects marked instruction sections, validates their bounds and non-overlap, and rewrites TLS reads in private staged executable mappings only. Raw cache checks retain their previous semantics. The standalone parser test actually passed under C++20/UBSan; full cache integration, mapper linkage and real firmware have not been tested. Commpage installation is wired into entry-check, and V68 reports CPUFAMILY_UNKNOWN consistently in the commpage and sysctl instead of A15 (Apple XNU osfmk/mach/machine.h defines UNKNOWN as zero). Actual V68 family, feature ABI, timebase and PAuth_LR support are still unresolved; no unsupported feature is claimed to be implemented by this change. Normal boot remains gated.
