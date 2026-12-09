/**
 * @file src/platform/windows/apollo_identity.h
 * @brief Host bridge to the Apollo identity sidecar (USB/IP + HIDMaestro).
 */
#pragma once

#ifdef _WIN32

  #include <apollo/input/backend.hpp>

  #include <memory>
  #include <string>

namespace platf::apollo_identity {

  /**
   * @brief Create a virtual controller through the identity sidecar.
   *
   * The sidecar presents the controller on a real USB/IP bus so SDL3, WGI,
   * XInput and DirectInput see the same device. It is used for Xbox profiles
   * that VHF cannot expose as a GIP interface.
   *
   * @param profile ApolloInput profile.
   * @param identity_key Stable identity key for the virtual device.
   * @param identity_profile Explicit HIDMaestro profile id, or "auto".
   * @param error Optional human-readable reason on failure.
   * @return Device, or null when the sidecar or profile is unavailable.
   */
  std::unique_ptr<apollo::input::Device> create_device(
    apollo::input::Profile profile,
    const std::string &identity_key,
    const std::string &identity_profile,
    std::string *error = nullptr);

}  // namespace platf::apollo_identity

#endif  // _WIN32
