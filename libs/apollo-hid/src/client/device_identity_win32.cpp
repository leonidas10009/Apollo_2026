/**
 * @file src/client/device_identity_win32.cpp
 * @brief Windows HID identity enumeration and conflict detection.
 */
#include <apollo/hid/device_identity.hpp>

#ifdef _WIN32

  #include <setupapi.h>
  #include <hidsdi.h>
  #include <hidpi.h>
  #include <cfgmgr32.h>
  // devpkey.h declares the DEVPKEY_* constants with DEFINE_DEVPROPKEY. In a
  // static library one translation unit must instantiate them.
  #include <initguid.h>
  #include <devpkey.h>

  #include <algorithm>
  #include <array>
  #include <cstddef>
  #include <cstdlib>
  #include <cwchar>
  #include <cwctype>
  #include <optional>
  #include <string>
  #include <string_view>
  #include <utility>
  #include <vector>

namespace apollo::hid {
  namespace {

    /// Windows problem code for a non-present (phantom) devnode.
    constexpr DWORD kPhantomProblem = 45;

    /**
     * @brief Check whether a wide string contains an ASCII token, ignoring case.
     *
     * @param text Haystack.
     * @param token ASCII token.
     * @return True when found.
     */
    bool wide_contains_ascii_case_insensitive(std::wstring_view text, std::wstring_view token) {
      if (token.empty() || text.size() < token.size()) {
        return false;
      }
      const auto lower = [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(static_cast<wint_t>(ch)));
      };
      for (std::size_t index = 0; index + token.size() <= text.size(); ++index) {
        bool match = true;
        for (std::size_t offset = 0; offset < token.size(); ++offset) {
          if (lower(text[index + offset]) != lower(token[offset])) {
            match = false;
            break;
          }
        }
        if (match) {
          return true;
        }
      }
      return false;
    }

    /**
     * @brief Convert the ASCII subset of a wide string.
     *
     * Serial numbers and PnP tokens are ASCII. Non-ASCII characters are
     * replaced with '?' so classification stays deterministic.
     *
     * @param text Input text.
     * @return Narrow copy.
     */
    std::string ascii_from_wide(std::wstring_view text) {
      std::string result;
      result.reserve(text.size());
      for (const auto ch : text) {
        result.push_back(ch >= 0 && ch <= 0x7F ? static_cast<char>(ch) : '?');
      }
      return result;
    }

    /**
     * @brief Read a string device property.
     *
     * @param set Device information set.
     * @param info Device info.
     * @param key Property key.
     * @return Value, or empty when unavailable.
     */
    std::wstring device_string_property(HDEVINFO set,
                                        SP_DEVINFO_DATA &info,
                                        const DEVPROPKEY &key) {
      DEVPROPTYPE type = 0;
      DWORD required = 0;
      if (!SetupDiGetDevicePropertyW(set, &info, &key, &type, nullptr, 0, &required, 0) ||
          required < sizeof(wchar_t)) {
        return {};
      }
      std::vector<std::byte> buffer(required + sizeof(wchar_t));
      if (!SetupDiGetDevicePropertyW(set,
                                     &info,
                                     &key,
                                     &type,
                                     reinterpret_cast<PBYTE>(buffer.data()),
                                     static_cast<DWORD>(buffer.size()),
                                     &required,
                                     0) ||
          type != DEVPROP_TYPE_STRING) {
        return {};
      }
      return std::wstring(reinterpret_cast<const wchar_t *>(buffer.data()));
    }

    /**
     * @brief Read a GUID device property.
     *
     * @param set Device information set.
     * @param info Device info.
     * @param key Property key.
     * @param value Receives the GUID.
     * @return True when available.
     */
    bool device_guid_property(HDEVINFO set,
                              SP_DEVINFO_DATA &info,
                              const DEVPROPKEY &key,
                              GUID &value) {
      DEVPROPTYPE type = 0;
      DWORD required = 0;
      GUID buffer {};
      if (!SetupDiGetDevicePropertyW(set,
                                     &info,
                                     &key,
                                     &type,
                                     reinterpret_cast<PBYTE>(&buffer),
                                     sizeof(buffer),
                                     &required,
                                     0) ||
          type != DEVPROP_TYPE_GUID) {
        return false;
      }
      value = buffer;
      return true;
    }

    /**
     * @brief Read the hardware IDs of a devnode.
     *
     * Works for non-present devices where opening the HID interface is not
     * possible, so a phantom Apollo VHF parent still reports its VID/PID.
     *
     * @param set Device information set.
     * @param info Device info.
     * @return Hardware ID strings.
     */
    std::vector<std::wstring> hardware_ids(HDEVINFO set, SP_DEVINFO_DATA &info) {
      DWORD type = 0;
      DWORD required = 0;
      SetupDiGetDeviceRegistryPropertyW(
        set, &info, SPDRP_HARDWAREID, &type, nullptr, 0, &required);
      if (required < sizeof(wchar_t)) {
        return {};
      }

      std::vector<std::byte> buffer(required + sizeof(wchar_t));
      if (!SetupDiGetDeviceRegistryPropertyW(set,
                                             &info,
                                             SPDRP_HARDWAREID,
                                             &type,
                                             reinterpret_cast<PBYTE>(buffer.data()),
                                             static_cast<DWORD>(buffer.size()),
                                             &required)) {
        return {};
      }

      std::vector<std::wstring> result;
      const auto *text = reinterpret_cast<const wchar_t *>(buffer.data());
      const auto *end = text + required / sizeof(wchar_t);
      while (text < end && *text != L'\0') {
        std::wstring value(text);
        result.push_back(std::move(value));
        text += result.back().size() + 1;
      }
      return result;
    }

    /**
     * @brief Parse `VID_xxxx&PID_yyyy` from a hardware ID.
     *
     * @param ids Hardware ID list.
     * @param vendor Receives the vendor ID.
     * @param product Receives the product ID.
     * @return True when both were found.
     */
    bool hardware_vid_pid(const std::vector<std::wstring> &ids,
                          std::uint16_t &vendor,
                          std::uint16_t &product) {
      for (const auto &id : ids) {
        const auto vid = id.find(L"VID_");
        const auto pid = id.find(L"PID_");
        if (vid == std::wstring::npos || pid == std::wstring::npos) {
          continue;
        }
        const auto parse = [&id](std::size_t offset) -> std::uint16_t {
          if (offset + 4 > id.size()) {
            return 0;
          }
          wchar_t *end = nullptr;
          const auto value = std::wcstoul(id.c_str() + offset, &end, 16);
          return value <= 0xFFFFU ? static_cast<std::uint16_t>(value) : 0;
        };
        vendor = parse(vid + 4);
        product = parse(pid + 4);
        if (vendor != 0 && product != 0) {
          return true;
        }
      }
      return false;
    }

    /**
     * @brief Read the parent devnode instance ID.
     *
     * @param set Device information set.
     * @param info Device info.
     * @return Parent instance ID, or empty.
     */
    std::wstring parent_instance_id(HDEVINFO set, SP_DEVINFO_DATA &info) {
      DEVINST parent = 0;
      if (CM_Get_Parent(&parent, info.DevInst, 0) == CR_SUCCESS) {
        std::array<wchar_t, 512> buffer {};
        if (CM_Get_Device_IDW(parent, buffer.data(), static_cast<ULONG>(buffer.size()), 0) ==
            CR_SUCCESS) {
          return std::wstring(buffer.data());
        }
      }

      // Non-present children may not expose a parent through CM_Get_Parent but
      // still carry the property written when the devnode was created.
      return device_string_property(set, info, DEVPKEY_Device_Parent);
    }

    /**
     * @brief Check whether a devnode is present and not a phantom.
     *
     * @param instance Devnode instance.
     * @return True when present.
     */
    bool devnode_present(DEVINST instance) {
      DWORD status = 0;
      DWORD problem = 0;
      if (CM_Get_DevNode_Status(&status, &problem, instance, 0) != CR_SUCCESS) {
        return false;
      }
      return problem != kPhantomProblem;
    }

    /**
     * @brief Read a HID string defensively.
     *
     * @param handle Open HID handle.
     * @param reader HidD_* string function.
     * @return String, or empty when unavailable.
     */
    template <typename Reader>
    std::wstring read_hid_string(HANDLE handle, Reader reader) {
      std::array<wchar_t, 512> buffer {};
      if (!reader(handle, buffer.data(), static_cast<ULONG>(sizeof(buffer)))) {
        return {};
      }
      buffer.back() = L'\0';
      return std::wstring(buffer.data());
    }

  }  // namespace

  bool is_apollo_instance_id(std::wstring_view instance_id) noexcept {
    if (instance_id.empty()) {
      return false;
    }
    return wide_contains_ascii_case_insensitive(instance_id, L"APOLLO-HID-") ||
           wide_contains_ascii_case_insensitive(instance_id, L"APLH-") ||
           wide_contains_ascii_case_insensitive(instance_id, L"APOLLO_XUSB360") ||
           wide_contains_ascii_case_insensitive(instance_id, L"APOLLO_HID") ||
           wide_contains_ascii_case_insensitive(instance_id, L"\\APOLLO000");
  }

  std::vector<HidDeviceIdentity> enumerate_hid_devices(bool present_only,
                                                       bool gamepads_only) {
    std::vector<HidDeviceIdentity> result;

    GUID hid_guid {};
    HidD_GetHidGuid(&hid_guid);

    const DWORD flags = DIGCF_DEVICEINTERFACE | (present_only ? DIGCF_PRESENT : 0);
    HDEVINFO set = SetupDiGetClassDevsW(&hid_guid, nullptr, nullptr, flags);
    if (set == INVALID_HANDLE_VALUE) {
      return result;
    }

    for (DWORD index = 0;; ++index) {
      SP_DEVICE_INTERFACE_DATA interface_data {};
      interface_data.cbSize = sizeof(interface_data);
      if (!SetupDiEnumDeviceInterfaces(set, nullptr, &hid_guid, index, &interface_data)) {
        break;
      }

      DWORD required = 0;
      SetupDiGetDeviceInterfaceDetailW(set, &interface_data, nullptr, 0, &required, nullptr);
      if (required == 0) {
        continue;
      }

      std::vector<std::byte> detail_buffer(required);
      auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(detail_buffer.data());
      detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

      SP_DEVINFO_DATA dev_info {};
      dev_info.cbSize = sizeof(dev_info);
      if (!SetupDiGetDeviceInterfaceDetailW(
            set, &interface_data, detail, required, &required, &dev_info)) {
        continue;
      }

      HidDeviceIdentity device;
      device.device_path = detail->DevicePath;
      device.present = devnode_present(dev_info.DevInst);

      std::array<wchar_t, 512> instance_buffer {};
      if (SetupDiGetDeviceInstanceIdW(set,
                                      &dev_info,
                                      instance_buffer.data(),
                                      static_cast<DWORD>(instance_buffer.size()),
                                      nullptr)) {
        device.instance_id = instance_buffer.data();
      }
      device.parent_instance_id = parent_instance_id(set, dev_info);
      device.friendly_name =
        device_string_property(set, dev_info, DEVPKEY_Device_FriendlyName);
      device.has_container_id =
        device_guid_property(set, dev_info, DEVPKEY_Device_ContainerId, device.container_id);
      device.has_bus_type =
        device_guid_property(set, dev_info, DEVPKEY_Device_BusTypeGuid, device.bus_type);

      HANDLE handle = CreateFileW(device.device_path.c_str(),
                                  0,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  nullptr,
                                  OPEN_EXISTING,
                                  0,
                                  nullptr);
      if (handle != INVALID_HANDLE_VALUE) {
        HIDD_ATTRIBUTES attributes {};
        attributes.Size = sizeof(attributes);
        if (HidD_GetAttributes(handle, &attributes)) {
          device.vendor_id = attributes.VendorID;
          device.product_id = attributes.ProductID;
          device.version = attributes.VersionNumber;
        }

        PHIDP_PREPARSED_DATA preparsed = nullptr;
        if (HidD_GetPreparsedData(handle, &preparsed)) {
          HIDP_CAPS caps {};
          if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
            device.usage_page = caps.UsagePage;
            device.usage = caps.Usage;
          }
          HidD_FreePreparsedData(preparsed);
        }

        device.product = read_hid_string(handle, HidD_GetProductString);
        device.manufacturer = read_hid_string(handle, HidD_GetManufacturerString);
        device.serial = read_hid_string(handle, HidD_GetSerialNumberString);
        CloseHandle(handle);
      }

      if (device.vendor_id == 0 || device.product_id == 0) {
        hardware_vid_pid(hardware_ids(set, dev_info), device.vendor_id, device.product_id);
      }

      device.gamepad = device.usage_page == 0x01 &&
                       (device.usage == 0x04 || device.usage == 0x05 || device.usage == 0x08);
      const auto serial_ascii = ascii_from_wide(device.serial);
      device.serial_kind = classify_serial(serial_ascii);
      device.apollo_virtual =
        device.serial_kind == SerialKind::apollo_virtual ||
        is_apollo_instance_id(device.instance_id) ||
        is_apollo_instance_id(device.parent_instance_id);

      if (gamepads_only && !device.gamepad) {
        continue;
      }
      result.push_back(std::move(device));
    }

    SetupDiDestroyDeviceInfoList(set);
    return result;
  }

  std::vector<IdentityConflict> find_identity_conflicts(
    const std::vector<HidDeviceIdentity> &devices) {
    std::vector<IdentityConflict> conflicts;

    for (std::size_t first = 0; first < devices.size(); ++first) {
      for (std::size_t second = first + 1; second < devices.size(); ++second) {
        const auto &left = devices[first];
        const auto &right = devices[second];

        // Historical phantom devnodes are cleanup work, not live conflicts.
        if (!left.present && !right.present) {
          continue;
        }

        if (!left.instance_id.empty() && left.instance_id == right.instance_id) {
          conflicts.push_back(IdentityConflict {
            IdentityConflictKind::duplicate_instance,
            left,
            right,
            L"Two HID interfaces report the same PnP instance ID.",
          });
          continue;
        }

        const auto both_serial_present = !left.serial.empty() && left.serial == right.serial;
        if (both_serial_present) {
          if (left.apollo_virtual && right.apollo_virtual) {
            conflicts.push_back(IdentityConflict {
              IdentityConflictKind::duplicate_virtual_serial,
              left,
              right,
              L"Two Apollo virtual controllers share the same HID serial.",
            });
          } else if (left.apollo_virtual != right.apollo_virtual) {
            conflicts.push_back(IdentityConflict {
              IdentityConflictKind::physical_serial_reused,
              left,
              right,
              L"An Apollo virtual controller reuses a physical controller serial.",
            });
          }
          continue;
        }

        // VHF cannot provide HID product/serial strings, so a physical and a
        // virtual controller with the same VID/PID are genuinely ambiguous to
        // SDL/Steam unless the host hides one or uses an Apollo-only identity.
        if (left.present && right.present &&
            left.vendor_id == right.vendor_id && left.product_id == right.product_id &&
            (left.serial.empty() || right.serial.empty())) {
          if (left.apollo_virtual != right.apollo_virtual) {
            conflicts.push_back(IdentityConflict {
              IdentityConflictKind::same_vid_pid_without_serial,
              left,
              right,
              L"A physical and an Apollo virtual controller share VID/PID and at "
              L"least one has no HID serial string.",
            });
          } else if (left.apollo_virtual && right.apollo_virtual) {
            conflicts.push_back(IdentityConflict {
              IdentityConflictKind::ambiguous_virtual_identity,
              left,
              right,
              L"Two Apollo virtual controllers share VID/PID and at least one has "
              L"no HID serial; SDL/Steam may bucket or reuse configuration.",
            });
          }
        }
      }
    }

    return conflicts;
  }

  const HidDeviceIdentity *find_present_device_by_serial(
    const std::vector<HidDeviceIdentity> &devices,
    std::wstring_view serial) noexcept {
    if (serial.empty()) {
      return nullptr;
    }
    for (const auto &device : devices) {
      if (device.present && device.serial == serial) {
        return &device;
      }
    }
    return nullptr;
  }

  std::wstring_view identity_conflict_name(IdentityConflictKind kind) noexcept {
    switch (kind) {
      case IdentityConflictKind::duplicate_virtual_serial:
        return L"duplicate virtual serial";
      case IdentityConflictKind::physical_serial_reused:
        return L"physical serial reused";
      case IdentityConflictKind::same_vid_pid_without_serial:
        return L"same VID/PID without serial";
      case IdentityConflictKind::ambiguous_virtual_identity:
        return L"ambiguous virtual identity";
      case IdentityConflictKind::duplicate_instance:
        return L"duplicate instance";
    }
    return L"unknown";
  }

}  // namespace apollo::hid

#endif  // _WIN32
