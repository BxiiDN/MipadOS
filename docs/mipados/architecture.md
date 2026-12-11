# MipadOS architecture

MipadOS is a fork of [iDroid](https://github.com/tiann/iDroid). It keeps iDroid's design
whole — read [docs/architecture.md](../architecture.md) first — and adds an iPad as the
device the app is by default. This page lists only what MipadOS changes and why.

## The pipeline (unchanged from upstream)

```
Android app (Java, io.github.bxiidn.mipados)
  ├─ fwprep (Go, libfwprep.so)      IPSW members → System + OS cryptex + Data volumes,
  │                                  dyld shared cache prepared, IOKit registry from the
  │                                  iPad's device tree
  ├─ ikernel (C++, libikernel.so)   stands in for XNU: seccomp traps svc #0x80, BSD calls,
  │                                  Mach IPC/MIG, IOKit; every iPadOS process is a Linux
  │                                  process of the app, on the CPU directly
  └─ gpu-host (libgpuhost.so)       Metal → reims-vgpu → metal2vulkan → Vulkan → Adreno
                                     (the system's driver, or Mesa Turnip when it is below
                                     the runtime's floor)
```

No emulator, no hypervisor, no root, nothing flashed.

## Why the iPad mini (6th generation)

Upstream runs one firmware: iOS 27.2.1 (24B156) for the iPhone 14 (iPhone14,7, A15,
T8110). MipadOS picks the iPad whose firmware is the closest to it, so that everything
upstream verified on that firmware carries over:

| | Upstream | MipadOS |
| --- | --- | --- |
| Model | iPhone14,7 (D27AP) | iPad14,1 (J310AP), iPad mini 6th gen, Wi-Fi |
| Chip | A15, T8110 (ApChipID 0x8110) | A15, T8110 (ApChipID 0x8110) |
| GPU family | AGX G14 | AGX G14 |
| Build | iOS 27.2.1, 24B156 | iPadOS 27.2.1, 24B156 |
| IPSW | `iPhone14,7_27.2.1_24B156_Restore.ipsw` | `iPad_Fall_2021_27.2.1_24B156_Restore.ipsw` |
| System / OS cryptex | 141-10327-223 / 141-09773-235 | 141-10472-224 / 141-09336-234 |
| Panel | 1170 × 2532, 460 ppi | 1488 × 2266, 326 ppi |

Every number in the right column was measured from Apple's server by
[`.github/workflows/ipad-audit.yml`](../../.github/workflows/ipad-audit.yml), whose same
steps reproduce the left column exactly. Newer iPads (A16, A17 Pro, M-series) would bring a
different chip, GPU family and shared cache: none of upstream's verification would hold.

The Wi-Fi model is taken: it has no baseband for the system to wait for.

## What changed

**fwprep** (`tools/fwprep`)
- `install.go`: the firmware set `iPad14,1` (members and sizes as measured).
- `identity.go`: the iPad mini panel and the host name `iPad`, written to the root's
  `Caches/idroid/identity`, which ikernel reads.
- `cache.go`: the iPad's shared cache (UUID `a9b5c49d…`) gets QuartzCore's two patches —
  the window server's CPU renderer and `CAMetalContextCreate`'s 30-second wait — at the
  addresses its symbols have (the same as the phone's: same build, same chip), with every
  replaced word expected. Upstream applied the phone's patches to any cache it did not
  know; MipadOS applies them to the phone's cache alone and prepares an unknown cache
  without code patches, since a patch written at another cache's address would break a
  function at random.

**ikernel** (`kernel/`)
- `identity::tablet()` and `identity::ios_family()`. launchd's personas are an iOS-family
  device's (iPhone or iPad), not a watch's.
- The iPad's QuartzCore words go back for the GPU path through the generic
  `restore_replaced_words` (fwprep's restore file), not the phone's address table.
- `Caches/idroid/display`: the panel the app's display setting chose replaces the
  device's own (panel lines only).

**The app** (`app/`)
- Its own name, package (`io.github.bxiidn.mipados`, Java package and JNI names alike),
  icon and boot picture, as [TRADEMARKS.md](../../TRADEMARKS.md) asks of a fork.
- `Device.IPAD` is the default; the iPhone and the Apple Watch stay selectable in Settings.
- The guest daemons (speaker driver, IPA installer, DNS bridge), IPA installs and the
  first-boot wait apply to an iOS-family device.
- The device check lets a 4.19 kernel on a processor without pointer authentication pass
  in amber (see [compatibility.md](compatibility.md)).

## The display

iPadOS lays out its UI from the panel it is told of. The default is the iPad mini's own
panel (1488 × 2266, portrait), shown on the Xiaomi Pad 6's 2880 × 1800 screen without
distortion (the app keeps the aspect). A panel of the tablet's own shape (1800 × 2880) can
be given through `Caches/idroid/display`; whether SpringBoard lays out a non-Apple size
correctly is untested, so it is not the default.
