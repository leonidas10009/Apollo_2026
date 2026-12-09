/**
 * @file src/backends/windows/apollo_hid_backend.cpp
 * @brief Apollo HID (UMDF2 + VHF) backend for Windows virtual controllers.
 *
 * This backend talks to the Apollo HID driver through apollo-hid-client. Each
 * virtual device owns its own control handle, so controllers are isolated per
 * file object in the driver and closing one device never removes another.
 */
#include "apollo/input/backend.hpp"

#include "backends/backend_factory.hpp"

#ifdef _WIN32

  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif

  #include <windows.h>

  #include <apollo/hid/client.hpp>
  #include <apollo/hid/devnode_cleanup.hpp>
  #include <apollo/hid/driver_version.hpp>
  #include <apollo/hid/identity.hpp>
  #include <apollo/hid/profile.hpp>
  #include <apollo/hid/report.hpp>
  #include <apollo/hid/slots.hpp>
  #include <apollo/hid/wgi_compat.hpp>
  #include <apollo/hid/xusb360.hpp>

  #include <algorithm>
  #include <array>
  #include <atomic>
  #include <chrono>
  #include <cmath>
  #include <condition_variable>
  #include <cstdint>
  #include <cstdio>
  #include <cstring>
  #include <memory>
  #include <mutex>
  #include <optional>
  #include <span>
  #include <string>
  #include <thread>
  #include <utility>
  #include <vector>

namespace apollo::input::detail {
  namespace {

    namespace hid = apollo::hid;

    /// Conversion factor from radians per second to DS4 gyro units.
    constexpr float DS4_GYRO_SCALE = 16.0F * 57.2957795F;

    /// Conversion factor from meters per second squared to DS4 accelerometer units.
    constexpr float DS4_ACCEL_SCALE = 8192.0F / 9.80665F;

    /// Feedback polling interval used only when the driver lacks WAIT_OUTPUT.
    constexpr int FEEDBACK_POLL_INTERVAL_MS = 8;

    /// Maximum blocked wait for one output report on a protocol-3 driver.
    constexpr std::uint32_t FEEDBACK_WAIT_TIMEOUT_MS = 50;

    /**
     * @brief Reject an old or unreadable driver before opening a control handle.
     *
     * The version is read from the PnP device property, not from the control
     * handle, so probing driver 0.1.0.5 cannot trigger its global cleanup.
     *
     * @param error Optional human-readable reason.
     * @return True when the installed driver is new enough.
     */
    bool ensure_supported_driver(std::string *error) {
      const auto version = hid::installed_driver_version();
      if (!version) {
        if (error) {
          *error = "Apollo HID driver is not installed or its version cannot be read; install 0.1.0.6 or newer";
        }
        return false;
      }
      if (!hid::supports_current_protocol(*version)) {
        if (error) {
          *error = "Apollo HID driver " + hid::format_driver_version(*version) +
                   " is too old; install 0.1.0.6 or newer";
        }
        return false;
      }
      return true;
    }

    /**
     * @brief Map an ApolloInput profile to an Apollo HID profile.
     *
     * Only profiles with a native HID descriptor are mapped. Other profiles
     * intentionally fail so Backend::create_compatible() can walk the
     * compatibility chain.
     *
     * @param profile ApolloInput profile.
     * @return Apollo HID profile, or std::nullopt when not implemented.
     */
    std::optional<hid::Profile> to_hid_profile(Profile profile) {
      switch (profile) {
        case Profile::generic:
          return hid::Profile::generic;
        case Profile::dualshock4:
          return hid::Profile::dualshock4;
        case Profile::dualsense:
          return hid::Profile::dualsense;
        case Profile::dualsense_edge:
          return hid::Profile::dualsense_edge;
        case Profile::xbox_one:
          return hid::Profile::xbox_one;
        case Profile::xbox_series:
          return hid::Profile::xbox_series;
        case Profile::xbox_elite:
          return hid::Profile::xbox_elite;
        case Profile::switch_pro:
          return hid::Profile::switch_pro;
        case Profile::steam_controller:
          return hid::Profile::steam_controller;
        case Profile::steam_deck:
          return hid::Profile::steam_deck;
        default:
          return std::nullopt;
      }
    }

    /**
     * @brief Map an Apollo HID profile back to an ApolloInput profile.
     *
     * @param profile Apollo HID profile.
     * @return ApolloInput profile, or std::nullopt when unknown.
     */
    std::optional<Profile> to_input_profile(hid::Profile profile) {
      switch (profile) {
        case hid::Profile::generic:
          return Profile::generic;
        case hid::Profile::dualshock4:
          return Profile::dualshock4;
        case hid::Profile::xbox_360:
          return Profile::xbox_360;
        case hid::Profile::xbox_one:
          return Profile::xbox_one;
        case hid::Profile::xbox_series:
          return Profile::xbox_series;
        case hid::Profile::xbox_elite:
          return Profile::xbox_elite;
        case hid::Profile::dualsense:
          return Profile::dualsense;
        case hid::Profile::dualsense_edge:
          return Profile::dualsense_edge;
        case hid::Profile::switch_pro:
          return Profile::switch_pro;
        case hid::Profile::steam_controller:
          return Profile::steam_controller;
        case hid::Profile::steam_deck:
          return Profile::steam_deck;
      }
      return std::nullopt;
    }

    /**
     * @brief Whether a profile is served by the native XUSB/XInput companion.
     *
     * Xbox profiles always take this path so games and emulators that require
     * XInput receive a real XInput pad. Other families keep their native HID
     * profiles.
     *
     * @param profile ApolloInput profile.
     * @return True for Xbox 360/One/Series/Elite.
     */
    bool is_xusb_profile(Profile profile) {
      switch (profile) {
        case Profile::xbox_360:
        case Profile::xbox_one:
        case Profile::xbox_series:
        case Profile::xbox_elite:
          return true;
        default:
          return false;
      }
    }

    /**
     * @brief XUSB identity reported for one Xbox profile.
     *
     * The Xbox One profile uses 045E:02E0, the Bluetooth Xbox One S
     * controller identity. SDL derives the pad name and GUID from this
     * pair plus the product version, so using the physical controller's
     * PID makes the virtual pad's SDL identity match the real pad. The
     * original Xbox One USB identity 045E:02D1 remains in the HID profile
     * table; Xbox profiles are served by this XUSB path.
     *
     * @param profile Xbox profile.
     * @return Packed VID/PID; zero uses the companion default 045E:028E.
     */
    std::uint32_t xusb_identity(Profile profile) {
      switch (profile) {
        case Profile::xbox_360:
          return APOLLO_XUSB_IDENTITY(0x045E, 0x028E);
        case Profile::xbox_one:
          return APOLLO_XUSB_IDENTITY(0x045E, 0x02E0);
        case Profile::xbox_series:
          return APOLLO_XUSB_IDENTITY(0x045E, 0x0B12);
        case Profile::xbox_elite:
          return APOLLO_XUSB_IDENTITY(0x045E, 0x0B00);
        default:
          return 0;
      }
    }

    /**
     * @brief Translate the ApolloInput button mask to the Apollo HID mask.
     *
     * @param buttons ApolloInput button bit mask.
     * @return Apollo HID button bit mask.
     */
    std::uint32_t to_hid_buttons(std::uint32_t buttons) {
      std::uint32_t result = 0;
      const auto set = [buttons, &result](Button source, hid::Button target) {
        if ((buttons & button_bit(source)) != 0) {
          result |= static_cast<std::uint32_t>(target);
        }
      };

      set(Button::a, hid::Button::a);
      set(Button::b, hid::Button::b);
      set(Button::x, hid::Button::x);
      set(Button::y, hid::Button::y);
      set(Button::dpad_up, hid::Button::dpad_up);
      set(Button::dpad_down, hid::Button::dpad_down);
      set(Button::dpad_left, hid::Button::dpad_left);
      set(Button::dpad_right, hid::Button::dpad_right);
      set(Button::start, hid::Button::start);
      set(Button::options, hid::Button::start);
      set(Button::back, hid::Button::back);
      set(Button::share, hid::Button::back);
      set(Button::guide, hid::Button::guide);
      set(Button::left_thumb, hid::Button::left_stick);
      set(Button::right_thumb, hid::Button::right_stick);
      set(Button::left_shoulder, hid::Button::left_shoulder);
      set(Button::right_shoulder, hid::Button::right_shoulder);
      set(Button::touchpad, hid::Button::misc1);
      set(Button::touchpad_click, hid::Button::misc1);
      set(Button::paddle1, hid::Button::paddle1);
      set(Button::paddle2, hid::Button::paddle2);
      set(Button::paddle3, hid::Button::paddle3);
      set(Button::paddle4, hid::Button::paddle4);
      set(Button::misc2, hid::Button::misc2);
      return result;
    }

    /**
     * @brief Convert an ApolloInput gamepad state to the HID state.
     *
     * @param state ApolloInput state.
     * @return Apollo HID state.
     */
    hid::GamepadState to_hid_state(const GamepadState &state) {
      hid::GamepadState result {};
      result.buttons = to_hid_buttons(state.buttons);
      result.left_x = state.left_x;
      result.left_y = state.left_y;
      result.right_x = state.right_x;
      result.right_y = state.right_y;
      result.left_trigger = state.left_trigger;
      result.right_trigger = state.right_trigger;
      result.hat = 8;
      result.battery_level = 10;
      result.battery_cable = true;
      return result;
    }

    /**
     * @brief Map driver capability bits to the ApolloInput capability model.
     *
     * The profile matrix defines the maximum feature set; the device info from
     * the driver defines what this build actually exposes.
     *
     * @param info Driver device information.
     * @param profile Actual ApolloInput profile.
     * @return Effective capabilities.
     */
    Capabilities to_capabilities(const hid::DeviceInfo &info, Profile profile) {
      auto capabilities = profile_capabilities(profile);
      const auto bits = hid::capabilities_from_bits(info.capabilities);

      capabilities.rumble = hid::has_capability(bits, hid::Capability::rumble);
      capabilities.leds = hid::has_capability(bits, hid::Capability::rgb_led);
      capabilities.imu = hid::has_capability(bits, hid::Capability::imu);
      capabilities.touchpad = hid::has_capability(bits, hid::Capability::touchpad);
      capabilities.adaptive_triggers = hid::has_capability(bits, hid::Capability::adaptive_triggers);
      capabilities.trigger_rumble = hid::has_capability(bits, hid::Capability::trigger_rumble);
      capabilities.player_leds = hid::has_capability(bits, hid::Capability::player_leds);
      capabilities.battery = hid::has_capability(bits, hid::Capability::battery);
      capabilities.paddles = hid::has_capability(bits, hid::Capability::paddles);
      return capabilities;
    }

    /**
     * @brief Build a stable 16-byte serial from a caller identity key.
     *
     * The Apollo HID driver hashes this value again and prefixes the Windows
     * instance with APOLLO-HID-, so the serial is a namespace token, not a
     * physical-device identifier.
     *
     * @param name Device name (legacy fallback when no key is supplied).
     * @param profile Requested profile.
     * @param identity_key Caller-provided durable key, or empty.
     * @return Zero-padded printable serial.
     */
    std::array<std::uint8_t, 16> make_serial(const std::string &name,
                                             Profile profile,
                                             const std::string &identity_key) {
      std::string key = identity_key;
      if (key.empty()) {
        // Legacy callers do not pass a key. Include the profile and a
        // per-process create index so two pads with the same generic name do
        // not share a devnode. New callers should pass identity_key.
        static std::atomic<std::uint32_t> counter {0};
        const auto sequence = counter.fetch_add(1, std::memory_order_relaxed);
        key = name + "#" + to_string(profile) + "#" + std::to_string(sequence);
      }

      const auto identity = hid::make_identity_id(key);
      const auto text = hid::make_short_serial(identity);
      std::array<std::uint8_t, 16> serial {};
      std::copy(text.begin(), text.end(), serial.begin());
      return serial;
    }

    /**
     * @brief Derive the same container GUID as the HID driver from a serial.
     *
     * The HID driver hashes the 16-byte serial with the Apollo identity
     * namespace and then derives the VHF container from that identity. The
     * XUSB sibling must use exactly the same GUID so Windows groups both
     * interfaces of one logical controller in one container.
     *
     * @param serial 16-byte serial passed to the HID CreateRequest.
     * @return Container GUID matching the HID child.
     */
    GUID make_container_id(const std::array<std::uint8_t, 16> &serial) {
      const auto identity = hid::make_identity_id(
        std::span<const std::uint8_t>(serial.data(), serial.size()));
      constexpr std::string_view container_namespace = "APOLLO-HID/container/v1";
      std::uint64_t first = 1469598103934665603ULL;
      std::uint64_t second = 0x84222325CBF29CE4ULL;
      const auto consume = [&first, &second](std::uint8_t byte) {
        first ^= byte;
        first *= 1099511628211ULL;
        second ^= static_cast<std::uint64_t>(byte) + 0x9E3779B97F4A7C15ULL;
        second *= 1099511628211ULL;
      };
      for (const auto byte : container_namespace) {
        consume(static_cast<std::uint8_t>(byte));
      }
      consume(0);
      for (const auto byte : identity.bytes) {
        consume(byte);
      }

      GUID guid {};
      guid.Data1 = static_cast<unsigned long>(first >> 32);
      guid.Data2 = static_cast<unsigned short>(first >> 16);
      guid.Data3 = static_cast<unsigned short>(first);
      for (std::size_t index = 0; index < 8; ++index) {
        guid.Data4[index] = static_cast<unsigned char>(second >> (8 * index));
      }
      guid.Data3 = static_cast<unsigned short>((guid.Data3 & 0x0FFFU) | 0x5000U);
      guid.Data4[0] = static_cast<unsigned char>((guid.Data4[0] & 0x3FU) | 0x80U);
      return guid;
    }

    /**
     * @brief Compare two feedback payloads for duplicate suppression.
     *
     * A physical Xbox pad exposes both HID and XUSB interfaces. Games may send
     * the same rumble/LED output through both, so the composite device
     * forwards only the first copy within a short window.
     *
     * @param left First feedback payload.
     * @param right Second feedback payload.
     * @return True when every observable field is equal.
     */
    bool same_feedback(const Feedback &left, const Feedback &right) {
      return left.type == right.type &&
             left.low_frequency == right.low_frequency &&
             left.high_frequency == right.high_frequency &&
             left.left_trigger_rumble == right.left_trigger_rumble &&
             left.right_trigger_rumble == right.right_trigger_rumble &&
             left.led_red == right.led_red &&
             left.led_green == right.led_green &&
             left.led_blue == right.led_blue &&
             left.player_leds == right.player_leds &&
             left.trigger == right.trigger &&
             left.trigger_mode == right.trigger_mode &&
             left.trigger_valid_flags == right.trigger_valid_flags &&
             left.left_trigger_effect.mode == right.left_trigger_effect.mode &&
             left.left_trigger_effect.parameters == right.left_trigger_effect.parameters &&
             left.right_trigger_effect.mode == right.right_trigger_effect.mode &&
             left.right_trigger_effect.parameters == right.right_trigger_effect.parameters;
    }

    /**
     * @brief Check whether an XInput slot is free before creating an XUSB pad.
     *
     * XUSB slots are global. A physical Xbox 360 pad, ViGEmBus or another
     * virtual XUSB product may already occupy one. Resolve XInput dynamically
     * so the library keeps no Link dependency on xinput.
     *
     * @param index XInput slot.
     * @return True when the slot is free or the XInput API is unavailable.
     */
    template<typename T>
    T load_proc(HMODULE module, const char *name) {
      const auto proc = GetProcAddress(module, name);
      T result {};
      static_assert(sizeof(result) == sizeof(proc));
      std::memcpy(&result, &proc, sizeof(result));
      return result;
    }

    bool xinput_slot_free(std::uint32_t index) {
      using XInputGetStateFn = DWORD (WINAPI *)(DWORD, void *);
      static const auto get_state = [] {
        const auto module = LoadLibraryW(L"xinput1_4.dll");
        if (module == nullptr) {
          return static_cast<XInputGetStateFn>(nullptr);
        }
        return load_proc<XInputGetStateFn>(module, "XInputGetState");
      }();

      if (get_state == nullptr) {
        return true;
      }

      struct XInputState {
        DWORD packet_number;
        struct {
          WORD buttons;
          BYTE left_trigger;
          BYTE right_trigger;
          SHORT thumb_lx;
          SHORT thumb_ly;
          SHORT thumb_rx;
          SHORT thumb_ry;
        } gamepad;
      } state {};

      return get_state(index, &state) == ERROR_DEVICE_NOT_CONNECTED;
    }

    /**
     * @brief Scale a floating-point sensor value to a clamped DS4 raw value.
     *
     * @param value Sensor value.
     * @param scale Conversion factor.
     * @return Clamped signed 16-bit value.
     */
    std::int16_t sensor_value(float value, float scale) {
      const auto scaled = std::clamp(value * scale, -32768.0F, 32767.0F);
      return static_cast<std::int16_t>(scaled);
    }

    /**
     * @brief One virtual controller backed by the Apollo HID driver.
     */
    class ApolloHidDevice final: public Device {
    public:
      /**
       * @brief Construct a virtual device.
       *
       * @param client Open control handle dedicated to this device.
       * @param slot Slot returned by the driver.
       * @param info Device information exposed by the backend.
       * @param wgi_session Scoped Windows.Gaming.Input mapping for DualSense.
       */
      ApolloHidDevice(hid::Client client,
                      std::uint32_t slot,
                      DeviceInfo info,
                      hid::WgiCompatSession wgi_session = {}):
          client_(std::move(client)),
          slot_(slot),
          info_(std::move(info)),
          wgi_session_(std::move(wgi_session)) {
        if (info_.capabilities.rumble || info_.capabilities.leds ||
            info_.capabilities.player_leds || info_.capabilities.adaptive_triggers) {
          feedback_thread_ = std::thread(&ApolloHidDevice::feedback_loop, this);
        }
      }

      ~ApolloHidDevice() override {
        disconnect();
      }

      ApolloHidDevice(const ApolloHidDevice &) = delete;
      ApolloHidDevice &operator=(const ApolloHidDevice &) = delete;

      const DeviceInfo &info() const override {
        return info_;
      }

      bool connected() const override {
        return connected_.load(std::memory_order_relaxed);
      }

      bool update(const GamepadState &state) override {
        if (!connected()) {
          return false;
        }

        auto sanitized = state;
        AnalogDeadzone deadzone;
        {
          std::lock_guard lock(state_mutex_);
          deadzone = deadzone_;
        }
        sanitize_gamepad_state(sanitized, deadzone);

        hid::GamepadState report;
        {
          std::lock_guard lock(state_mutex_);
          auto next = to_hid_state(sanitized);
          next.imu = state_.imu;
          next.touchpad = state_.touchpad;
          next.timestamp = ++report_timestamp_;
          state_ = next;
          report = state_;
        }
        return submit(report);
      }

      void set_deadzone(const AnalogDeadzone &deadzone) override {
        std::lock_guard lock(state_mutex_);
        deadzone_ = deadzone;
      }

      bool update_touchpad(const TouchpadState &state) override {
        if (!connected() || !info_.capabilities.touchpad) {
          return false;
        }

        hid::GamepadState report;
        {
          std::lock_guard lock(state_mutex_);
          const auto timestamp = ++report_timestamp_;
          auto &touchpad = state_.touchpad;
          touchpad.points[0].active = state.active;
          touchpad.points[0].id = 0;
          touchpad.points[0].x = state.x;
          touchpad.points[0].y = state.y;
          touchpad.points[1] = {};
          touchpad.packet_counter = static_cast<std::uint8_t>(++touch_packet_);
          touchpad.timestamp = static_cast<std::uint8_t>(timestamp);
          state_.timestamp = timestamp;
          report = state_;
        }
        return submit(report);
      }

      bool update_imu(const ImuSample &sample) override {
        if (!connected() || !info_.capabilities.imu) {
          return false;
        }

        hid::GamepadState report;
        {
          std::lock_guard lock(state_mutex_);
          state_.imu.gyro_x = sensor_value(sample.gyro_x, DS4_GYRO_SCALE);
          state_.imu.gyro_y = sensor_value(sample.gyro_y, DS4_GYRO_SCALE);
          state_.imu.gyro_z = sensor_value(sample.gyro_z, DS4_GYRO_SCALE);
          state_.imu.accel_x = sensor_value(sample.accel_x, DS4_ACCEL_SCALE);
          state_.imu.accel_y = sensor_value(sample.accel_y, DS4_ACCEL_SCALE);
          state_.imu.accel_z = sensor_value(sample.accel_z, DS4_ACCEL_SCALE);
          state_.timestamp = ++report_timestamp_;
          report = state_;
        }
        return submit(report);
      }

      void set_feedback_callback(FeedbackCallback callback) override {
        {
          std::lock_guard lock(feedback_mutex_);
          feedback_ = std::move(callback);
        }
        feedback_cv_.notify_all();
      }

      void disconnect() override {
        if (!connected_.exchange(false)) {
          return;
        }

        {
          std::lock_guard lock(feedback_mutex_);
          feedback_running_ = false;
        }
        feedback_cv_.notify_all();
        if (feedback_thread_.joinable()) {
          feedback_thread_.join();
        }

        std::lock_guard io_lock(io_mutex_);
        hid::Error error = hid::Error::none;
        client_.destroy(slot_, &error);
        client_.close();
        // The virtual device is gone; release the scoped WGI mapping.
        wgi_session_ = hid::WgiCompatSession {};
      }

    private:
      /**
       * @brief Encode and submit one complete HID report.
       *
       * @param state HID state.
       * @return True when the driver accepted the report.
       */
      bool submit(const hid::GamepadState &state) {
        if (!connected()) {
          return false;
        }

        const auto hid_profile = to_hid_profile(info_.profile);
        if (!hid_profile) {
          return false;
        }
        const auto report = hid::encode_report(*hid_profile, state);

        std::lock_guard io_lock(io_mutex_);
        hid::Error error = hid::Error::none;
        return client_.submit(slot_, report, &error);
      }

      /**
       * @brief Poll driver output reports and translate them to feedback.
       */
      void feedback_loop() {
        std::unique_lock lock(feedback_mutex_);
        while (feedback_running_) {
          if (!feedback_) {
            feedback_cv_.wait(lock, [this] {
              return !feedback_running_ || static_cast<bool>(feedback_);
            });
            continue;
          }

          auto callback = feedback_;
          lock.unlock();
          const bool wait_blocked = poll_feedback(callback);
          lock.lock();
          if (!wait_blocked) {
            // Polling fallback and non-timeout errors need a short throttle;
            // a WAIT_OUTPUT timeout already blocked for its own interval.
            feedback_cv_.wait_for(lock, std::chrono::milliseconds(FEEDBACK_POLL_INTERVAL_MS), [this] {
              return !feedback_running_;
            });
          }
        }
      }

      /**
       * @brief Read one output report and invoke the callback.
       *
       * Uses the protocol-3 inverted call when available and falls back to
       * non-blocking polling for protocol-2 drivers.
       *
       * @param callback Callback copied by the feedback loop.
       * @return True when the call already blocked for a wait interval.
       */
      bool poll_feedback(const FeedbackCallback &callback) {
        hid::Error error = hid::Error::none;
        std::optional<hid::OutputEvent> output;
        bool used_wait = false;

        if (feedback_wait_supported_) {
          used_wait = true;
          output = client_.wait_output(slot_, FEEDBACK_WAIT_TIMEOUT_MS, &error);
          if (!output && error == hid::Error::not_supported) {
            // Protocol 2 driver: switch to non-blocking polling permanently.
            feedback_wait_supported_ = false;
            used_wait = false;
          }
        }
        if (!output && !used_wait) {
          output = client_.read_output(slot_, &error);
        }
        if (!output) {
          return used_wait && error == hid::Error::timeout;
        }

        const auto hid_profile = to_hid_profile(info_.profile);
        if (!hid_profile) {
          return used_wait;
        }
        const auto parsed = hid::parse_feedback(
          *hid_profile, std::span<const std::uint8_t>(output->report, output->report_size));
        if (!parsed) {
          return used_wait;
        }

        // Forward every rumble update, including a report whose motors are
        // zero. The zero report is how most games stop a previous effect; if it
        // is filtered out the physical controller keeps vibrating until the
        // client's rumble timeout expires.
        if (parsed->rumble) {
          Feedback rumble;
          rumble.type = FeedbackType::rumble;
          rumble.low_frequency = static_cast<std::uint16_t>(parsed->low_frequency_rumble) * 257U;
          rumble.high_frequency = static_cast<std::uint16_t>(parsed->high_frequency_rumble) * 257U;
          rumble.left_trigger_rumble =
            static_cast<std::uint16_t>(parsed->left_trigger_rumble) * 257U;
          rumble.right_trigger_rumble =
            static_cast<std::uint16_t>(parsed->right_trigger_rumble) * 257U;
          callback(rumble);
        }

        if (parsed->lightbar) {
          last_red_ = parsed->red;
          last_green_ = parsed->green;
          last_blue_ = parsed->blue;
          has_lightbar_color_ = true;
        }

        if (parsed->lightbar || parsed->player_leds != 0) {
          Feedback led;
          led.type = FeedbackType::led;
          // A player-LED-only report must not reset the lightbar to black. Keep
          // the last color when the report does not carry RGB data.
          led.led_red = has_lightbar_color_ ? last_red_ : parsed->red;
          led.led_green = has_lightbar_color_ ? last_green_ : parsed->green;
          led.led_blue = has_lightbar_color_ ? last_blue_ : parsed->blue;
          led.player_leds = parsed->player_leds;
          callback(led);
        }

        // The game may send a trigger-only report, a rumble-and-trigger
        // report, or an explicit "off" effect. Forward the exact valid mask
        // and both raw 11-byte blocks; the host bridge needs them to reproduce
        // the resistance on the physical DualSense. Filtering on
        // trigger_mode != none would drop the "off" effect and leave the
        // previous resistance stuck on the trigger.
        if (parsed->trigger_valid_flags != 0) {
          Feedback adaptive;
          adaptive.type = FeedbackType::adaptive_trigger;
          adaptive.trigger_valid_flags = parsed->trigger_valid_flags;
          adaptive.left_trigger_effect.mode = parsed->left_trigger_effect.mode;
          adaptive.left_trigger_effect.parameters = parsed->left_trigger_effect.parameters;
          adaptive.right_trigger_effect.mode = parsed->right_trigger_effect.mode;
          adaptive.right_trigger_effect.parameters = parsed->right_trigger_effect.parameters;
          adaptive.trigger_mode = static_cast<std::uint8_t>(parsed->trigger_mode);
          adaptive.trigger = 0;
          callback(adaptive);
        }

        return used_wait;
      }

      hid::Client client_;  ///< Dedicated control handle.
      hid::WgiCompatSession wgi_session_;  ///< Scoped WGI mapping for DualSense.
      std::uint32_t slot_ {};  ///< Driver slot.
      DeviceInfo info_;  ///< Public device information.
      std::atomic<bool> connected_ {true};  ///< Lifecycle state.
      std::mutex io_mutex_;  ///< Serializes submit/destroy on the handle.
      std::mutex state_mutex_;  ///< Protects state_, deadzone_ and counters.
      hid::GamepadState state_ {};  ///< Latest merged HID state.
      AnalogDeadzone deadzone_ {};  ///< Analog filter configuration.
      std::uint16_t report_timestamp_ {};  ///< DS4 report timestamp.
      std::uint8_t touch_packet_ {};  ///< DS4 touch packet counter.
      std::uint8_t last_red_ {};  ///< Last lightbar red value.
      std::uint8_t last_green_ {};  ///< Last lightbar green value.
      std::uint8_t last_blue_ {};  ///< Last lightbar blue value.
      bool has_lightbar_color_ {};  ///< True after the first RGB report.
      std::mutex feedback_mutex_;  ///< Protects callback and worker flags.
      std::condition_variable feedback_cv_;  ///< Wakes the feedback worker.
      FeedbackCallback feedback_;  ///< User callback.
      bool feedback_running_ {true};  ///< Worker lifecycle flag.
      bool feedback_wait_supported_ {true};  ///< Protocol-3 WAIT_OUTPUT available.
      std::thread feedback_thread_;  ///< Output wait/polling thread.
    };

    /**
     * @brief One virtual Xbox 360 pad backed by the XUSB companion.
     *
     * XUSB is the native XInput path: unlike the HID Xbox profiles, it answers
     * XInputGetState and is visible to XInput-only games and emulators.
     */
    class ApolloXusbDevice final: public Device {
    public:
      /**
       * @brief Construct an XUSB-backed device.
       *
       * @param pad Created XUSB pad.
       * @param info Public device information.
       */
      ApolloXusbDevice(hid::Xusb360Pad pad, DeviceInfo info):
          pad_(std::move(pad)),
          info_(std::move(info)) {
        feedback_thread_ = std::thread(&ApolloXusbDevice::feedback_loop, this);
      }

      ~ApolloXusbDevice() override {
        disconnect();
      }

      ApolloXusbDevice(const ApolloXusbDevice &) = delete;
      ApolloXusbDevice &operator=(const ApolloXusbDevice &) = delete;

      const DeviceInfo &info() const override {
        return info_;
      }

      bool connected() const override {
        return connected_.load(std::memory_order_relaxed);
      }

      bool update(const GamepadState &state) override {
        if (!connected()) {
          return false;
        }

        auto sanitized = state;
        AnalogDeadzone deadzone;
        {
          std::lock_guard lock(state_mutex_);
          deadzone = deadzone_;
        }
        sanitize_gamepad_state(sanitized, deadzone);

        std::lock_guard io_lock(io_mutex_);
        hid::Error error = hid::Error::none;
        return pad_.submit(to_hid_state(sanitized), &error);
      }

      void set_deadzone(const AnalogDeadzone &deadzone) override {
        std::lock_guard lock(state_mutex_);
        deadzone_ = deadzone;
      }

      void set_feedback_callback(FeedbackCallback callback) override {
        {
          std::lock_guard lock(feedback_mutex_);
          feedback_ = std::move(callback);
        }
        feedback_cv_.notify_all();
      }

      void disconnect() override {
        if (!connected_.exchange(false)) {
          return;
        }

        {
          std::lock_guard lock(feedback_mutex_);
          feedback_running_ = false;
        }
        feedback_cv_.notify_all();
        if (feedback_thread_.joinable()) {
          feedback_thread_.join();
        }

        std::lock_guard io_lock(io_mutex_);
        pad_.close();
      }

    private:
      /**
       * @brief Poll XUSB rumble/player-LED feedback and invoke the callback.
       */
      void feedback_loop() {
        std::unique_lock lock(feedback_mutex_);
        while (feedback_running_) {
          if (!feedback_) {
            feedback_cv_.wait(lock, [this] {
              return !feedback_running_ || static_cast<bool>(feedback_);
            });
            continue;
          }

          auto callback = feedback_;
          lock.unlock();
          poll_feedback(callback);
          lock.lock();
          feedback_cv_.wait_for(lock, std::chrono::milliseconds(FEEDBACK_POLL_INTERVAL_MS), [this] {
            return !feedback_running_;
          });
        }
      }

      /**
       * @brief Read one pending XUSB output block and translate it.
       *
       * @param callback Callback copied by the feedback loop.
       */
      void poll_feedback(const FeedbackCallback &callback) {
        hid::Error error = hid::Error::none;
        std::optional<hid::Feedback> output;
        {
          std::lock_guard io_lock(io_mutex_);
          output = pad_.read_feedback(&error);
        }
        if (!output) {
          return;
        }

        if (output->rumble) {
          Feedback rumble;
          rumble.type = FeedbackType::rumble;
          rumble.low_frequency = static_cast<std::uint16_t>(output->low_frequency_rumble) * 257U;
          rumble.high_frequency = static_cast<std::uint16_t>(output->high_frequency_rumble) * 257U;
          callback(rumble);
        }

        if (output->player_leds_valid) {
          Feedback led;
          led.type = FeedbackType::led;
          led.player_leds = output->player_leds;
          callback(led);
        }
      }

      hid::Xusb360Pad pad_;  ///< XUSB shared section and software device.
      DeviceInfo info_;  ///< Public device information.
      std::atomic<bool> connected_ {true};  ///< Lifecycle state.
      std::mutex io_mutex_;  ///< Serializes submit/read/close.
      std::mutex state_mutex_;  ///< Protects deadzone_.
      AnalogDeadzone deadzone_ {};  ///< Analog filter configuration.
      std::mutex feedback_mutex_;  ///< Protects callback and worker flags.
      std::condition_variable feedback_cv_;  ///< Wakes the feedback worker.
      FeedbackCallback feedback_;  ///< User callback.
      bool feedback_running_ {true};  ///< Worker lifecycle flag.
      std::thread feedback_thread_;  ///< Output polling thread.
    };

    /**
     * @brief One logical Xbox controller with HID and XUSB interfaces.
     *
     * A physical Xbox controller exposes a HID collection for SDL/DirectInput
     * and an XUSB interface for XInput. The Apollo XUSB companion alone only
     * provides the latter, which is why SDL2/EmulationStation cannot enumerate
     * it. This composite owns both siblings, submits the same state to both,
     * and gives them the same container GUID so Windows groups them into one
     * device. Feedback is deduplicated because games may send the same rumble
     * or LED output through either interface.
     */
    class CompositeXboxDevice final: public Device {
    public:
      /**
       * @brief Construct a composite Xbox device.
       *
       * @param hid HID sibling, or null when it could not be created.
       * @param xusb XUSB sibling.
       * @param info Public device information.
       */
      CompositeXboxDevice(std::unique_ptr<Device> hid,
                          std::unique_ptr<Device> xusb,
                          DeviceInfo info):
          hid_(std::move(hid)),
          xusb_(std::move(xusb)),
          info_(std::move(info)) {}

      ~CompositeXboxDevice() override {
        disconnect();
      }

      CompositeXboxDevice(const CompositeXboxDevice &) = delete;
      CompositeXboxDevice &operator=(const CompositeXboxDevice &) = delete;

      const DeviceInfo &info() const override {
        return info_;
      }

      bool connected() const override {
        return connected_.load(std::memory_order_relaxed) &&
               ((hid_ && hid_->connected()) || (xusb_ && xusb_->connected()));
      }

      bool update(const GamepadState &state) override {
        if (!connected()) {
          return false;
        }

        bool accepted = false;
        if (hid_) {
          accepted = hid_->update(state) || accepted;
        }
        if (xusb_) {
          accepted = xusb_->update(state) || accepted;
        }
        return accepted;
      }

      void set_deadzone(const AnalogDeadzone &deadzone) override {
        if (hid_) {
          hid_->set_deadzone(deadzone);
        }
        if (xusb_) {
          xusb_->set_deadzone(deadzone);
        }
      }

      bool update_touchpad(const TouchpadState &state) override {
        return hid_ && hid_->update_touchpad(state);
      }

      bool update_imu(const ImuSample &sample) override {
        return hid_ && hid_->update_imu(sample);
      }

      void set_feedback_callback(FeedbackCallback callback) override {
        {
          std::lock_guard lock(feedback_mutex_);
          feedback_ = callback;
        }

        auto forward = [this](const Feedback &feedback) {
          deliver(feedback);
        };
        if (hid_) {
          hid_->set_feedback_callback(forward);
        }
        if (xusb_) {
          xusb_->set_feedback_callback(forward);
        }
      }

      void disconnect() override {
        if (!connected_.exchange(false)) {
          return;
        }

        if (hid_) {
          hid_->disconnect();
        }
        if (xusb_) {
          xusb_->disconnect();
        }
      }

    private:
      /**
       * @brief Forward feedback from either sibling at most once.
       *
       * @param feedback Feedback payload.
       */
      void deliver(const Feedback &feedback) {
        FeedbackCallback callback;
        {
          std::lock_guard lock(feedback_mutex_);
          if (!feedback_) {
            return;
          }

          const auto now = std::chrono::steady_clock::now();
          if (last_feedback_ && same_feedback(*last_feedback_, feedback) &&
              now - last_feedback_time_ < std::chrono::milliseconds(50)) {
            return;
          }
          last_feedback_ = feedback;
          last_feedback_time_ = now;
          callback = feedback_;
        }
        callback(feedback);
      }

      std::unique_ptr<Device> hid_;  ///< HID sibling for SDL/DirectInput.
      std::unique_ptr<Device> xusb_;  ///< XUSB sibling for XInput.
      DeviceInfo info_;  ///< Public device information.
      std::atomic<bool> connected_ {true};  ///< Lifecycle state.
      std::mutex feedback_mutex_;  ///< Protects feedback routing state.
      FeedbackCallback feedback_;  ///< Client feedback callback.
      std::optional<Feedback> last_feedback_;  ///< Last forwarded payload.
      std::chrono::steady_clock::time_point last_feedback_time_ {};  ///< Last forward time.
    };

    /**
     * @brief Apollo HID backend factory.
     */
    class ApolloHidBackend final: public Backend {
    public:
      ApolloHidBackend() {
        // Remove a DualSense WGI mapping left by a crashed controller before
        // a new session starts. Only Apollo-marked keys are deleted.
        (void)hid::WgiCompatSession::recover_stale();
      }

      const char *name() const override {
        return "apollo_hid";
      }

      bool available(std::string *error) const override {
        if (!ensure_supported_driver(error)) {
          return false;
        }

        hid::Error open_error = hid::Error::none;
        auto client = hid::Client::open(&open_error);
        if (!client) {
          if (error) {
            *error = std::string {hid::error_message(open_error)};
          }
          return false;
        }

        const auto version = client->version(&open_error);
        if (!version) {
          if (error) {
            *error = std::string {hid::error_message(open_error)};
          }
          return false;
        }
        if (!hid::is_compatible_version(*version)) {
          if (error) {
            *error = "Apollo HID protocol version mismatch: driver " +
                     std::to_string(version->protocol_version) + ", client " +
                     std::to_string(hid::PROTOCOL_VERSION);
          }
          return false;
        }
        if (version->max_report_size < hid::DUALSHOCK4_REPORT_SIZE) {
          if (error) {
            *error = "Apollo HID driver report size is too small";
          }
          return false;
        }

        if (error) {
          error->clear();
        }
        return true;
      }

      std::unique_ptr<Device> create(Profile profile, const std::string &name, std::string *error) override {
        return create_with_identity(profile, name, {}, error);
      }

      /**
       * @brief Create one VHF HID pad while the caller holds create_mutex_.
       *
       * @param hid_profile Concrete HID profile.
       * @param name Device name.
       * @param serial 16-byte durable serial.
       * @param error Optional failure reason.
       * @return HID device, or null when creation fails.
       */
      std::unique_ptr<ApolloHidDevice> create_hid_locked(hid::Profile hid_profile,
                                                         const std::string &name,
                                                         const std::array<std::uint8_t, 16> &serial,
                                                         std::string *error) {
        hid::Error hid_error = hid::Error::none;
        auto client = hid::Client::open(&hid_error);
        if (!client) {
          if (error) {
            *error = std::string {hid::error_message(hid_error)};
          }
          return nullptr;
        }

        const auto version = client->version(&hid_error);
        if (!version || !hid::is_compatible_version(*version) ||
            version->max_report_size < hid::DUALSHOCK4_REPORT_SIZE) {
          if (error) {
            *error = !version
              ? std::string {hid::error_message(hid_error)}
              : "Apollo HID protocol or report size is incompatible";
          }
          return nullptr;
        }

        // Windows ships a DS5 GameInput mapping that a VHF-only pad cannot
        // satisfy; scope a neutral mapping before the devnode arrives so WGI
        // still lists the controller as a RawGameController. The session is
        // skipped when a physical DualSense is present and restored when the
        // virtual device disconnects.
        hid::WgiCompatSession wgi_session;
        if (hid_profile == hid::Profile::dualsense ||
            hid_profile == hid::Profile::dualsense_edge) {
          hid::WgiCompatReason reason = hid::WgiCompatReason::none;
          wgi_session = hid::WgiCompatSession::enable(hid_profile, &reason);
          (void)reason;
        }

        const auto created = client->create_pad(hid_profile, hid::AUTO_SLOT, serial, &hid_error);
        if (!created) {
          if (error) {
            *error = std::string {hid::error_message(hid_error)};
          }
          return nullptr;
        }

        const auto driver_info = client->device_info(created->slot, &hid_error);
        if (!driver_info) {
          if (error) {
            *error = std::string {hid::error_message(hid_error)};
          }
          client->destroy(created->slot);
          return nullptr;
        }

        const auto actual_hid_profile = static_cast<hid::Profile>(driver_info->profile);
        const auto actual_profile = to_input_profile(actual_hid_profile).value_or(Profile::generic);

        DeviceInfo info;
        info.profile = actual_profile;
        info.capabilities = to_capabilities(*driver_info, actual_profile);
        info.name = name;

        if (error) {
          error->clear();
        }
        return std::make_unique<ApolloHidDevice>(std::move(*client),
                                                 created->slot,
                                                 std::move(info),
                                                 std::move(wgi_session));
      }

      /**
       * @brief Create an Xbox pad with HID and XUSB interfaces.
       *
       * A physical Xbox controller exposes a HID collection for SDL/DirectInput
       * and an XUSB interface for XInput. The virtual pad must expose both so
       * every application sees it regardless of its input API. The HID sibling
       * uses the Xbox Series identity (SDL and EmulationStation map it); the
       * XUSB sibling keeps the requested Xbox identity and its own container.
       * Sharing one container makes xinputhid drain the HID input queue, so
       * SDL/DirectInput see the pad but never receive a report.
       *
       * @param profile Xbox profile that selects the XUSB identity.
       * @param name Device name.
       * @param identity_key Durable identity key for the HID sibling.
       * @param error Optional failure reason.
       * @return Composite device, or null when no XInput slot/companion is available.
       */
      std::unique_ptr<Device> create_xusb360(Profile profile,
                                             const std::string &name,
                                             const std::string &identity_key,
                                             std::string *error) {
        std::lock_guard create_lock(create_mutex_);

        if (!ensure_supported_driver(error)) {
          return nullptr;
        }

        const auto serial = make_serial(name, Profile::xbox_series, identity_key);

        hid::Error last_error = hid::Error::none;
        for (std::uint32_t index = 0; index < APOLLO_XUSB360_MAX_PADS; ++index) {
          if (!xinput_slot_free(index)) {
            continue;
          }

          // Keep the XUSB companion in its own container instead of sharing
          // the HID sibling's container. When both nodes share a container,
          // the xinputhid upper filter on the XUSB node drains the HID input
          // reports: HidD_GetInputReport still returns the latest report, but
          // ReadFile (SDL, DirectInput, joy.cpl) receives nothing and the
          // virtual pad is detected without producing input. Distinct
          // containers keep the HID and XInput paths independently usable.
          auto pad = hid::Xusb360Pad::create(
            index, &last_error, xusb_identity(profile), nullptr);
          if (!pad) {
            if (last_error != hid::Error::slot_in_use) {
              break;
            }
            continue;
          }

          DeviceInfo info;
          info.profile = profile;
          // The companion provides rumble/player LEDs; trigger rumble,
          // battery and paddles are not part of the XUSB contract.
          info.capabilities = profile_capabilities(Profile::xbox_360);
          info.name = name;

          std::string hid_error;
          auto hid_device = create_hid_locked(hid::Profile::xbox_series, name, serial, &hid_error);
          if (!hid_device) {
            OutputDebugStringA(
              ("Apollo HID: XUSB created but HID sibling failed: " + hid_error + "\r\n").c_str());
          }

          if (error) {
            error->clear();
          }
          auto xusb_device = std::make_unique<ApolloXusbDevice>(std::move(*pad), info);
          return std::make_unique<CompositeXboxDevice>(
            std::move(hid_device), std::move(xusb_device), std::move(info));
        }

        if (error) {
          *error = last_error == hid::Error::none
            ? "Apollo XUSB: all XInput slots are occupied"
            : std::string {"Apollo XUSB: "} + std::string {hid::error_message(last_error)};
        }
        return nullptr;
      }

      std::unique_ptr<Device> create_with_identity(Profile profile,
                                                   const std::string &name,
                                                   const std::string &identity_key,
                                                   std::string *error) override {
        if (is_xusb_profile(profile)) {
          return create_xusb360(profile, name, identity_key, error);
        }

        const auto hid_profile = to_hid_profile(profile);
        if (!hid_profile) {
          if (error) {
            *error = std::string {"Apollo HID does not implement the "} + to_string(profile) +
                     " profile; use create_compatible() to fall back";
          }
          return nullptr;
        }

        // A periodic host reaper may run while a new session creates a pad
        // with the same durable identity. Serialize create and reap so the
        // reaper cannot remove a devnode between the driver create and the
        // device becoming present.
        std::lock_guard create_lock(create_mutex_);

        if (!ensure_supported_driver(error)) {
          return nullptr;
        }

        const auto serial = make_serial(name, profile, identity_key);
        return create_hid_locked(*hid_profile, name, serial, error);
      }

      std::vector<Profile> supported_profiles() const override {
        std::vector<Profile> profiles;
        for (const auto &profile : hid::supported_profiles()) {
          if (const auto mapped = to_input_profile(profile.profile)) {
            profiles.push_back(*mapped);
          }
        }
        // Xbox 360 is not a VHF HID profile: it is served by the XUSB
        // companion and XInput. Expose it explicitly.
        if (std::find(profiles.begin(), profiles.end(), Profile::xbox_360) == profiles.end()) {
          profiles.push_back(Profile::xbox_360);
        }
        return profiles;
      }

      ReapResult reap_stale_devices() override {
        std::lock_guard create_lock(create_mutex_);
        // Keep the periodic pass away from ambiguous orphan VHF children:
        // their only marker is an Apollo-profile hardware ID, which another
        // VHF product can share. apollo-hid-cleanup --orphans is the explicit
        // recovery path.
        const auto result = hid::reap_stale_devnodes(false, true);
        return {
          result.removed(),
          result.failed(),
          result.enumeration_failed(),
        };
      }

    private:
      std::mutex create_mutex_;  ///< Serializes device creation with periodic reaping.
    };
  }  // namespace

  /**
   * @brief Create the Apollo HID backend.
   *
   * @return Apollo HID backend instance.
   */
  std::unique_ptr<Backend> create_apollo_hid_backend() {
    return std::make_unique<ApolloHidBackend>();
  }
}  // namespace apollo::input::detail

#endif
