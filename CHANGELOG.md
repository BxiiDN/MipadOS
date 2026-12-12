# Changelog

MipadOS's own changes. Upstream iDroid's history is in the git log before the fork point
(`7e59fc3`, "feat(sensors): motion sensors, device motion and screen rotation…").

## 0.2.0-alpha.5 — the boot hang after mount: found and fixed

From the tablet (0.2.0-alpha.4's diagnostic ZIP): launchd had used 446 s of CPU; its thread
32438 was "running" at `pc 0x100047408`, `lr 0x10004788c` in both dumps (t+121 s, t+241 s).
Disassembled (`.github/workflows/ipad-sym.yml`, launchd from the IPSW's OS image): that is
launchd's handling of a child's end (`proc_pidinfo` for the exit reason, then
`proc_pid_rusage`), and `0x10004788c` is `b 0x100047408`, which `0x100047408` (`mov x0, x21`)
can only loop back to if it had become a `ret`.

**Cause:** MipadOS's own PAC-site rewrite (0.2.0-alpha.1, `kernel/isa_compat.cpp`). It writes a
plain instruction over an emulated RETAB/BLRAA/AUTIA through `/proc/self/mem`, which it opens
once per process. But `/proc/self/mem` names the memory of the process that opened it, and a
descriptor a child inherits across fork still writes into the parent. launchd had it open;
`/sbin/mount`, forked from launchd, emulated a RETAB in its own dyld at `0x100047408` and
wrote the RET into **launchd's** code there. Only on a processor without PAuth (the Snapdragon
870): in CI the instructions never trap, so nothing was ever rewritten.

**Fix:** each process opens its own: a descriptor whose opener is not this process is closed
and the file opened again. isatest forks a child that rewrites a RETAB and checks the
parent's code is untouched. Not yet seen on the tablet.

- ikernel's dump watch dumps only a boot that stopped early (24 live processes or fewer): in CI
  a dump of a moving boot (158 processes at four minutes) froze each process in turn for over a
  minute and RunningBoard killed the Settings app the test was launching (run 48902670011).

## 0.2.0-alpha.4 — the stopped boot's stacks, from ikernel itself

From the tablet (0.2.0-alpha.3's diagnostic ZIP): with the GPU (the earlier boot,
`ikernel.prev.log`) and with **CPU only** (`no-gpu`, this boot) alike, launchd stops right after
`/sbin/mount` ends: the last program started is `mount` at t+0.8 s, nothing in six minutes. So
the GPU is not the cause. The ZIP's process list was empty: HyperOS refuses an app the
executable link of its own other processes, so the dump signal was never sent.

- ikernel `--dump-after SECONDS` (the app passes 120): a thread of launchd's process logs the
  process table (pid, parent, host pid, program, live or ended) two minutes into the boot and
  again at four, and sends every live process the dump signal, so every guest thread's pc and
  frames are in `ikernel.log` whatever the app can see.
- The app finds iPadOS's processes by their command line where the executable link is refused
  (Restart iPadOS and the Graphics and Display settings stop them through it too), and the
  diagnostic ZIP lists each thread with its state and wait channel.

## 0.2.0-alpha.3 — where a stopped boot stands

From the tablet (0.2.0-alpha.2's diagnostic ZIP): **Turnip now drives the Adreno 650**
(`gpu-driver: turnip`; gpu-host listening, its device made); the boot stopped after launchd's
`/sbin/mount` and nothing more happened for ten minutes (`ikernel.log`: launchd ran fsck,
fsck_apfs and mount, all ended 0; backboardd never opened a HID service, so the panel never
answered).

- The diagnostic ZIP lists iPadOS's processes (name, state, where the kernel holds it, CPU
  time) and sends each ikernel's dump signal first: every guest thread's pc and frames go into
  `ikernel.log`. `.github/workflows/ipad-sym.yml` names those addresses against the iPad's
  shared cache.
- ikernel's `--log proc` (on in the app) also names every program started, with its pid.
- The boot screen's status no longer runs off the screen: type sized by the screen's short
  side, the time on the first line, the rest wrapped below it (four lines at most): where the
  boot stands, the last program started, and, while the GPU is in use and the panel has not
  answered, a pointer to the CPU-only setting.
- Settings → **Graphics**: GPU (Turnip / the device's driver, where taken) or **CPU only**,
  to tell a boot that stops in the GPU path from one that stops in ikernel. A change stops
  iPadOS; the next start uses it. No Vulkan feature is reported other than as the driver does.
- LRCPC2's `LDAPUR`/`LDAPURS*`/`STLUR*` are done in software where the processor lacks them
  (the Kryo 585: LRCPC, no ILRCPC), as LDAPR already was, instead of stopping the process with
  SIGILL (isatest). No SIGILL has been seen on the tablet; the shared cache is built for
  arm64e's baseline.
- In CI, after `/sbin/mount` launchd starts its boot tasks next (`prng_seedctl`, `tzinit`,
  `sysstatuscheck`, `usermanagerd`, `xpcroleaccountd`, …: it continues each it spawned
  suspended); on the tablet none of them was started, so launchd itself stops right after
  mount there. The ZIP's thread dump will show where.
- The proc log's lines carry the time since the boot began; the previous boot's log is kept as
  `ikernel.prev.log`; `boot-status.txt` records, minute by minute, whether the panel answered,
  the frames, whether the GPU is in use, the SpringBoard watchdog aborts and the last program
  started. The processes list has each one's RSS and thread count. All in the diagnostic ZIP.

## 0.2.0-alpha.2 — SpringBoard's backlight watchdog; the window follows the tablet

From the tablet (0.2.0-alpha.1): the boot stayed on the app's logo, in portrait.

### Boot
- **SpringBoard no longer stopped by its backlight watchdog** (docs/mipados/testing.md §9). On
  the iPad, CoreBrightness found no service with `backlight-control`, so every display mode it
  was asked to set failed ("No container for handle Display(id: 1)"), and SpringBoard's
  backlight host aborted on its watchdog every minute, in every CI boot at the Xiaomi Pad 6's
  panel. The iPad mini's backlight is driven by its display coprocessor (its device-tree node
  names a `dcp-brightness-node`); the framebuffer now carries `backlight-control`
  (tools/fwprep/registry.go), where the tree has no `core-brightness` node (the iPhone's has
  one and is left alone). In CI: no SpringBoard abort in any of eight iPad boots across runs
  48871604772 and 48876687799 (before: every boot at 1800 × 2880); taps open apps.
- A boot past two minutes without the Home Screen says on the boot screen for how long, how far
  it got (ikernel's panel; iPadOS's first picture), how often SpringBoard's watchdog stopped
  it, and where the logs are (the icon's menu → Settings → Share logs). In Indonesian too.
- Settings → **Restart iPadOS**. Changing the display panel now stops iPadOS too: it kept
  running while the app was closed, so the new panel never took effect.

### Display
- The window follows how the tablet is held (Android's rotation lock is respected): the boot
  screen is upright in landscape. iPadOS's panel stays fixed to the glass and iPadOS turns its
  own picture by the orientation sensor, as an iPad does. In CI, told landscape by the orientation sensor, iPadOS turned its Home Screen
  (run 48871604772: read upright only when turned back a quarter).

### GPU (from the tablet's diagnostic ZIP)
- The device's own driver is Vulkan 1.1.128 (below 1.3). Turnip lacked one item of
  metal2vulkan's floor, `storageBuffer8BitAccess` (Turnip has it on a7xx only): it is now
  enabled where offered and not required; the translator keeps 1-byte places in their word
  without it. Rendering on the Adreno 650 is still to be seen on the tablet.
- gpu-host's `--mode` came after its socket argument, so gpu-host refused the command line on
  the iPad, whatever the driver: fixed.
- ikernel runs with `--log proc`: each process's end and each kill reach the diagnostic ZIP.

### Kernel
- The tablet's probe passed: VERDICT PASS on Linux 4.19.325 (testing.md §4a).

### Diagnostics
- `--log missing` shows a found IOKit property's value; CI's `--turn` holds the tablet landscape
  through the orientation sensor and reads and taps the turned Home Screen.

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
