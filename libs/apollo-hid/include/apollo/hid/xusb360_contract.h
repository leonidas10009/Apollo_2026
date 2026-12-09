/**
 * @file include/apollo/hid/xusb360_contract.h
 * @brief Shared-memory contract for the experimental Xbox 360 XUSB companion.
 *
 * The companion is a UMDF2 function driver that registers
 * GUID_DEVINTERFACE_XUSB so Windows exposes an XInput pad. It reads the pad
 * state from a pagefile-backed section created by the client and publishes
 * rumble/LED feedback back through the same section.
 *
 * The layout is C-compatible so the same header can be included by the driver
 * and by the C++ client. It is intentionally small and independent from the
 * HID IOCTL protocol: the XUSB companion does not create a HID collection.
 *
 * This module is experimental. See docs/XUSB360.md.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Maximum number of Xbox 360 XUSB pads (XInput slots).
#define APOLLO_XUSB360_MAX_PADS 4

/// Section name prefix. The full name is Global\ApolloXusb360<N>.
#define APOLLO_XUSB360_SECTION_PREFIX L"Global\\ApolloXusb360"

/// Hardware ID matched by the XUSB section of apollohid.inf.
#define APOLLO_XUSB360_HARDWARE_ID L"ROOT\\APOLLO_XUSB360"

/// Upper filter that admits a System-class XUSB companion to WGI's XUSB
/// dispatch. The filter never actually attaches to the System-class node; the
/// string is the documented Windows.Gaming.Input gate (same technique as
/// HIDMaestro). The INF writes it, and the client reapplies it per instance.
#define APOLLO_XUSB_WGI_FILTER L"xinputhid"


/// Device interface registered by the companion (same GUID as xusb22.sys).
#define APOLLO_XUSB360_INTERFACE_GUID \
  {0xEC87F1E3, 0xC13B, 0x4100, {0xB5, 0xF7, 0x8B, 0x84, 0xD5, 0x42, 0x60, 0xCB}}

/// XUSB IOCTL codes used by xinput1_4.dll.
#define APOLLO_XUSB_IOCTL_GET_INFORMATION 0x80006000u
#define APOLLO_XUSB_IOCTL_GET_CAPABILITIES 0x8000E004u
#define APOLLO_XUSB_IOCTL_GET_LED_STATE 0x8000E008u
#define APOLLO_XUSB_IOCTL_GET_STATE 0x8000E00Cu
#define APOLLO_XUSB_IOCTL_SET_STATE 0x8000A010u
#define APOLLO_XUSB_IOCTL_WAIT_GUIDE 0x8000E014u
#define APOLLO_XUSB_IOCTL_GET_BATTERY_INFO 0x8000E018u
#define APOLLO_XUSB_IOCTL_POWER_DOWN 0x8000A01Cu
#define APOLLO_XUSB_IOCTL_GET_AUDIO_INFO 0x8000E020u
#define APOLLO_XUSB_IOCTL_GET_INFORMATION_EX 0x8000E3FCu
#define APOLLO_XUSB_IOCTL_WAIT_FOR_SYSTEM_BUTTONS 0x8000E384u
#define APOLLO_XUSB_IOCTL_WAIT_FOR_INPUT 0x8000E3ACu
#define APOLLO_XUSB_IOCTL_POWER_INFO 0x80006380u

/// XInput button bits (XINPUT_GAMEPAD::wButtons).
#define APOLLO_XUSB_BUTTON_DPAD_UP 0x0001u
#define APOLLO_XUSB_BUTTON_DPAD_DOWN 0x0002u
#define APOLLO_XUSB_BUTTON_DPAD_LEFT 0x0004u
#define APOLLO_XUSB_BUTTON_DPAD_RIGHT 0x0008u
#define APOLLO_XUSB_BUTTON_START 0x0010u
#define APOLLO_XUSB_BUTTON_BACK 0x0020u
#define APOLLO_XUSB_BUTTON_LEFT_THUMB 0x0040u
#define APOLLO_XUSB_BUTTON_RIGHT_THUMB 0x0080u
#define APOLLO_XUSB_BUTTON_LEFT_SHOULDER 0x0100u
#define APOLLO_XUSB_BUTTON_RIGHT_SHOULDER 0x0200u
#define APOLLO_XUSB_BUTTON_A 0x1000u
#define APOLLO_XUSB_BUTTON_B 0x2000u
#define APOLLO_XUSB_BUTTON_X 0x4000u
#define APOLLO_XUSB_BUTTON_Y 0x8000u

/// XUSB state layout constants (xusb22.sys 10.0.26100).
#define APOLLO_XUSB_STATE_SIZE 29u
#define APOLLO_XUSB_STATE_VERSION 0x0103u
#define APOLLO_XUSB_WAIT_VERSION 0x0102u
#define APOLLO_XUSB_REPORT_ID 0x00u
#define APOLLO_XUSB_REPORT_SIZE 0x14u
#define APOLLO_XUSB_DEFAULT_VENDOR_ID 0x045Eu
#define APOLLO_XUSB_DEFAULT_PRODUCT_ID 0x028Eu
#define APOLLO_XUSB_DEVTYPE_GAMEPAD 0x01u
#define APOLLO_XUSB_SUBTYPE_GAMEPAD 0x01u
#define APOLLO_XUSB_CAPS_WIRELESS 0x0002u

/// Pack a VID/PID pair for APOLLO_XUSB360_INPUT::identity.
#define APOLLO_XUSB_IDENTITY(vendor_id, product_id) \
  ((uint32_t)(vendor_id) | ((uint32_t)(product_id) << 16))

#pragma pack(push, 1)

/**
 * @brief Input state written by Apollo, read by the companion.
 *
 * `input_sequence` is a seqlock: the writer increments it to an odd value,
 * writes the fields, then increments it to an even value. A reader that sees
 * an odd value or a changed value across the copy must retry.
 */
typedef struct APOLLO_XUSB360_INPUT {
  volatile uint32_t input_sequence;  ///< Seqlock counter.
  uint32_t connected;  ///< 1 while the virtual pad exists.
  uint32_t packet_number;  ///< XINPUT_STATE::dwPacketNumber.
  uint16_t buttons;  ///< XINPUT_GAMEPAD::wButtons.
  uint8_t left_trigger;  ///< 0..255.
  uint8_t right_trigger;  ///< 0..255.
  int16_t thumb_lx;  ///< XINPUT_GAMEPAD::sThumbLX.
  int16_t thumb_ly;  ///< XINPUT_GAMEPAD::sThumbLY (positive is up).
  int16_t thumb_rx;  ///< XINPUT_GAMEPAD::sThumbRX.
  int16_t thumb_ry;  ///< XINPUT_GAMEPAD::sThumbRY (positive is up).
  /// Optional XUSB identity: vendor in the low 16 bits, product in the high
  /// 16 bits. Zero keeps the default Xbox 360 identity 045E:028E.
  uint32_t identity;
  uint32_t reserved[5];  ///< Reserved for future fields.
} APOLLO_XUSB360_INPUT;

/**
 * @brief Feedback written by the companion, read by Apollo.
 *
 * `output_sequence` uses the same seqlock rules as the input sequence.
 */
typedef struct APOLLO_XUSB360_OUTPUT {
  volatile uint32_t output_sequence;  ///< Seqlock counter.
  uint16_t left_motor;  ///< Left/large rumble, 0..255.
  uint16_t right_motor;  ///< Right/small rumble, 0..255.
  uint8_t led;  ///< XUSB LED state, when flags has bit 0.
  uint8_t flags;  ///< Bit 0: LED, bit 1: vibration.
  uint16_t reserved;  ///< Alignment.
  uint32_t reserved2[6];  ///< Reserved for future fields.
} APOLLO_XUSB360_OUTPUT;

/**
 * @brief Complete shared section mapped by both sides.
 */
typedef struct APOLLO_XUSB360_SHARED {
  APOLLO_XUSB360_INPUT input;  ///< Pad state.
  APOLLO_XUSB360_OUTPUT output;  ///< Rumble/LED feedback.
} APOLLO_XUSB360_SHARED;

#pragma pack(pop)

#if defined(_MSC_VER)
  #define APOLLO_XUSB_INLINE static __inline
#else
  #define APOLLO_XUSB_INLINE static inline
#endif

/**
 * @brief Write a little-endian 16-bit value at a byte offset.
 *
 * @param output Destination bytes.
 * @param value Value to encode.
 */
APOLLO_XUSB_INLINE void apollo_xusb_write_u16(uint8_t *output, uint16_t value) {
  output[0] = (uint8_t)(value & 0xFFu);
  output[1] = (uint8_t)((value >> 8) & 0xFFu);
}

/**
 * @brief Write a little-endian 32-bit value at a byte offset.
 *
 * @param output Destination bytes.
 * @param value Value to encode.
 */
APOLLO_XUSB_INLINE void apollo_xusb_write_u32(uint8_t *output, uint32_t value) {
  output[0] = (uint8_t)(value & 0xFFu);
  output[1] = (uint8_t)((value >> 8) & 0xFFu);
  output[2] = (uint8_t)((value >> 16) & 0xFFu);
  output[3] = (uint8_t)((value >> 24) & 0xFFu);
}

/**
 * @brief Build the 29-byte state xinput1_4 expects from an input block.
 *
 * The layout is the xusb22.sys 10.0.26100 layout: version 0x0103, state[2] 1
 * (GET_STATE), state[4] 0xFF (no headset), the packet number at 5, the input
 * report id 0 at 9 and its size 20 at 10, then the XINPUT_GAMEPAD fields at
 * 11..22. A disconnected or empty input keeps the header and leaves the
 * report empty, so no stale controls are reported.
 *
 * @param input Input block, or NULL for a disconnected pad.
 * @param state Destination, APOLLO_XUSB_STATE_SIZE bytes.
 */
APOLLO_XUSB_INLINE void apollo_xusb_build_state(const APOLLO_XUSB360_INPUT *input,
                                                uint8_t state[APOLLO_XUSB_STATE_SIZE]) {
  uint32_t index = 0;
  for (; index < APOLLO_XUSB_STATE_SIZE; ++index) {
    state[index] = 0;
  }
  state[0] = (uint8_t)(APOLLO_XUSB_STATE_VERSION & 0xFFu);
  state[1] = (uint8_t)((APOLLO_XUSB_STATE_VERSION >> 8) & 0xFFu);
  state[2] = 0x01;
  state[4] = 0xFF;
  if (input == 0 || input->connected == 0) {
    return;
  }

  apollo_xusb_write_u32(&state[5], input->packet_number);
  state[9] = (uint8_t)APOLLO_XUSB_REPORT_ID;
  state[10] = (uint8_t)APOLLO_XUSB_REPORT_SIZE;
  apollo_xusb_write_u16(&state[11], input->buttons);
  state[13] = input->left_trigger;
  state[14] = input->right_trigger;
  apollo_xusb_write_u16(&state[15], (uint16_t)input->thumb_lx);
  apollo_xusb_write_u16(&state[17], (uint16_t)input->thumb_ly);
  apollo_xusb_write_u16(&state[19], (uint16_t)input->thumb_rx);
  apollo_xusb_write_u16(&state[21], (uint16_t)input->thumb_ry);
}

/**
 * @brief Fill the 24-byte GamepadCapabilities0101 reply.
 *
 * The first four bytes are the xusb22 header: the 0x0103 version word in
 * little endian, then the XInput device type and subtype. The rest is the
 * reference wired gamepad's button, trigger, stick and vibration data.
 *
 * @param capabilities Destination, 24 bytes.
 */
APOLLO_XUSB_INLINE void apollo_xusb_fill_capabilities_v1(uint8_t capabilities[24]) {
  static const uint8_t base[24] = {
    0x03, 0x01, 0x01, 0x01, 0xFF, 0xF7, 0xFF, 0xFF,
    0xC0, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0xFF,
  };
  uint32_t index = 0;
  for (; index < 24; ++index) {
    capabilities[index] = base[index];
  }
  // GamepadCapabilities0101 carries Type at byte 2 and SubType at byte 3.
  // Zero (XINPUT_DEVSUBTYPE_UNKNOWN) makes SDL and WGI skip the pad even
  // though XInputGetState succeeds; a gamepad is type 1, subtype 1.
  capabilities[2] = (uint8_t)APOLLO_XUSB_DEVTYPE_GAMEPAD;
  capabilities[3] = (uint8_t)APOLLO_XUSB_SUBTYPE_GAMEPAD;
}

/**
 * @brief Capability flags for one XUSB identity.
 *
 * The wired Xbox 360 identity (045E:028E) must not advertise
 * XINPUT_CAPS_WIRELESS; SDL and WGI use the flags as part of the controller
 * identity. The Xbox One/Series/Elite identities used by Apollo are
 * wireless-capable and keep the wireless flag.
 *
 * @param vendor_id USB vendor ID.
 * @param product_id USB product ID.
 * @return Capability flags for the 36-byte 0102 reply.
 */
APOLLO_XUSB_INLINE uint16_t apollo_xusb_capability_flags(uint16_t vendor_id,
                                                         uint16_t product_id) {
  if (vendor_id == 0x045Eu && product_id == 0x028Eu) {
    return 0u;
  }
  return APOLLO_XUSB_CAPS_WIRELESS;
}

/**
 * @brief Fill the 36-byte GamepadCapabilities0102 reply.
 *
 * The header carries the XInput type/subtype, the capability flags, the
 * identity and the controller index. The rest is the reference wired
 * gamepad's button, trigger, stick and vibration data. The product version
 * is zero because the Bluetooth Xbox One S (045E:02E0) reports version
 * 0x0000; the SDL GUID includes it, so a different value would give the
 * virtual pad a different identity from the physical controller.
 *
 * @param capabilities Destination, 36 bytes.
 * @param vendor_id USB vendor ID (045E for Xbox).
 * @param product_id USB product ID selected by the Xbox profile.
 * @param controller_index XInput controller index, 0..3.
 */
APOLLO_XUSB_INLINE void apollo_xusb_fill_capabilities_v2(uint8_t capabilities[36],
                                                         uint16_t vendor_id,
                                                         uint16_t product_id,
                                                         uint32_t controller_index) {
  static const uint8_t base[36] = {
    0x03, 0x01, 0x01, 0x01, 0x02, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0xFA, 0x34, 0x22,
    0xFF, 0xF7, 0xFF, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF,
    0xC0, 0xFF, 0xC0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x00, 0x00, 0xFF, 0xFF,
  };
  uint32_t index = 0;
  for (; index < 36; ++index) {
    capabilities[index] = base[index];
  }
  // GamepadCapabilities0102 carries Type at byte 2, SubType at byte 3,
  // Flags at 4..5, VID at 6..7, PID at 8..9 and ProductVersion at 10..11.
  // The Bluetooth Xbox One S reports type 1, subtype 1, wireless flags and
  // version 0; those values make SDL name the virtual pad "Xbox One S
  // Controller" with the same GUID as the physical controller.
  capabilities[2] = (uint8_t)APOLLO_XUSB_DEVTYPE_GAMEPAD;
  capabilities[3] = (uint8_t)APOLLO_XUSB_SUBTYPE_GAMEPAD;
  apollo_xusb_write_u16(&capabilities[4],
                        apollo_xusb_capability_flags(vendor_id, product_id));
  apollo_xusb_write_u16(&capabilities[6], vendor_id);
  apollo_xusb_write_u16(&capabilities[8], product_id);
  apollo_xusb_write_u16(&capabilities[10], 0);
  capabilities[12] = (uint8_t)(controller_index & 0xFFu);
}

#ifdef __cplusplus
}  // extern "C"
#endif

#if defined(_MSC_VER) && defined(__cplusplus)
  static_assert(sizeof(APOLLO_XUSB360_INPUT) == 48, "XUSB360 input layout changed");
  static_assert(sizeof(APOLLO_XUSB360_OUTPUT) == 36, "XUSB360 output layout changed");
  static_assert(sizeof(APOLLO_XUSB360_SHARED) == 84, "XUSB360 shared layout changed");
#endif
