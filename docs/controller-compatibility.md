# Controller Compatibility Study — ApolloInput Nova

> **2026-12-08 update:** the Xbox composite HID sibling and XUSB companion use
> **separate ContainerIDs** (`host 1.0.8+`). Sharing the HID serial's container
> made the `xinputhid` upper filter on the XUSB node drain the HID `ReadFile`
> queue: `HidD_GetInputReport` worked, but SDL2/HIDAPI, DirectInput and joy.cpl
> received no reports. Apollo 1.0.10 also recreates the retained pads once,
> ~25 s after launching RetroBat, so EmulationStation opens the virtual HID as a
> hotplug device. The open live-validation item is documented in
> `docs/INCIDENT-COMPOSITE-GAMEPAD-2026-12-08.md`.

> **2026-12-06 update:** Xbox 360/One/Series/Elite now use the Apollo HID
> **XUSB/XInput companion** (`apollohid_xusb`), not the HID profiles or
> ViGEmBus. ViGEmBus and `libvirtualhid` are **legacy and unsupported** on this
> host: they are implicated in **Code 10** failures of physical Xbox and
> DualSense controllers. Do not install them. See
> `apollo HID/docs/INCIDENT-BSP-D8-ABXY-2026-12-06.md`.

## Scope

This document studies the controllers that the Apollo host can expose to games
through the standalone `apollo-input` library, released as **ApolloInput Nova
0.4.2**. It covers:

- virtual controller profiles created on the host,
- the Windows Apollo HID (UMDF2 + VHF), Windows ViGEmBus and Linux uinput
  backends,
- automatic profile selection from client-reported controller data,
- compatibility fallback when a backend cannot create the preferred profile,
- the physical controllers those profiles are intended to represent.

The library creates virtual devices on the host. Reading physical controllers
on the client is a different problem; projects such as duaLib, SwitchKit and
simple-xpad are useful references for that side and for HID protocol details.

## Input path

```text
physical controller -> Moonlight/Artemis client -> Apollo -> apollo-input -> game
physical controller <- Moonlight/Artemis client <- Apollo <- apollo-input <- game
```

A feature works only when every layer supports it. A virtual profile can
represent a feature that the physical controller or the client cannot send, and
a physical controller can report a feature that the selected virtual profile
cannot expose.

## Profiles

| Canonical profile | Aliases | Intended controller |
|---|---|---|
| `xbox_360` | `x360`, `xbox360` | Xbox 360; universal XInput fallback |
| `xbox_one` | `xone`, `xboxone` | Xbox One |
| `xbox_series` | `xseries`, `xboxseries` | Xbox Series with Share |
| `xbox_elite` | `elite`, `elite_2`, `xboxelite` | Xbox Elite Series 2 with paddles |
| `dualshock4` | `ds4`, `ps4` | DualShock 4 |
| `dualsense` | `ds5`, `ps5` | DualSense |
| `dualsense_edge` | `ds5_edge`, `ps5_edge` | DualSense Edge with paddles |
| `switch_pro` | `switch`, `pro_controller` | Switch Pro Controller |
| `steam_controller` | `steam`, `valve_steam_controller` | Steam Controller |
| `steam_deck` | `deck`, `steamdeck` | Steam Deck built-in controls |
| `generic` | `hid` | Generic HID gamepad |

Names and aliases are case-insensitive.

## Profile feature matrix

| Profile | Rumble | Trigger rumble | Lightbar | Player LEDs | IMU | Touchpad | Adaptive triggers | Battery | Paddles | Misc buttons |
|---|---|---|---|---|---|---|---|---|---|---|
| `xbox_360` | Yes | No | No | No | No | No | No | No | No | 0 |
| `xbox_one` | Yes | Yes | No | No | No | No | No | Yes | No | 0 |
| `xbox_series` | Yes | Yes | No | No | No | No | No | Yes | No | 1 |
| `xbox_elite` | Yes | Yes | No | No | No | No | No | Yes | Yes | 1 |
| `dualshock4` | Yes | No | Yes | No | Yes | Yes | No | Yes | No | 0 |
| `dualsense` | Yes | No | Yes | Yes | Yes | Yes | Yes | Yes | No | 1 |
| `dualsense_edge` | Yes | No | Yes | Yes | Yes | Yes | Yes | Yes | Yes | 1 |
| `switch_pro` | Yes | No | Yes | Yes | Yes | No | No | Yes | No | 1 |
| `steam_controller` | Yes | No | No | No | Yes | Yes | No | Yes | Yes | 0 |
| `steam_deck` | Yes | No | No | No | Yes | Yes | No | Yes | Yes | 1 |
| `generic` | Yes | No | No | No | No | No | No | No | No | 0 |

This matrix describes what the profile model can represent. A backend reports
the subset it can actually expose through `DeviceInfo::capabilities`.

## Backend matrix

| Backend | Platform | Profiles | Backend-specific capabilities | Requirements |
|---|---|---|---|---|
| Apollo HID | Windows | All built-in profiles; DualSense is native, Switch/Steam use compatibility HID descriptors, Xbox exposes HID + XUSB/XInput composite interfaces | DS4/DS5 rumble, lightbar, player LEDs and native DualSense touchpad/IMU/battery; up to 8 independent pads. Xbox 360/One/Series/Elite create an HID sibling (Xbox Series descriptor) plus the XUSB/XInput companion with **separate ContainerIDs** (1.0.8+), plus a one-shot hotplug recreation after a RetroBat launch (1.0.10). WGI: XUSB `xinputhid` re-arrival (gamepad) and a scoped DS5 GameInput mapping (raw controller) | Apollo HID driver 0.1.6.0 (separate download; protocol 3; 0.1.0.6+ supported); client/core 0.8.0 with `apollo-hid-detect` |
| ViGEmBus | Windows | Xbox 360, DualShock 4; other profiles via `create_compatible()` | Xbox 360 rumble; DS4 rumble, lightbar, IMU, touchpad | ViGEmBus 1.22.0 installed |
| uinput | Linux | Every built-in profile | Buttons, sticks, triggers, D-pad, paddles, Share, touchpad click | Writable `/dev/uinput` |
| Null | All | Every built-in profile | Simulated state and optional data | None |

Apollo HID is the native UMDF2 + VHF backend. It creates one control handle per
virtual device, so controllers are isolated per file object and closing one
device never removes another. Slots are scoped to the handle and `AUTO_SLOT`
lets the driver choose the lowest free slot. DS4 uses the 64-byte PlayStation
layout; DS5 uses the native DualSense layout (USB report `0x01`, BT `0x31`,
feature reports). Switch and Steam use compatibility HID descriptors. **Xbox
360/One/Series/Elite create a composite pad**: a HID sibling with the Xbox
Series descriptor (VID/PID matching the requested profile family) plus the
XUSB/XInput companion, each under its own ContainerID (1.0.8+). This mirrors a
physical Xbox controller, which exposes a HID collection for SDL/DirectInput
and an XUSB interface for XInput. RetroBat/EmulationStation therefore sees the
HID interface while XInput games see the XUSB interface; the host feeds both
from the same state and deduplicates feedback. The backend is selected
explicitly with `BackendKind::apollo_hid`; the Apollo host selects it when
`gamepad_driver = apollohid`.

**SDL/EmulationStation GUID note.** SDL2's HIDAPI GUID embeds a CRC16 of the
device name. The Apollo Xbox HID sibling enumerates as
`Xbox Series X Controller` and therefore gets GUID
`0300115b5e040000120b000000056800`, not the XInput-style
`030000005e040000120b000000056800` (CRC 0). EmulationStation matches input
configs by exact GUID, so RetroBat needs a mapping entry for the HIDAPI GUID;
the 2026-12-08 deployment added one to `es_input.cfg`. Detection works without
the mapping, but the pad remains unconfigured in ES.

**ViGEmBus and `libvirtualhid` are legacy and unsupported on this host.** They
are implicated in Code 10 failures of physical Xbox and DualSense controllers.
`automatic` must not use them for Xbox profiles; if the XUSB companion cannot
start, return an error and investigate the controller/Bluetooth stack.
`create_compatible()` remains only for the legacy diagnostic paths.

uinput cannot expose HID reports, IMU, touchpad contacts, battery, LEDs, or
force feedback. It does expose the full set of digital buttons, including
profile-specific paddles and misc buttons, using `BTN_TRIGGER_HAPPY*`.

## Verification status (2026-12-06)

This table reflects what was actually verified on the development machine, not
what the profile model can represent. Xbox rows were updated after the XUSB
integration and the BSP-D8 ABXY incident; see
`apollo HID/docs/INCIDENT-BSP-D8-ABXY-2026-12-06.md`.

| Profile | Enumeration | HID / DirectInput | Native layout | XInput | Game / Steam |
|---|---:|---:|---|---:|---|
| `dualsense` (PS5) | `054C:0CE6` | 64-byte HID report, 275-byte layout-compatible descriptor; DirectInput sees the virtual gamepad | **No**: DS4 offsets for triggers/buttons/IMU/touch/battery; no BT `0x31` | ❌ (not applicable) | libScePad PASS with the Apollo virtual pad; WGI raw controller PASS with the scoped mapping |
| `xbox_one` | `045E:02E0` | **XUSB companion**; HID 17-byte diagnostic | XUSB/XInput (not GIP) | ✅ XUSB slot 0 | A/B resolved (BSP-D8 Switch layout); game/Steam pending |
| `xbox_series` | `045E:0B12` | **XUSB companion**; HID 17-byte diagnostic | XUSB/XInput (not GIP) | ✅ XUSB slot 0 | Game/Steam pending |
| `xbox_elite` | `045E:0B00` | **XUSB companion**; paddles not GIP | XUSB/XInput (not GIP) | ✅ XUSB slot 0 | Paddles not exposed over XUSB |
| `dualshock4` | `054C:09CC` | 64-byte HID; DirectInput 6 axes / 14 buttons / 1 POV | Partial: touchpad shifted one byte | ❌ (not applicable) | Pending |
| others | Enumerated in previous validation | HID / DirectInput | Compatibility HID | ❌ | Pending |

**Reading the table:** "Profile implemented" means the profile compiles,
enumerates and produces HID reports valid for its descriptor. It does **not**
mean bit-exact vendor emulation, XInput support or in-game validation.

### Reference implementations for a native DualSense profile

- [DualSenseClient](https://github.com/DualSenseClient/DualSenseClient) —
  C#/.NET, **GPL-3.0**. Covers USB, Bluetooth and Edge: 64-byte USB input
  `0x01`, 78-byte Bluetooth `0x31`, 47-byte output payload (`0x02`/`0x31`),
  player LEDs, lightbar, haptics and 11-byte adaptive-trigger effect blocks.
  Useful as a specification and for golden-report comparisons.
- [dualsensectl](https://github.com/nowrep/dualsensectl) — C, **GPL-2.0**.
  Compact Linux CLI covering every adaptive-trigger mode, lightbar, player LEDs,
  microphone, audio and the Bluetooth CRC. Good for cross-checking trigger
  effect layouts.
- Linux `drivers/hid/hid-playstation.c` (GPL-2.0) — canonical DualShock 4 /
  DualSense structures and offsets.
- Nielk1's `TriggerEffectGenerator` — verified adaptive-trigger byte layouts
  (cited by DualSenseClient and dualsensectl).

**License note:** DualSenseClient is GPL-3.0; `dualsensectl` and the Linux
driver are GPL-2.0. Copying their code into the MIT `apollo HID` driver would
require a license decision; reimplementing the documented layouts and using them
as test references avoids that. The Apollo host itself is GPL-3.0, so a
host-side implementation has more options than the standalone MIT driver.

## Analog precision and anti-drift

Ghost drift is usually one of three problems:

1. A physical controller or client reports a small non-zero rest value.
2. One axis crosses a per-axis threshold before the other, creating diagonal drift.
3. A paused session keeps the last stick or trigger value until fresh input arrives.

ApolloInput Nova addresses all three:

- `sanitize_gamepad_state()` applies a radial deadzone, so both axes are evaluated
  by vector magnitude and tiny values snap to an exact `0,0` center.
- Values outside the deadzone are rescaled, preserving full travel and direction.
- Triggers have an independent deadzone and are rescaled from the threshold.
- `Device::set_deadzone()` lets a host choose stricter or looser filtering.
- A neutral report must be sent when a paused session resumes; the Apollo host
  patch implements this before rebinding the virtual gamepad.

The default is 3% for sticks and 2% for triggers. A diagnostic drift test is
available in the controller tester.

## Automatic selection

`recommended_profile()` uses the controller family and reported capabilities:

| Client controller | Recommendation |
|---|---|
| Xbox family, no paddles | `xbox_series` |
| Xbox family with paddles | `xbox_elite` |
| PlayStation without paddles | `dualshock4` |
| PlayStation with paddles | `dualsense_edge` |
| Nintendo | `switch_pro` |
| Steam Controller with touchpad/motion | `steam_controller` |
| Steam Deck with touchpad/motion/paddles | `steam_deck` |
| Unknown with touchpad/motion | `dualshock4` |
| Unknown with paddles, no touchpad/motion | `xbox_elite` |
| Unknown, no advanced capabilities | `xbox_series` |

The client protocol reports only the PlayStation family, not the exact model.
Automatic selection therefore uses the DualShock 4 identity for PlayStation
pads instead of guessing DualSense from touchpad or motion support. Select
`ds5`/`ds5_edge` explicitly to expose adaptive triggers and Edge paddles.

Streaming hosts should combine this recommendation with
`Backend::create_compatible()` so the host still creates a working controller
when the preferred profile is unavailable.

## Compatibility fallback

Each profile has a chain from richest to most compatible:

```text
dualsense_edge -> dualsense -> dualshock4 -> xbox_360 -> generic
xbox_elite     -> xbox_series -> xbox_one -> xbox_360 -> generic
steam_deck     -> steam_controller -> dualsense -> dualshock4 -> xbox_360 -> generic
switch_pro     -> xbox_360 -> generic
```

The device returned by `create_compatible()` reports the profile it actually
emulates in `DeviceInfo::profile`. Callers should show that actual profile in
logs and diagnostics.

## Physical controller notes

### Xbox 360

- Family: `xbox`.
- Recommended profile: `xbox_series` (or `xbox_360` when exact XInput identity
  is required).
- Buttons, sticks, triggers and rumble work with ViGEmBus and uinput.
- No Share, motion, touchpad, or battery.

### Xbox One

- Family: `xbox`.
- Recommended profile: `xbox_series`.
- ViGEmBus falls back to Xbox 360, losing trigger rumble and battery metadata.
- uinput exposes the profile identity but not trigger rumble or battery.
- A future HID backend can expose trigger rumble and battery.

### Xbox Series X|S

- Family: `xbox`.
- Recommended profile: `xbox_series`.
- Share maps to the model's `Button::share`. ViGEmBus cannot expose it; uinput
  exposes it as an extra evdev button.
- A future HID backend can expose Share and battery.

### Xbox Elite Series 2

- Family: `xbox`, `has_paddles = true`.
- Recommended profile: `xbox_elite`.
- ViGEmBus falls back to Xbox 360 and loses paddles.
- uinput exposes four paddles as `BTN_TRIGGER_HAPPY1..4`.
- SDL_GameControllerDB already maps Elite paddles as `paddle1..paddle4` on
  supported platforms, so exposing stable paddle buttons is useful.

### DualShock 3

- Family: `playstation`; usually reports no touchpad.
- Recommended profile: `dualshock4`.
- Motion may be forwarded when the client supports it.
- No touchpad or lightbar semantics.

### DualShock 4

- Family: `playstation`, touchpad and motion present.
- Recommended profile: `dualsense`; select `dualshock4` when a game specifically
  requires DS4 identity.
- ViGEmBus exposes DS4 rumble, lightbar, IMU and touchpad.
- uinput exposes only digital/analog input.

### DualSense

- Family: `playstation`, touchpad and motion present.
- Recommended profile: `dualsense`.
- ViGEmBus falls back to DualShock 4 and loses adaptive triggers and player LEDs.
- uinput exposes only digital/analog input.
- Adaptive trigger effect encoding is documented by projects such as duaLib and
  is a target for the future UHID/VHF backends.

### DualSense Edge

- Family: `playstation`, `has_paddles = true`.
- Recommended profile: `dualsense_edge`.
- The model treats the two function buttons and two rear paddles as four paddle
  buttons (`paddle1..paddle4`).
- ViGEmBus falls back to DualShock 4 and loses paddles; uinput exposes them as
  extra evdev buttons.

### Nintendo Switch Pro Controller

- Family: `nintendo`.
- Recommended profile: `switch_pro`.
- Features: rumble, motion, player LEDs, battery and Capture.
- ViGEmBus falls back to Xbox 360, losing motion and LEDs.
- uinput exposes a Switch Pro identity plus digital/analog input.

### Nintendo Joy-Con

- Family: `nintendo`.
- Recommended profile: `switch_pro` when a combined controller is presented.
- Single Joy-Con layouts have fewer buttons; the client is responsible for
  presenting a combined or individual device.
- Switch 2 controllers are not supported by the current SwitchKit reference and
  have no virtual profile yet.

### Steam Controller

- Family: `steam`.
- Recommended profile: `steam_controller` when touchpad/motion are present.
- The library models one touchpad and one motion sensor. Dual touchpads are not
  separately representable yet.
- Paddles/grips map to `paddle1..paddle4`; uinput exposes them as extra buttons.
- ViGEmBus falls back to DualShock 4 or Xbox 360.

### Steam Deck

- Family: `steam_deck`.
- Recommended profile: `steam_deck`.
- Same limitations as the Steam Controller plus a misc button.
- SDL_GameControllerDB maps Deck rear buttons as paddles, confirming the model.

### 8BitDo and generic controllers

- XInput mode: report as `xbox`, use `xbox_series`.
- Switch mode: report as `nintendo`, use `switch_pro`.
- Generic HID: use `generic` or let `recommended_profile()` choose.
- Bluetooth vs USB mode can change which features the client exposes. The host
  should treat client-reported capabilities as authoritative.

## References

| Project | License | Useful for |
|---|---|---|
| [WujekFoliarz/duaLib](https://github.com/WujekFoliarz/duaLib) | MIT | DS4/DualSense reports, adaptive triggers, Edge extra buttons |
| [Meorge/SwitchKit](https://github.com/Meorge/SwitchKit) | MIT | Switch Pro/Joy-Con reports, HD Rumble, IMU, player lights |
| [adamczykpiotr/simple-xpad](https://github.com/adamczykpiotr/simple-xpad) | See repository | Xbox One native/Bluetooth behavior and rumble limits |
| [mdqinc/SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB) | zlib | Controller GUIDs, standard mappings, paddle/misc conventions |

These projects are references, not runtime dependencies. No code from
LizardByte's Source-Available License 1.0 components is used by `apollo-input`.

## Known gaps

1. Linux uinput cannot expose IMU, touchpad contacts, battery or LEDs.
2. ViGEmBus cannot create Xbox One/Series, DualSense, Switch Pro or Steam
   profiles, nor adaptive triggers or paddles.
3. Apollo HID: DualSense is native, Xbox uses the XUSB/XInput companion and
   Switch/Steam use compatibility HID descriptors; Steam validation is pending.
4. Apollo HID feedback uses asynchronous `WAIT_OUTPUT` on protocol 3; older
   drivers without it remain on 8 ms polling.
5. The Apollo host selects `ApolloHidBackend` with `gamepad_driver = apollohid`;
   game, Steam and broader hardware validation remain pending.
6. Steam dual touchpads are collapsed into one logical touchpad.
7. Switch 2 and Joy-Con 2 protocols are not modeled.
8. No macOS backend in `apollo-input`.
9. No force feedback in the uinput backend.

## Roadmap

1. **ApolloInput Nova 0.2.0**: profile model, aliases, recommendation, fallback,
   profile-aware uinput, ViGEm capability reporting. *(done)*
2. **ApolloInput Nova 0.4.2**: Apollo HID backend, one client handle per device,
   DS4 touchpad/IMU/battery/feedback, stable identity, XUSB/XInput and explicit
   backend selection. *(current)*
3. **Apollo host integration**: explicit `gamepad_driver = apollohid`, per-profile
   selection and per-device host input/feedback lifecycle. *(implemented; hardware
   validation remains)*
4. **Advanced Apollo HID profiles**: DualSense native, Xbox 360/One/Series/Elite
   via XUSB/XInput, Edge, Switch Pro, Steam Controller/Deck and paddles.
   *(implemented; adaptive-trigger forwarding is wired in the host)*
5. **Linux UHID backend**: full HID profiles, IMU, touchpad and adaptive triggers.
6. **macOS IOHID/DriverKit backend**: requires entitlements and notarization.
7. **Switch 2 / Steam dual-touchpad model**: extend the profile model once the
   report formats are validated.

## Validation checklist

- [x] Core unit tests for profiles, aliases, capabilities, identities,
      recommendations, fallback, anti-drift filtering and null backend.
- [x] Windows ViGEmBus XInput loopback test.
- [x] Windows ViGEmBus compatibility fallback test (DualSense -> DualShock 4).
- [x] Controller tester: list, monitor, self-test and XInput verification with
      virtual Xbox 360 and DualShock 4 devices.
- [x] DualSense `054C:0CE6` on the target machine: drift PASS (202 samples,
      0 after filtering) and physical → DualShock 4 bridge.
- [x] Apollo HID backend compiles in the standalone and nested Nova checkouts.
- [x] Apollo HID backend embedded in the installed archive; external consumer
      with `find_package(apollo-input)` links correctly.
- [x] Driver version probe rejects 0.1.0.5 without opening a control handle.
- [x] Profile registry and report encoders for all built-in profiles.
- [x] Apollo HID multi-pad test on hardware (8 generic, 4 DS4; driver 0.1.5.8, historical).
- [ ] Validate DS5/Edge, Switch Pro and Steam compatibility descriptors.
- [x] Xbox 360/One/Series/Elite XUSB/XInput path (standalone and Fritchii mapping).
- [ ] Apollo host integration hardware test with `gamepad_driver = apollohid` in a real game.
- [ ] Linux uinput test on real hardware (`evtest`, `jstest`, SDL3 testcontroller).
- [ ] Steam Input recognition for each uinput profile.
- [ ] DualSense adaptive trigger test on Apollo HID.
- [ ] Switch Pro motion/rumble test on Apollo HID.
