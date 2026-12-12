# Fold8 port (development)

This branch starts from upstream iDroid v0.5-era commit 45d4d35. The first incremental change adapts [PR #284](https://github.com/tiann/iDroid/pull/284) to the newer upstream identity-based panel and preserves the watch path. The [Duo port](https://github.com/xhaozhuo-eng/fk-iPhoneDuo/tree/fold/dev) is a reference for subsequent V68AP and runtime folding work, not a proven bootable Duo build.

## Current experiment

In launcher Settings, select **Experimental display resolution** while using the desired cover or inner display. Confirm the guest restart. The stock mode stays default. Native mode samples the active Android display at each fresh boot and supplies a single portrait, even-aligned geometry to ikernel and gpu-host. The existing frame-based layout and normalized touch mapping remain intact. Switching physical displays while the guest is running does not automatically restart it; true guest reflow is not implemented. The guest remains iPhone14,7. Firmware identity, downloaded firmware, and its data volume are not changed by the setting.

Do not install over an existing official APK without checking signatures. A different signing key requires an independent installation/backup plan. No Apple firmware is included.

## Host folding continuity

The active display listener detects changes in physical display mode without a device-name or pixel-size whitelist. The main activity handles density and screen-layout configuration changes without recreation; surface resize or replacement cancels outstanding normal and synthetic Back touches before remapping the existing guest frame. This keeps the host presentation independent of the guest's boot resolution. It does not implement guest display reflow or a second virtual framebuffer.

## Test

Host-side pure Java test:
```sh
out=$(mktemp -d)
javac -d "$out" app/src/dev/idroid/panel/{PanelGeometry,FoldDisplayState}.java scripts/tests/{PanelGeometryTest,FoldDisplayStateTest}.java
java -cp "$out" dev.idroid.panel.PanelGeometryTest
java -cp "$out" dev.idroid.panel.FoldDisplayStateTest
rm -r "$out"
```

Device checks (not yet performed): stock phone and Watch boot; native cover/inner fresh boot; GPU and CPU frame sizes; touch at edges; folding with a running guest without reboot; restore stock. Validate actual Galaxy device model, CPU instruction availability and Vulkan driver before implementing V68AP. Do not claim Duo support until iPhone19,4 identity and SpringBoard are both verified on-device.

## Duo bring-up plan (dependency order)

Reference: [Duo fork at 6997d45](https://github.com/xhaozhuo-eng/fk-iPhoneDuo/tree/6997d45dac7ac1cc825ef283a22fdebb257e7262), especially docs/11, docs/13, docs/15, docs/19 and the actual profile and candidate words. That branch has no verified Duo boot; its pinned patchSets is empty. Do not copy its old loader or software PAC implementation blindly.

1. **Raw inputs:** `fwprep duo-stage -ipsw FILE -out NEW_DIR` validates archive size, member sizes, BuildManifest and V68 device-tree identity, extracts the OS cryptex cache into a separate non-bootable inspection directory and checks the reference UUID and original QuartzCore words, including the software-renderer landing site. No guest data volume or firmware patches. Actual IPSW extraction and device-tree interpretation need validation against the real archive; this command is not enabled in the app.
2. **Cache and ISA:** separate x1 family mapping and slide handling from legacy. Legacy preparation and loader must not touch x1. Measure actual host instruction support and inspect SIGILL; implement only semantically verified CPA/PAuth_LR instructions. Do not promote the reference QuartzCore candidate into production until runtime validation.
3. **Identity and boot:** add per-model device tree registry and independent firmware/data root, prepare a CPU-rendered minimal Duo boot, verify iPhone19,4 / 24B91034 and launchd, then backboardd/SpringBoard. Preserve phone/Watch support. Do not expose unsupported guest in launcher.
4. **GPU and folding:** implement independent disp0/dispsec framebuffer states and notifications, then connect host display transitions and hinge events to the guest. Verify GPU driver, both displays, touch mapping and no guest restart on SM-F971N.

No Apple firmware is committed. Do not bypass firmware validation or report a boot from static inspection alone.

### CPA compatibility implementation

A deliberately limited scalar fallback for ADDPT, SUBPT, MADDPT and MSUBPT is now integrated in the existing SIGILL dispatcher for the matching V68AP identity only. It handles untagged low addresses, signed offsets, shifts, SP/XZR semantics and refuses overflowing or tagged operands without changing registers. It does not emulate poisoned pointers, SVE/SME or PAuth_LR, and the V68AP loader block is retained. Reference: Arm A64 instruction descriptions (ADDPT/SUBPT/MADDPT/MSUBPT); the Duo fork's low CPA helper is the starting point, extended to all four scalar forms with the current upstream VA limit.

Host test (independent of a device or firmware):
```sh
c++ -std=c++20 -Wall -Wextra -Werror -fsanitize=undefined -O2 tests/host/duo_cpa_test.cpp -o /tmp/duo_cpa_test
/tmp/duo_cpa_test
```
The test is arithmetic/decoder coverage, not proof of native Android execution, complete CPA2 support or guest boot. PAuth_LR must be evaluated with real sign/authenticate/return semantics and actual host capability before further integration.

For the phase-by-phase acceptance criteria and current work, see [Fold8 delivery phases](fold8-phases.md).
