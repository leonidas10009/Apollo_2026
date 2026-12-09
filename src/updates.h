/**
 * @file src/updates.h
 * @brief Apollo release checking and assisted update support.
 */
#pragma once

// standard includes
#include <cstdint>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>

// lib includes
#include <nlohmann/json.hpp>

namespace updates {
  /**
   * @brief Release information returned by the GitHub releases API.
   */
  struct release_t {
    std::string version;  ///< Release tag without a leading `v`.
    std::string name;  ///< Display name of the release.
    std::string body;  ///< Markdown release notes.
    std::string html_url;  ///< GitHub release page.
    std::string download_url;  ///< Browser download URL for the portable package.
    std::string download_name;  ///< Portable package file name.
    std::string digest;  ///< GitHub asset digest, normally `sha256:<hex>`.
    std::int64_t size {};  ///< Portable package size in bytes.
    bool prerelease {};  ///< Whether the release is a pre-release.
    std::string published_at;  ///< ISO-8601 publication timestamp.
  };

  /**
   * @brief Compare two Apollo version strings.
   *
   * The comparison accepts an optional leading `v`, numeric dot-separated
   * components, and an optional pre-release suffix such as `beta.2`. A local
   * `-dirty` suffix is treated as a development build so an identical release
   * does not trigger an update.
   *
   * @param candidate Version being considered.
   * @param current Currently installed version.
   * @return True when @p candidate is newer than @p current.
   */
  [[nodiscard]] bool version_greater(std::string_view candidate, std::string_view current);

  /**
   * @brief Parse one release object from the GitHub releases API.
   *
   * @param release Release JSON object.
   * @param prerelease Whether the caller already knows this is a pre-release.
   * @return Parsed release data, or nullopt when required fields are missing.
   */
  [[nodiscard]] std::optional<release_t> release_from_json(const nlohmann::json &release, bool prerelease);

  /**
   * @brief Compare an expected GitHub asset digest with a computed SHA-256 value.
   *
   * @param expected Digest from the GitHub API, optionally prefixed with `sha256:`.
   * @param actual Computed lowercase or uppercase hexadecimal SHA-256 value.
   * @return True when both values represent the same hash.
   */
  [[nodiscard]] bool digest_matches(std::string_view expected, std::string_view actual);

  /**
   * @brief Compute the SHA-256 digest of a file.
   *
   * The file is read incrementally so a portable package can be hashed without
   * loading it into memory. The digest is written as standard lowercase
   * hexadecimal, the same representation GitHub publishes for release assets.
   *
   * @param file UTF-8 path of the file to hash.
   * @param digest Receives the 64-character lowercase hexadecimal digest.
   * @param error Human-readable error when the file cannot be read or hashed.
   * @return True when the digest was computed.
   */
  [[nodiscard]] bool sha256_file(const std::string &file, std::string &digest, std::string &error);

  /**
   * @brief Get the cached update status as JSON for the Web UI.
   *
   * @return JSON object containing the current version, latest releases, and
   *         assisted-update state.
   */
  [[nodiscard]] nlohmann::json status();

  /**
   * @brief Get the cached Apollo HID release and locally installed driver version.
   *
   * @return JSON object for the Windows driver status panel.
   */
  [[nodiscard]] nlohmann::json apollo_hid_status();

  /**
   * @brief Run an update check immediately.
   *
   * @return True when the remote release data was refreshed successfully.
   */
  bool check_now();

  /**
   * @brief Start an assisted update in the background.
   *
   * The selected release must be present in the cached update status and must
   * be newer than the running version. On Windows the portable package is
   * downloaded, verified against the GitHub asset digest, and handed to the
   * update script.
   *
   * @param version Release version to install.
   * @param allow_dirty Whether the caller explicitly allows replacing a local
   *        development build.
   * @param error Human-readable error when the request is rejected.
   * @return True when the background update was started.
   */
  bool apply_async(std::string_view version, bool allow_dirty, std::string &error);

  /**
   * @brief Background loop that refreshes release information periodically.
   *
   * @param stop_token Token used to stop the loop during application shutdown.
   */
  void run(std::stop_token stop_token);

  /**
   * @brief Join any assisted-update worker before process teardown.
   *
   * The worker is deliberately kept joinable so it never touches logging or
   * configuration globals after they have been destroyed.
   */
  void shutdown();
}  // namespace updates
