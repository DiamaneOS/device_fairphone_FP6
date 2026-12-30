# Fairphone 6 device configuration

Android product `FP6` (`lunch FP6-cur-user`), at `device/fairphone/FP6` in the
GrapheneOS workspace. Shared DiamaneOS configuration is in `vendor/diamaneos`.

- Keeps Fairphone's product identity (brand, device, model) in the fingerprint,
  as GrapheneOS keeps Google's. Build ID, number and keys are DiamaneOS's.
- Needs two generated inputs, and the build fails without either:
  - `vendor/fairphone/FP6`: selected stock vendor files, HAL, init and VINTF
    integration
  - `device/fairphone/FP6-kernel`: kernel, modules, device tree, board
    definitions and module load lists
- Hardware facts come from Fairphone's published `vendor/fairphone/fps` and
  `platform/vendor/qcom/volcano` sources. `NOTICE` lists what each file
  derives from.
- No manufacturing product, userdata or keys are imported.
- Release signing is done by diamaneos-tools (`docs/SIGNING.md`).

## Layout

| Path | Contents |
|---|---|
| `boot/` | fstab, init and ueventd files, module load lists, recovery init |
| `power/` | power HAL config, camera hint client, power stats HAL, task profiles |
| `audio/`, `callaudio/` | audio packages, AOSP effects, the call-audio bridge app ([callaudio/SECURITY.md](callaudio/SECURITY.md)) |
| `bluetooth/` | HCI service with its seccomp filter |
| `camera/`, `media/` | stock CamX camera, hardware video encoders, hardware decoders as the user chooses (off by default), DRM HALs |
| `modem/`, `telephony/`, `gnss/`, `nfc/`, `wifi/` | radios and their configuration ([telephony/IMS.md](telephony/IMS.md), [wifi/README.md](wifi/README.md)) |
| `fingerprint/` | fingerprint HAL over the stock module, `fpclean`: deletes fingerprints an earlier system left behind |
| `timekeep/` | `timekeepd`: keeps the clock across reboots |
| `firmware/` | `fwrelease`: finds the installed Fairphone firmware release for Settings |
| `compat/` | compatibility libraries for stock vendor files |
| `display/` | display configuration: brightness table and high-brightness limits |
| `rro/` | resource overlays |
| `sepolicy/` | device policy ([sepolicy/README.md](sepolicy/README.md)) |

## Boot and images

- Pages are 4 KiB.
- Boot, init_boot and recovery use header v4. Recovery has no kernel (stock
  layout). OS version and patch level are in AVB properties.
- Android and recovery share one fstab (`boot/fstab.qcom`, stock settings).
- Vendor modules load after the firmware mounts.
  - `boot/modules/` splits the kernel's `modules.load` into a platform list,
    then per-subsystem lists loaded in parallel.
  - A kernel change to `modules.load` needs the same change here, or the image
    checks fail.
- AVB chain as on stock. Rollback index locations: recovery 28, vbmeta_system
  29, boot 30, init_boot 31. The top-level vbmeta uses 0. Each index is the
  platform patch date.
  - Stock uses 1 to 4 for its chains and stores 0 at location 0. A return to
    stock after a locked DiamaneOS boot needs `fastboot oem reset-rollback`
    while unlocked, before relocking.
  - vbmeta_system covers pvmfw too: the bootloader rejects a slot without it.
  - dm-verity uses SHA-256.
- Boot control: Fairphone's `hardware/qcom/bootctrl` and `recovery-ext`, with
  CFI.
  - It runs as `vendor_bootctl` with CAP_SYS_RAWIO only.
  - It can open only the A/B GPT disks, misc and the UFS BSG node
    (`boot/ueventd.rc`).
- Recovery (`boot/init.recovery.qcom.rc`): USB peripheral mode, modem firmware
  mounted read-only before ADSP boot, platform wipe hooks only. Includes
  fastbootd.

## Display

- Brightness comes from `display/display_port_130.xml`: a table measured on the
  panel (white, 20 % window), 36 points from panel level 10 (2.0 nits) to 3480
  (1151 nits).
- Brightness is linear in nits, so equal slider steps look about equal.
  - Android allows a shaped brightness-to-backlight map only through
    `evenDimmer`. While it is on, Android offers no Extra dim switch.
- The manual slider ends at level 2048 (757 nits). Above it only white gets
  brighter: mid greys stay put and colours oversaturate.
- The band above is for sunlight: automatic brightness at 10000 lux or more,
  without a time limit, also in battery saver. The curve reaches the top at
  20000 lux.
- Levels 3481 to 4094 (up to 1364 nits) are not used.
- Range, default and dim values are in
  `rro/FP6FrameworksOverlay/res/values/brightness.xml`. Its minimum must equal
  the table's first backlight point, and the image checks compare the table with
  the measured panel curve.

## Services

- Thermal, lights, vibrator, USB and health: the Qualcomm HALs listed in
  `device.mk`, built from source.
- Power: LineageOS libperfmgr (unmodified mirror) and power HAL
  (`hardware/lineage/interfaces`), with `power/powerhint.json`, as system with
  CAP_SYS_NICE.
  - The HAL's optional ADPF task profiles are off here, so it uses Uclamp.
  - Camera hints reach it through `libqti-perfd-client`.
  - Qualcomm's perf daemon is not installed.
- Mobile data: `datad` and `wlantunneld` from `hardware/diamaneos/datad`, in
  place of the stock nicmd.
- Power stats: DiamaneOS's own HAL.
  - It reports SoC and subsystem sleep times from `/dev/stats`.
  - There are no energy meters: the phone has no on-device power monitor.

## Fairphone Camera

Fairphone's own camera app (`com.fps.camera`, signed by TCL) is not part of
the image. The App Store installs it. The app loads Fairphone's closed camera
libraries and calls the stock camera algorithm service, which are part of the
image and come from the build's stock release (`camera/fpcamera`).

- The APK that fits those files is the one the same stock release ships, so
  the build declares two system features:
  - `de.diamaneos.fairphone_camera`: the image has the algorithm service and
    the libraries (`camera/fpcamera/de.diamaneos.fairphone_camera.xml`).
  - `de.diamaneos.fairphone_camera.apk_` followed by the first 16 hex
    characters of that APK's SHA-256: the files in the image are the ones this
    APK was shipped with.
- The tools write the second feature into the generated vendor tree
  (`/vendor/etc/permissions/de.diamaneos.fairphone_camera.app.xml`).
  - They pin the APK of the stock release by size and SHA-256, check it
    against the stock image and name the feature after it.
  - It is never written by hand.
- The image checks require exactly one such feature, the one of the APK
  pinned for the build's stock release.
- A catalog version of the app lists both features, the second one for its own
  APK. The App Store offers a version only on a build that declares every
  feature the version lists.

Moving the OS to another stock release includes the app:

- The tools pin the camera APK of the new stock package together with the new
  vendor files. The vendor step stops when the stock image holds another APK
  than the pinned one.
- Test the app on the phone with the new OS build, also when the APK is the
  same as before:
  - photo, video and 60 fps video,
  - the modes that use the algorithm service (portrait, night and HDR),
  - no network access for the app, as before.
- Collect the algorithm service's system call profile again
  (`camera/fpcamera/seccomp`), as after any change of the stock files.
- The same APK in the new stock release keeps its feature and needs no new
  catalog version.
- Another APK gets its own catalog version, tied to its own hash and published
  together with that OS release. The earlier catalog version stays tied to the
  earlier APK.

## Licence

Apache-2.0 ([LICENSE](LICENSE)). Third-party notices: [NOTICE](NOTICE) and
the `provenance.json` files.
