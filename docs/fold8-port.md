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

## Next implementation

Adapt the Duo reference's device profile, dual framebuffer/HID protocol and shared panel state onto the current upstream, addressing V68AP arm64e_x1 instructions, QuartzCore, independent display services and GPU presentation. Keep experimental firmware in a separate guest root/data volume. No bypass of firmware validation gates.
