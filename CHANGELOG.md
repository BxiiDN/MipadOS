# Changelog

MipadOS's own changes. Upstream iDroid's history is in the git log before the fork point
(`7e59fc3`, "feat(sensors): motion sensors, device motion and screen rotation…").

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
