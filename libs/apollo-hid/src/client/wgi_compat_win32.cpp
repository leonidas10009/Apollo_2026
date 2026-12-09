/**
 * @file src/client/wgi_compat_win32.cpp
 * @brief Scoped WGI/GameInput mapping shim for virtual DualSense controllers.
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

  #include <apollo/hid/wgi_compat.hpp>

  #include <windows.h>
  #include <cfgmgr32.h>
  #include <hidsdi.h>
  #include <hidpi.h>
  #include <setupapi.h>

  #include <array>
  #include <cwchar>
  #include <map>
  #include <mutex>
  #include <string>
  #include <vector>

namespace apollo::hid {
  namespace {

    constexpr GUID kHidInterfaceGuid = {
      0x4D1E55B2, 0xF16F, 0x11CF, {0x88, 0xCB, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30}
    };

    constexpr wchar_t kDs5Key[] =
      L"SYSTEM\\CurrentControlSet\\Control\\GameInput\\Devices\\054C0CE600010005";
    constexpr wchar_t kEdgeKey[] =
      L"SYSTEM\\CurrentControlSet\\Control\\GameInput\\Devices\\054C0DF200010005";

    constexpr wchar_t kMarkerName[] = L"ApolloWgiCompat";

    // Windows' own DualSense UINavigation table. Keeping it preserves the
    // navigation hints while the neutral HapticFeedback value avoids the DS5
    // haptics provider that a VHF device cannot satisfy.
    constexpr std::array<std::uint8_t, 59> kDualSenseUiNavigation {
      0x02, 0x0A, 0x09, 0x0A, 0x08, 0x0A, 0x01, 0x0A, 0x02, 0x0B, 0x00, 0x4B,
      0x00, 0x6B, 0x00, 0x2B, 0x00, 0xA9, 0xD0, 0x01, 0xA9, 0x50, 0x01, 0xA9,
      0xD0, 0x00, 0xA9, 0x50, 0x00, 0x0A, 0x00, 0x0A, 0x03, 0x0A, 0x0A, 0x0A,
      0x0B, 0xA9, 0x50, 0x03, 0xA9, 0x50, 0x04, 0x0A, 0x04, 0x0A, 0x05, 0xA9,
      0xD0, 0x05, 0xA9, 0x50, 0x05, 0xA9, 0xD0, 0x02, 0xA9, 0x50, 0x02,
    };

    struct ShimProfile {
      Profile profile {};
      const wchar_t *key {};
      std::uint16_t vendor_id {};
      std::uint16_t product_id {};
      const wchar_t *description {};
    };

    const ShimProfile *shim_profile(Profile profile) {
      static const ShimProfile dualsense {
        Profile::dualsense, kDs5Key, 0x054C, 0x0CE6, L"Apollo Virtual DualSense",
      };
      static const ShimProfile edge {
        Profile::dualsense_edge, kEdgeKey, 0x054C, 0x0DF2, L"Apollo Virtual DualSense Edge",
      };
      if (profile == Profile::dualsense) {
        return &dualsense;
      }
      if (profile == Profile::dualsense_edge) {
        return &edge;
      }
      return nullptr;
    }

    bool is_apollo_vhf_child(DEVINST device) {
      DEVINST current = device;
      for (int depth = 0; depth < 4; ++depth) {
        DEVINST parent = 0;
        if (CM_Get_Parent(&parent, current, 0) != CR_SUCCESS) {
          return false;
        }
        wchar_t id[512] = {};
        if (CM_Get_Device_IDW(parent, id, ARRAYSIZE(id), 0) != CR_SUCCESS) {
          return false;
        }
        if (std::wcsstr(id, L"APOLLO-HID-") != nullptr) {
          return true;
        }
        current = parent;
      }
      return false;
    }

    bool physical_controller_present(const ShimProfile &shim) {
      HDEVINFO set = SetupDiGetClassDevsW(&kHidInterfaceGuid,
                                          nullptr,
                                          nullptr,
                                          DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
      if (set == INVALID_HANDLE_VALUE) {
        return false;
      }

      bool found = false;
      for (DWORD index = 0; !found; ++index) {
        SP_DEVICE_INTERFACE_DATA interface_data {};
        interface_data.cbSize = sizeof(interface_data);
        if (!SetupDiEnumDeviceInterfaces(set,
                                         nullptr,
                                         &kHidInterfaceGuid,
                                         index,
                                         &interface_data)) {
          break;
        }

        DWORD required = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &interface_data, nullptr, 0, &required, nullptr);
        if (required == 0) {
          continue;
        }
        std::vector<BYTE> buffer(required);
        auto *detail = reinterpret_cast<PSP_DEVICE_INTERFACE_DETAIL_DATA_W>(buffer.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        SP_DEVINFO_DATA info {};
        info.cbSize = sizeof(info);
        if (!SetupDiGetDeviceInterfaceDetailW(set,
                                              &interface_data,
                                              detail,
                                              required,
                                              &required,
                                              &info)) {
          continue;
        }

        HANDLE handle = CreateFileW(detail->DevicePath,
                                    GENERIC_READ,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    nullptr,
                                    OPEN_EXISTING,
                                    0,
                                    nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
          continue;
        }
        HIDD_ATTRIBUTES attributes {};
        attributes.Size = sizeof(attributes);
        const bool matches = HidD_GetAttributes(handle, &attributes) &&
                             attributes.VendorID == shim.vendor_id &&
                             attributes.ProductID == shim.product_id;
        CloseHandle(handle);
        if (matches && !is_apollo_vhf_child(info.DevInst)) {
          found = true;
        }
      }

      SetupDiDestroyDeviceInfoList(set);
      return found;
    }

    enum class MarkerState {
      absent,
      ours,
      foreign,
    };

    MarkerState read_marker(const wchar_t *key_path) {
      HKEY key = nullptr;
      if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, key_path, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return MarkerState::absent;
      }
      DWORD type = 0;
      DWORD value = 0;
      DWORD size = sizeof(value);
      const auto result = RegQueryValueExW(key,
                                           kMarkerName,
                                           nullptr,
                                           &type,
                                           reinterpret_cast<LPBYTE>(&value),
                                           &size);
      RegCloseKey(key);
      if (result == ERROR_FILE_NOT_FOUND) {
        return MarkerState::foreign;
      }
      if (result != ERROR_SUCCESS || type != REG_DWORD || value != 1) {
        return MarkerState::foreign;
      }
      return MarkerState::ours;
    }

    WgiCompatReason write_mapping(const ShimProfile &shim) {
      HKEY key = nullptr;
      DWORD disposition = 0;
      const auto open = RegCreateKeyExW(HKEY_LOCAL_MACHINE,
                                        shim.key,
                                        0,
                                        nullptr,
                                        REG_OPTION_NON_VOLATILE,
                                        KEY_READ | KEY_WRITE,
                                        nullptr,
                                        &key,
                                        &disposition);
      if (open == ERROR_ACCESS_DENIED) {
        return WgiCompatReason::elevation_required;
      }
      if (open != ERROR_SUCCESS) {
        return WgiCompatReason::io_error;
      }

      if (disposition == REG_OPENED_EXISTING_KEY && read_marker(shim.key) == MarkerState::foreign) {
        RegCloseKey(key);
        return WgiCompatReason::conflict;
      }

      const auto set_string = [key](const wchar_t *name, const wchar_t *value) {
        return RegSetValueExW(key,
                              name,
                              0,
                              REG_SZ,
                              reinterpret_cast<const BYTE *>(value),
                              static_cast<DWORD>((std::wcslen(value) + 1) * sizeof(wchar_t))) ==
               ERROR_SUCCESS;
      };
      const auto set_dword = [key](const wchar_t *name, DWORD value) {
        return RegSetValueExW(key,
                              name,
                              0,
                              REG_DWORD,
                              reinterpret_cast<const BYTE *>(&value),
                              sizeof(value)) == ERROR_SUCCESS;
      };

      bool ok = set_string(L"Description", shim.description);
      ok = set_string(L"HapticFeedback", L"DS4Alt") && ok;
      ok = RegSetValueExW(key,
                          L"UINavigation",
                          0,
                          REG_BINARY,
                          kDualSenseUiNavigation.data(),
                          static_cast<DWORD>(kDualSenseUiNavigation.size())) == ERROR_SUCCESS &&
           ok;
      ok = set_dword(kMarkerName, 1) && ok;
      RegCloseKey(key);
      return ok ? WgiCompatReason::none : WgiCompatReason::io_error;
    }

    void remove_mapping(const wchar_t *key_path) {
      if (read_marker(key_path) != MarkerState::ours) {
        return;
      }
      RegDeleteKeyW(HKEY_LOCAL_MACHINE, key_path);
    }

    std::mutex g_shim_mutex;
    std::map<Profile, unsigned> g_shim_refcounts;
    std::map<Profile, HANDLE> g_shim_mutexes;
    std::map<Profile, bool> g_shim_owns_key;

    std::wstring shim_mutex_name(const ShimProfile &shim) {
      return std::wstring {L"Global\\ApolloWgiCompat"} +
             (shim.product_id == 0x0DF2 ? L"0DF2" : L"0CE6");
    }

  }  // namespace

  struct WgiCompatSession::Impl {
    Profile profile {};
    bool active {};
  };

  namespace {
    void release_session(Profile profile, bool active) noexcept {
      if (!active) {
        return;
      }
      std::lock_guard lock(g_shim_mutex);
      const auto iter = g_shim_refcounts.find(profile);
      if (iter == g_shim_refcounts.end()) {
        return;
      }
      if (--iter->second == 0) {
        if (const auto *shim = shim_profile(profile); shim != nullptr) {
          if (g_shim_owns_key[profile]) {
            remove_mapping(shim->key);
          }
          if (const auto mutex = g_shim_mutexes[profile]; mutex != nullptr) {
            CloseHandle(mutex);
          }
        }
        g_shim_refcounts.erase(iter);
        g_shim_owns_key.erase(profile);
        g_shim_mutexes.erase(profile);
      }
    }
  }  // namespace

  WgiCompatSession::WgiCompatSession() noexcept = default;

  WgiCompatSession::~WgiCompatSession() {
    if (impl_ != nullptr) {
      release_session(impl_->profile, impl_->active);
    }
  }

  WgiCompatSession::WgiCompatSession(WgiCompatSession &&other) noexcept
    : impl_(std::move(other.impl_)) {}

  WgiCompatSession &WgiCompatSession::operator=(WgiCompatSession &&other) noexcept {
    if (this != &other) {
      if (impl_ != nullptr) {
        release_session(impl_->profile, impl_->active);
      }
      impl_ = std::move(other.impl_);
    }
    return *this;
  }

  WgiCompatSession WgiCompatSession::enable(Profile profile, WgiCompatReason *reason) {
    if (reason != nullptr) {
      *reason = WgiCompatReason::none;
    }
    WgiCompatSession session;
    const auto *shim = shim_profile(profile);
    if (shim == nullptr) {
      if (reason != nullptr) {
        *reason = WgiCompatReason::unsupported_profile;
      }
      return session;
    }
    if (physical_controller_present(*shim)) {
      if (reason != nullptr) {
        *reason = WgiCompatReason::physical_controller_present;
      }
      return session;
    }

    std::lock_guard lock(g_shim_mutex);
    auto &refcount = g_shim_refcounts[profile];
    if (refcount == 0) {
      const auto mutex_name = shim_mutex_name(*shim);
      HANDLE owner_mutex = CreateMutexW(nullptr, FALSE, mutex_name.c_str());
      const auto create_error = GetLastError();
      if (owner_mutex == nullptr) {
        g_shim_refcounts.erase(profile);
        if (reason != nullptr) {
          *reason = create_error == ERROR_ACCESS_DENIED
            ? WgiCompatReason::elevation_required
            : WgiCompatReason::io_error;
        }
        return session;
      }

      if (create_error == ERROR_ALREADY_EXISTS) {
        // Another process already owns the mapping; participate without
        // deleting it on close.
        CloseHandle(owner_mutex);
        g_shim_owns_key[profile] = false;
        g_shim_mutexes[profile] = nullptr;
      } else {
        const auto result = write_mapping(*shim);
        if (result != WgiCompatReason::none) {
          CloseHandle(owner_mutex);
          g_shim_refcounts.erase(profile);
          if (reason != nullptr) {
            *reason = result;
          }
          return session;
        }
        g_shim_owns_key[profile] = true;
        g_shim_mutexes[profile] = owner_mutex;
      }
    }
    ++refcount;

    auto impl = std::make_unique<Impl>();
    impl->profile = profile;
    impl->active = true;
    session.impl_ = std::move(impl);
    return session;
  }

  bool WgiCompatSession::active() const noexcept {
    return impl_ != nullptr && impl_->active;
  }

  unsigned WgiCompatSession::recover_stale() noexcept {
    unsigned removed = 0;
    for (const auto profile : {Profile::dualsense, Profile::dualsense_edge}) {
      const auto *shim = shim_profile(profile);
      if (shim == nullptr) {
        continue;
      }
      const auto mutex_name = shim_mutex_name(*shim);
      if (const auto mutex = OpenMutexW(SYNCHRONIZE, FALSE, mutex_name.c_str());
          mutex != nullptr) {
        // An active session owns the mapping; never remove it.
        CloseHandle(mutex);
        continue;
      }
      if (read_marker(shim->key) == MarkerState::ours) {
        RegDeleteKeyW(HKEY_LOCAL_MACHINE, shim->key);
        ++removed;
      }
    }
    return removed;
  }

}  // namespace apollo::hid

#endif
