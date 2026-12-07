/**
 * @file src/client/driver_version_win32.cpp
 * @brief Installed driver version probing through SetupAPI device properties.
 */
#ifdef _WIN32

  #include <apollo/hid/device_interface.hpp>
  #include <apollo/hid/driver_version.hpp>

  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif

  #include <windows.h>
  #include <setupapi.h>
  #include <devpkey.h>

  #include <cstddef>
  #include <cstdio>
  #include <cwchar>
  #include <cwctype>
  #include <tuple>
  #include <vector>

namespace apollo::hid {
  namespace {

    /**
     * @brief DEVPKEY_Device_DriverVersion without importing the SDK symbol.
     */
    constexpr DEVPROPKEY DEVICE_DRIVER_VERSION_KEY {
      {0xa8b865dd, 0x2e3d, 0x4094, {0xad, 0x97, 0xe5, 0x93, 0xa7, 0x0c, 0x75, 0xd6}},
      3
    };

  }  // namespace

  std::optional<DriverVersion> parse_driver_version(std::wstring_view text) {
    std::wstring token;
    for (std::size_t index = 0; index <= text.size(); ++index) {
      const auto character = index < text.size() ? text[index] : L' ';
      if (std::iswdigit(character) || character == L'.') {
        token.push_back(character);
        continue;
      }
      if (token.empty()) {
        continue;
      }

      int parts[4] = {};
#if defined(_MSC_VER)
      const auto count = swscanf_s(token.c_str(), L"%d.%d.%d.%d",
                                   &parts[0], &parts[1], &parts[2], &parts[3]);
#else
      const auto count = std::swscanf(token.c_str(), L"%d.%d.%d.%d",
                                      &parts[0], &parts[1], &parts[2], &parts[3]);
#endif
      token.clear();
      if (count >= 3) {
        return DriverVersion {parts[0], parts[1], parts[2], count >= 4 ? parts[3] : 0};
      }
    }
    return std::nullopt;
  }

  std::string format_driver_version(const DriverVersion &version) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%d.%d.%d.%d",
                  version.major, version.minor, version.patch, version.build);
    return buffer;
  }

  bool supports_current_protocol(const DriverVersion &version) {
    return std::tie(version.major, version.minor, version.patch, version.build) >=
           std::tie(MINIMUM_DRIVER_VERSION.major,
                    MINIMUM_DRIVER_VERSION.minor,
                    MINIMUM_DRIVER_VERSION.patch,
                    MINIMUM_DRIVER_VERSION.build);
  }

  std::optional<DriverVersion> installed_driver_version() {
    HDEVINFO devices = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_APOLLO_HID,
                                            nullptr,
                                            nullptr,
                                            DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) {
      return std::nullopt;
    }

    std::optional<DriverVersion> result;
    for (DWORD index = 0;; ++index) {
      SP_DEVICE_INTERFACE_DATA interface_data {};
      interface_data.cbSize = sizeof(interface_data);

      if (!SetupDiEnumDeviceInterfaces(devices,
                                       nullptr,
                                       &GUID_DEVINTERFACE_APOLLO_HID,
                                       index,
                                       &interface_data)) {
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

      SP_DEVINFO_DATA device_info {};
      device_info.cbSize = sizeof(device_info);
      if (!SetupDiGetDeviceInterfaceDetailW(devices,
                                            &interface_data,
                                            detail,
                                            required,
                                            &required,
                                            &device_info)) {
        continue;
      }

      DEVPROPTYPE type = 0;
      wchar_t version[128] {};
      DWORD size = 0;
      if (!SetupDiGetDevicePropertyW(devices,
                                     &device_info,
                                     &DEVICE_DRIVER_VERSION_KEY,
                                     &type,
                                     reinterpret_cast<PBYTE>(version),
                                     sizeof(version),
                                     &size,
                                     0)) {
        continue;
      }
      if (type != DEVPROP_TYPE_STRING || size < sizeof(wchar_t)) {
        continue;
      }

      result = parse_driver_version(version);
      if (result) {
        break;
      }
    }

    SetupDiDestroyDeviceInfoList(devices);
    return result;
  }

}  // namespace apollo::hid

#endif
