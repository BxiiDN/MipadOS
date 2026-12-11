# MipadOS test results

Every claim here names the run that proves it. A run on GitHub Actions is linked; a run
on the Xiaomi Pad 6 names the APK and the log it produced. What has no such run is not
claimed.

## 1. Firmware audit — VERIFIED

Run: [iPad firmware audit #48743157659](https://github.com/BxiiDN/MipadOS/actions/runs/48743157659)
(`.github/workflows/ipad-audit.yml`).

- The method reproduces upstream's iPhone numbers exactly: IPSW 11 435 790 353 bytes,
  `DeviceTree.d27ap.im4p` 51 588 packed / 51 568, cryptex 2 415 919 104, System 8 388 608 000.
- iPad (`iPad_Fall_2021_27.2.1_24B156_Restore.ipsw`): IPSW 11 076 975 641 bytes;
  `DeviceTree.j310ap.im4p` 40 094 / 40 079; OS cryptex `141-09336-234` 2 415 919 104;
  System `141-10472-224` 8 053 063 680. BuildManifest: `j310ap`/`j311ap`, ApChipID 0x8110.
- Device tree: model iPad14,1, board J310AP, target J310, product iPad mini.
- Shared caches: iPhone UUID `2031cc2ca338374fac86d04d7e4b2b5c`, iPad
  `a9b5c49dec3a39079f126fb734da05a1`. QuartzCore's `AccelServer::renderer`,
  `Server::sw_renderer` and `CAMetalContextCreate` are at the same addresses in both.
- ISA census of the iPad cache: see [compatibility.md](compatibility.md).

## 2. Install and first boot on arm64 Linux — VERIFIED (CPU rendering, no tablet)

Run: [iPad boot #48743873636](https://github.com/BxiiDN/MipadOS/actions/runs/48743873636)
(`.github/workflows/ipad-boot.yml`, GitHub's `ubuntu-24.04-arm` runner, ikernel built with
the NDK as for Android).

- `fwprep install -device iPad14,1` from Apple's IPSW: all steps (system, cryptex, cache,
  registry, data) in 2 min 31 s; root 21 GB. The iPad cache's code patches applied with
  every expected word matching. Identity written: `machine=iPad14,1 board=J310AP
  target_type=J310 hostname=iPad os_version=27.2.1 os_build=24B156 panel 1488×2266@326`.
- `/sbin/launchd` under ikernel: **launchd, backboardd and SpringBoard running** at the
  first check (45 s) and at every check after (six checks, ~8 minutes).
- **SpringBoard wrote `IconState.plist`** (the Home Screen's layout) about 3.5 minutes in.
- A panel frame of **1488 × 2266** was received over ikernel's panel link (CPU rendering).
- Seen in the log: a handful of widget extensions and `chronod` stopping on a guest
  breakpoint (`brk`) — not on the path to the Home Screen; to look at.

## 3. Home Screen read, an app opened, second boot — pending

Run: the next `iPad boot` (with `tools/ci_panel.py`): OCR of the Home Screen, a tap on the
Settings icon by its label, the swipe Home, then the system stopped and started again on
the same Data volume. Results are added here when the run ends.

## 4. On the Xiaomi Pad 6 — NOT YET RUN

Nothing in this section is proven yet. The procedure, with what each step must show:

| Step | Proof |
| --- | --- |
| Install the release APK | `adb install -r MipadOS-*.apk` succeeds; a second release installs over it |
| Device check | the guide's items: CPU (amber: emulated PAC/JSCVT), kernel 4.19 (amber), memory, storage |
| Firmware | download or local IPSW; `fwprep` steps to `done` in `files/` |
| Boot | `ps -A` (as the app user) shows launchd, backboardd, SpringBoard; `files/ikernel.log` |
| Home Screen | a screenshot of the app showing iPadOS's Home Screen |
| GPU | `files/gpu-host.log`: "Vulkan through the driver" (Turnip or Qualcomm), and the app's log "the GPU's host is up" |
| Touch | opening Settings by a tap; edge swipes |
| Apps | an app opens; an unencrypted IPA installs and opens |
| Network, audio | Safari loads a page; a sound plays through the speaker |
| Persistence | a setting changed in iPadOS survives a restart of the app |
| Host stability | Android stays responsive; no LMK kill of the app in `logcat` during 10 minutes |
