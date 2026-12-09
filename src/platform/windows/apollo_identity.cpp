/**
 * @file src/platform/windows/apollo_identity.cpp
 * @brief Host bridge to the Apollo identity sidecar.
 */

#ifndef NOMINMAX
  #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
#endif

#include "apollo_identity.h"

#include <apollo/input/gamepad.hpp>

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace platf::apollo_identity {
  namespace {
    constexpr wchar_t PIPE_NAME[] = L"\\\\.\\pipe\\apollo-identity-v1";
    constexpr std::uint16_t PROTOCOL_VERSION = 1;
    constexpr std::size_t MAX_FRAME = 8192;

    enum class MessageType : std::uint8_t {
      hello = 1,
      hello_ack = 2,
      create = 3,
      create_result = 4,
      state = 5,
      destroy = 6,
      feedback = 7,
      error = 8,
    };

    void put_u16(std::vector<std::uint8_t> &out, std::uint16_t value) {
      out.push_back(static_cast<std::uint8_t>(value & 0xFF));
      out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    }

    void put_u32(std::vector<std::uint8_t> &out, std::uint32_t value) {
      for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFF));
      }
    }

    void put_i16(std::vector<std::uint8_t> &out, std::int16_t value) {
      put_u16(out, static_cast<std::uint16_t>(value));
    }

    void put_string(std::vector<std::uint8_t> &out, const std::string &value) {
      const auto size = static_cast<std::uint16_t>(value.size());
      put_u16(out, size);
      out.insert(out.end(), value.begin(), value.end());
    }

    std::uint16_t read_u16(const std::vector<std::uint8_t> &data, std::size_t &offset) {
      if (offset + 2 > data.size()) {
        offset = data.size();
        return 0;
      }
      const auto value = static_cast<std::uint16_t>(data[offset]) |
                         static_cast<std::uint16_t>(data[offset + 1]) << 8;
      offset += 2;
      return value;
    }

    std::uint32_t read_u32(const std::vector<std::uint8_t> &data, std::size_t &offset) {
      if (offset + 4 > data.size()) {
        offset = data.size();
        return 0;
      }
      std::uint32_t value = 0;
      for (int i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(data[offset + i]) << (8 * i);
      }
      offset += 4;
      return value;
    }

    std::string read_string(const std::vector<std::uint8_t> &data, std::size_t &offset) {
      const auto size = read_u16(data, offset);
      if (offset + size > data.size()) {
        offset = data.size();
        return {};
      }
      std::string value(reinterpret_cast<const char *>(data.data() + offset), size);
      offset += size;
      return value;
    }

    bool write_all(HANDLE pipe, const void *data, std::size_t size) {
      const auto *bytes = static_cast<const std::uint8_t *>(data);
      while (size > 0) {
        DWORD written = 0;
        const auto chunk = static_cast<DWORD>(size > 0xFFFFFFFF ? 0xFFFFFFFF : size);
        if (!WriteFile(pipe, bytes, chunk, &written, nullptr) || written == 0) {
          return false;
        }
        bytes += written;
        size -= written;
      }
      return true;
    }

    bool write_frame(HANDLE pipe, MessageType type, const std::vector<std::uint8_t> &payload) {
      std::vector<std::uint8_t> header(5);
      const auto size = static_cast<std::uint32_t>(payload.size() + 1);
      for (int i = 0; i < 4; ++i) {
        header[i] = static_cast<std::uint8_t>((size >> (8 * i)) & 0xFF);
      }
      header[4] = static_cast<std::uint8_t>(type);
      if (!write_all(pipe, header.data(), header.size())) {
        return false;
      }
      return payload.empty() || write_all(pipe, payload.data(), payload.size());
    }

    bool read_all(HANDLE pipe, void *data, std::size_t size) {
      auto *bytes = static_cast<std::uint8_t *>(data);
      while (size > 0) {
        DWORD read = 0;
        const auto chunk = static_cast<DWORD>(size > 0xFFFFFFFF ? 0xFFFFFFFF : size);
        if (!ReadFile(pipe, bytes, chunk, &read, nullptr) || read == 0) {
          return false;
        }
        bytes += read;
        size -= read;
      }
      return true;
    }

    bool read_all_timeout(HANDLE pipe, void *data, std::size_t size, DWORD timeout_ms) {
      auto *bytes = static_cast<std::uint8_t *>(data);
      const auto deadline = GetTickCount64() + timeout_ms;
      while (size > 0) {
        DWORD available = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) {
          return false;
        }
        if (available == 0) {
          if (GetTickCount64() >= deadline) {
            return false;
          }
          Sleep(5);
          continue;
        }
        const auto chunk = static_cast<DWORD>(size < available ? size : available);
        DWORD read = 0;
        if (!ReadFile(pipe, bytes, chunk, &read, nullptr) || read == 0) {
          return false;
        }
        bytes += read;
        size -= read;
      }
      return true;
    }

    bool read_frame(HANDLE pipe, MessageType &type, std::vector<std::uint8_t> &payload, DWORD timeout_ms) {
      std::uint8_t header[5] {};
      if (!read_all_timeout(pipe, header, sizeof(header), timeout_ms)) {
        return false;
      }
      const auto size = static_cast<std::uint32_t>(header[0]) |
                        static_cast<std::uint32_t>(header[1]) << 8 |
                        static_cast<std::uint32_t>(header[2]) << 16 |
                        static_cast<std::uint32_t>(header[3]) << 24;
      if (size < 1 || size > MAX_FRAME) {
        return false;
      }
      type = static_cast<MessageType>(header[4]);
      payload.resize(size - 1);
      return payload.empty() || read_all(pipe, payload.data(), payload.size());
    }

    std::wstring module_directory() {
      std::wstring buffer(MAX_PATH, L'\0');
      for (;;) {
        const auto length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) {
          return {};
        }
        if (length < buffer.size()) {
          buffer.resize(length);
          break;
        }
        buffer.resize(buffer.size() * 2);
      }
      const auto slash = buffer.find_last_of(L"\\/");
      return slash == std::wstring::npos ? std::wstring {} : buffer.substr(0, slash);
    }

    bool file_exists(const std::wstring &path) {
      const auto attributes = GetFileAttributesW(path.c_str());
      return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
    }

    std::wstring find_sidecar() {
      const auto dir = module_directory();
      if (dir.empty()) {
        return {};
      }
      const std::wstring candidates[] = {
        dir + L"\\apollo-identityd.exe",
        dir + L"\\apollo-identityd\\apollo-identityd.exe",
        dir + L"\\tools\\apollo-identityd\\apollo-identityd.exe",
      };
      for (const auto &candidate : candidates) {
        if (file_exists(candidate)) {
          return candidate;
        }
      }
      return {};
    }

    bool launch_sidecar(std::string *error) {
      const auto path = find_sidecar();
      if (path.empty()) {
        if (error) {
          *error = "apollo-identityd.exe not found";
        }
        return false;
      }

      const auto dir = path.substr(0, path.find_last_of(L"\\/"));
      auto command = L"\"" + path + L"\" --parent " + std::to_wstring(GetCurrentProcessId());
      STARTUPINFOW startup {};
      startup.cb = sizeof(startup);
      PROCESS_INFORMATION process {};
      if (!CreateProcessW(path.c_str(),
                          command.data(),
                          nullptr,
                          nullptr,
                          FALSE,
                          CREATE_NO_WINDOW,
                          nullptr,
                          dir.c_str(),
                          &startup,
                          &process)) {
        if (error) {
          *error = "could not start apollo-identityd.exe (error " + std::to_string(GetLastError()) + ")";
        }
        return false;
      }
      CloseHandle(process.hThread);
      CloseHandle(process.hProcess);
      return true;
    }

    HANDLE connect_pipe(std::string *error) {
      bool launched = false;
      DWORD last_error = ERROR_FILE_NOT_FOUND;
      for (int attempt = 0; attempt < 150; ++attempt) {
        const auto pipe = CreateFileW(PIPE_NAME,
                                     GENERIC_READ | GENERIC_WRITE,
                                     0,
                                     nullptr,
                                     OPEN_EXISTING,
                                     0,
                                     nullptr);
        if (pipe != INVALID_HANDLE_VALUE) {
          return pipe;
        }
        last_error = GetLastError();
        if (last_error == ERROR_PIPE_BUSY) {
          WaitNamedPipeW(PIPE_NAME, 200);
        }
        if (!launched) {
          std::string launch_error;
          launch_sidecar(&launch_error);
          launched = true;
        }
        Sleep(100);
      }
      if (error) {
        *error = "could not connect to apollo-identityd (error " + std::to_string(last_error) + ")";
      }
      return INVALID_HANDLE_VALUE;
    }

    std::string profile_id_for(apollo::input::Profile profile) {
      switch (profile) {
        case apollo::input::Profile::xbox_series:
          return "xbox-series-xs";
        case apollo::input::Profile::xbox_one:
          return "xbox-one-s";
        case apollo::input::Profile::xbox_elite:
          return "xbox-elite-v2";
        default:
          return {};
      }
    }

    class IdentityDevice final: public apollo::input::Device {
    public:
      IdentityDevice(HANDLE pipe, apollo::input::DeviceInfo info):
          pipe_ {pipe}, info_ {std::move(info)} {
        // The feedback reader is started lazily; see update().
      }

      ~IdentityDevice() override {
        disconnect();
      }

      const apollo::input::DeviceInfo &info() const override {
        return info_;
      }

      bool connected() const override {
        return connected_.load(std::memory_order_acquire);
      }

      bool update(const apollo::input::GamepadState &state) override {
        if (!connected()) {
          return false;
        }

        auto sanitized = state;
        apollo::input::sanitize_gamepad_state(sanitized, deadzone_);

        std::vector<std::uint8_t> payload;
        payload.reserve(16);
        put_u32(payload, sanitized.buttons);
        payload.push_back(sanitized.left_trigger);
        payload.push_back(sanitized.right_trigger);
        put_i16(payload, sanitized.left_x);
        put_i16(payload, sanitized.left_y);
        put_i16(payload, sanitized.right_x);
        put_i16(payload, sanitized.right_y);

        std::lock_guard lock {write_mutex_};
        if (pipe_ == INVALID_HANDLE_VALUE || !write_frame(pipe_, MessageType::state, payload)) {
          connected_.store(false, std::memory_order_release);
          return false;
        }

        poll_feedback();
        return connected();
      }

      void set_deadzone(const apollo::input::AnalogDeadzone &deadzone) override {
        deadzone_ = deadzone;
      }

      void set_feedback_callback(apollo::input::FeedbackCallback callback) override {
        std::lock_guard lock {callback_mutex_};
        callback_ = std::move(callback);
      }

      void disconnect() override {
        if (disconnected_.exchange(true, std::memory_order_acq_rel)) {
          return;
        }
        connected_.store(false, std::memory_order_release);

        std::lock_guard lock {write_mutex_};
        if (pipe_ != INVALID_HANDLE_VALUE) {
          write_frame(pipe_, MessageType::destroy, {});
          CloseHandle(pipe_);
          pipe_ = INVALID_HANDLE_VALUE;
        }
      }

    private:
      void poll_feedback() {
        for (;;) {
          DWORD available = 0;
          if (!PeekNamedPipe(pipe_, nullptr, 0, nullptr, &available, nullptr)) {
            connected_.store(false, std::memory_order_release);
            return;
          }
          if (available == 0) {
            return;
          }

          const auto old_size = feedback_buffer_.size();
          feedback_buffer_.resize(old_size + available);
          DWORD read = 0;
          if (!ReadFile(pipe_, feedback_buffer_.data() + old_size, available, &read, nullptr) || read == 0) {
            feedback_buffer_.resize(old_size);
            connected_.store(false, std::memory_order_release);
            return;
          }
          feedback_buffer_.resize(old_size + read);
          parse_feedback();
          if (!connected()) {
            return;
          }
        }
      }

      void parse_feedback() {
        std::size_t offset = 0;
        while (feedback_buffer_.size() - offset >= 5) {
          const auto size = static_cast<std::uint32_t>(feedback_buffer_[offset]) |
                            static_cast<std::uint32_t>(feedback_buffer_[offset + 1]) << 8 |
                            static_cast<std::uint32_t>(feedback_buffer_[offset + 2]) << 16 |
                            static_cast<std::uint32_t>(feedback_buffer_[offset + 3]) << 24;
          if (size < 1 || size > MAX_FRAME) {
            connected_.store(false, std::memory_order_release);
            feedback_buffer_.clear();
            return;
          }

          const auto total = 5 + (size - 1);
          if (feedback_buffer_.size() - offset < total) {
            break;
          }

          const auto type = static_cast<MessageType>(feedback_buffer_[offset + 4]);
          const auto *payload = feedback_buffer_.data() + offset + 5;
          const auto payload_size = size - 1;
          if (type == MessageType::feedback && payload_size >= 12) {
            handle_feedback(payload);
          } else if (type == MessageType::error) {
            connected_.store(false, std::memory_order_release);
          }
          offset += total;
        }

        if (offset != 0) {
          feedback_buffer_.erase(feedback_buffer_.begin(), feedback_buffer_.begin() + offset);
        }
      }

      void handle_feedback(const std::uint8_t *payload) {
        const auto kind = payload[0];
        apollo::input::Feedback feedback;
        if (kind == 0) {
          feedback.type = apollo::input::FeedbackType::rumble;
          feedback.low_frequency = static_cast<std::uint16_t>(payload[1] | (payload[2] << 8));
          feedback.high_frequency = static_cast<std::uint16_t>(payload[3] | (payload[4] << 8));
          feedback.left_trigger_rumble = static_cast<std::uint16_t>(payload[5] | (payload[6] << 8));
          feedback.right_trigger_rumble = static_cast<std::uint16_t>(payload[7] | (payload[8] << 8));
        } else if (kind == 1) {
          feedback.type = apollo::input::FeedbackType::led;
          feedback.led_red = payload[9];
          feedback.led_green = payload[10];
          feedback.led_blue = payload[11];
        } else {
          return;
        }

        apollo::input::FeedbackCallback callback;
        {
          std::lock_guard lock {callback_mutex_};
          callback = callback_;
        }
        if (callback) {
          callback(feedback);
        }
      }

      HANDLE pipe_ {INVALID_HANDLE_VALUE};
      apollo::input::DeviceInfo info_;
      apollo::input::AnalogDeadzone deadzone_ {};
      std::atomic<bool> connected_ {true};
      std::atomic<bool> disconnected_ {false};
      std::mutex write_mutex_;
      std::mutex callback_mutex_;
      apollo::input::FeedbackCallback callback_;
      std::vector<std::uint8_t> feedback_buffer_;
    };
  }  // namespace

  std::unique_ptr<apollo::input::Device> create_device(
    apollo::input::Profile profile,
    const std::string &identity_key,
    const std::string &identity_profile,
    std::string *error) {
    auto profile_id = identity_profile;
    if (profile_id.empty() || profile_id == "auto") {
      profile_id = profile_id_for(profile);
    }
    if (profile_id.empty()) {
      if (error) {
        *error = "the identity backend does not implement this profile";
      }
      return nullptr;
    }

    const auto pipe = connect_pipe(error);
    if (pipe == INVALID_HANDLE_VALUE) {
      return nullptr;
    }

    const auto fail = [&](const std::string &message) -> std::unique_ptr<apollo::input::Device> {
      if (error) {
        *error = message;
      }
      CloseHandle(pipe);
      return nullptr;
    };

    {
      std::vector<std::uint8_t> hello;
      put_u16(hello, PROTOCOL_VERSION);
      if (!write_frame(pipe, MessageType::hello, hello)) {
        return fail("could not send hello to apollo-identityd");
      }
    }

    MessageType type {};
    std::vector<std::uint8_t> payload;
    if (!read_frame(pipe, type, payload, 30000) || type != MessageType::hello_ack) {
      return fail("apollo-identityd did not answer the handshake");
    }

    {
      std::vector<std::uint8_t> create;
      create.push_back(0);  // form: automatic
      put_string(create, profile_id);
      put_string(create, identity_key);
      if (!write_frame(pipe, MessageType::create, create)) {
        return fail("could not send create to apollo-identityd");
      }
    }

    if (!read_frame(pipe, type, payload, 30000) || type != MessageType::create_result) {
      return fail("apollo-identityd did not answer the create request");
    }

    std::size_t offset = 0;
    const auto status = static_cast<std::int32_t>(read_u32(payload, offset));
    read_u16(payload, offset);  // vendor id
    read_u16(payload, offset);  // product id
    const auto actual_profile = read_string(payload, offset);
    const auto message = read_string(payload, offset);
    if (status != 0) {
      return fail(message.empty() ? "apollo-identityd rejected the create request" : message);
    }

    apollo::input::DeviceInfo info;
    info.profile = profile;
    info.capabilities = apollo::input::profile_capabilities(profile);
    info.name = "Apollo Stream Controller";

    (void) actual_profile;
    return std::make_unique<IdentityDevice>(pipe, std::move(info));
  }
}  // namespace platf::apollo_identity
