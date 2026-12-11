# MipadOS: open issues

What is not done or not proven yet, most important first. Upstream's own list is
[KNOWN-ISSUES.md](../../KNOWN-ISSUES.md); everything in it applies here too.

## Found in CI

0. **SpringBoard's backlight watchdog on the iPad: fixed in 0.2.0-alpha.2** in CI (testing.md
   §9): no abort in eight boots. Still to be seen on the tablet.

## Not yet proven on the Xiaomi Pad 6

1. **No run on the tablet yet.** Everything below the firmware's install (ikernel on msm-4.19
   and the Kryo 585, the Adreno 650 through Qualcomm's driver or Turnip, touch, sound,
   sensors) is inherited from upstream and untested on this device. The proof plan is in
   [testing.md](testing.md).
2. **Kernel 4.19.** Upstream has never run below 5.10. v0.2 replaces the missing
   `pidfd_getfd` with an SCM_RIGHTS hand-over and checks the rest with an on-device probe
   (`libmipadosprobe.so`: seccomp by IP, fixed ranges, MAP_FIXED_NOREPLACE, shared futexes,
   process_vm_readv, descriptor passing, 16 children). CI boots under a 4.19 system-call filter;
   the probe's verdict on the tablet itself is still to be seen.
3. **Adreno 650: refused on the tablet, cause now known** (testing.md §4a): the device's driver
   is Vulkan 1.1; Turnip lacked only `storageBuffer8BitAccess`, optional from 0.2.0-alpha.2,
   whose gpu-host command line is also fixed. Earlier text: The APK carries Turnip
   (Mesa 27.0-devel, which lists FD650 over KGSL) and libadrenotools. v0.2 waits 45 s instead
   of 15 for the GPU host, writes which driver each try used and how it ended into
   `gpu-probe.log`, shows those lines on the GPU page, and puts the log in the diagnostic ZIP.
   Rendering on the Adreno is not proven; without it iPadOS draws on the CPU.
4. **`ldapur`/`stlur` (LRCPC2)** on a core without it: any reached would stop the process
   with SIGILL; none is handled in software yet.

## Display

5. The default panel is the screen's own (1800 × 2880 on the Xiaomi Pad 6, iPadOS laid out in
   CI), but issue 0 hit every CI boot at that size so far; Settings → Display switches to the
   iPad mini's 1488 × 2266. Full screen, rotation and the immersive mode are implemented and
   not yet seen on the tablet.
6. Refresh rate: upstream drives up to the screen's rate (120 Hz on its test phone); 144 Hz
   on the Xiaomi Pad 6 is untested.

## Features asked for and not implemented

7. Microphone, Bluetooth, stylus, hardware keyboard and mouse, brightness from iPadOS,
   clipboard and file sharing between Android and iPadOS (only IPA installs cross today).
8. App settings for RAM use, GPU driver choice, resolution/FPS, backup/restore, firmware
   repair and live CPU/GPU/RAM/FPS monitoring: not written yet (upstream has the log share,
   device switch and update check).
9. Pause/resume: Android keeps iPadOS running in the background (upstream's behaviour);
   no explicit pause.

## Signing

10. Releases are signed with MipadOS's own permanent key (repository secret
    `ANDROID_KEYSTORE`). An APK built without it (forks, pull requests) is signed with a key
    made for that run and will not install over a release.
