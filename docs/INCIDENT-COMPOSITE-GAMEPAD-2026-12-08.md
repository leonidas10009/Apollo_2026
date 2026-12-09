# Incident: composite Xbox pad is detected but RetroBat does not respond

**Date:** 2026-12-08 (16:15 local; updated 17:55, annotated 2026-12-09)
**Status:** **SUPERSEDED for RetroBat/Eden by the USB/IP GIP path (2026-12-08).**
The composite HID and XUSB paths deliver input at the device/Windows API level,
and a synthetic composite pad controls EmulationStation. The remaining issue
was that RetroBat's SDL3 stack expects the Xbox GIP interface, which a generic
VHF HID sibling does not expose. The host now creates a real GIP pad
(`045E:0B12`, HID child `045E:02FF`) through the `apollo-identityd` sidecar for
apps configured with `gamepad_backend = usbip`; RetroBat/Eden, SDL2/SDL3,
XInput slot 0 and two simultaneous pads were validated. The VHF/XUSB path
remains the default for other apps. GIP rumble and exact per-model identity
are still open in `apollo HID/docs/PENDING-2026-12-08.md`. This document is kept
as the diagnostic history for the composite HID/XUSB investigation.


> **Update 2026-12-08 17:55 — dead HID `ReadFile` queue found and fixed.**
>
> The original "neutral state" conclusion was incomplete: `XInputGetState`
> showed live input while the HID sibling was not delivering reports to SDL.
> The HID sibling and the XUSB companion shared the **same ContainerID**. With
> that grouping, the `xinputhid` upper filter on the XUSB node drains the HID
> input queue: `HidD_GetInputReport` returns the latest cached report, but
> `ReadFile` (used by SDL2/HIDAPI, DirectInput and joy.cpl) completes **zero**
> reads. Evidence on the composite: `apollo-hid-read 45e:0b12 --readfile`
> reported `completions=0 timeouts=16`, while the same tool in
> `HidD_GetInputReport` mode returned a report.
>
> Host releases built during this investigation:
>
> | Version | Change | ReadFile result |
> |---|---|---|
> | 1.0.7-dirty | HID + XUSB composite under one ContainerID | **0 reports / timeouts** |
> | 1.0.8-dirty | HID and XUSB get **separate ContainerIDs** | **live 17-byte reports** |
> | 1.0.9-dirty | Recreate the pad 25 s after launching RetroBat (hotplug for ES) | double recreation race, final HID node dead |
> | 1.0.10-dirty | Serialize the recreation (`recreating_gamepads`) and drop client packets during it | one `Recreating virtual gamepad [0]`; ReadFile alive |
>
> A **synthetic composite** created while ES was running (`apollo-input-controller-tester
> selftest --profile xbox_series --backend apollo_hid`) was detected by ES and
> moved the UI (3D SEN / 2048), proving the 1.0.8+ HID profile and ES mapping are
> valid. The DS4 tester pad also worked.
>
> **Current blocker:** the live client pad is created by the service before
> RetroBat/ES starts. ES opens it during startup but does not attach a reader;
> recreating it later should hotplug it, but the 1.0.10 run disconnected at
> 17:52:41 before the button test. The next validation must reconnect with
> 1.0.10, wait for the single recreation toast (~25 s), then press buttons. If ES
> still ignores it, the remaining hypotheses are (a) ES reuses the old SDL
> joystick instance because the recreated pad keeps the same serial/GUID, and
> (b) ES's own `es_input.cfg` mapping is not applied to the recreated instance.
> The next code option is to rotate the HID serial on recreation (new PnP
> instance) while keeping VID/PID, or to force an ES restart after the pad is
> recreated.
>
> Artifacts: live host `1.0.10-dirty`, SHA-256
> `B2D4FFCFE3FA86231CCD2FA89827BA767AE474849D4C83133F9FAE51EAB6F9E0`,
> 238,901,568 B. Backups: 1.0.9 in
> `deploy-backups\manual-2026-12-08-1.0.10-serialized`, 1.0.8 in
> `manual-2026-12-08-1.0.9-hotplug`, 1.0.7 in
> `manual-2026-12-08-1.0.8-container`.
>
> Code changes: `libs/apollo-input/src/backends/windows/apollo_hid_backend.cpp`
> no longer passes the HID serial's container to `Xusb360Pad::create()`;
> `src/input.cpp` stores `gamepad.arrival`, implements
> `recreate_gamepads()`/`schedule_gamepad_recreation()` and the
> `recreating_gamepads` guard; `src/process.cpp` schedules the recreation for
> the `retrobat` app; `src/input.h` exposes the new API. Host version is
> 1.0.10-dirty; `ctest` passes (`test_sunshine` 100%).
>
> Driver-side integration note:
> [INCIDENT-HID-XUSB-CONTAINER-2026-12-08.md](../../../apollo%20HID/docs/INCIDENT-HID-XUSB-CONTAINER-2026-12-08.md).

## Symptom

- RetroBat/EmulationStation did not see the virtual Xbox pad while the host
  exposed only the XUSB/XInput companion (SDL2 enumerated 0 joysticks).
- Host 1.0.7 adds a HID sibling under the same container. SDL2 now enumerates
  and opens the pad, but the user still reports that RetroBat does not respond
  ("nada sigue igual").

## Environment

| Item | Value |
|---|---|
| Host | `1.0.7-dirty`, SHA-256 `E3D8C84362B71B99A000FA72A5E16BF5E33C9AC682C52C6C1EC201FC3D1F478E`, 238.873.185 B |
| Service | `ApolloService` Running; `Release\version` = `1.0.7-dirty` |
| Driver | Apollo HID 0.1.5.9, `ROOT\SYSTEM\0001 = OK` (not modified) |
| Config | `gamepad_driver = apollohid`; global `gamepad = xone`; `retrobat.gamepad = auto` |
| RetroBat | EmulationStation `42.2026.1205.1917`, SDL2 **2.32.8** at `J:\RetroBat\emulationstation\SDL2.dll` |
| Client | Artemis 1.0.8 / Artemis TV 1.0.8-TV (announces pads in `connectionStarted()`/`deviceAdded()`) |
| Previous host | 1.0.6-dirty (`AB227D57…5284296`) in `deploy-backups\manual-2026-12-08-composite` |

Build verification for 1.0.7:
`cmake --build cmake-build-release --target test_sunshine sunshine -j 4`
(MSYS2 UCRT64) produced `1.0.7-dirty`; `ctest --output-on-failure` passed
(`test_sunshine` 1/1); `apollo-input-core-tests` passed in
`cmake-build-apollo-input`.

## What works

1. **Composite creation succeeds.** The VHF parent and the XUSB companion exist
   simultaneously and share one ContainerID:
   - VHF: `VHF\HID_DEVICE_SYSTEM_VHF\1&79F5D87&2&APOLLO-HID-D1287B25CED633ECC3FF6308777D4FDF`
   - XUSB: `SWD\ROOT\APOLLO0000` (`Apollo XUSB 360 Companion`)
   - Both: container `{BFDA546E-0934-53C9-82CB-0748BCDADB68}`
2. **HID child is present** as
   `HID\HID_DEVICE_SYSTEM_VHF\2&17a98f02&2&0000` (the suffix `&1&`/`&2&` changes
   when the pad is recreated; the ContainerID/GUID stay stable).
3. **SDL2 enumerates and opens the virtual pad:**
   - `SDL_NumJoysticks()` = **1**
   - name = `Xbox Series X Controller`
   - vendor/product = `0x045E:0x0B12`
   - GUID = `0300115b5e040000120b000000056800`
   - path = `\\?\hid#hid_device_system_vhf#2&17a98f02&2&0000#{4d1e55b2-f16f-11cf-88cb-001111000030}`
   - `SDL_IsGameController(0)` = 1
   - `SDL_JoystickOpen(0)` = OK, **6 axes, 16 buttons, 0 hats**
4. **No startup-order problem:** the pad arrived at **16:02:50**; ES started at
   **16:03:06**, then was restarted again at **16:10:33** (after the mapping
   edit) while the pad remained present.
5. **ES mapping fixed.** SDL's HIDAPI GUID includes a CRC16 of the device name
   (`0x5B11` for "Xbox Series X Controller"), so the virtual GUID differs from
   the old XInput-style entry (`030000005e040000120b000000056800`, CRC 0).
   A cloned Xbox Series mapping with GUID
   `0300115b5e040000120b000000056800` was added to
   `J:\RetroBat\emulationstation\.emulationstation\es_input.cfg`
   (backup: `es_input.cfg.bak-2026-12-08-apollo-composite`; XML validated).
   ES was restarted after the edit and the entry is present.
6. **XInput slot 0 is connected** and its packet counter advances.

## What fails

> **Superseded by the 17:55 update above.** The 15:xx neutral-state observation
> was caused by the HID `ReadFile` starvation, not by missing client input.
> `XInputGetState` was later confirmed to track the client while the HID sibling
> remained silent. The historical evidence below is kept for context.

- **The virtual pad state stays neutral.** A 30 s XInput monitor while the user
  was asked to press buttons showed:
  - `slot 0 packet 57 → 74`
  - `buttons=0x0000`, `lt=0`, `rt=0`, `lx=ly=rx=ry=0`
  - `changes=0`
- Consequently ES/RetroBat detects the pad but receives no button/stick input.
- ES logs contain only unrelated theme errors (`systemCoverSize`, missing
  `mess` system); no controller error.
- The physical Bluetooth `Xbox Wireless Controller` devnode is present on the
  host, but XInput slots 1–3 return `1167` (not connected). It is not the pad
  under test.

## Evidence summary

| Check | Result |
|---|---|
| XUSB companion present | Yes, `SWD\ROOT\APOLLO0000` |
| VHF HID parent present | Yes, `VHF\…APOLLO-HID-D1287B25…` |
| Same ContainerID | Yes, `{BFDA546E-0934-53C9-82CB-0748BCDADB68}` |
| SDL2 joystick count | 1 |
| SDL2 name / VID:PID | Xbox Series X Controller / `045E:0B12` |
| SDL2 open | OK, 6 axes / 16 buttons |
| SDL2 GUID | `0300115b5e040000120b000000056800` |
| ES mapping present | Yes (after 16:08:34 edit) |
| ES restarted after edit | Yes (16:10:33) |
| XInput slot 0 | Connected, packets advance |
| XInput state on button press | **Neutral, no changes** |

`Xusb360Pad::submit()` advances `packet_number` only when the state changes
(`xusb360_pad_state_equal`). The 57 → 74 progress therefore means the shared
state changed at least 17 times between samples, but the 50 ms sampler observed
only neutral values; the changes may be transient, caused by app/session
transitions, or use a neutral encoding the sampler did not distinguish. A
high-rate capture (or host-side logging of the incoming gamepad packet) is
needed to tell whether the client sends any non-neutral state at all.

## Root-cause hypotheses (ordered)

1. **The client is not sending controller input.** Apollo creates the pad from
   the client's gamepad arrival/capabilities packet, so the pad can exist while
   the client controller is disconnected, asleep, or not forwarded by Artemis.
   This is the leading hypothesis because the XUSB state (fed from the same host
   `GamepadState`) is also neutral.
2. **The host input pipeline is receiving neutral packets.** If the client sends
   gamepad packets but `buttonFlags`/sticks are zero, or the controller number
   does not match the allocated slot, `gamepad_update()` submits neutral state.
3. **Composite update path.** `CompositeXboxDevice::update()` forwards to both
   siblings, and `XInput` is neutral, so the HID encoding is not the first thing
   to blame; the upstream `GamepadState` is already neutral.
4. **ES mapping** was a real secondary issue and is fixed; it can only matter
   once non-neutral input reaches the pad.
5. **HID report encoding** is unlikely to be the current blocker because XInput
   and HID consume the same state; the XUSB path is also neutral.

## Next steps (current blocker)

1. **Validate 1.0.10 with the live client.** Reconnect the tablet, open
   RetroBat, wait for the single `Recreating virtual gamepad [0]` event (~25 s
   after the app launch) and the one connect/disconnect toast, then press
   buttons/sticks. Confirm:
   - `apollo-hid-read 45e:0b12 --readfile` returns changing 17-byte reports
     while pressing (the 17:52:32 run already returned a neutral report and
     `completions=2`, so the channel is alive).
   - ES moves the selection. If it does, close the incident.
2. **If ES still ignores the recreated live pad**, test whether it is reusing
   the old joystick instance:
   - Rotate the Apollo HID serial on recreation (keep VID/PID) so Windows and
     SDL see a genuinely new PnP device. The synthetic tester pad works with a
     different serial; the live pad keeps `pad/xbox_series/0`.
   - As a diagnostic, restart EmulationStation after the recreation and check
     whether the same pad then responds. If a fresh ES works, the problem is
     ES's hotplug/instance reuse, not the HID channel.
3. **Inspect ES Controller Settings** with the final pad present: verify the
   pad is listed and that the `es_input.cfg` entry with GUID
   `0300115b5e040000120b000000056800` is applied. Mapping exists
   (`es_input.cfg.bak-2026-12-08-apollo-composite` backup), but ES may not
   reapply it to a hotplugged device.
4. **Keep the host log evidence.** The live `sunshine.log` is ACL-protected; use
   the elevated copy script and grep for `CLIENT CONNECTED`, `Apollo HID gamepad`,
   `Recreating virtual gamepad`, `stale devnode cleanup` and `Failed to recreate`.
5. **Do not re-add the shared ContainerID.** The 1.0.8 split is the fix for the
   dead `ReadFile` queue. If a future release needs device grouping, remove the
   `xinputhid` upper filter or verify that it does not drain the HID sibling.

## Applied changes / work state

### Host repo `_update/Apollo-git` (WIP commit `9e83019e`, not pushed)

- `CMakeLists.txt`: version 1.0.7.
- `package.json`: version 1.0.7.
- `libs/apollo-input/CMakeLists.txt`: apollo-input 0.4.2.
- `libs/apollo-input/src/backends/windows/apollo_hid_backend.cpp`:
  - `make_container_id()` matching the driver algorithm;
  - `same_feedback()` + feedback dedupe;
  - `create_hid_locked()`;
  - `CompositeXboxDevice` (HID + XUSB, shared state, disconnect, feedback);
  - `create_xusb360(profile, name, identity_key, error)` builds the HID sibling
    (`xbox_series`, `APOLLO-HID` serial) and passes the shared ContainerID to
    `Xusb360Pad::create`.
- `libs/apollo-hid/include/apollo/hid/xusb360.hpp`: optional
  `const GUID *container = nullptr` parameter.
- `libs/apollo-hid/src/client/xusb360_win32.cpp`: uses the override, otherwise
  the per-index container.
- Docs: `docs/changelog.md`, `docs/controller-compatibility.md`,
  `docs/status.md`, `libs/apollo-input/CHANGELOG.md`.

### `apollo HID` checkout (WIP commit `21a6bcf`, not pushed)

- Same two XUSB files (`include/apollo/hid/xusb360.hpp`,
  `src/client/xusb360_win32.cpp`) as the vendored copy. These are **not** what
  the host compiles; keep both in sync when committing.

### RetroBat (not in git)

- `J:\RetroBat\emulationstation\.emulationstation\es_input.cfg`:
  added virtual GUID `0300115b5e040000120b000000056800`.
  Backup: `es_input.cfg.bak-2026-12-08-apollo-composite`.
- `_update\Release\config\apps.json`: `retrobat.gamepad = auto`.
  Backup: `apps.json.bak-2026-12-08-composite` (and the older
  `apps.json.bak-2026-12-08-ds4-hid`).

### Live deployment

- `E:\ProyectoProgramacion\apolo_V2026\_update\Release\apollo.exe`
- SHA-256 `E3D8C84362B71B99A000FA72A5E16BF5E33C9AC682C52C6C1EC201FC3D1F478E`
- Size 238.873.185 B, version `1.0.7-dirty`
- Service `ApolloService` Running.
- Deploy script: `C:\Users\Leonidas\AppData\Local\Temp\opencode\deploy_apollo_107_composite.ps1`
  (self-elevating via UAC; stops the service, backs up, copies, sets
  `retrobat.gamepad=auto`, restarts).
- Validation scripts: `validate_composite.ps1`, `add_es_mapping.ps1` in the same
  temp folder.

## Useful helper scripts (temp folder)

- `C:\Users\Leonidas\AppData\Local\Temp\opencode\validate_composite.ps1`
  — XInput slots, PnP Apollo/Xbox devnodes + ContainerID, SDL2 enumeration.
- `C:\Users\Leonidas\AppData\Local\Temp\opencode\add_es_mapping.ps1`
  — clones the Xbox Series ES mapping with the HIDAPI GUID (idempotent,
  creates a backup).
- `C:\Users\Leonidas\AppData\Local\Temp\opencode\deploy_apollo_107_composite.ps1`
  — elevated deploy: stops the service, backs up the live exe, copies the new
  build, sets `retrobat.gamepad=auto`, writes `Release\version`, restarts and
  copies the config.
- `C:\Users\Leonidas\AppData\Local\Temp\opencode\copy_apollo_log_latest.ps1`
  — elevated copy of `Release\config` (including `sunshine.log`) to
  `C:\Users\Leonidas\AppData\Local\Temp\opencode\apollo-deploy\config-latest`,
  then grants the current user read access. Run this to inspect the live log.

## Rollback

1. Stop `ApolloService`.
2. Copy `deploy-backups\manual-2026-12-08-composite\apollo.exe` to
   `_update\Release\apollo.exe`.
3. Set `_update\Release\version` to `1.0.6-dirty`.
4. Restore `Release\config\apps.json.bak-2026-12-08-composite` if needed.
5. Start `ApolloService`.
6. Restore `es_input.cfg.bak-2026-12-08-apollo-composite` if the ES mapping must
   be reverted.

## Notes / gotchas

- `SDL_JoystickGetDeviceGUID` returns a **16-byte struct by value**; the old
  PowerShell probe signature (`void (int, byte[])`) is wrong and crashes when a
  joystick exists. Use a `ulong lo; ulong hi` struct and `PtrToStringAnsi` for
  UTF-8 name/path.
- The HID child instance ID does **not** contain `VID_045E&PID_0B12`; it is
  `HID\HID_DEVICE_SYSTEM_VHF\…`. Filter by the VHF parent/`APOLLO-HID` serial or
  by hardware IDs, not by the instance ID alone.
- The VHF child suffix (`&1&` vs `&2&`) changes across recreations; only the
  container and SDL GUID are stable.
- The live `sunshine.log` and `apps.json` under `_update\Release\config` are
  ACL-protected; reading them requires elevation (or a copy made by an elevated
  script).
- `retrobat.gamepad = ds4` remains a diagnostic fallback, not the product fix.
