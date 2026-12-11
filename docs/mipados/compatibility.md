# MipadOS compatibility

Statuses: **VERIFIED** (proven by a test whose evidence is linked), **PARTIAL** (part of it
proven), **UNTESTED** (implemented or inherited, not yet run where it counts), **BLOCKED**
(known not to work yet). Nothing here is VERIFIED on the Xiaomi Pad 6 until a run on the
tablet says so ([testing.md](testing.md)).

## Target device: Xiaomi Pad 6 (pipa, 23043RP34C)

| Requirement (upstream) | Xiaomi Pad 6 | Status |
| --- | --- | --- |
| arm64 with LSE atomics | Kryo 585 (Cortex-A77 / A55, Armv8.2): LSE present | expected OK |
| Pointer authentication (optional) | absent: PAC instructions are rewritten in the shared cache (`-nopauth`) and done in software (`isa_compat.cpp`) | UNTESTED on this CPU |
| RCpc `ldapr` | present on the A77 (`lrcpc`); rewritten to `ldar` where a core lacks it | UNTESTED on this CPU |
| `fjcvtzs` (JSCVT) | absent: emulated in ikernel's SIGILL handler (`isa_compat.cpp`) | UNTESTED on this CPU |
| PAC sites outside the cache | each emulated once, then rewritten as RET/BLR/BR/NOP (v0.2, `isatest`) | unit-tested on arm64; UNTESTED on this CPU |
| Linux 5.10+ (no PAuth) | msm-4.19.325 | **decided by the probe on the tablet** (v0.2): `libmipadosprobe.so` tries every capability ikernel needs; CI boots iPadOS with all post-4.19 system calls answering ENOSYS (testing.md §7). `pidfd_getfd` is replaced by an `SCM_RIGHTS` handover |
| 8 GB RAM | 8 GB | OK |
| 50 GB free storage | 256 GB model | OK |
| Android phantom-process limit lifted | Developer options (Android 13+) | as upstream's guide |

The ISA census of the iPad's shared cache (`fw/isa_census.py`, run by the audit workflow)
counts about 16 million PAC instructions, 166 000 `ldapr`, 1 200 `fjcvtzs` and some
110 000 words matching the `ldapur/stlur` mask (a 9-bit mask: mostly data, as the census
notes). Upstream handles the first three; whether any `ldapur/stlur` is reached on a core
without LRCPC2 is to be seen in the tablet's log (`ikernel: SIGILL`).

## GPU: Adreno 650

| | Status |
| --- | --- |
| Metal → reims-vgpu → metal2vulkan → Vulkan | inherited from upstream, device-independent |
| Qualcomm's own Vulkan driver | tried first; on SM8250 it is likely below metal2vulkan's floor |
| Mesa Turnip (A6xx is Turnip's oldest, best-supported family) | carried in the APK; the app falls back to it automatically | 
| Adreno 650 tested | **REFUSED on the tablet in v0.1** (the user's check). v0.2 shows the host's reasons on the GPU page and in the diagnostic archive; the cause is not known until that log is read |
| CPU rendering fallback | iPad's QuartzCore patches in place (fwprep) |

## Firmware

| Device | Firmware | Status |
| --- | --- | --- |
| iPad14,1 iPad mini (6th gen) | iPadOS 27.2.1, 24B156 | measured (audit workflow); install + boot on arm64 Linux: see testing.md |
| iPhone14,7 | iOS 27.2.1, 24B156 | upstream's, unchanged |
| Watch7,1 | watchOS 27.2, 24S118 | upstream's, unchanged |

Other iPads, other versions: not supported. A different chip or build changes the shared
cache, its patches and the GPU's feature profile; each needs the audit again.

## Hardware integration on the tablet (inherited from upstream)

Touch and multi-touch with iPadOS's edge gestures, volume keys, the speaker, motion
sensors and rotation, battery and charging state, the network (outbound, through Android),
IPA installs, and the camera (experimental): implemented upstream for iOS; the same code
serves iPadOS. All **UNTESTED** on the Xiaomi Pad 6.

Not implemented upstream and not yet in MipadOS: microphone, Bluetooth, stylus, hardware
keyboard and mouse, brightness from iPadOS, clipboard sharing, and file sharing between
Android and iPadOS beyond IPA installs. These are listed in [known-issues.md](known-issues.md).
