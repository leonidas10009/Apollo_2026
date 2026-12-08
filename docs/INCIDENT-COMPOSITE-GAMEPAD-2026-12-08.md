# Incident: composite Xbox pad is detected but RetroBat does not respond

**Date:** 2026-12-08 (16:15 local)
**Status:** **OPEN** — the composite device and the HID/XInput interfaces work; the
virtual pad currently receives only **neutral** state, so RetroBat/ES detects it
but cannot be controlled. The ES input mapping was also fixed; live validation is
blocked on confirming whether the client sends controller input.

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

## Next steps

1. **Confirm the client controller.** On the Artemis client, verify the
   controller is connected/paired to the client (not the host), that it works in
   the Artemis/Moonlight overlay, and test a second physical controller.
2. **Repeat the XInput capture** with a longer window and explicit prompts:
   press A/B/X/Y, move both sticks, press both triggers. If the state is still
   neutral, the problem is upstream of the virtual device.
3. **Add temporary input logging** (next build):
   - `src/input.cpp` in the gamepad packet handler: log
     `controllerNumber`, `activeGamepadMask`, `buttonFlags`, `leftStickX/Y`,
     `rightStickX/Y`, `leftTrigger`, `rightTrigger` (rate-limited).
   - `src/platform/windows/input.cpp` in `gamepad_update()`: log the converted
     `apollo::input::GamepadState` before `device->update(state)`.
   - Rebuild, deploy, reproduce, and read the log (the live log is ACL-protected;
     copy it with an elevated script).
4. **A/B the profile.** Temporarily set `retrobat.gamepad = ds4` (backup
   `apps.json`), restart the service, and test whether the DS4 HID pad responds
   to the same client input. DS4 neutral → client/host pipeline; DS4 works →
   Xbox-specific path.
5. **Inspect ES with the pad connected.** Open ES Controller Settings and check
   whether the pad is listed. If listed, map one button manually and confirm the
   virtual GUID entry is used; this separates detection from input.
6. **Capture the live host log.** Copy
   `_update\Release\config\sunshine.log` with elevation and grep for
   `Apollo HID`, `could not create`, and any new input/error lines.
7. **If the client is the cause**, test another client (phone/TV) or connect a
   USB controller to the client; rule out the Artemis gamepad announcement and
   input forwarding paths.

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
