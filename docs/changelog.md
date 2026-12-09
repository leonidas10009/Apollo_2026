# Changelog

## Apollo 2026 1.0.10 — 2026-12-09

### Release build and CI fixes (2026-12-09)

- **Native Windows CI repaired.** `test_sunshine` now receives the vendored
  `libs/apollo-hid/include` path, so `src/updates.cpp` finds
  `apollo/hid/driver_version.hpp` on a clean checkout. The tray visual test
  also receives the platform icon set it validates (`.ico` on Windows, PNG on
  macOS) instead of only the SVG sources, which fixes the missing
  `test_assets/web/images/apollo.ico` failure in run `48366616252`. Its
  assertions now match the current Apollo tray labels and accept the
  server-qualified `Open Apollo (...)` menu entry, so it validates production
  behavior instead of stale upstream strings.
- **Gamepad identity options exposed.** `gamepad_backend` and
  `gamepad_identity` are documented in `docs/configuration.md` and editable in
  the Web UI Input panel (`config_tabs.json` and `en.json`), so USB/IP GIP apps
  can be configured without editing `apps.json` by hand.
- **ApolloInput Nova version corrected to 0.4.2** in the public header and
  documentation, matching CMake and the changelog.
- The Web UI bundle was rebuilt (`index-D_V1gbwT.js`) and deployed together
  with the host and the feedback sidecar.

### Apollo identity sidecar (2026-12-08)

- **Host-side USB/IP identity plane for Xbox GIP.** A new
  `apollo-identityd` sidecar (HIDMaestro 2.4.2, self-contained .NET) lets an app
  receive an Xbox pad as a real USB/IP GIP device instead of the VHF HID
  sibling. This is what makes SDL3/Eden accept the pad in RetroBat.
- **Per-app configuration:** `gamepad_backend = "usbip"` and
  `gamepad_identity = "auto" | <profile>` in `apps.json`. Xbox
  One/Series/Elite map to `xbox-one-s`/`xbox-series-xs`/`xbox-elite-v2`;
  everything else keeps VHF/XUSB. `SaveApp` preserves both fields when the app
  is edited in the Web UI, and the host falls back to XUSB/VHF if the sidecar
  is unavailable.
- **Security and packaging:** one named pipe per pad with an ACL for
  SYSTEM/Administrators/current user; only `xbox-*` gamepad profiles are
  accepted. `tools/apollo-identityd/build.ps1` and the Windows packaging rules
  publish/install the self-contained sidecar in `apollo-identityd\`.
- **Validated:** SDL2/SDL3 `Xbox One Controller`, XInput slot 0,
  DirectInput, RetroBat/Eden `SDL3 match` + Player 1 without
  `No SDL3 match`; two simultaneous pads SDL3 2 / XInput slots 0-1. The driver
  and protocol 3 are unchanged.
- **Left stick fix (2026-12-08):** the HIDMaestro GIP profile does not fill the
  simple-stick roles, so the sidecar treated both sticks as the right one. It
  now maps by position (0 = left, 1 = right); deployed with backup
  `apollo-identityd.bak-before-leftstick-20261208-215457`.
- **Right-stick volume:** EmulationStation's `RightStickVolume`, not a pad
  axis; disabled in `es_settings.cfg` with backup. Confirmation pending.
- **Pending:** confirmation of left stick/volume, exact per-model identity
  (client VID/PID/name/bus packet), GIP rumble (report `0x0F`; a dedicated
  feedback queue is required), UI fields and a host version bump. See
  `apollo HID/docs/PENDING-2026-12-08.md` and
  `apollo HID/docs/USBIP-DYNAMIC-IDENTITY-DESIGN.md` in the driver repository.

### Input

- **Input detection compatibility layer (Apollo HID 0.8.0 / driver 0.1.6.0).**
  The vendored `libs/apollo-hid` now includes `apollo::hid::compat`, the
  `apollo-hid-detect` verifier, the XUSB `xinputhid` re-arrival and the scoped
  `WgiCompatSession` for virtual DualSense. `ApolloHidBackend` enables the DS5
  mapping before `create_pad()` when no physical DualSense is present, releases
  it on disconnect and recovers stale Apollo-owned mappings at startup. The
  DualSense descriptor is now the 275-byte layout-compatible form (13-bit
  vendor field as a value); the input report remains 64 bytes. The driver
  source package in `src_assets/windows/drivers/apollohid` was updated to 0.1.6.0 and
  hash-verified. Validation: `apollo-hid-detect` PASS for HID/DI/Raw/WGI/SDL3
  on generic/DS4/DS5/Switch/Steam and for Xbox Series XUSB; libScePad accepts
  the 275-byte DualSense; driver conformance 92/92 + fuzz 5.000.

### Windows packaging

- **Separate Apollo HID driver download:** the NSIS installer and portable host
  ZIP no longer bundle or install the 0.1.6.0 UMDF2 package. Release packaging
  rebuilds `apollohid_package` directly from the private `apollo HID` source,
  signs it with the existing development certificate, then creates
  `Apollo-HID-Driver-win64.zip`, its SHA-256 asset and a release manifest. The
  server checks the stable manifest at startup and once per day, then shows a
  download notice when the installed driver is older. Installation remains a
  separate administrator action and requires `install.bat --allow-dev-cert`.
  Installing or removing the gamepad driver does not install or remove the
  host. The XUSB companion keeps `WD` access for `xinput1_4`.
- **Reproducible Apollo HID build:** the client/core sources are vendored in
  `libs/apollo-hid`; the host sets `APOLLO_INPUT_APOLLO_HID_DIR` to that copy and
  `APOLLO_INPUT_REQUIRE_APOLLO_HID=ON`, so a clean checkout cannot silently
  build a host without the backend. The separately generated driver asset checks
  client/core and driver versions against the source, INF and DLL resources, and
  writes SHA-256 manifests for the package and release asset.

### Input

- **Xbox composite HID and XUSB now use separate ContainerIDs (1.0.8).** Sharing
  one container made the `xinputhid` upper filter on the XUSB node drain the HID
  input queue: `HidD_GetInputReport` returned the latest report, but `ReadFile`
  (SDL2/HIDAPI, DirectInput, joy.cpl) timed out with zero reads, so RetroBat/ES
  detected the pad but received no buttons or axes. The XUSB companion now uses
  its own per-index container and the HID sibling keeps the serial-derived
  container. Verified with `apollo-hid-read --readfile`: live 17-byte reports.
- **RetroBat hotplug recreation (1.0.9/1.0.10).** EmulationStation opens virtual
  HID pads once at startup and does not attach a reader to pads that predate its
  input subsystem. After launching the `retrobat` app, Apollo now destroys and
  recreates the retained pads so ES receives a hotplug event. Recreation is
  serialized with an `input_t::recreating_gamepads` guard and client packets are
  dropped while it runs, avoiding the double-create race that left the host
  feeding a different HID node than the one ES enumerated. The host logs
  `Recreating virtual gamepad [n] for frontend hotplug` once per controller.
- **Xbox controllers are now composite HID + XUSB/XInput pads.** A physical
  Xbox controller exposes a HID collection for SDL/DirectInput and an XUSB
  interface for XInput. The virtual pad previously exposed only XUSB, so
  RetroBat/EmulationStation (SDL2) could not enumerate it even though XInput
  games could. The Apollo HID backend now creates both siblings, submits the
  same state to both, and deduplicates feedback. This keeps every input API
  working without forcing a DS4 profile. The initial 1.0.7 build shared one
  container GUID; 1.0.8 separates them because `xinputhid` drained the HID
  `ReadFile` queue (see the entry above).
- **PS4 clients no longer become PS5 pads in automatic mode.** The GameStream
  arrival packet reports the PlayStation family but not the exact model. Apollo
  now selects DualShock 4 for PlayStation clients (and unknown touchpad/motion
  pads) instead of inferring DualSense from capabilities. `ds5`/`ds5_edge`
  remain explicit selections. The libvirtualhid path uses the same rule.
- **Xbox 360 is selectable with the Apollo HID driver.** `gamepad = x360` is no
  longer rewritten to `auto`; Apollo HID already serves it through the
  XUSB/XInput companion with the compatible `045E:028E` identity.
- **Apollo HID feedback callback snapshot.** The backend callback now captures
  the feedback queue and client index by value, removing the race with
  `rebind_gamepad()` during a resumed session.
- Fixed inverted Y axes on Apollo HID virtual gamepads. Sunshine/Moonlight sends
  XInput convention (positive Y is up) while ApolloInput uses the native HID
  convention (positive Y is down); both left and right Y axes are now converted
  and saturated correctly.
- Added `InputAxisConversionTest.ConvertsXInputYToHidAxis`.
- **DualSense adaptive-trigger feedback:** the Apollo HID backend now keeps the
  raw 11-byte left/right trigger blocks and the valid mask, forwards the
  `0x05` off effect and sends them through `set_adaptive_triggers`. Zero-motor
  rumble reports are forwarded as explicit stops. ApolloInput Nova is now
  `0.4.0`.
- **Stable Apollo HID identity:** ApolloInput 0.3.2 adds
  `create_with_identity()` and `create_compatible_with_identity()`. The host
  passes `pad/<profile>/<globalIndex>` from `alloc_gamepad()`, so the Windows
  instance, container and pairing MAC survive reconnects and restarts instead
  of rotating with the process ID. Regression tests cover identity propagation
  through profile fallback.
- **Phantom devnodes:** VHF leaves a Code 45 PnP devnode after `VhfDelete`. The
  embedded Apollo HID client now removes the exact non-present Apollo parent and
  HID child with `DIF_REMOVE` from `destroy()`/`close()`, and the first `open()`
  of the service reaps leftovers from a crash or forced kill. This is the
  root-cause fix; the manual cleanup script remains only as recovery. Validation
  with the installed driver and 1.000 cycles is pending.
- **Session-end and periodic reaper:** Apollo HID client 0.7.5 and ApolloInput
  0.4.0 add `reap_stale_devnodes()` / `Backend::reap_stale_devices()`. The host
  attempts a cleanup immediately when a virtual pad is freed, triggers a
  one-second retry burst for 30 s, and keeps a 60 s reaper as the long-stop.
  The reaper skips while `active_apollo_gamepads > 0` and performs a single
  SetupAPI enumeration per pass, so it never competes with the input path.
- **Conformance elevation gate:** `apollo-hid-conformance` now exits with 77
  before creating devices when the process token is not elevated. A
  non-elevated `ctest` run had left 72 Apollo parent phantoms and 36 orphan
  children; elevated cleanup returned the machine to 0 Apollo / 0 orphans.
  The elevated suite now has **92 checks** and adds the session-close open-HID
  race plus a crash-style leftover test.
- **Native Xbox XInput:** Apollo HID driver 0.1.5.8 and ApolloInput 0.4.0 route
  Xbox 360/One/Series/Elite through the XUSB companion instead of a
  DirectInput-only HID profile. The selected profile controls the reported
  VID/PID; `gamepad = xone` reports `045E:02E0`. Driver 0.1.5.7 fixed the XUSB
  slot index parser so `APOLLO0001` uses index 1; 0.1.5.8 fixes the reported
  type/subtype/flags/version. The XUSB client builds with MinGW by resolving
  `SwDeviceCreate`/`SwDeviceClose` from `cfgmgr32`. Runtime: pad on slot 0,
  packets, rumble `117/58`, LED and `XInputGetCapabilitiesEx` matching the
  physical pad.

### Web UI

- Apollo HID is presented as the free backend in all 22 supported locales.
- The gamepad backend description and the advanced-profile summary now change
  with the selected backend: automatic Virtual HID Broker/ViGEmBus, Apollo HID,
  Virtual HID Broker, ViGEmBus or None.
- The input status panel reports Apollo HID as active and shows the embedded
  ApolloInput Nova version (0.4.0).
- Virtual HID Broker paid-driver notices are suppressed when
  `gamepad_driver = apollohid`.
- Removed stale translations that claimed DualSense, Switch Pro and Xbox Series
  required Virtual HID Broker.
- Web suite: 19 files / 264 tests passed; production build deployed as
  `index-B9IE1PuG.js`.

## Apollo 2026 1.0.4 — 2026-12-04

Hotfix release for the assisted Windows updater.

### Update system

- Fixed SHA-256 verification. The updater in 1.0.2/1.0.3 emitted the digest in
  reverse byte order, so every portable update failed verification even when the
  GitHub asset was intact.
- Hashing is incremental and returns standard lowercase hexadecimal. The package
  size is checked before hashing and the download is bounded by the expected size.
- The updater refuses to start when free disk space is insufficient, cancels
  downloads during shutdown, and serializes the installer handoff so two updates
  cannot run concurrently.
- Orphaned `applying` states are reported as failures, stale failures from a
  different installed version are hidden, and the dashboard renders a single
  error alert.
- The PowerShell helper validates and extracts the package before stopping
  Apollo, mirrors every package entry except `config`/`updates`, writes the
  `version` file, removes files introduced by a failed attempt, and prunes update
  artifacts older than 30 days.

### Packaging

- Portable packages and installers now include the installed `version` file.
- The build directory's update helper is kept in sync with the source script.

### Bootstrap

- **1.0.2/1.0.3 installations cannot update themselves** because the broken
  verifier is in the installed binary. Install 1.0.4 manually once. Assisted
  updates work from 1.0.4 onward.

### Validation

- Native CTest: 967 tests, 953 passed, 14 skipped, 0 failed.
- Web: 19 files / 263 tests passed; production build passed.
- Helper success and forced-failure rollback verified in an isolated sandbox.

## Apollo 2026 1.0.3 — 2026-12-03

Release based on Sunshine `2026.1116.25010`.

### Windows gamepad backend

- Added the optional Apollo HID backend (`gamepad_driver = apollohid`) with controller profile and input/feedback routing.
- The host executable includes the Apollo HID client/core; install the separate Apollo HID UMDF2 driver package version 0.1.0.6 or newer.
- Xbox profiles enumerate as HID and do not provide XInput. Use ViGEmBus when XInput compatibility is required.

### Validation and limitations

- Windows host and production Web UI builds completed locally; the installer and portable ZIP were generated from the release source.
- Web CI passed. Native Windows CI failed during CMake configuration, so its build and CTest did not run.
- Apollo HID hardware validation remains pending. Binaries and installer are unsigned.
- Source builds with Apollo HID enabled require the private sibling `apollo HID` source checkout and `APOLLO_INPUT_APOLLO_HID_DIR`; the UMDF2 driver package is separate.

### Client defaults

- Documented Artemis TV alongside Artemis 2026 as a supported companion Android TV client.
- Newly paired clients after the first device now default to **Launch Apps** plus
  every input type (controller, touch, pen, mouse and keyboard), mask `0x07001F00`.
  Clipboard, file transfer and server-command permissions remain disabled.
- Windows creates a default `server_cmd` list with **Bubbles**, **Apagar PC**,
  **Reiniciar PC** and **Cancelar apagado** when no list exists. Existing custom
  lists are preserved.

### Updates

- Added a daily GitHub release check with dashboard, top-bar badge and system-tray
  notification. Pre-releases are included only when `notify_pre_releases` is enabled.
- Added assisted Windows updates from the portable ZIP: SHA-256 verification,
  backup, service restart and rollback. See [updates.md](updates.md).

### Security and reliability

- Web UI passwords now use PBKDF2-HMAC-SHA256 with a per-password salt, a
  constant-time verifier and a compatibility path for legacy SHA-256 hashes.
  Failed logins are rate limited without counting ordinary unauthenticated page
  loads.
- Configuration, app lists, paired-client state and credentials are written
  atomically with backups; invalid app indexes are rejected instead of silently
  rewriting the list.
- GameStream client identity is bound to the TLS connection that presented the
  certificate, missing identities fail closed, TLS session resumption is disabled
  and active connections refresh their identity deadline.
- Release notes are sanitized with DOMPurify. The Content-Security-Policy keeps
  the GameDB/IGDB cover picker and remote release-note images working while
  blocking script injection, and responses include HSTS and `nosniff`.
- The assisted Windows updater verifies the GitHub asset digest, survives the
  service job-object lifetime, writes status atomically and rolls back on failure.

### Localization

- Completed the Spanish localization catalog (202 missing keys added) and removed
  hardcoded English from the update, permission, Featured Apps, log and credential
  screens.

### Apollo HID virtual gamepad backend

- Linked ApolloInput Nova 0.3.0 and its Apollo HID UMDF2 + VHF backend into the
  Windows host.
- Added the explicit `gamepad_driver = apollohid` option with profile selection
  for Xbox One/Series/Elite, DS4/DualSense/Edge, Switch Pro, Steam Controller/Deck
  and generic HID. The existing `all` policy is unchanged.
- Routed per-controller buttons, axes, triggers, touch, motion and supported
  rumble/LED feedback through ApolloInput. Apollo HID Xbox profiles are HID and
  do not provide XInput; use ViGEmBus for XInput compatibility.
- Forwarded configured stick/trigger deadzones and PlayStation-style profile
  preferences to Apollo HID. Battery and adaptive-trigger feedback are not yet
  exposed by the host adapter.
- Updated the Input UI, configuration reference, compatibility notes and status
  documentation. Hardware validation of the host integration remains open.

## Apollo 2026 1.0.2 — 2026-11-21

Maintenance release with controller integration, session cleanup and Web UI updates.

### Session and app cleanup

- The default Windows **Steam Big Picture** entry now uses `steam://exit` and
  `terminate-on-pause`, so leaving Big Picture and closing Steam happen when the
  last client disconnects instead of leaving the Steam window open on the desktop.
- Creating an application in the Web UI now assigns a UUID, and editing an app
  without sending its UUID preserves the existing identity.
- Repeated `proc::terminate()` calls are now safe no-ops, and stale prep-command
  iterators are cleared after termination.
- Added regression coverage for the default Windows Steam entry and for app UUID
  generation/preservation.

### ApolloInput Nova 0.3.0

- Vendored `libs/apollo-input` **0.3.0** with the native **Apollo HID**
  (UMDF2 + VHF) backend for Windows.
- Apollo HID supports `generic`, `dualshock4`, DS5/Edge, Xbox
  One/Series/Elite, Switch Pro and Steam Controller/Deck. Advanced profiles use
  compatibility HID descriptors; Xbox profiles are HID, not XInput.
- Apollo HID supports one client handle per virtual device, up to 8 simultaneous
  controllers and DS4/DS5 feedback/touchpad/IMU.
- Added safe PnP driver-version probing; the backend refuses driver 0.1.0.5
  before opening a control handle.
- At this release, Apollo HID was not yet linked or selectable from the host;
  host integration followed in 1.0.3.

### Gamepad precision and compatibility

- Added profiles for Xbox Elite, DualSense Edge, Steam Controller and Steam Deck,
  plus trigger rumble, player LEDs, battery, paddles, misc buttons and
  `Button::misc2`.
- Added `recommended_profile()`, `profile_capabilities()`, `profile_identity()`,
  `profile_compatibility_chain()` and `Backend::create_compatible()`.
- Added radial stick deadzone, center snap, trigger deadzone and
  `Device::set_deadzone()`.
- Made the Linux uinput backend profile-aware with profile-specific USB identity
  and extra buttons.
- Added the Windows controller tester; the standalone library also ships a
  browser-based visual tester.
- Apollo host: added `gamepad_stick_deadzone` (0–30 %, default 3) and
  `gamepad_trigger_deadzone` (0–30 %, default 2), radial filtering, resume
  neutralization and `LI_CTYPE_STEAM` detection.
- Web UI: deadzone controls and English locale strings.
- Web UI: application posters keep their aspect ratio with a contained image and
  a blurred backdrop instead of cropping square or landscape art.
- Web UI: Featured Apps is now a local directory with **Artemis 2026** only;
  official Moonlight clients are no longer advertised by Apollo.
- Web UI: the Input tab shows the ApolloInput Nova integration status, the
  active host backend and the precision values, and clarifies that advanced
  profiles require Virtual HID Broker.
- Added controller compatibility and integration documentation.
- Tests: 948 C++ tests (935 pass, 13 skipped, 0 failures), 258 Web UI tests and
  2/2 `apollo-input` tests.

## Apollo 2026 1.0.1 — 2026-11-20

Maintenance release focused on remote power control.

- Added authenticated `POST /servercmd?index=N` on the GameStream HTTPS server to run
  an entry from `server_cmd` without an active stream. Requires a paired client
  certificate and the `server_cmd` permission.
- Refactored `server_cmd` execution into `stream::execute_server_command()` and shared
  it with the control stream.
- Documented the endpoint, security requirements and a power-command example in
  [configuration.md](configuration.md).
- Artemis client: shut down / restart / cancel actions in the PC action sheet, with
  confirmation and no stream required.
- Version metadata: release builds now record the Git commit. Use Git for Windows when
  configuring on Windows to avoid a false dirty tree from the MSYS2 Git submodule check.

## Apollo 2026 1.0.0 — 2026-11-20

First stable Apollo 2026 release, based on Sunshine `2026.1116.25010`.

- Rebased Apollo on the Sunshine 2026 architecture while retaining Apollo features.
- Added the modern Vue 3 Web UI with sidebar shell, dashboard, command palette,
  themes, client management, app ordering, `.art` export and OTP/QR pairing.
- Restored virtual display (SudoVDA), per-client permissions, commands, input-only
  mode, rumble forwarding and VideoToolbox software policy.
- Windows target renamed to `apollo.exe`; installer includes the complete SudoVDA
  package and setup scripts.
- Added the standalone MIT [`libs/apollo-input`](../libs/apollo-input/README.md)
  library with ViGEmBus and uinput backends.
- Removed unregistered legacy Web UI handlers, unused Vue components and dead
  Sunshine icon assets.
- Hardened cover uploads with CSRF validation, fixed missing-UUID handling for
  virtual displays, and made optional update checks non-blocking.
- Dependency cleanup: `npm audit` reports 0 vulnerabilities.
- Tests: 942 C++ tests (931 pass, 11 skipped, 0 failures) and 238 Web UI tests.

### Known limitations

- Virtual HID Broker requires a paid machine license for driver-backed gamepads.
- ViGEmBus is EOL and only provides Xbox 360/DualShock 4 emulation.
- Code signing, clean-machine installer validation and macOS hardware validation
  remain pending.
- See [status.md](status.md) for the full open-work list.

See the [Apollo releases](https://github.com/leonidas10009/Apollo_2026/releases) for binaries and
release notes.
