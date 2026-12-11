# Changelog

MipadOS's own changes. Upstream iDroid's history is in the git log before the fork point
(`7e59fc3`, "feat(sensors): motion sensors, device motion and screen rotation…").

## 0.2.0-alpha.1 — first fixes from the Xiaomi Pad 6

What the first install on the tablet showed: the kernel check amber, the GPU check refused,
the app not full screen. CI results: docs/mipados/testing.md §5–§9. Nothing here has run on the
Xiaomi Pad 6 yet; what fails is in docs/mipados/known-issues.md.

### Kernel 4.19 (the Xiaomi Pad 6's msm-4.19.325)
- **Device check by a probe, not a version number**: `libmipadosprobe.so` (app/jni/hostprobe.c)
  tries as the app what ikernel needs — seccomp trapping by instruction pointer (TSYNC), the
  guest's fixed address ranges, MAP_FIXED_NOREPLACE honoured, a memfd arena with shared futexes
  across fork, process_vm_readv, a pipe end handed between processes, 16 children, and the
  instructions (missing ones are emulated). Its verdict is the kernel item; its report is kept.
- **Fileports without pidfd_getfd**: Linux 4.19 has neither `pidfd_open` nor `pidfd_getfd`, and
  upstream's `/proc` fallback reopens files only — a pipe or socket sent with `xpc_fd_create`
  was lost. The sending process now hands its descriptor over on an abstract Unix socket with
  `SCM_RIGHTS` (peers of the app's own user only, `SO_PEERCRED`).
- CI boots iPadOS under `tests/compat/kernel419`: every system call newer than 4.19 answers
  ENOSYS, with the shared cache prepared as for a processor without PAuth.

### CPU (Snapdragon 870: no PAuth, no JSCVT)
- An emulated RETAB / BLRAA / BRAAZ / AUTIA site outside the shared cache is written once as RET /
  BLR / BR / NOP (what the emulation does, keys being off), through `/proc/self/mem`, keeping the
  page's protection. Before, every function return of dyld and the programs trapped.
  `tests/host/isatest` checks it on arm64.

### Display
- **Full screen on a landscape tablet**: activities are no longer locked to portrait (Android 12L+
  letterboxed them on the Pad 6's landscape glass — the black band at the side). The iPad's
  upright panel is fixed to the glass a quarter turn (`PanelTurn`): the GPU layer's buffer
  transform, the CPU path's canvas, touches and the motion sensors all use the same turn, and
  iPadOS turns its own UI as the tablet is held. The guide and Settings are immersive too.
- **The panel is the screen's own by default**: 1800 × 2880 on the Xiaomi Pad 6 (iPadOS lays its
  Home Screen out there, CI-verified). Settings → Display switches to the iPad mini's 1488 × 2266.
- The GPU host's display (the AHardwareBuffer image reader) is the panel's size, not the iPhone's.

### GPU
- The GPU check shows the host's own reasons (which driver each try took, what was missing or
  refused) from `gpu-probe.log`.
- The probe waits 45 s for the GPU host (15 before) and writes into `gpu-probe.log` which driver
  each try used (the device's Vulkan driver, then Turnip) and whether it listened, ended or
  timed out.

### Touch (CI)
- A tap on the iPad's Settings icon opens Settings, and a swipe from the bottom edge goes home,
  in every CI boot where SpringBoard stays up (testing.md §5). Where it does not, it is
  SpringBoard's backlight watchdog (testing.md §9, known-issues 0), not the touch path.

### Diagnostics without ADB
- Settings → Share logs: `mipados-diagnostics-*.zip` adds the probe's report, `/proc/cpuinfo`,
  `/proc/version`, memory, the screen, the panel and its turn, the identity iPadOS answers with,
  the GPU driver chosen, beside ikernel's, the GPU host's and fwprep's logs and crash reports.
- ikernel `--log input`: which HID services were opened, and where each touch went.
- ikernel `--log proc`: every process's end (exit status, signal, abort with its reason) and
  every kill with the process that sent it.
- `tools/dsc_sym.py` names shared-cache addresses (image and nearest export) from the cache
  alone; `tests/compat/crash_summary.py` summarises crash reports; CI prints both.

## 0.1.0-alpha.1 — 2026-12-11 — first iPad build (pre-release)

### Added
- **iPad device profile**: iPadOS 27.2.1 (24B156) for the iPad mini (6th generation),
  iPad14,1 (A15 / T8110, the chip and build of upstream's iPhone 14). IPSW members and
  sizes measured from Apple's server (`ipad-audit.yml`, which reproduces upstream's iPhone
  numbers exactly).
- fwprep: firmware set `iPad14,1`, the iPad mini panel (1488 × 2266, 326 ppi), host name
  `iPad`, and QuartzCore's two shared-cache patches for the iPad's cache (UUID-keyed, every
  replaced word expected).
- ikernel: `identity::tablet()` / `ios_family()`; personas as on an iOS-family device; a
  display override file for the panel.
- CI: `iPad firmware audit` (measures the firmware and the shared cache's patch targets),
  `iPad boot` (installs and boots iPadOS on an arm64 runner, with screenshots).
- Tools: `tools/ipsw_members.py` (an IPSW's members by HTTP byte ranges, ZIP64),
  `tools/dsc_probe.py` (a shared cache's UUID and words at addresses).
- Docs: `docs/mipados/` (architecture, compatibility, testing, open issues).

### Changed
- The app is **MipadOS**: package `io.github.bxiidn.mipados` (Java package and JNI names),
  its own name, icon and boot picture, as upstream's TRADEMARKS.md asks of a fork. The iPad
  is the default device; iPhone and Apple Watch remain selectable.
- Guest daemons, IPA installs and the first-boot wait apply to an iOS-family device.
- Device check: a 4.19 kernel on a processor without pointer authentication passes in amber
  as untested (Xiaomi Pad 6), instead of being refused.
- fwprep applies the phone's code patches to the phone's cache only; an unknown cache is
  prepared without code patches rather than patched at the phone's addresses.
- APK workflow: builds on `mipados/**`, names `MipadOS-*.apk`, signs with MipadOS's
  permanent key.
