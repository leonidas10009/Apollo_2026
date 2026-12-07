# Third-party notices

Apollo HID is MIT-licensed. This file records external work used as a
specification, data source or behavioral reference. No GPL code is copied into
this repository.

| Source | License | Use in Apollo HID |
|---|---|---|
| [Linux `drivers/hid/hid-playstation.c`](https://github.com/torvalds/linux/blob/master/drivers/hid/hid-playstation.c) | GPL-2.0 | **Specification only.** Canonical DS4/DualSense report offsets, sizes, output common section, touch/IMU layout and trigger/CRC seeds were reimplemented independently. |
| [dualsensectl](https://github.com/nowrep/dualsensectl) | GPL-2.0 | **Specification only.** Adaptive-trigger mode/parameter layouts and Bluetooth CRC seed behavior were used as a cross-check. |
| [DualSenseClient](https://github.com/DualSenseClient/DualSenseClient) | GPL-3.0 | **Specification only.** Product-level behavior reference for Bluetooth/USB DualSense and trigger effects. |
| [WinUHid](https://github.com/cgutman/WinUHid) | MIT | **Data/reference.** Neutral DS4/DS5 calibration values, firmware fixture bytes and feature-report behavior were used as defaults in `encode_feature_report()`. The driver architecture is UMDF2 + VHF, same as Apollo HID. |
| [inputino](https://github.com/swordmaster2k/inputino) / neutral calibration tables cited by WinUHid | see upstream | Neutral calibration constants used by WinUHid for controller emulation. |
| [nondebug/dualsense](https://github.com/nondebug/dualsense) | public hardware documentation | Real DualSense USB report descriptor (273 bytes) and report map used as the descriptor/layout reference. |
| [Switch2Connect](https://github.com/TommyWabg/Switch2Connect) | GPL-3.0 | **Behavioral reference only.** Product-level expectations for native PS4/PS5 motion, adaptive triggers, driver selection and fallback. No code was copied. |
| [ViGEmBus](https://github.com/nefarius/ViGEmBus) / [ViGEmClient](https://github.com/nefarius/ViGEmClient) | BSD-3-Clause / MIT | Optional fallback backend, unchanged. |
| [360Controller](https://github.com/360Controller/360Controller) | GPL-2.0 | **Specification only.** macOS IOKit driver for physical Xbox 360/One controllers. Used as a reference for the Xbox 360 XUSB input report (20 B), rumble/LED command layout and the confirmation that Xbox 360 is an XUSB device, not a HID gamepad. No code is copied or linked; Apollo HID keeps XInput on ViGEmBus. |
| [hiddriver360](https://github.com/EinTim23/hiddriver360) | GPL-3.0 | **Behavioral reference only.** Xbox 360 console plugin that registers third-party USB HID controllers inside XAM. Requires the official Xbox 360 SDK and targets the console, not Windows; it is not a virtual XUSB bus and has no rumble. No code is copied or linked. |
| [HIDMaestro](https://github.com/hifihedgehog/HIDMaestro) | MIT | **Adapted code/reference.** The experimental Xbox 360 XUSB companion (`driver/xusb360`) and client adapt the XUSB answer/state layout and the UMDF2 XUSB-interface approach from HIDMaestro. Portions copyright (c) 2026 HIDMaestro Contributors, MIT. The full notice is in `LICENSES/HIDMaestro-MIT.txt`. The rest of the HIDMaestro SDK is not bundled. |
| [duaLib](https://github.com/WujekFoliarz/duaLib) | MIT | **ABI/reference only.** Public `libScePad` function signatures and data-structure layouts used by the `apollo-hid-scepad` diagnostic harness. No code is copied or linked; the harness loads the installed Sony DLL dynamically. |
| [ps5-led](https://github.com/u2n4/ps5-led) | MIT | **Protocol/behavior reference only.** Its DualSense Bluetooth LED sequence documents the connection-complete sensor timestamp, `release_leds`, the Bluetooth output framing and the 547-byte Windows transfer padding. No code is copied or linked. |

## Notes

- GPL sources are used as public specifications. Apollo HID does not include or
  link their code. If GPL code is ever copied into this project, the combined
  work must be distributed under GPL and the license of this repository must be
  updated.
- The DualSense descriptor is factual hardware data captured from a retail
  controller, not creative code.
- The calibration/firmware values are small numeric tables from an MIT project
  and are attributed here and in `src/core/report.cpp`.
