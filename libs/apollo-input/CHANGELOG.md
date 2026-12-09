# Changelog

## 0.4.2 — 2026-12-08

- Xbox 360/One/Series/Elite virtual pads now expose a **HID sibling plus the
  XUSB/XInput companion**. This mirrors a physical Xbox controller:
  RetroBat/EmulationStation/SDL/DirectInput see the HID collection, while XInput
  games and emulators see the XUSB interface. The host submits the same state to
  both and deduplicates feedback.
- **The HID and XUSB siblings must use different ContainerIDs.** The initial
  0.4.2 build put both under the HID serial's container. With that grouping the
  `xinputhid` upper filter on the XUSB node drains the HID input queue:
  `HidD_GetInputReport` returns the latest report, but `ReadFile` (SDL2/HIDAPI,
  DirectInput, joy.cpl) completes zero reads and the frontend detects the pad
  without receiving input. `ApolloHidBackend` now passes `nullptr` to
  `Xusb360Pad::create()`, so the XUSB companion uses its per-index container and
  the HID sibling keeps the serial-derived one. Verified with
  `apollo-hid-read --readfile` returning live reports.
- `Xusb360Pad::create()` keeps the optional container override for callers that
  explicitly need a specific XUSB container; the Apollo host does not share the
  HID container anymore.

## Unreleased

- Automatic profile selection no longer guesses DualSense from touchpad or
  motion support. PlayStation-family and unknown touchpad/motion controllers
  now select DualShock 4, because the GameStream arrival packet does not
  distinguish a DualShock 4 from a DualSense. `ds5` and `ds5_edge` remain
  explicit choices.

## 0.4.0 — 2026-12-06

- Xbox 360/One/Series/Elite now create a native XUSB/XInput pad through the
  Apollo HID companion instead of an HID-only DirectInput profile. Games and
  emulators that require XInput see a real controller.
- The XUSB client is built with MinGW and MSVC: `SwDeviceCreate`/`SwDeviceClose`
  are resolved dynamically from `cfgmgr32.dll`, so the Apollo host can embed
  the source without an MSVC-only import library.
- The XUSB companion accepts an optional packed VID/PID identity. The selected
  Xbox profile controls the reported identity (360: `045E:028E`, One:
  `045E:02D1`, Series: `045E:0B12`, Elite: `045E:0B00`).
- The backend skips XInput slots already occupied by a physical pad or ViGEmBus
  and exposes Xbox 360 in `supported_profiles()`.
- Fixed the companion slot index parser: `APOLLO0001` now maps to index 1
  instead of collapsing every instance to index 0.

## 0.3.3 — 2026-12-06

- Added `Backend::reap_stale_devices()` with a `ReapResult` summary. The
  default is a no-op; the Apollo HID backend runs the combined phantom and
  orphan-child cleanup added in Apollo HID client 0.7.4.
- The host can now retry stale Apollo HID devnode cleanup after session
  teardown. A game that keeps the HID child open no longer leaves Code 45
  phantoms until the next service start: the host attempts an immediate pass
  when a virtual pad is freed, then a one-second retry burst for 30 s, with a
  permanent 60 s reaper as the long-stop.
- Serialized Apollo HID device creation with the periodic reap so a durable
  identity being recreated cannot be removed between the driver create and the
  devnode becoming present.
- The ViGEmBus backend source is now compiled only when ViGEmClient was found.
  A Windows build without ViGEmClient previously failed on the missing
  `ViGEm/Client.h` even though CMake reported the backend disabled.

## 0.3.2 — 2026-12-05

- Added `Backend::create_with_identity()` and
  `Backend::create_compatible_with_identity()`. A host can now pass a durable
  key (for example `pad/dualsense/0`) through profile fallback so the Windows
  instance, container and pairing MAC survive reconnects and restarts.
- The Apollo HID backend derives its 16-byte serial from that key with
  `make_identity_id()`/`make_short_serial()` instead of PID + counter. The
  embedded identity source keeps the package self-contained.
- `create()` and `create_compatible()` keep their previous behavior for legacy
  callers; the default identity overload forwards to `create()`.
- Added core tests for identity propagation through fallback and for the legacy
  empty-key path.
- **Phantom devnode lifecycle:** the embedded Apollo HID client now removes the
  exact non-present `APOLLO-HID-<hex>` VHF parent and its HID child with
  `SetupDiCallClassInstaller(DIF_REMOVE)` from `Client::destroy()`/`close()`.
  The first `Client::open()` of the service reaps leftovers from a crashed
  process. Only non-present Apollo-namespaced devnodes are touched; present
  devices, physical controllers and other VHF products are excluded.

## 0.3.1 — 2026-12-04

- Preserved the raw 11-byte DualSense adaptive-trigger blocks and the trigger
  valid mask in `Feedback`. This lets a host forward resistance effects
  (weapon, bow, galloping, machine, feedback) and explicit "off" effects
  without reducing them to a mode or strength.
- Forwarded zero-valued rumble reports as stop requests. Previously only
  non-zero motor values were emitted, so a physical controller could keep
  vibrating until the client rumble timeout expired.
- Added regression coverage for trigger-only reports, explicit off effects and
  rumble stop reports.

## 0.3.0 — 2026-11-21

- Added the Apollo HID backend (`BackendKind::apollo_hid`) for the UMDF2 + VHF
  driver.
- Added a non-invasive `DEVPKEY_Device_DriverVersion` check so probing driver
  0.1.0.5 cannot trigger its global controller cleanup.
- Each Apollo HID device owns a dedicated client handle, so multiple controllers
  are isolated per file object.
- Added DS4 touchpad, IMU, rumble and lightbar passthrough through Apollo HID.
- Added compatibility HID profiles for DualSense/Edge, Xbox One/Series/Elite,
  Switch Pro and Steam Controller/Deck.
- Added player LED, trigger rumble and adaptive-trigger feedback fields.
- Added `apollo_hid`, `apollohid` and `apollo-hid` backend aliases.
- Embedded the Apollo HID client/core sources so the installed archive is
  self-contained.
- Added the `APOLLO_INPUT_WITH_APOLLO_HID` and `APOLLO_INPUT_APOLLO_HID_DIR`
  CMake options.
- Added `--backend <name>` to the controller tester `selftest` and `bridge`
  commands.
- The automatic Windows backend still prefers ViGEmBus when it is built; Apollo
  HID is selected explicitly or when ViGEmBus is absent.

## 0.2.0 — 2026-11-21

- Added `xbox_elite`, `dualsense_edge`, `steam_controller` and `steam_deck`
  profiles.
- Added trigger rumble, player LEDs, battery, paddles, misc buttons and
  `Button::misc2`.
- Added `profile_capabilities()`, `profile_identity()`, `recommended_profile()`
  and `profile_compatibility_chain()`.
- Added `Backend::create_compatible()`.
- Added case-insensitive profile, family and backend aliases.
- Added radial stick deadzone, center snap, trigger deadzone and
  `Device::set_deadzone()`.
- Made the Linux uinput backend profile-aware with correct USB identity and
  extra evdev buttons.
- Added the Windows controller tester.
- Added the visual browser-based tester.
- Added the Apollo streaming precision/anti-drift patch.
- Added controller compatibility studies and guides.
- Added Doxygen API documentation and a GitHub Pages deployment workflow.

## 0.1.0

- Initial standalone library with ViGEmBus, uinput and null backends.
