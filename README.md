<p align="center">
  <img src="assets/mipados-logo.svg" alt="MipadOS" width="96" height="96">
</p>

<h1 align="center">MipadOS</h1>

<p align="center">
  iPadOS, unmodified, inside an ordinary Android app — made for the Xiaomi Pad 6.<br>
  No flashing. No root. No CPU emulation. No virtual machine.
</p>

<p align="center">
  <a href="https://github.com/BxiiDN/MipadOS/releases/latest">Download APK</a> ·
  <a href="docs/mipados/compatibility.md">Compatibility</a> ·
  <a href="docs/mipados/testing.md">Test results</a> ·
  <a href="docs/mipados/known-issues.md">Open issues</a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

---

MipadOS is a fork of [iDroid](https://github.com/tiann/iDroid) by the iDroid authors. iDroid
runs Apple's own iOS user space natively on an Android phone's arm64 CPU, with a small
program, `ikernel`, standing in for Apple's XNU kernel. MipadOS keeps that architecture whole
and makes the device it runs an **iPad**: iPadOS 27.2.1 for the iPad mini (6th generation),
whose A15 chip and firmware build are the very ones upstream runs on the iPhone 14 — so what
upstream verified carries over, instead of an iPhone dressed up as an iPad.

> **Work in progress, and honest about it.** iPadOS installs and boots under ikernel on arm64
> Linux in CI (see [Test results](docs/mipados/testing.md)). It has **not yet been run on a
> Xiaomi Pad 6**; until it has, the tablet-side items below are untested.
> MipadOS contains no Apple software: the app downloads the firmware from Apple's servers.

## Status

| | Status |
| --- | --- |
| iPad firmware chosen by audit (iPad14,1, A15/T8110, 24B156) | done — measured from Apple's server |
| `fwprep install` of iPadOS 27.2.1 | verified in CI (arm64 Linux) |
| launchd / backboardd / SpringBoard running | verified in CI (arm64 Linux) |
| iPadOS Home Screen drawn (CPU rendering), read by OCR | verified in CI, first and second boot |
| Data kept across a restart | verified in CI (Home Screen layout not rebuilt) |
| Touch from the panel link opening an app | **not working yet** in CI — top open issue |
| Snapdragon 870 (no PAC, kernel 4.19) | allowed by the device check as *untested*; needs the tablet |
| Adreno 650 hardware rendering (Turnip fallback carried) | untested on the tablet |
| Touch, sound, sensors, network on the tablet | inherited from upstream, untested on the tablet |

## How it works

- **`ikernel` plays XNU.** Every system call iPadOS makes is intercepted with `seccomp` and
  answered by `ikernel` (BSD calls, Mach IPC, IOKit…). Each iPadOS process is a Linux process
  inside the app's sandbox, running on the CPU directly.
- **`fwprep` prepares the firmware** on the tablet: it reads only the IPSW members it needs
  (byte ranges, resumable), unpacks the System volume and OS cryptex, prepares the dyld
  shared cache for a CPU without pointer authentication, and builds the IOKit registry from
  the iPad's own device tree.
- **Metal on the GPU.** Metal is translated to Vulkan through
  [reims-vgpu](https://github.com/steelbrain/reims-vgpu) and `metal2vulkan`, on Qualcomm's
  driver or Mesa's Turnip (Adreno 6xx/7xx); CPU rendering is the fallback.

Details: [docs/mipados/architecture.md](docs/mipados/architecture.md) (what MipadOS changes)
and upstream's [docs/architecture.md](docs/architecture.md).

## Requirements

| | |
| --- | --- |
| Device | Xiaomi Pad 6 (pipa) is the target. Other arm64 Android devices that meet upstream's floor may work. |
| Processor | arm64 with LSE atomics |
| Kernel | 5.10+; 4.19 allowed as untested on processors without pointer authentication |
| Memory / storage | 8 GB RAM, ~50 GB free (less with a local IPSW) |
| Firmware | iPadOS 27.2.1 (24B156) for iPad mini (6th generation), downloaded from Apple during setup (Apple's software, under Apple's license; complying with it is up to you) |

## Install

1. Download `MipadOS-*.apk` from [Releases](https://github.com/BxiiDN/MipadOS/releases/latest)
   and install it. Later releases install over it (one permanent signing key).
2. Open it and follow the guide: device check → allow child processes (Developer options →
   *Disable child process restrictions*) → firmware (download ~11 GB, or pick a local
   `iPad_Fall_2021_27.2.1_24B156_Restore.ipsw`) → prepare.
3. Boot. The first boot builds the app registry and Home Screen and takes several minutes.

To report a problem: long-press the icon → **Settings** → **Share logs**, right after it
happens.

## Building

Everything builds in GitHub Actions: `APK` (the app, on macOS), `iPad firmware audit`
(re-measures the firmware) and `iPad boot` (installs and boots iPadOS on an arm64 runner).
Local builds: upstream's [docs/building.md](docs/building.md); the app id is
`io.github.bxiidn.mipados`.

## Legal

MipadOS is an independent project, not affiliated with or endorsed by Apple, Google,
Xiaomi or the iDroid project. iPadOS, iPad and iPhone are trademarks of Apple Inc.; Android
is a trademark of Google LLC; Xiaomi is a trademark of Xiaomi Inc.

This repository contains no firmware and no code of Apple's. `kernel/gen/` holds names of
system calls and MIG routines taken from the tables in Apple's open-source XNU;
`gpu/bundle/compat/` declares a few calls and records as those sources give them. The
shared-cache patches in `tools/fwprep/cache.go` are addresses and instruction words, as
upstream's are.

## License

Copyright (C) 2026 the iDroid authors and the MipadOS contributors (each commit's author, in
the git history).

MipadOS is free software: you can redistribute it and/or modify it under the terms of the
GNU General Public License as published by the Free Software Foundation, either version 3
of the License, or (at your option) any later version ([LICENSE](LICENSE)). It is
distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the
implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. Each source file
names its license on its first line (`SPDX-License-Identifier`).

As section 7(e) of the GPL allows, iDroid's license grants no rights to the name "iDroid"
or its picture ([TRADEMARKS.md](TRADEMARKS.md)); MipadOS therefore has its own name, package
and icon, and is "based on iDroid".

Other people's work in the repository and in the app stays under its own license:

- `gpu/patches/` holds changes to `reims-vgpu` and `metal2vulkan`, which are their authors'
  under the GNU GPL (version 2 or later) or LGPL (version 3 or later); the patches, and
  `gpu/bundle/compat/` that the bundle's build uses, carry those licenses
  (`GPL-2.0-or-later OR LGPL-3.0-or-later`).
- `tools/fwprep/aea/` is blacktop's, under the MIT license
  ([its LICENSE](tools/fwprep/aea/LICENSE)).
- Mesa's Turnip and libadrenotools, where the APK carries them, under their own licenses
  (listed in the app's Settings → Licenses).

Contributions are under the license of the files they change, signed off under the
Developer Certificate of Origin: [CONTRIBUTING.md](CONTRIBUTING.md).
