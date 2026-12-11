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

## 3. The Home Screen read — VERIFIED (CPU rendering, no tablet); app open — NOT YET

Run: [iPad boot #48748408354](https://github.com/BxiiDN/MipadOS/actions/runs/48748408354)
(`tools/ci_panel.py`: one panel connection for the whole boot, OCR with tesseract).

- The first frames reached the panel link about 9 minutes in (CPU rendering on 4 runner
  cores). OCR of the 1488 × 2266 frames read the **iPadOS Home Screen**:
  `9:03AM Fri Dec 11` (the date beside the time is iPadOS's status bar; an iPhone's shows
  the time alone), a calendar widget's days, and the dock and grid labels
  `Files, Home, Camera, App Store, Books, Games, TV, News, Settings`.
- SpringBoard was not running at one check (t+686 s) and was again at the next: it
  restarted once, with no breakpoint of its own in the log. To find out.
- Tapping the Settings icon by its OCR position: the frames read over the next 12 s were
  still the Home Screen's. The run counted that as "opened" by a too-loose rule; it is not
  claimed. The rule now asks for the Settings app's own words for two minutes (next run).
- Second boot on the same Data volume (every ikernel process killed, as Android's
  force-stop does): SpringBoard up at once; `IconState.plist` kept, not rewritten (its time
  stayed 08:57:32). The frames read 6 minutes in were not yet the Home Screen's labels when
  the run stopped looking; the next run waits for them.
- Breakpoints (`brk`) in the log, none in SpringBoard or backboardd: CalculatorWidget,
  LauncherControlExtension, bluetoothd, SBRendererService, chronod, coreservicesd.

## 3b. Stricter rerun — Home Screen VERIFIED in both boots; touch NOT working in CI

Run: [iPad boot #48752376697](https://github.com/BxiiDN/MipadOS/actions/runs/48752376697).

- First boot: layout written at t+184 s; the Home Screen's labels read by OCR at t+546 s
  (`9:28AM Fri Dec 11 … Games TV News Settings`).
- Tap on the Settings icon: for two minutes after it no frame showed any word of the
  Settings app (the News widget filled in meanwhile). **The app did not open.**
- Second boot (every ikernel process killed first): SpringBoard up 1 s after the start,
  Home Screen labels read at t+451 s, `IconState.plist` unchanged (09:23:03) — the Data
  volume carried over. A tap there changed no frame at all in two minutes.
- So: touches sent over the panel link did not reach iPadOS as a tap on the runner. The
  touch path is upstream's generic HID digitizer (`fwprep` registry + `touch_from_host`),
  which works for iOS on phones; why iPadOS does not act on it here is open
  ([known-issues.md](known-issues.md) #1).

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
