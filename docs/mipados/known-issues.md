# MipadOS: open issues

What is not done or not proven yet, most important first. Upstream's own list is
[KNOWN-ISSUES.md](../../KNOWN-ISSUES.md); everything in it applies here too.

## Found in CI

0. **Touch does not reach iPadOS on the arm64 runner.** iPadOS boots to its Home Screen
   (read by OCR in both boots), but a tap sent over ikernel's panel link on the Settings
   icon did not open it ([testing.md](testing.md) §3b). Next: a boot with ikernel's touch
   log (`--log frames` prints `touches:`), checking that backboardd opened the
   `Touchscreen` service and that its events reach SpringBoard; compare with the same run
   on the iPhone firmware. Until then touch on the tablet is expected to fail the same way.

## Not yet proven on the Xiaomi Pad 6

1. **No run on the tablet yet.** Everything below the firmware's install (ikernel on msm-4.19
   and the Kryo 585, the Adreno 650 through Qualcomm's driver or Turnip, touch, sound,
   sensors) is inherited from upstream and untested on this device. The proof plan is in
   [testing.md](testing.md).
2. **Kernel 4.19.** Upstream has never run below 5.10. The audit of ikernel's host calls
   found nothing missing in 4.19, but behaviour differences (seccomp, `MAP_FIXED_NOREPLACE`
   honoured, `/proc` fallback for descriptor passing) can only be seen on the device.
3. **Adreno 650.** Untested. Qualcomm's SM8250 driver is probably below metal2vulkan's
   floor, so Turnip is expected to draw; if neither takes the device, iPadOS draws on the
   CPU (slow, but correct).
4. **`ldapur`/`stlur` (LRCPC2)** on a core without it: any reached would stop the process
   with SIGILL; none is handled in software yet.

## Display

5. The default panel is the iPad mini's (1488 × 2266, 8.3", 326 ppi), scaled onto the
   2880 × 1800 screen with its shape kept: iPadOS's own tablet UI, not the tablet's full
   width. A panel of the Xiaomi Pad 6's shape is possible (`Caches/idroid/display`) but
   SpringBoard's layout at a size Apple never shipped is unknown; the in-app setting for it
   is not written yet.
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
