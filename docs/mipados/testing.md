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

## 5. v0.2: the touch path — VERIFIED in CI on the iPad (CPU rendering, no tablet), when SpringBoard stays up

A tap sent over ikernel's panel link on the Settings icon, found by OCR, opens Settings on
iPadOS 27.2.1 / iPad14,1; a swipe up from the bottom edge goes back to the Home Screen.

- [Run #48793633736](https://github.com/BxiiDN/MipadOS/actions/runs/48793633736): the Home
  Screen read at t+552 s; tapped at 0.738,0.638; 40 s later the page read `Settings, Apple
  Account, Airplane Mode, Wi-Fi, Bluetooth, Battery, General, Accessibility, Appearance, Apple
  Pencil` (the iPad's own Settings: *Apple Pencil*); after the swipe home, the Home Screen
  again. `RESULT home=yes opened=yes back=yes`.
- The same in [#48790773876](https://github.com/BxiiDN/MipadOS/actions/runs/48790773876),
  [#48796347414 (ipad)](https://github.com/BxiiDN/MipadOS/actions/runs/48796347414),
  [#48805773738 (ipad-again)](https://github.com/BxiiDN/MipadOS/actions/runs/48805773738) and
  [#48816188109 (ipad)](https://github.com/BxiiDN/MipadOS/actions/runs/48816188109); the
  iPhone14,7 opens Settings in every run ([#48825901242](https://github.com/BxiiDN/MipadOS/actions/runs/48825901242)).
- **Where it fails, SpringBoard is not up**: see §9. The earlier failures (§3b; runs
  48765539748, 48768317492, 48775930018 — eight turns and mirrors of the axes tried, none
  opened Settings) were all boots in which SpringBoard was starting again every minute; the
  touches reached backboardd's queue every time (`--log input`).

## 6. v0.2: iPadOS on the Xiaomi Pad 6's own panel — VERIFIED (CPU rendering, no tablet)

Run: [iPad boot #48772221713 (ipad-screen)](https://github.com/BxiiDN/MipadOS/actions/runs/48772221713) with
`Caches/idroid/display` = 1800 × 2880 at 309 ppi.

- Frames of **1800 × 2880** over the panel link; OCR of the Home Screen read `FaceTime, Files,
  Reminders, Maps, Home, Camera, App Store, Books, Games, TV, News, Settings` — a wider grid
  than on the iPad mini's panel. iPadOS lays itself out on this size; it is the default panel
  from v0.2.

## 7. v0.2: Linux 4.19's system calls, a processor without PAuth — VERIFIED as far as a runner goes

Run: [iPad boot #48765539748 (ipad-419)](https://github.com/BxiiDN/MipadOS/actions/runs/48765539748)
and [#48768317492](https://github.com/BxiiDN/MipadOS/actions/runs/48768317492).

- ikernel under `tests/compat/kernel419` (every system call numbered 424 or above answers
  ENOSYS: pidfd_*, clone3, close_range, openat2, faccessat2, io_uring…), the shared cache
  prepared with `FWPREP_AS_NO_PAUTH`: launchd, backboardd and SpringBoard up at the first check,
  Home Screen layout at t+184 s, its labels read at t+456 s — as without the filter.
- With v0.2's kernel (fileports over SCM_RIGHTS, the PAC rewrite) and the tablet's own panel
  (1800 × 2880): Home Screen read in every `ipad-pad6` boot (#48796347414, #48801091523,
  #48805773738, #48810330614).
- Not shown by a runner: the tablet's own kernel behaviour, Android's app sandbox, the Kryo 585
  trapping on PAC/JSCVT. The probe (`libmipadosprobe.so`) is what tries those on the tablet.

## 8. v0.2: the PAC site rewrite — VERIFIED (unit test on arm64)

Run: Test workflow `local` job, [#48768317621](https://github.com/BxiiDN/MipadOS/actions/runs/48768317621),
`tests/host/isatest`: RETAB → RET, BLRAA x1 → BLR x1, AUTIA → NOP, BRAAZ x19 → BR x19, each
emulated first with the right result; the page stays `r-x`; four sites rewritten.

## 9. v0.2: SpringBoard's backlight watchdog on the iPad — FIXED IN CI (0.2.0-alpha.2)

In about half the boots at the iPad mini's panel (1488 × 2266) and in every boot with another
panel (1800 × 2880, 744 × 1133: 6 of 6), SpringBoard aborts every minute or so and launchd
starts it again; a tap then never reaches a SpringBoard that takes touches. Never on the
iPhone. What the runs show ([#48820887243](https://github.com/BxiiDN/MipadOS/actions/runs/48820887243),
`--log proc` and the os_log of both programs):

- Each SpringBoard ends in `abort_with_payload` (namespace 32, code 0xb): `BLS CB_DM watchdog:
  OSDI:…:LCD transitionToDisplayMode:ActiveOn withDuration:0.185000s` — the backlight host in
  SpringBoard (BacklightServicesHost, a `dispatch_after` timer; frames named by
  `tools/dsc_sym.py`) waits 14 s, three times, for CoreBrightness to finish turning the display
  on. No crash report is written; no process sends it a signal.
- backboardd's CoreBrightness: `CBBrightnessBroadcaster init failed`, `Modules not ready`, and
  every `DisplayMode` SpringBoard sets fails with `No container for handle Display(id: 1)`.
  CoreBrightness looks the backlight up by `backlight-control` and finds no service. The
  iPhone's device tree has a `core-brightness` node; the iPad's has none.
- Not the cause: the panel's size as drawing time (the runner's load is alike in passing and
  failing boots, #48816188109), the device tree's `backlight` node (dropped: the same aborts,
  #48810330614).
- Tried: an `AppleARMBacklight` service with `backlight-control` on the iPad's `backlight`
  node. The iPhone still boots and opens Settings with it; on the iPad backboardd faults
  (SIGSEGV) every two minutes and nothing is drawn (#48825901242). The fault is a null
  pointer read inside CoreBrightness (`CoreBrightness + 0xeab20`, #48831079347): its LCD path
  needs something of the backlight this registry does not give yet. The service is not in
  v0.2.0-alpha.1.
- **The fix (0.2.0-alpha.2):** the iPad mini's backlight is driven by its display coprocessor
  (its node names a `dcp-brightness-node`), so `backlight-control` goes on the framebuffer, and
  only where the tree has no `core-brightness` node (the iPhone's has one; given the property,
  its backboardd faulted, #48871604772). With it, in
  [#48871604772](https://github.com/BxiiDN/MipadOS/actions/runs/48871604772) and
  [#48876687799](https://github.com/BxiiDN/MipadOS/actions/runs/48876687799): eight iPad
  boots (four at 1800 × 2880, four at 1488 × 2266), no SpringBoard abort, no "No container" in
  backboardd's log; Settings opened by a tap in four, and in the other four the harness's taps
  opened other apps (Camera, Calendar, the News widget) while the Home Screen was still settling.
  The iPhone opened Settings with the corrected rule.
- Before the fix, on the tablet: touch worked only in a boot where SpringBoard
  stays up. Where the Home Screen does not respond, restarting the app (or Settings → Display →
  the iPad mini's panel, the one that passed in CI) is the workaround to try.

## 10. iPadOS turned by the orientation sensor — VERIFIED in CI (no tablet)

`tools/ci_panel.py --turn` sends the orientation sensor's sample the app sends when the tablet
is held landscape. [#48871604772](https://github.com/BxiiDN/MipadOS/actions/runs/48871604772),
`ipad-pad6` and `ipad`: after UIDeviceOrientation 3, the frame read upright only when turned a
quarter (13 Home Screen labels, against 0 unturned): iPadOS laid its Home Screen out in
landscape on the panel, which stays fixed to the glass. backboardd logged `Set BrightnessSystem
property:CBUIOrientation to:4 … from portrait to landscapeLeft`. The system asks for the
orientation sensor itself (`SENSOR_RATES {5: 1, 4: 16667}`). In [#48896060319](https://github.com/BxiiDN/MipadOS/actions/runs/48896060319) (`ipad-pad6`:
Linux 4.19's system calls, the shared cache without PAuth, 1800 × 2880) a tap on Settings in the
landscape Home Screen, its point turned back into the panel's, opened Settings (its page read
40 s later: Accessibility, Airplane, Battery, Bluetooth, General, Wi-Fi), on the CPU, with no
SpringBoard abort.

In the same run the boot after `/sbin/mount` goes on, in order: `init_data_protection`,
`mobile_obliterator`, `mount` again (`apfs_boot_util`), `MSUEarlyBootTask`,
`MobileAssetEarlyBootTask`, `cc_fips_test`, `keybagd`, `usermanagerd`, … each spawned suspended and
continued by launchd. On the tablet (0.2.0-alpha.2) launchd continued nothing after the first
`mount`: it stops there, before `init_data_protection` (§4b).

## 4c. On the Xiaomi Pad 6: 0.2.0-alpha.4's ZIP (2026-12-12 08:46) — the hang's cause

- One process: launchd, 446 s of CPU, 10 threads. ikernel's dump watch (t+121 s, t+241 s):
  thread 32438 "running" at `pc 0x100047408`, `lr 0x10004788c` both times; the main thread in
  `bsdthread_terminate` (dispatch_main), the others idle in `workq_kernreturn`.
- launchd from the IPSW (`.github/workflows/ipad-sym.yml`, run on `ci/ipad-sym`):
  `0x10004788c` is `b 0x100047408`; `0x100047408` is `mov x0, x21`, in launchd's handling of a
  child's end (`proc_pidinfo` exit reason, `proc_pid_rusage`). The thread can stay between them
  only if `0x100047408` holds a `ret`.
- Cause: `kernel/isa_compat.cpp`'s PAC-site rewrite wrote through a `/proc/self/mem` descriptor
  inherited from launchd, i.e. into launchd: `/sbin/mount`'s dyld RETAB at `0x100047408`.
  Fixed in 0.2.0-alpha.5 (each process opens its own; isatest's fork case). With the fix, CI
  [#48910388573](https://github.com/BxiiDN/MipadOS/actions/runs/48910388573) `ipad-pad6`: Home
  Screen, Settings opened, landscape, Settings opened in landscape, no abort. On the tablet: not
  yet seen.

## 4b. On the Xiaomi Pad 6: 0.2.0-alpha.2's diagnostic ZIP (2026-12-12 06:27) — boot stops after mount

- **GPU: Turnip taken.** `gpu-driver: turnip`; `gpu-host.log`: Turnip loaded through
  libidroid_vulkan, the runtime's device made (`wire 3, region 1024 MiB, features …`), surfaces
  in place, `listening on @io.github.bxiidn.mipados.gpu`. No client connected, no pipeline
  created, no frame (`pipelines: 0 created`). `gpu-probe.log` is the earlier boot's (the probe
  runs only when no driver is remembered). So making `storageBuffer8BitAccess` optional (0.2.0-
  alpha.2) let the Adreno 650 through the floor; rendering on it is still unproven.
- **Boot:** `ikernel.log` (`--log proc`, exits and kills only in that build): launchd stopped
  and continued `/sbin/fsck`, `/sbin/fsck_apfs`, `/sbin/mount`, all ended 0; nothing after for
  ten minutes, no process ended, nothing killed, no guest fault. backboardd never opened a HID
  service (which starts the panel link), so the app's panel never connected. Daemons that keep
  running log nothing in that build, so how far launchd got is not known: 0.2.0-alpha.3 logs
  every program started, with times, and the ZIP holds every guest thread's stack.
- Panel 1800 × 2880 at 309 ppi (SCREEN); MemAvailable 1.6 GiB of 7.4 GiB; the kernel probe
  still PASS.
- The boot screen's status line ran off the landscape screen (fixed in 0.2.0-alpha.3).

## 4a. On the Xiaomi Pad 6: v0.2.0-alpha.1's diagnostic ZIP (2026-12-12) — FIRST DEVICE EVIDENCE

From the user's tablet (23043RP34C, HyperOS 4, Android 17 / API 37, Linux
4.19.325-cip135-st19-pipa-hyperos4-perf+), Settings → Share logs:

- **Kernel probe: VERDICT PASS** (`host-probe.txt`). Every required check passed: LSE, the
  counter, seccomp trapping by instruction pointer, the guest's fixed ranges (8–64 GiB and the
  shared cache at 0x180000000), MAP_FIXED_NOREPLACE, a memfd with shared futexes across fork,
  process_vm_readv, a pipe end handed over with SCM_RIGHTS over an abstract socket, 16
  children, prctl names. `pidfd_getfd` is missing (ENOSYS) as expected; the SCM_RIGHTS fallback
  is what passes. HWCAP: atomics, lrcpc, asimddp; no ilrcpc, jscvt, paca, pacg.
- **GPU refused, both drivers, for named reasons** (`gpu-probe.log`):
  - the device's own Vulkan driver: Vulkan 1.1.128, below metal2vulkan's 1.3;
  - Turnip (Mesa 27.0-devel, KGSL): one item below the floor,
    `VkPhysicalDeviceVulkan12Features.storageBuffer8BitAccess` (Turnip offers it on a7xx
    only). 0.2.0-alpha.2 makes it optional: the translator keeps 1-byte places in their word
    without it.
- `gpu-host.log`: gpu-host's usage text, once a try: the app put `--mode` after the socket
  argument, so even a GPU that passed the probe would not have started (fixed in 0.2.0-alpha.2).
- `display.txt`: the screen's natural orientation is portrait, 1800 × 2880, 309 ppi. At the
  time of the ZIP the user had chosen the iPad mini's panel (1488 × 2266).
- `ikernel.log` held only the battery line: the app ran ikernel without process logs. From
  0.2.0-alpha.2 it runs with `--log proc`.

## 4. On the Xiaomi Pad 6 — NOT YET RUN

Nothing in this section is proven yet. Without ADB, every step's evidence is in the app's
Settings → Share logs: `mipados-diagnostics-*.zip` (the probe's report `host-probe.txt`,
`/proc/cpuinfo`, `/proc/version`, `display.txt`, `gpu-probe.log`, `gpu-host.log`, ikernel's
log and crash reports). The procedure, with what each step must show:

| Step | Proof |
| --- | --- |
| Install the release APK | `adb install -r MipadOS-*.apk` succeeds; a second release installs over it |
| Device check | the guide's items: CPU (amber: emulated PAC/JSCVT), kernel by the probe (`host-probe.txt`: VERDICT ok / ok-with-fallbacks), memory, storage |
| Firmware | download or local IPSW; `fwprep` steps to `done` in `files/` |
| Boot | `ps -A` (as the app user) shows launchd, backboardd, SpringBoard; `files/ikernel.log` |
| Home Screen | a screenshot of the app showing iPadOS's Home Screen |
| GPU | `files/gpu-host.log`: "Vulkan through the driver" (Turnip or Qualcomm), and the app's log "the GPU's host is up" |
| Touch | opening Settings by a tap; edge swipes |
| Apps | an app opens; an unencrypted IPA installs and opens |
| Network, audio | Safari loads a page; a sound plays through the speaker |
| Persistence | a setting changed in iPadOS survives a restart of the app |
| Host stability | Android stays responsive; no LMK kill of the app in `logcat` during 10 minutes |
