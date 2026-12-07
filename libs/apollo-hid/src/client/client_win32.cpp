/**
 * @file src/client/client_win32.cpp
 * @brief Win32 implementation of the Apollo HID client.
 */
#ifdef _WIN32

  #include <apollo/hid/client.hpp>
  #include <apollo/hid/device_interface.hpp>
  #include <apollo/hid/devnode_cleanup.hpp>
  #include <apollo/hid/identity.hpp>

  #include <setupapi.h>
  #include <windows.h>

  #include <algorithm>
  #include <cstddef>
  #include <cstdint>
  #include <cstring>
  #include <mutex>
  #include <string>
  #include <vector>

namespace apollo::hid {
  namespace {

    /// Result of an overlapped device operation.
    enum class IoOutcome {
      ok,
      timeout,
      cancelled,
      failed,
    };

    /**
     * @brief Per-call overlapped state.
     *
     * Every client call owns one of these, so an input submission and a
     * pending feedback wait can overlap on the same handle.
     */
    struct IoOperation {
      OVERLAPPED overlapped {};
      HANDLE event { INVALID_HANDLE_VALUE };

      IoOperation() : event(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {}

      ~IoOperation() {
        if (event != nullptr && event != INVALID_HANDLE_VALUE) {
          CloseHandle(event);
        }
      }

      IoOperation(const IoOperation &) = delete;
      IoOperation &operator=(const IoOperation &) = delete;
    };

    /**
     * @brief Map a Win32 error to a stable client error.
     *
     * @param code GetLastError() value.
     * @return Client error.
     */
    Error map_win32_error(DWORD code) {
      switch (code) {
        case ERROR_SUCCESS:
          return Error::none;
        case ERROR_ACCESS_DENIED:
          return Error::access_denied;
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_DEVICE_NOT_CONNECTED:
          return Error::driver_unavailable;
        case ERROR_NOT_FOUND:
          return Error::slot_not_found;
        case ERROR_ALREADY_EXISTS:
          return Error::slot_in_use;
        case ERROR_NOT_SUPPORTED:
          return Error::unsupported_profile;
        case ERROR_INVALID_PARAMETER:
          return Error::invalid_argument;
        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY:
        case ERROR_NO_SYSTEM_RESOURCES:
          return Error::device_limit;
        case ERROR_OPERATION_ABORTED:
          return Error::cancelled;
        case ERROR_TIMEOUT:
          return Error::timeout;
        case ERROR_BUSY:
        case ERROR_RETRY:
          return Error::busy;
        case ERROR_INVALID_FUNCTION:
          return Error::not_supported;
        case ERROR_INSUFFICIENT_BUFFER:
          return Error::invalid_argument;
        default:
          return Error::io_error;
      }
    }

    /**
     * @brief Run one DeviceIoControl call with an optional wait timeout.
     *
     * @param handle Device handle opened with FILE_FLAG_OVERLAPPED.
     * @param ioctl IOCTL code.
     * @param input Input buffer, may be null.
     * @param input_size Input size.
     * @param output Output buffer, may be null.
     * @param output_size Output size.
     * @param wait_ms Timeout in milliseconds, or INFINITE.
     * @param transferred Bytes transferred on success.
     * @param win32_error Last error on failure.
     * @return Outcome of the operation.
     */
    IoOutcome run_ioctl(HANDLE handle,
                        DWORD ioctl,
                        const void *input,
                        DWORD input_size,
                        void *output,
                        DWORD output_size,
                        DWORD wait_ms,
                        DWORD *transferred,
                        DWORD *win32_error) {
      IoOperation operation;
      if (operation.event == nullptr || operation.event == INVALID_HANDLE_VALUE) {
        *win32_error = GetLastError();
        return IoOutcome::failed;
      }
      operation.overlapped.hEvent = operation.event;

      DWORD immediate = 0;
      if (DeviceIoControl(handle,
                          ioctl,
                          const_cast<void *>(input),
                          input_size,
                          output,
                          output_size,
                          &immediate,
                          &operation.overlapped)) {
        *transferred = immediate;
        return IoOutcome::ok;
      }

      const auto error = GetLastError();
      if (error != ERROR_IO_PENDING) {
        *win32_error = error;
        return IoOutcome::failed;
      }

      const auto wait = WaitForSingleObject(operation.event, wait_ms);
      if (wait == WAIT_OBJECT_0) {
        DWORD bytes = 0;
        if (GetOverlappedResult(handle, &operation.overlapped, &bytes, FALSE)) {
          *transferred = bytes;
          return IoOutcome::ok;
        }
        *win32_error = GetLastError();
        return *win32_error == ERROR_OPERATION_ABORTED ? IoOutcome::cancelled
                                                       : IoOutcome::failed;
      }

      if (wait == WAIT_TIMEOUT) {
        // Cancel and reap. Reaping is required before the handle is reused or
        // closed; the driver completes the request from its cancel callback.
        CancelIoEx(handle, &operation.overlapped);
        DWORD bytes = 0;
        if (GetOverlappedResult(handle, &operation.overlapped, &bytes, TRUE)) {
          // Feedback arrived between the timeout and the cancellation.
          *transferred = bytes;
          return IoOutcome::ok;
        }
        *win32_error = ERROR_TIMEOUT;
        return IoOutcome::timeout;
      }

      *win32_error = GetLastError();
      CancelIoEx(handle, &operation.overlapped);
      DWORD ignored = 0;
      GetOverlappedResult(handle, &operation.overlapped, &ignored, TRUE);
      return IoOutcome::failed;
    }

    /**
     * @brief Map an I/O outcome to a stable client error.
     *
     * @param outcome Overlapped result.
     * @param code Win32 error when outcome is failed.
     * @return Client error.
     */
    Error map_io_outcome(IoOutcome outcome, DWORD code) {
      switch (outcome) {
        case IoOutcome::ok:
          return Error::none;
        case IoOutcome::timeout:
          return Error::timeout;
        case IoOutcome::cancelled:
          return Error::cancelled;
        case IoOutcome::failed:
          return map_win32_error(code);
      }
      return Error::unknown;
    }

    /**
     * @brief Map a driver CreateResponse status to a client error.
     *
     * @param value Status value.
     * @return Client error.
     */
    Error map_status(std::uint32_t value) {
      switch (static_cast<Status>(value)) {
        case Status::ok:
          return Error::none;
        case Status::invalid_parameter:
          return Error::invalid_argument;
        case Status::unsupported_profile:
          return Error::unsupported_profile;
        case Status::slot_in_use:
          return Error::slot_in_use;
        case Status::slot_not_found:
          return Error::slot_not_found;
        case Status::device_limit:
          return Error::device_limit;
        case Status::driver_not_ready:
          return Error::driver_unavailable;
        case Status::io_failed:
          return Error::io_error;
        case Status::cancelled:
          return Error::cancelled;
      }
      return Error::unknown;
    }

    /**
     * @brief Store an error if the caller requested it.
     *
     * @param error Destination, may be null.
     * @param value Error value.
     */
    void set_error(Error *error, Error value) noexcept {
      if (error != nullptr) {
        *error = value;
      }
    }

    /// Serializes create/destroy cleanup within this process so a stale
    /// devnode cannot be removed while the same identity is being recreated.
    std::mutex g_lifecycle_mutex;

    /**
     * @brief Build the exact PnP filter for a driver instance ID.
     *
     * @param instance_id 16-byte identity returned by CreateResponse.
     * @return `APOLLO-HID-<32 hex>`.
     */
    std::wstring phantom_filter(const std::array<std::uint8_t, 16> &instance_id) {
      IdentityId identity;
      identity.bytes = instance_id;
      const auto text = make_serial_string(identity);
      return std::wstring(text.begin(), text.end());
    }

    /**
     * @brief Best-effort removal of a non-present Apollo devnode.
     *
     * The client is also used by unprivileged tools. A failure is ignored: the
     * next service start performs the same cleanup as SYSTEM.
     */
    void cleanup_identity(const std::array<std::uint8_t, 16> &instance_id) noexcept {
      try {
        (void) cleanup_apollo_phantoms(phantom_filter(instance_id), true);
      } catch (...) {
        // Cleanup is best effort; never let it change the client result.
      }
    }

    /**
     * @brief Reap Apollo phantoms and orphan children from previous runs.
     *
     * Runs once per process on the first Client::open(). The host service runs
     * as SYSTEM, so it has SeLoadDriverPrivilege; unprivileged tools simply
     * skip the removal and leave it for the next service start.
     */
    void cleanup_stale_apollo_phantoms_once() noexcept {
      static std::once_flag once;
      try {
        std::call_once(once, [] {
          // The automatic pass is deliberately conservative: orphan children
          // are ambiguous (another VHF product can share the profile IDs), so
          // only the namespaced parent/child and Apollo XUSB phases run here.
          // Use apollo-hid-cleanup --orphans for explicit recovery.
          (void) reap_stale_devnodes(false, true);
        });
      } catch (...) {
        // Best effort only.
      }
    }

    /**
     * @brief Open a device interface path.
     *
     * @param path Interface path.
     * @param error Error destination.
     * @return Handle or INVALID_HANDLE_VALUE.
     */
    HANDLE open_interface(const std::wstring &path, Error *error) {
      const auto handle = CreateFileW(path.c_str(),
                                      GENERIC_READ | GENERIC_WRITE,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE,
                                      nullptr,
                                      OPEN_EXISTING,
                                      FILE_FLAG_OVERLAPPED,
                                      nullptr);
      if (handle == INVALID_HANDLE_VALUE) {
        set_error(error, map_win32_error(GetLastError()));
        return INVALID_HANDLE_VALUE;
      }
      return handle;
    }

  }  // namespace

  Client::Client(HANDLE handle) noexcept : handle_(handle) {}

  Client::~Client() {
    close();
  }

  Client::Client(Client &&other) noexcept :
      handle_(other.handle_),
      identities_(std::move(other.identities_)) {
    other.handle_ = INVALID_HANDLE_VALUE;
  }

  Client &Client::operator=(Client &&other) noexcept {
    if (this != &other) {
      close();
      handle_ = other.handle_;
      identities_ = std::move(other.identities_);
      other.handle_ = INVALID_HANDLE_VALUE;
    }
    return *this;
  }

  std::optional<Client> Client::open(Error *error) {
    set_error(error, Error::none);
    cleanup_stale_apollo_phantoms_once();

    HDEVINFO devices = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_APOLLO_HID,
                                            nullptr,
                                            nullptr,
                                            DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) {
      set_error(error, map_win32_error(GetLastError()));
      return std::nullopt;
    }

    std::optional<Client> result;
    for (DWORD index = 0;; ++index) {
      SP_DEVICE_INTERFACE_DATA interface_data {};
      interface_data.cbSize = sizeof(interface_data);

      if (!SetupDiEnumDeviceInterfaces(devices, nullptr, &GUID_DEVINTERFACE_APOLLO_HID, index, &interface_data)) {
        const auto code = GetLastError();
        if (code != ERROR_NO_MORE_ITEMS && result == std::nullopt) {
          set_error(error, map_win32_error(code));
        }
        break;
      }

      DWORD required = 0;
      SetupDiGetDeviceInterfaceDetailW(devices, &interface_data, nullptr, 0, &required, nullptr);
      if (required == 0) {
        continue;
      }

      std::vector<std::byte> buffer(required);
      auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(buffer.data());
      detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

      if (!SetupDiGetDeviceInterfaceDetailW(devices, &interface_data, detail, required, &required, nullptr)) {
        continue;
      }

      auto handle = open_interface(detail->DevicePath, error);
      if (handle != INVALID_HANDLE_VALUE) {
        result.emplace(Client(handle));
        break;
      }
    }

    SetupDiDestroyDeviceInfoList(devices);
    if (result == std::nullopt && error != nullptr && *error == Error::none) {
      *error = Error::driver_unavailable;
    }
    return result;
  }

  bool Client::is_open() const noexcept {
    return handle_ != INVALID_HANDLE_VALUE;
  }

  void Client::close() noexcept {
    std::lock_guard lifecycle_lock(g_lifecycle_mutex);

    if (handle_ != INVALID_HANDLE_VALUE) {
      CloseHandle(handle_);
      handle_ = INVALID_HANDLE_VALUE;
    }

    // The driver destroys the slots when the file object closes. Remove the
    // non-present VHF devnodes that would otherwise remain as Code 45. Do not
    // allocate here: close() is noexcept. cleanup_identity catches its own
    // failures.
    for (const auto &[slot, identity] : identities_) {
      (void) slot;
      cleanup_identity(identity);
    }
    identities_.clear();
  }

  std::optional<Version> Client::version(Error *error) const {
    if (!is_open()) {
      set_error(error, Error::driver_unavailable);
      return std::nullopt;
    }

    Version version {};
    DWORD returned = 0;
    DWORD code = 0;
    const auto outcome = run_ioctl(handle_, IOCTL_GET_VERSION, nullptr, 0,
                                   &version, sizeof(version), INFINITE, &returned, &code);
    if (outcome != IoOutcome::ok) {
      set_error(error, map_io_outcome(outcome, code));
      return std::nullopt;
    }
    if (returned != sizeof(Version) || version.size != sizeof(Version)) {
      set_error(error, Error::invalid_argument);
      return std::nullopt;
    }
    set_error(error, Error::none);
    return version;
  }

  std::optional<CreateResponse> Client::create(const CreateRequest &request, Error *error) {
    if (!is_open()) {
      set_error(error, Error::driver_unavailable);
      return std::nullopt;
    }
    if (request.size != sizeof(CreateRequest)) {
      set_error(error, Error::invalid_argument);
      return std::nullopt;
    }

    std::lock_guard lifecycle_lock(g_lifecycle_mutex);
    CreateResponse response {};
    DWORD returned = 0;
    DWORD code = 0;
    const auto outcome = run_ioctl(handle_, IOCTL_CREATE_DEVICE,
                                   &request, sizeof(request),
                                   &response, sizeof(response),
                                   INFINITE, &returned, &code);
    if (outcome != IoOutcome::ok) {
      auto mapped = map_io_outcome(outcome, code);
      // Driver 0.1.5.0 and older completed a duplicate slot with
      // STATUS_ALREADY_REGISTERED, which Win32 maps to ERROR_INTERNAL_ERROR.
      // Newer packages use STATUS_OBJECT_NAME_COLLISION (ERROR_ALREADY_EXISTS).
      if (code == ERROR_INTERNAL_ERROR && request.slot != AUTO_SLOT) {
        mapped = Error::slot_in_use;
      }
      set_error(error, mapped);
      return std::nullopt;
    }
    if (returned != sizeof(CreateResponse) || response.size != sizeof(CreateResponse)) {
      set_error(error, Error::invalid_argument);
      return std::nullopt;
    }
    if (response.status != static_cast<std::uint32_t>(Status::ok)) {
      set_error(error, map_status(response.status));
      return std::nullopt;
    }

    std::array<std::uint8_t, 16> identity {};
    std::copy_n(response.instance_id, identity.size(), identity.begin());
    identities_[response.slot] = identity;

    set_error(error, Error::none);
    return response;
  }

  std::optional<CreateResponse> Client::create_pad(Profile profile,
                                                   std::uint32_t slot,
                                                   std::span<const std::uint8_t> serial,
                                                   Error *error) {
    if (serial.size() > sizeof(CreateRequest::serial)) {
      // Silently truncating would let two different caller keys become the same
      // identity. Reject the request and let the caller choose a valid key.
      set_error(error, Error::invalid_argument);
      return std::nullopt;
    }

    CreateRequest request {};
    request.size = sizeof(request);
    request.profile = static_cast<std::uint32_t>(profile);
    request.slot = slot;

    const auto count = std::min(serial.size(), sizeof(request.serial));
    if (count > 0) {
      std::copy_n(serial.begin(), count, request.serial);
    }

    return create(request, error);
  }

  bool Client::destroy(std::uint32_t slot, Error *error) {
    if (!is_open()) {
      set_error(error, Error::driver_unavailable);
      return false;
    }

    std::lock_guard lifecycle_lock(g_lifecycle_mutex);
    const auto entry = identities_.find(slot);
    const std::optional<std::array<std::uint8_t, 16>> identity =
      entry != identities_.end()
        ? std::optional<std::array<std::uint8_t, 16>> {entry->second}
        : std::nullopt;

    DestroyRequest request {};
    request.size = sizeof(request);
    request.slot = slot;

    DWORD returned = 0;
    DWORD code = 0;
    const auto outcome = run_ioctl(handle_, IOCTL_DESTROY_DEVICE,
                                   &request, sizeof(request),
                                   nullptr, 0, INFINITE, &returned, &code);
    if (outcome == IoOutcome::ok && entry != identities_.end()) {
      identities_.erase(entry);
    }
    if (identity) {
      // Remove the devnode even if the IOCTL reported an error: the driver may
      // have removed it already, and present devices are skipped by the
      // cleanup implementation. If destroy failed, close() retries later.
      cleanup_identity(*identity);
    }
    if (outcome != IoOutcome::ok) {
      set_error(error, map_io_outcome(outcome, code));
      return false;
    }
    set_error(error, Error::none);
    return true;
  }

  bool Client::submit(std::uint32_t slot, const EncodedReport &report, Error *error) {
    if (!is_open()) {
      set_error(error, Error::driver_unavailable);
      return false;
    }
    if (report.size == 0 || report.size > MAX_REPORT_SIZE) {
      set_error(error, Error::invalid_argument);
      return false;
    }
    if (report.data[0] != report.report_id) {
      set_error(error, Error::invalid_argument);
      return false;
    }

    InputRequest request {};
    request.size = sizeof(request);
    request.slot = slot;
    request.report_id = report.report_id;
    request.report_size = static_cast<std::uint32_t>(report.size);
    std::memcpy(request.report, report.data.data(), report.size);

    DWORD returned = 0;
    DWORD code = 0;
    const auto outcome = run_ioctl(handle_, IOCTL_SUBMIT_INPUT,
                                   &request, sizeof(request),
                                   nullptr, 0, INFINITE, &returned, &code);
    if (outcome != IoOutcome::ok) {
      set_error(error, map_io_outcome(outcome, code));
      return false;
    }
    set_error(error, Error::none);
    return true;
  }

  std::optional<OutputEvent> Client::read_output(std::uint32_t slot, Error *error) {
    if (!is_open()) {
      set_error(error, Error::driver_unavailable);
      return std::nullopt;
    }

    SlotRequest request {};
    request.size = sizeof(request);
    request.slot = slot;

    OutputEvent event {};
    DWORD returned = 0;
    DWORD code = 0;
    const auto outcome = run_ioctl(handle_, IOCTL_READ_OUTPUT,
                                   &request, sizeof(request),
                                   &event, sizeof(event),
                                   INFINITE, &returned, &code);
    if (outcome != IoOutcome::ok) {
      // Protocol 2 returns ERROR_NOT_FOUND for both an empty queue and a
      // missing slot; protocol 3 uses ERROR_NO_MORE_ITEMS for an empty queue.
      // Keep both as "nothing pending" so the call is version-independent.
      set_error(error,
                (outcome == IoOutcome::failed &&
                 (code == ERROR_NOT_FOUND || code == ERROR_NO_MORE_ITEMS))
                  ? Error::none
                  : map_io_outcome(outcome, code));
      return std::nullopt;
    }
    if (returned != sizeof(OutputEvent) || event.size != sizeof(OutputEvent)) {
      set_error(error, Error::invalid_argument);
      return std::nullopt;
    }
    set_error(error, Error::none);
    return event;
  }

  std::optional<OutputEvent> Client::wait_output(std::uint32_t slot,
                                                 std::uint32_t timeout_ms,
                                                 Error *error) {
    if (timeout_ms == 0) {
      return read_output(slot, error);
    }
    if (!is_open()) {
      set_error(error, Error::driver_unavailable);
      return std::nullopt;
    }

    OutputWaitRequest request {};
    request.size = sizeof(request);
    request.slot = slot;

    OutputEvent event {};
    DWORD returned = 0;
    DWORD code = 0;
    const auto outcome = run_ioctl(handle_, IOCTL_WAIT_OUTPUT,
                                   &request, sizeof(request),
                                   &event, sizeof(event),
                                   timeout_ms, &returned, &code);
    if (outcome != IoOutcome::ok) {
      if (outcome == IoOutcome::failed &&
          (code == ERROR_INVALID_FUNCTION || code == ERROR_NOT_SUPPORTED)) {
        set_error(error, Error::not_supported);
      } else {
        set_error(error, map_io_outcome(outcome, code));
      }
      return std::nullopt;
    }
    if (returned != sizeof(OutputEvent) || event.size != sizeof(OutputEvent)) {
      set_error(error, Error::invalid_argument);
      return std::nullopt;
    }
    set_error(error, Error::none);
    return event;
  }

  std::optional<DeviceInfo> Client::device_info(std::uint32_t slot, Error *error) {
    if (!is_open()) {
      set_error(error, Error::driver_unavailable);
      return std::nullopt;
    }

    SlotRequest request {};
    request.size = sizeof(request);
    request.slot = slot;

    DeviceInfo info {};
    DWORD returned = 0;
    DWORD code = 0;
    const auto outcome = run_ioctl(handle_, IOCTL_GET_DEVICE_INFO,
                                   &request, sizeof(request),
                                   &info, sizeof(info),
                                   INFINITE, &returned, &code);
    if (outcome != IoOutcome::ok) {
      set_error(error, map_io_outcome(outcome, code));
      return std::nullopt;
    }
    if (returned != sizeof(DeviceInfo) || info.size != sizeof(DeviceInfo)) {
      set_error(error, Error::invalid_argument);
      return std::nullopt;
    }
    set_error(error, Error::none);
    return info;
  }

}  // namespace apollo::hid

#endif
