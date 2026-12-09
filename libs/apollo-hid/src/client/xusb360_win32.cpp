/**
 * @file src/client/xusb360_win32.cpp
 * @brief Win32 client for the experimental Xbox 360 XUSB companion.
 *
 * Portions of the XUSB state layout are adapted from HIDMaestro
 * (https://github.com/hifihedgehog/HIDMaestro), Copyright (c) 2026 HIDMaestro
 * Contributors, MIT. See LICENSES/HIDMaestro-MIT.txt.
 */
#ifdef _WIN32

  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #ifndef _WIN32_WINNT
    #define _WIN32_WINNT 0x0A00
  #endif

  #include <apollo/hid/xusb360.hpp>

  #include <windows.h>
  #include <cfgmgr32.h>
  #include <setupapi.h>
  #include <sddl.h>

  #include <algorithm>
  #include <cstdint>
  #include <cstring>
  #include <cwctype>
  #include <string>
  #include <string_view>
  #include <vector>

namespace apollo::hid {
  namespace {

    constexpr wchar_t kSectionSddl[] =
      L"D:PAI(A;;GA;;;SY)(A;;GA;;;BA)(A;;GA;;;LS)";
    constexpr wchar_t kInstancePrefix[] = L"APOLLO000";

    /*
     * swdevice.h is part of the Windows SDK but not MinGW-w64. The public ABI
     * is small and stable, so declare it locally and resolve it from
     * swdevice.dll at runtime. This keeps the XUSB client usable by the
     * MinGW-built Apollo host without linking an MSVC-only import library.
     */
    using HSWDEVICE_COMPAT = void *;

    struct SW_DEVICE_CREATE_INFO_COMPAT {
      ULONG cbSize;
      PCWSTR pszInstanceId;
      PCWSTR pszzHardwareIds;
      PCWSTR pszzCompatibleIds;
      const GUID *pContainerId;
      ULONG CapabilityFlags;
      PCWSTR pszDeviceDescription;
      PCWSTR pszDeviceLocation;
      const SECURITY_DESCRIPTOR *pSecurityDescriptor;
    };

    using SW_DEVICE_CREATE_CALLBACK_COMPAT = VOID (WINAPI *)(HSWDEVICE_COMPAT,
                                                             HRESULT,
                                                             PVOID,
                                                             PCWSTR);
    using SwDeviceCreateFn = HRESULT (WINAPI *)(PCWSTR,
                                                PCWSTR,
                                                const SW_DEVICE_CREATE_INFO_COMPAT *,
                                                ULONG,
                                                const void *,
                                                SW_DEVICE_CREATE_CALLBACK_COMPAT,
                                                PVOID,
                                                HSWDEVICE_COMPAT *);
    using SwDeviceCloseFn = VOID (WINAPI *)(HSWDEVICE_COMPAT);

    /**
     * @brief Resolve the software-device API from swdevice.dll.
     *
     * @return Function table; entries are null when the DLL is unavailable.
     */
    /**
     * @brief Load a function pointer without a function-type cast warning.
     *
     * GetProcAddress returns FARPROC; GCC's -Wcast-function-type rejects a
     * direct reinterpret_cast to a function type. Copying the pointer bits is
     * the portable Win32 workaround.
     *
     * @tparam T Function pointer type.
     * @param module Loaded module.
     * @param name Exported function name.
     * @return Function pointer, or null.
     */
    template<typename T>
    T load_proc(HMODULE module, const char *name) {
      const auto proc = GetProcAddress(module, name);
      T result {};
      static_assert(sizeof(result) == sizeof(proc));
      std::memcpy(&result, &proc, sizeof(result));
      return result;
    }

    /*
     * Windows exports SwDeviceCreate/SwDeviceClose from CFGMGR32, not from a
     * separate swdevice.dll. Resolving them dynamically keeps the source
     * portable across the MSVC SDK and MinGW.
     */
    struct SwDeviceApi {
      SwDeviceCreateFn create {};
      SwDeviceCloseFn close {};
    };

    const SwDeviceApi &swdevice_api() {
      static const SwDeviceApi api = [] {
        SwDeviceApi result;
        const auto module = LoadLibraryW(L"cfgmgr32.dll");
        if (module == nullptr) {
          return result;
        }
        result.create = load_proc<SwDeviceCreateFn>(module, "SwDeviceCreate");
        result.close = load_proc<SwDeviceCloseFn>(module, "SwDeviceClose");
        return result;
      }();
      return api;
    }

    std::wstring section_name(std::uint32_t index) {
      return std::wstring(APOLLO_XUSB360_SECTION_PREFIX) + std::to_wstring(index);
    }

    /**
     * @brief Name of the exclusive owner mutex for one XInput slot.
     *
     * The shared section is only a data plane; the kernel mutex is the
     * cross-process ownership token. It is released automatically if the owner
     * crashes, so a later Apollo process can recover the slot without deleting
     * a pairing or a saved controller.
     */
    std::wstring owner_token_name(std::uint32_t index) {
      return section_name(index) + L".owner";
    }

    std::wstring instance_id(std::uint32_t index) {
      return std::wstring(kInstancePrefix) + std::to_wstring(index);
    }

    void set_error(Error *error, Error value) noexcept {
      if (error != nullptr) {
        *error = value;
      }
    }

    constexpr DWORD kStartTimeoutMs = 5000;
    constexpr DWORD kRemovalTimeoutMs = 2000;
    constexpr DWORD kPollIntervalMs = 25;
    constexpr DWORD kPhantomProblem = 45;  // CM_PROB_PHANTOM

    /**
     * @brief SwDeviceCreate completion callback.
     *
     * The device state is verified through PnP instead of relying on the
     * asynchronous callback, so this only needs to satisfy the API contract.
     */
    VOID WINAPI create_callback(HSWDEVICE_COMPAT, HRESULT, PVOID, PCWSTR) {}

    /**
     * @brief Expected PnP instance ID for one XUSB index.
     *
     * @param index XInput slot/index.
     * @return Full instance ID under the software-device enumerator.
     */
    std::wstring expected_instance(std::uint32_t index) {
      return std::wstring(L"SWD\\ROOT\\") + instance_id(index);
    }

    /**
     * @brief Locate a devnode, including a non-present phantom.
     *
     * @param full_instance Full PnP instance ID.
     * @param problem Receives the problem code when found.
     * @return True when the devnode exists.
     */
    bool locate_instance(const std::wstring &full_instance, DWORD *problem) {
      DEVINST device = 0;
      std::wstring mutable_id = full_instance;
      if (CM_Locate_DevNodeW(&device, mutable_id.data(), CM_LOCATE_DEVNODE_PHANTOM) != CR_SUCCESS) {
        return false;
      }
      ULONG status = 0;
      ULONG node_problem = 0;
      if (CM_Get_DevNode_Status(&status, &node_problem, device, 0) != CR_SUCCESS) {
        return false;
      }
      if (problem != nullptr) {
        *problem = node_problem;
      }
      return true;
    }

    /**
     * @brief Case-insensitive wide-character comparison for PnP identifiers.
     */
    bool equal_ascii_wide(wchar_t left, wchar_t right) noexcept {
      return std::towlower(static_cast<wint_t>(left)) ==
             std::towlower(static_cast<wint_t>(right));
    }

    /**
     * @brief Check that a devnode carries the Apollo XUSB hardware ID.
     *
     * The instance ID `SWD\ROOT\APOLLO000x` is a shared namespace. Another
     * product could use the same instance name, so a phantom may only be
     * removed when its hardware ID is the Apollo companion ID.
     *
     * @param set Device information set.
     * @param info Opened devnode.
     * @return True when the multi-sz hardware IDs contain the Apollo ID.
     */
    bool has_apollo_xusb_hardware_id(HDEVINFO set, SP_DEVINFO_DATA &info) {
      DWORD type = 0;
      DWORD required = 0;
      SetupDiGetDeviceRegistryPropertyW(
        set, &info, SPDRP_HARDWAREID, &type, nullptr, 0, &required);
      if (required < sizeof(wchar_t)) {
        return false;
      }

      std::vector<wchar_t> buffer(required / sizeof(wchar_t) + 2, L'\0');
      if (!SetupDiGetDeviceRegistryPropertyW(set,
                                             &info,
                                             SPDRP_HARDWAREID,
                                             &type,
                                             reinterpret_cast<PBYTE>(buffer.data()),
                                             static_cast<DWORD>(buffer.size() * sizeof(wchar_t)),
                                             &required)) {
        return false;
      }

      const std::wstring_view expected(APOLLO_XUSB360_HARDWARE_ID);
      const wchar_t *text = buffer.data();
      const wchar_t *end = text + required / sizeof(wchar_t);
      while (text < end && *text != L'\0') {
        const std::wstring_view value(text);
        if (value.size() == expected.size() &&
            std::equal(value.begin(), value.end(), expected.begin(), equal_ascii_wide)) {
          return true;
        }
        text += value.size() + 1;
      }
      return false;
    }

    /**
     * @brief Remove a non-present Apollo XUSB devnode if one exists.
     *
     * Only a phantom is removed. A present device means another owner is
     * alive (or the previous owner did not release it), so the caller must
     * fail instead of stealing it.
     *
     * @param full_instance Full PnP instance ID.
     * @param removed Receives true when the devnode is gone after the call.
     * @return True when the instance is absent or was removed.
     */
    bool remove_stale_instance(const std::wstring &full_instance, bool *removed) {
      if (removed != nullptr) {
        *removed = false;
      }

      HDEVINFO set = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES);
      if (set == INVALID_HANDLE_VALUE) {
        return false;
      }

      SP_DEVINFO_DATA info {};
      info.cbSize = sizeof(info);
      if (!SetupDiOpenDeviceInfoW(set, full_instance.c_str(), nullptr, 0, &info)) {
        const auto error = GetLastError();
        SetupDiDestroyDeviceInfoList(set);
        return error == ERROR_NO_SUCH_DEVINST || error == ERROR_NOT_FOUND;
      }

      ULONG status = 0;
      ULONG problem = 0;
      if (CM_Get_DevNode_Status(&status, &problem, info.DevInst, 0) != CR_SUCCESS ||
          problem != kPhantomProblem) {
        SetupDiDestroyDeviceInfoList(set);
        return false;
      }
      if (!has_apollo_xusb_hardware_id(set, info)) {
        SetupDiDestroyDeviceInfoList(set);
        return false;
      }

      bool ok = SetupDiCallClassInstaller(DIF_REMOVE, set, &info) != FALSE;
      if (!ok) {
        const auto error = GetLastError();
        ok = error == ERROR_NO_SUCH_DEVINST || error == ERROR_NOT_FOUND;
      }
      SetupDiDestroyDeviceInfoList(set);
      if (removed != nullptr && ok) {
        *removed = true;
      }
      return ok;
    }

    /**
     * @brief Wait until the companion has started its devnode.
     *
     * A successful SwDeviceCreate only means PnP accepted the request. The
     * XUSB interface is usable only after the function driver has started.
     *
     * @param full_instance Full PnP instance ID.
     * @return True when the devnode reports problem code 0 and DN_STARTED.
     */
    bool wait_for_instance_start(const std::wstring &full_instance) {
      const auto deadline = GetTickCount64() + kStartTimeoutMs;
      for (;;) {
        DEVINST device = 0;
        std::wstring mutable_id = full_instance;
        if (CM_Locate_DevNodeW(&device, mutable_id.data(), CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS) {
          ULONG status = 0;
          ULONG problem = 0;
          if (CM_Get_DevNode_Status(&status, &problem, device, 0) == CR_SUCCESS &&
              problem == 0 && (status & DN_STARTED) != 0) {
            return true;
          }
        }
        if (GetTickCount64() >= deadline) {
          return false;
        }
        Sleep(kPollIntervalMs);
      }
    }

    /**
     * @brief Wait until a closed software device leaves the PnP tree.
     *
     * @param full_instance Full PnP instance ID.
     */
    void wait_for_instance_removal(const std::wstring &full_instance) {
      const auto deadline = GetTickCount64() + kRemovalTimeoutMs;
      for (;;) {
        DWORD problem = 0;
        if (!locate_instance(full_instance, &problem) || problem == kPhantomProblem) {
          return;
        }
        if (GetTickCount64() >= deadline) {
          return;
        }
        Sleep(kPollIntervalMs);
      }
    }

    /**
     * @brief Wait until the devnode record itself disappears.
     *
     * DIF_REMOVE can return before the PnP record is gone. A create that races
     * the removal would reconnect to the half-removed instance with its old
     * ContainerID, defeating the slot-0 fix.
     *
     * @param full_instance Full PnP instance ID.
     */
    void wait_for_instance_gone(const std::wstring &full_instance) {
      const auto deadline = GetTickCount64() + kRemovalTimeoutMs;
      DWORD problem = 0;
      while (locate_instance(full_instance, &problem)) {
        if (GetTickCount64() >= deadline) {
          return;
        }
        Sleep(kPollIntervalMs);
      }
    }

    /**
     * @brief Open one PnP instance for property access.
     *
     * @param full_instance Full instance ID.
     * @param set Receives the device information set.
     * @param info Receives the device information element.
     * @return True on success.
     */
    bool open_instance(const std::wstring &full_instance,
                       HDEVINFO *set,
                       SP_DEVINFO_DATA *info) {
      if (set == nullptr || info == nullptr) {
        return false;
      }
      *set = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES);
      if (*set == INVALID_HANDLE_VALUE) {
        return false;
      }
      info->cbSize = sizeof(*info);
      if (!SetupDiOpenDeviceInfoW(*set, full_instance.c_str(), nullptr, 0, info)) {
        SetupDiDestroyDeviceInfoList(*set);
        *set = INVALID_HANDLE_VALUE;
        return false;
      }
      return true;
    }

    /**
     * @brief Read a REG_MULTI_SZ device property as a double-null-terminated
     *        buffer.
     *
     * @param set Device information set.
     * @param info Device information element.
     * @param property Property identifier (for example SPDRP_UPPERFILTERS).
     * @param values Receives the string list.
     * @return True when the property exists and is readable.
     */
    bool read_multi_sz(HDEVINFO set,
                       SP_DEVINFO_DATA &info,
                       DWORD property,
                       std::vector<wchar_t> *values) {
      if (values == nullptr) {
        return false;
      }
      DWORD type = 0;
      DWORD required = 0;
      SetupDiGetDeviceRegistryPropertyW(set, &info, property, &type, nullptr, 0, &required);
      if (required < sizeof(wchar_t)) {
        return false;
      }
      values->assign(required / sizeof(wchar_t) + 2, L'\0');
      if (!SetupDiGetDeviceRegistryPropertyW(
            set,
            &info,
            property,
            &type,
            reinterpret_cast<PBYTE>(values->data()),
            static_cast<DWORD>(values->size() * sizeof(wchar_t)),
            &required)) {
        return false;
      }
      values->resize(required / sizeof(wchar_t));
      while (!values->empty() && values->back() == L'\0') {
        values->pop_back();
      }
      values->push_back(L'\0');
      values->push_back(L'\0');
      return true;
    }

    /**
     * @brief Check whether a multi-string contains one value.
     *
     * @param values Double-null-terminated string list.
     * @param wanted Value to find.
     * @return True when present.
     */
    bool multi_sz_contains(const std::vector<wchar_t> &values, std::wstring_view wanted) {
      const wchar_t *text = values.data();
      const wchar_t *end = text + values.size();
      while (text < end && *text != L'\0') {
        const std::wstring_view value(text);
        if (value == wanted) {
          return true;
        }
        text += value.size() + 1;
      }
      return false;
    }

    /**
     * @brief Check the live XUSB instance for the WGI upper filter.
     *
     * @param full_instance Full PnP instance ID.
     * @return True when `UpperFilters` contains `xinputhid`.
     */
    bool instance_has_wgi_filter(const std::wstring &full_instance) {
      HDEVINFO set = INVALID_HANDLE_VALUE;
      SP_DEVINFO_DATA info {};
      if (!open_instance(full_instance, &set, &info)) {
        return false;
      }
      std::vector<wchar_t> filters;
      const auto present = read_multi_sz(set, info, SPDRP_UPPERFILTERS, &filters) &&
                           multi_sz_contains(filters, APOLLO_XUSB_WGI_FILTER);
      SetupDiDestroyDeviceInfoList(set);
      return present;
    }

    /**
     * @brief Ensure the live XUSB instance has the WGI upper filter.
     *
     * The INF already writes it. This per-instance repair covers an older
     * package, a device created before the package was updated, or a PnP
     * instance whose hardware key lost the value. The filter never attaches to
     * the System-class companion; it is the literal string that WGI's provider
     * gate checks.
     *
     * @param full_instance Full PnP instance ID.
     * @param present Receives whether the filter is present after the call.
     * @return True when the filter is present (already or after writing).
     */
    bool ensure_upper_filter(const std::wstring &full_instance, bool *present) {
      if (present != nullptr) {
        *present = false;
      }
      HDEVINFO set = INVALID_HANDLE_VALUE;
      SP_DEVINFO_DATA info {};
      if (!open_instance(full_instance, &set, &info)) {
        return false;
      }

      std::vector<wchar_t> filters;
      const bool readable = read_multi_sz(set, info, SPDRP_UPPERFILTERS, &filters);
      if (readable && multi_sz_contains(filters, APOLLO_XUSB_WGI_FILTER)) {
        SetupDiDestroyDeviceInfoList(set);
        if (present != nullptr) {
          *present = true;
        }
        return true;
      }

      // Append to the existing list. A missing property starts a new list.
      std::vector<wchar_t> updated;
      if (readable) {
        updated = filters;
        // Remove the double terminator so the new value can be appended.
        while (updated.size() >= 2 && updated[updated.size() - 1] == L'\0' &&
               updated[updated.size() - 2] == L'\0') {
          updated.pop_back();
        }
      }
      const std::wstring_view filter = APOLLO_XUSB_WGI_FILTER;
      updated.insert(updated.end(), filter.begin(), filter.end());
      updated.push_back(L'\0');
      updated.push_back(L'\0');

      const auto bytes = static_cast<DWORD>(updated.size() * sizeof(wchar_t));
      const bool written = SetupDiSetDeviceRegistryPropertyW(
        set,
        &info,
        SPDRP_UPPERFILTERS,
        reinterpret_cast<const BYTE *>(updated.data()),
        bytes) != FALSE;
      SetupDiDestroyDeviceInfoList(set);
      if (present != nullptr && written) {
        *present = true;
      }
      return written;
    }

    /**
     * @brief Change one devnode state through DIF_PROPERTYCHANGE.
     *
     * @param full_instance Full PnP instance ID.
     * @param state DICS_ENABLE, DICS_DISABLE or DICS_PROPCHANGE.
     * @return True when the class installer accepted the change.
     */
    bool set_instance_state(const std::wstring &full_instance, DWORD state) {
      HDEVINFO set = INVALID_HANDLE_VALUE;
      SP_DEVINFO_DATA info {};
      if (!open_instance(full_instance, &set, &info)) {
        return false;
      }

      SP_PROPCHANGE_PARAMS params {};
      params.ClassInstallHeader.cbSize = sizeof(SP_CLASSINSTALL_HEADER);
      params.ClassInstallHeader.InstallFunction = DIF_PROPERTYCHANGE;
      params.StateChange = state;
      params.Scope = DICS_FLAG_GLOBAL;
      params.HwProfile = 0;

      const bool ok =
        SetupDiSetClassInstallParamsW(set,
                                      &info,
                                      &params.ClassInstallHeader,
                                      sizeof(params)) != FALSE &&
        SetupDiCallClassInstaller(DIF_PROPERTYCHANGE, set, &info) != FALSE;
      SetupDiDestroyDeviceInfoList(set);
      return ok;
    }

    /**
     * @brief Wait until a devnode stops being started.
     *
     * @param full_instance Full PnP instance ID.
     * @param timeout_ms Maximum wait.
     * @return True when the node is no longer started.
     */
    bool wait_for_instance_stop(const std::wstring &full_instance, DWORD timeout_ms) {
      const auto deadline = GetTickCount64() + timeout_ms;
      for (;;) {
        DEVINST device = 0;
        std::wstring mutable_id = full_instance;
        if (CM_Locate_DevNodeW(&device, mutable_id.data(), CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS) {
          ULONG status = 0;
          ULONG problem = 0;
          if (CM_Get_DevNode_Status(&status, &problem, device, 0) == CR_SUCCESS &&
              (status & DN_STARTED) == 0) {
            return true;
          }
        }
        if (GetTickCount64() >= deadline) {
          return false;
        }
        Sleep(kPollIntervalMs);
      }
    }

    /**
     * @brief Restart one XUSB devnode to force a WGI re-arrival.
     *
     * WGI only evaluates the `xinputhid` gate when a device (re)arrives.
     * A disable/enable cycle is the deterministic form; DIF_PROPERTYCHANGE is
     * the fallback for nodes that cannot be disabled.
     *
     * @param full_instance Full PnP instance ID.
     * @return True when the class installer accepted the restart sequence.
     */
    bool restart_instance(const std::wstring &full_instance) {
      if (set_instance_state(full_instance, DICS_DISABLE)) {
        (void)wait_for_instance_stop(full_instance, 2000);
        if (set_instance_state(full_instance, DICS_ENABLE)) {
          return true;
        }
      }

      // Some root-enumerated devices reject DICS_DISABLE but accept a
      // property-change restart.
      if (set_instance_state(full_instance, DICS_PROPCHANGE)) {
        Sleep(150);
        return true;
      }
      return false;
    }

    /**
     * @brief Create or open the shared section.
     *
     * @param index XInput slot.
     * @param mapping Receives the mapping handle.
     * @param view Receives the mapped view.
     * @param error Error destination.
     * @return True on success.
     */
    bool open_section(std::uint32_t index, HANDLE *mapping, APOLLO_XUSB360_SHARED **view, Error *error) {
      const auto name = section_name(index);

      PSECURITY_DESCRIPTOR descriptor = nullptr;
      SECURITY_ATTRIBUTES attributes {};
      attributes.nLength = sizeof(attributes);
      attributes.bInheritHandle = FALSE;
      if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
            kSectionSddl, SDDL_REVISION_1, &descriptor, nullptr)) {
        attributes.lpSecurityDescriptor = descriptor;
      }

      HANDLE handle = CreateFileMappingW(INVALID_HANDLE_VALUE,
                                         &attributes,
                                         PAGE_READWRITE,
                                         0,
                                         sizeof(APOLLO_XUSB360_SHARED),
                                         name.c_str());
      const auto create_error = GetLastError();
      if (descriptor != nullptr) {
        LocalFree(descriptor);
      }

      if (handle == nullptr && create_error == ERROR_ACCESS_DENIED) {
        // A section created by another process may have a different DACL.
        handle = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name.c_str());
      }
      if (handle == nullptr) {
        set_error(error, create_error == ERROR_ACCESS_DENIED ? Error::elevation_required : Error::io_error);
        return false;
      }

      auto *mapped = static_cast<APOLLO_XUSB360_SHARED *>(
        MapViewOfFile(handle, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(APOLLO_XUSB360_SHARED)));
      if (mapped == nullptr) {
        CloseHandle(handle);
        set_error(error, Error::io_error);
        return false;
      }

      // Initialization is deferred until the caller owns the section. This
      // avoids publishing a half-initialized state before the owner token and
      // the full seqlock reset are in place.
      *mapping = handle;
      *view = mapped;
      set_error(error, Error::none);
      return true;
    }

  }  // namespace

  std::uint16_t xusb360_buttons(std::uint32_t buttons) noexcept {
    std::uint16_t result = 0;
    if ((buttons & static_cast<std::uint32_t>(Button::a)) != 0) result |= APOLLO_XUSB_BUTTON_A;
    if ((buttons & static_cast<std::uint32_t>(Button::b)) != 0) result |= APOLLO_XUSB_BUTTON_B;
    if ((buttons & static_cast<std::uint32_t>(Button::x)) != 0) result |= APOLLO_XUSB_BUTTON_X;
    if ((buttons & static_cast<std::uint32_t>(Button::y)) != 0) result |= APOLLO_XUSB_BUTTON_Y;
    if ((buttons & static_cast<std::uint32_t>(Button::left_shoulder)) != 0) result |= APOLLO_XUSB_BUTTON_LEFT_SHOULDER;
    if ((buttons & static_cast<std::uint32_t>(Button::right_shoulder)) != 0) result |= APOLLO_XUSB_BUTTON_RIGHT_SHOULDER;
    if ((buttons & static_cast<std::uint32_t>(Button::back)) != 0) result |= APOLLO_XUSB_BUTTON_BACK;
    if ((buttons & static_cast<std::uint32_t>(Button::start)) != 0) result |= APOLLO_XUSB_BUTTON_START;
    if ((buttons & static_cast<std::uint32_t>(Button::left_stick)) != 0) result |= APOLLO_XUSB_BUTTON_LEFT_THUMB;
    if ((buttons & static_cast<std::uint32_t>(Button::right_stick)) != 0) result |= APOLLO_XUSB_BUTTON_RIGHT_THUMB;
    if ((buttons & static_cast<std::uint32_t>(Button::dpad_up)) != 0) result |= APOLLO_XUSB_BUTTON_DPAD_UP;
    if ((buttons & static_cast<std::uint32_t>(Button::dpad_down)) != 0) result |= APOLLO_XUSB_BUTTON_DPAD_DOWN;
    if ((buttons & static_cast<std::uint32_t>(Button::dpad_left)) != 0) result |= APOLLO_XUSB_BUTTON_DPAD_LEFT;
    if ((buttons & static_cast<std::uint32_t>(Button::dpad_right)) != 0) result |= APOLLO_XUSB_BUTTON_DPAD_RIGHT;
    return result;
  }

  void xusb360_write_state(const GamepadState &state, APOLLO_XUSB360_INPUT &input) noexcept {
    std::uint16_t buttons = xusb360_buttons(state.buttons);
    if (state.hat <= 7) {
      switch (state.hat) {
        case 0: buttons |= APOLLO_XUSB_BUTTON_DPAD_UP; break;
        case 1: buttons |= APOLLO_XUSB_BUTTON_DPAD_UP | APOLLO_XUSB_BUTTON_DPAD_RIGHT; break;
        case 2: buttons |= APOLLO_XUSB_BUTTON_DPAD_RIGHT; break;
        case 3: buttons |= APOLLO_XUSB_BUTTON_DPAD_DOWN | APOLLO_XUSB_BUTTON_DPAD_RIGHT; break;
        case 4: buttons |= APOLLO_XUSB_BUTTON_DPAD_DOWN; break;
        case 5: buttons |= APOLLO_XUSB_BUTTON_DPAD_DOWN | APOLLO_XUSB_BUTTON_DPAD_LEFT; break;
        case 6: buttons |= APOLLO_XUSB_BUTTON_DPAD_LEFT; break;
        case 7: buttons |= APOLLO_XUSB_BUTTON_DPAD_UP | APOLLO_XUSB_BUTTON_DPAD_LEFT; break;
        default: break;
      }
    }

    input.buttons = buttons;
    input.left_trigger = state.left_trigger;
    input.right_trigger = state.right_trigger;
    input.thumb_lx = state.left_x;
    // Apollo/DirectInput use positive-down; XInput uses positive-up.
    input.thumb_ly = static_cast<std::int16_t>(
      std::clamp<std::int32_t>(-static_cast<std::int32_t>(state.left_y), -32768, 32767));
    input.thumb_rx = state.right_x;
    input.thumb_ry = static_cast<std::int16_t>(
      std::clamp<std::int32_t>(-static_cast<std::int32_t>(state.right_y), -32768, 32767));
  }

  void xusb360_reset_shared(APOLLO_XUSB360_SHARED &shared,
                            std::uint32_t identity) noexcept {
    // The owner token makes this write exclusive. Zeroing the complete block
    // also clears a stale odd seqlock from a crashed previous owner, which
    // would otherwise make every subsequent report unreadable.
    std::memset(&shared, 0, sizeof(shared));
    shared.input.identity = identity;
    shared.input.connected = 1;
    shared.input.packet_number = 0;
  }

  bool xusb360_pad_state_equal(const APOLLO_XUSB360_INPUT &left,
                               const APOLLO_XUSB360_INPUT &right) noexcept {
    return left.connected == right.connected &&
           left.buttons == right.buttons &&
           left.left_trigger == right.left_trigger &&
           left.right_trigger == right.right_trigger &&
           left.thumb_lx == right.thumb_lx &&
           left.thumb_ly == right.thumb_ly &&
           left.thumb_rx == right.thumb_rx &&
           left.thumb_ry == right.thumb_ry;
  }

  GUID xusb360_container_id(std::uint32_t index) noexcept {
    // A non-null container keeps xinput1_4 from treating the pad as a
    // root-enumerated device and skipping slot 0 on current builds.
    GUID container = {
      0x9E5A7C31, 0x4B2D, 0x4E8F,
      {0xA1, 0x50, 0x4F, 0x4C, 0x4C, 0x4F, 0x00, 0x00},
    };
    container.Data4[6] = static_cast<unsigned char>((index >> 8) & 0xFFU);
    container.Data4[7] = static_cast<unsigned char>(index & 0xFFU);
    return container;
  }

  std::uint32_t xusb360_identity_for_profile(Profile profile) noexcept {
    switch (profile) {
      case Profile::xbox_one:
        return APOLLO_XUSB_IDENTITY(0x045E, 0x02E0);
      case Profile::xbox_series:
        return APOLLO_XUSB_IDENTITY(0x045E, 0x0B12);
      case Profile::xbox_elite:
        return APOLLO_XUSB_IDENTITY(0x045E, 0x0B00);
      case Profile::xbox_360:
      case Profile::generic:
      case Profile::dualshock4:
      case Profile::dualsense:
      case Profile::dualsense_edge:
      case Profile::switch_pro:
      case Profile::steam_controller:
      case Profile::steam_deck:
        return APOLLO_XUSB_IDENTITY(0x045E, 0x028E);
    }
    return APOLLO_XUSB_IDENTITY(0x045E, 0x028E);
  }

  std::optional<Feedback> xusb360_feedback(const APOLLO_XUSB360_OUTPUT &output) noexcept {
    if ((output.flags & 0x03U) == 0) {
      return std::nullopt;
    }

    Feedback feedback;
    if ((output.flags & 0x02U) != 0) {
      feedback.rumble = true;
      feedback.low_frequency_rumble =
        static_cast<std::uint8_t>(std::min<std::uint16_t>(output.left_motor, 255));
      feedback.high_frequency_rumble =
        static_cast<std::uint8_t>(std::min<std::uint16_t>(output.right_motor, 255));
    }
    if ((output.flags & 0x01U) != 0) {
      feedback.player_leds = output.led;
      feedback.player_leds_valid = true;
    }
    return feedback;
  }

  struct Xusb360Pad::Impl {
    HANDLE owner_token {};
    HANDLE mapping {};
    APOLLO_XUSB360_SHARED *view {};
    HSWDEVICE_COMPAT device {};
    std::uint32_t index {};
    std::uint32_t packet {};
    std::uint32_t last_output {};
    bool created {};
    bool upper_filter_present {};
    bool wgi_restart_attempted {};
    bool wgi_restart_succeeded {};
  };

  Xusb360Pad::Xusb360Pad() noexcept = default;

  Xusb360Pad::~Xusb360Pad() {
    close();
  }

  Xusb360Pad::Xusb360Pad(Xusb360Pad &&other) noexcept : impl_(std::move(other.impl_)) {}

  Xusb360Pad &Xusb360Pad::operator=(Xusb360Pad &&other) noexcept {
    if (this != &other) {
      close();
      impl_ = std::move(other.impl_);
    }
    return *this;
  }

  std::optional<Xusb360Pad> Xusb360Pad::create(std::uint32_t index,
                                               Error *error,
                                               std::uint32_t identity,
                                               const GUID *container_override,
                                               bool restart_for_wgi) {
    if (index >= APOLLO_XUSB360_MAX_PADS) {
      set_error(error, Error::invalid_argument);
      return std::nullopt;
    }

    auto impl = std::make_unique<Impl>();
    impl->index = index;

    // Only one process may own an XInput slot. Without this token two clients
    // can write the same shared section, and closing one marks the other's pad
    // disconnected. The mutex is automatically released if the owner crashes.
    const auto owner_name = owner_token_name(index);
    SetLastError(ERROR_SUCCESS);
    impl->owner_token = CreateMutexW(nullptr, FALSE, owner_name.c_str());
    if (impl->owner_token == nullptr) {
      const auto code = GetLastError();
      set_error(error, code == ERROR_ACCESS_DENIED ? Error::elevation_required : Error::io_error);
      return std::nullopt;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
      CloseHandle(impl->owner_token);
      impl->owner_token = nullptr;
      set_error(error, Error::slot_in_use);
      return std::nullopt;
    }

    if (!open_section(index, &impl->mapping, &impl->view, error)) {
      CloseHandle(impl->owner_token);
      impl->owner_token = nullptr;
      return std::nullopt;
    }
    xusb360_reset_shared(*impl->view, identity);
    impl->last_output = 0;

    const auto &api = swdevice_api();
    if (api.create == nullptr || api.close == nullptr) {
      impl->view->input.connected = 0;
      UnmapViewOfFile(impl->view);
      CloseHandle(impl->mapping);
      CloseHandle(impl->owner_token);
      impl->owner_token = nullptr;
      set_error(error, Error::not_supported);
      return std::nullopt;
    }

    const auto cleanup_failure = [&impl] {
      if (impl->view != nullptr) {
        impl->view->input.connected = 0;
        UnmapViewOfFile(impl->view);
        impl->view = nullptr;
      }
      if (impl->mapping != nullptr) {
        CloseHandle(impl->mapping);
        impl->mapping = nullptr;
      }
      if (impl->owner_token != nullptr) {
        CloseHandle(impl->owner_token);
        impl->owner_token = nullptr;
      }
    };

    // The fixed instance ID keeps the XInput slot and the shared-section
    // mapping stable across sessions. A previous life can leave the devnode
    // non-present (Code 45); remove only that phantom before reconnecting.
    const auto instance = instance_id(index);
    const auto expected = expected_instance(index);
    bool removed_stale = false;
    if (remove_stale_instance(expected, &removed_stale) && removed_stale) {
      wait_for_instance_gone(expected);
    }

    // Create the software device after the section exists, so the companion
    // can map it as soon as it starts. The explicit ContainerID is required:
    // with the null sentinel xinput1_4 skips slot 0 for this device on current
    // Windows builds. DriverRequired makes a missing companion fail visibly.
    const auto container = container_override != nullptr
      ? *container_override
      : xusb360_container_id(index);
    const wchar_t hardware_ids[] = APOLLO_XUSB360_HARDWARE_ID L"\0";
    SW_DEVICE_CREATE_INFO_COMPAT info {};
    info.cbSize = sizeof(info);
    info.pszInstanceId = instance.c_str();
    info.pszzHardwareIds = hardware_ids;
    info.pContainerId = &container;
    info.CapabilityFlags = 0x1U | 0x2U | 0x8U;  // Removable | SilentInstall | DriverRequired
    info.pszDeviceDescription = L"Apollo Virtual Xbox Controller";

    HSWDEVICE_COMPAT device = nullptr;
    HRESULT result = E_FAIL;
    for (int attempt = 0; attempt < 2; ++attempt) {
      device = nullptr;
      result = api.create(L"ROOT",
                          L"HTREE\\ROOT\\0",
                          &info,
                          0,
                          nullptr,
                          create_callback,
                          nullptr,
                          &device);
      if (SUCCEEDED(result)) {
        break;
      }

      const auto code = HRESULT_CODE(result);
      if (device != nullptr) {
        api.close(device);
        device = nullptr;
      }
      if (attempt == 0 && (code == ERROR_OBJECT_ALREADY_EXISTS || code == ERROR_ALREADY_EXISTS)) {
        bool removed = false;
        if (remove_stale_instance(expected, &removed) && removed) {
          wait_for_instance_gone(expected);
        }
        continue;
      }

      cleanup_failure();
      set_error(error,
                code == ERROR_ACCESS_DENIED ? Error::elevation_required
                : (code == ERROR_FILE_NOT_FOUND ? Error::not_supported
                : ((code == ERROR_OBJECT_ALREADY_EXISTS || code == ERROR_ALREADY_EXISTS)
                     ? Error::slot_in_use
                     : Error::io_error)));
      return std::nullopt;
    }

    if (FAILED(result) || device == nullptr) {
      cleanup_failure();
      set_error(error, Error::device_not_ready);
      return std::nullopt;
    }

    // SwDeviceCreate returning S_OK only means PnP accepted the request. Wait
    // for the companion to start before reporting success to the host.
    if (!wait_for_instance_start(expected)) {
      api.close(device);
      wait_for_instance_removal(expected);
      cleanup_failure();
      set_error(error, Error::device_not_ready);
      return std::nullopt;
    }

    // Windows.Gaming.Input only evaluates the `xinputhid` gate on a device
    // arrival. A first arrival is ignored even when the INF already wrote the
    // filter, so the reliable path is one transparent disable/enable cycle
    // after the companion exists. The INF value is repaired per instance when
    // an older package or a PnP reset lost it.
    impl->upper_filter_present = instance_has_wgi_filter(expected);
    if (restart_for_wgi) {
      impl->wgi_restart_attempted = true;

      bool filter_present = false;
      if (ensure_upper_filter(expected, &filter_present)) {
        impl->upper_filter_present = filter_present;
      }

      const bool restarted = restart_instance(expected);
      if (restarted) {
        impl->wgi_restart_succeeded = wait_for_instance_start(expected);
      }

      if (!impl->wgi_restart_succeeded) {
        // A failed disable or a rejected property change can leave the node
        // disabled. Re-enable it and verify that XInput still works; WGI
        // eligibility stays false but the pad is not sacrificed.
        (void)set_instance_state(expected, DICS_ENABLE);
        if (!wait_for_instance_start(expected)) {
          api.close(device);
          wait_for_instance_removal(expected);
          cleanup_failure();
          set_error(error, Error::device_not_ready);
          return std::nullopt;
        }
      }

      impl->upper_filter_present = instance_has_wgi_filter(expected);
    }

    impl->device = device;
    impl->created = true;
    impl->view->input.connected = 1;
    impl->view->input.packet_number = 0;
    set_error(error, Error::none);
    Xusb360Pad pad;
    pad.impl_ = std::move(impl);
    return pad;
  }

  bool Xusb360Pad::is_open() const noexcept {
    return impl_ != nullptr && impl_->view != nullptr;
  }

  std::uint32_t Xusb360Pad::index() const noexcept {
    return impl_ != nullptr ? impl_->index : 0;
  }

  bool Xusb360Pad::wgi_restart_succeeded() const noexcept {
    return impl_ != nullptr && impl_->wgi_restart_succeeded;
  }

  bool Xusb360Pad::upper_filter_present() const noexcept {
    return impl_ != nullptr && impl_->upper_filter_present;
  }

  bool Xusb360Pad::submit(const GamepadState &state, Error *error) {
    if (!is_open()) {
      set_error(error, Error::driver_unavailable);
      return false;
    }

    APOLLO_XUSB360_INPUT next = impl_->view->input;
    next.connected = 1;
    xusb360_write_state(state, next);

    // A physical xusb22 pad advances the packet number only when the state
    // changes. Keeping that contract avoids waking XInput/WGI consumers at
    // the full report rate while the controller is idle.
    const bool changed =
      impl_->view->input.connected == 0 ||
      !xusb360_pad_state_equal(next, impl_->view->input);
    if (changed) {
      impl_->packet = impl_->view->input.packet_number + 1;
    } else {
      impl_->packet = impl_->view->input.packet_number;
    }
    next.packet_number = impl_->packet;

    InterlockedIncrement(reinterpret_cast<volatile LONG *>(&impl_->view->input.input_sequence));
    MemoryBarrier();
    impl_->view->input.connected = next.connected;
    impl_->view->input.packet_number = next.packet_number;
    impl_->view->input.buttons = next.buttons;
    impl_->view->input.left_trigger = next.left_trigger;
    impl_->view->input.right_trigger = next.right_trigger;
    impl_->view->input.thumb_lx = next.thumb_lx;
    impl_->view->input.thumb_ly = next.thumb_ly;
    impl_->view->input.thumb_rx = next.thumb_rx;
    impl_->view->input.thumb_ry = next.thumb_ry;
    MemoryBarrier();
    InterlockedIncrement(reinterpret_cast<volatile LONG *>(&impl_->view->input.input_sequence));

    set_error(error, Error::none);
    return true;
  }

  std::optional<Feedback> Xusb360Pad::read_feedback(Error *error) {
    if (!is_open()) {
      set_error(error, Error::driver_unavailable);
      return std::nullopt;
    }

    APOLLO_XUSB360_OUTPUT output {};
    for (int attempt = 0; attempt < 4; ++attempt) {
      const auto first = impl_->view->output.output_sequence;
      if ((first & 1U) != 0) {
        continue;
      }
      MemoryBarrier();
      output = impl_->view->output;
      MemoryBarrier();
      const auto second = impl_->view->output.output_sequence;
      if (first == second) {
        if (second == impl_->last_output || second == 0) {
          set_error(error, Error::none);
          return std::nullopt;
        }
        impl_->last_output = second;
        set_error(error, Error::none);
        return xusb360_feedback(output);
      }
    }

    set_error(error, Error::none);
    return std::nullopt;
  }

  void Xusb360Pad::close() noexcept {
    if (impl_ == nullptr) {
      return;
    }

    const auto instance = expected_instance(impl_->index);
    if (impl_->view != nullptr) {
      impl_->view->input.connected = 0;
    }

    // Close the software device first. SwDeviceClose is asynchronous, so wait
    // until PnP has removed the devnode before another owner can reuse the
    // fixed instance ID. The owner token stays held during the wait.
    if (impl_->device != nullptr) {
      if (const auto &api = swdevice_api(); api.close != nullptr) {
        api.close(impl_->device);
      }
      impl_->device = nullptr;
      impl_->created = false;
      wait_for_instance_removal(instance);

      // A late phantom would make the next create reconnect to a device whose
      // driver is no longer running. Remove only the non-present node.
      bool removed = false;
      if (remove_stale_instance(instance, &removed) && removed) {
        wait_for_instance_gone(instance);
      }
    }

    if (impl_->view != nullptr) {
      UnmapViewOfFile(impl_->view);
      impl_->view = nullptr;
    }
    if (impl_->mapping != nullptr) {
      CloseHandle(impl_->mapping);
      impl_->mapping = nullptr;
    }
    if (impl_->owner_token != nullptr) {
      // Release only after the device and the section are gone, so a new owner
      // cannot observe a stale write from the outgoing process. Closing the
      // handle destroys the named token; no ReleaseMutex is needed because the
      // mutex is used only as a cross-process existence lock.
      CloseHandle(impl_->owner_token);
      impl_->owner_token = nullptr;
    }
    impl_.reset();
  }

}  // namespace apollo::hid

#endif
