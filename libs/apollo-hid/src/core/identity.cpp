/**
 * @file src/core/identity.cpp
 * @brief Portable virtual-controller identity policy.
 */
#include <apollo/hid/identity.hpp>

#include <cctype>

namespace apollo::hid {
  namespace {

    /// 64-bit FNV-1a offset basis.
    constexpr std::uint64_t FNV_OFFSET = 1469598103934665603ULL;

    /// 64-bit FNV-1a prime.
    constexpr std::uint64_t FNV_PRIME = 1099511628211ULL;

    /**
     * @brief SplitMix64 finalizer.
     *
     * @param value Input value.
     * @return Well-mixed output.
     */
    std::uint64_t mix64(std::uint64_t value) noexcept {
      value += 0x9E3779B97F4A7C15ULL;
      value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ULL;
      value = (value ^ (value >> 27)) * 0x94D049BB133111EBULL;
      return value ^ (value >> 31);
    }

    /**
     * @brief Check whether a string starts with a prefix, case-insensitively.
     *
     * @param text Input text.
     * @param prefix Prefix to match.
     * @return True when matched.
     */
    bool starts_with_ascii_case_insensitive(std::string_view text, std::string_view prefix) {
      if (text.size() < prefix.size()) {
        return false;
      }
      for (std::size_t index = 0; index < prefix.size(); ++index) {
        const auto left = static_cast<unsigned char>(text[index]);
        const auto right = static_cast<unsigned char>(prefix[index]);
        if (std::tolower(left) != std::tolower(right)) {
          return false;
        }
      }
      return true;
    }

  }  // namespace

  IdentityId make_identity_id(std::span<const std::uint8_t> key) noexcept {
    std::uint64_t first = FNV_OFFSET;
    std::uint64_t second = FNV_OFFSET ^ 0x9E3779B97F4A7C15ULL;

    const auto consume = [&first, &second](std::uint8_t byte) {
      first ^= byte;
      first *= FNV_PRIME;

      second ^= static_cast<std::uint64_t>(byte) + 0x9E3779B97F4A7C15ULL;
      second *= FNV_PRIME;
      second ^= second >> 29;
    };

    for (const auto byte : APOLLO_HID_IDENTITY_NAMESPACE) {
      consume(static_cast<std::uint8_t>(byte));
    }
    consume(0);
    for (const auto byte : key) {
      consume(byte);
    }
    consume(0xFFU);

    first = mix64(first);
    second = mix64(second ^ first);

    IdentityId identity;
    for (std::size_t index = 0; index < 8; ++index) {
      identity.bytes[index] = static_cast<std::uint8_t>((first >> (8 * index)) & 0xFFU);
      identity.bytes[8 + index] = static_cast<std::uint8_t>((second >> (8 * index)) & 0xFFU);
    }
    return identity;
  }

  IdentityId make_identity_id(std::string_view key) noexcept {
    return make_identity_id(std::span<const std::uint8_t>(
      reinterpret_cast<const std::uint8_t *>(key.data()), key.size()));
  }

  namespace {

    /**
     * @brief Hex-encode a byte span.
     *
     * @param bytes Input bytes.
     * @return Uppercase hexadecimal string.
     */
    std::string hex_encode(std::span<const std::uint8_t> bytes) {
      constexpr char digits[] = "0123456789ABCDEF";
      std::string result;
      result.reserve(bytes.size() * 2);
      for (const auto byte : bytes) {
        result.push_back(digits[(byte >> 4) & 0x0FU]);
        result.push_back(digits[byte & 0x0FU]);
      }
      return result;
    }

    /**
     * @brief Convert one hexadecimal digit to a value.
     *
     * @param ch Input character.
     * @return Value 0-15, or 0xFF when invalid.
     */
    std::uint8_t hex_value(char ch) noexcept {
      if (ch >= '0' && ch <= '9') {
        return static_cast<std::uint8_t>(ch - '0');
      }
      if (ch >= 'a' && ch <= 'f') {
        return static_cast<std::uint8_t>(ch - 'a' + 10);
      }
      if (ch >= 'A' && ch <= 'F') {
        return static_cast<std::uint8_t>(ch - 'A' + 10);
      }
      return 0xFFU;
    }

  }  // namespace

  std::string make_serial_string(const IdentityId &identity) {
    std::string result(APOLLO_HID_SERIAL_PREFIX);
    result += hex_encode(identity.bytes);
    return result;
  }

  std::string make_short_serial(const IdentityId &identity) {
    const auto hex = hex_encode(identity.bytes);
    // CreateRequest::serial is a fixed 16-byte field. Keep the full prefix and
    // as many bits as fit: "APLH-" + 11 hex digits = 16 printable bytes.
    return std::string(APOLLO_HID_CLIENT_SERIAL_PREFIX) + hex.substr(0, 11);
  }

  SerialValidation validate_serial(std::span<const std::uint8_t> serial) noexcept {
    if (serial.empty()) {
      return SerialValidation::empty;
    }
    if (serial.size() > APOLLO_HID_MAX_SERIAL_BYTES) {
      return SerialValidation::too_long;
    }

    bool any_non_zero = false;
    for (std::size_t index = 0; index < serial.size(); ++index) {
      const auto byte = serial[index];
      if (byte == 0) {
        // Clients zero-pad the fixed 16-byte field. Embedded NULs are allowed
        // only when every following byte is also zero; otherwise the value is
        // ambiguous and must be rejected.
        for (std::size_t rest = index; rest < serial.size(); ++rest) {
          if (serial[rest] != 0) {
            return SerialValidation::non_printable;
          }
        }
        break;
      }
      any_non_zero = true;
      if (byte < 0x20U || byte > 0x7EU) {
        return SerialValidation::non_printable;
      }
    }
    return any_non_zero ? SerialValidation::ok : SerialValidation::all_zero;
  }

  SerialKind classify_serial(std::string_view serial) noexcept {
    if (serial.empty()) {
      return SerialKind::unknown;
    }
    return is_apollo_serial(serial) ? SerialKind::apollo_virtual : SerialKind::physical;
  }

  bool is_apollo_serial(std::string_view serial) noexcept {
    return starts_with_ascii_case_insensitive(serial, APOLLO_HID_SERIAL_PREFIX) ||
           starts_with_ascii_case_insensitive(serial, APOLLO_HID_CLIENT_SERIAL_PREFIX);
  }

  std::string identity_to_hex(const IdentityId &identity) {
    return hex_encode(identity.bytes);
  }

  std::optional<IdentityId> identity_from_hex(std::string_view text) noexcept {
    if (text.size() != 32) {
      return std::nullopt;
    }
    IdentityId identity;
    for (std::size_t index = 0; index < 16; ++index) {
      const auto high = hex_value(text[index * 2]);
      const auto low = hex_value(text[index * 2 + 1]);
      if (high == 0xFFU || low == 0xFFU) {
        return std::nullopt;
      }
      identity.bytes[index] = static_cast<std::uint8_t>((high << 4) | low);
    }
    return identity;
  }

}  // namespace apollo::hid
