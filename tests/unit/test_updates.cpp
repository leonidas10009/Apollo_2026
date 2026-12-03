/**
 * @file tests/unit/test_updates.cpp
 * @brief Tests for Apollo release checking and update verification helpers.
 */

// test includes
#include "../tests_common.h"

// standard includes
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

// lib includes
#include <nlohmann/json.hpp>

// local includes
#include <src/updates.h>

using namespace std::literals;

TEST(UpdatesVersionTest, ComparesStableAndPreReleaseVersions) {
  EXPECT_TRUE(updates::version_greater("1.0.3"sv, "1.0.2"sv));
  EXPECT_FALSE(updates::version_greater("1.0.2"sv, "1.0.2"sv));
  EXPECT_TRUE(updates::version_greater("v1.0.3"sv, "1.0.2"sv));
  EXPECT_TRUE(updates::version_greater("1.0.3"sv, "1.0.3-beta.2"sv));
  EXPECT_FALSE(updates::version_greater("1.0.3-beta.2"sv, "1.0.3"sv));
  EXPECT_TRUE(updates::version_greater("1.0.3-beta.10"sv, "1.0.3-beta.2"sv));
  EXPECT_FALSE(updates::version_greater("1.0.3-beta.2"sv, "1.0.3-beta.10"sv));
  EXPECT_TRUE(updates::version_greater("1.0.4"sv, "1.0.3.9"sv));
}

TEST(UpdatesVersionTest, DoesNotReplaceLocalDevelopmentBuildsWithTheSameRelease) {
  EXPECT_FALSE(updates::version_greater("1.0.2"sv, "1.0.2-dirty"sv));
  EXPECT_FALSE(updates::version_greater("1.0.2-beta.2"sv, "1.0.2-dirty"sv));
  EXPECT_TRUE(updates::version_greater("1.0.3"sv, "1.0.2-dirty"sv));
}

TEST(UpdatesReleaseTest, ParsesPortableAssetAndDigest) {
  const auto release = nlohmann::json::parse(R"json({
    "tag_name": "v1.2.3",
    "name": "Apollo 1.2.3",
    "body": "Release notes",
    "html_url": "https://example.test/release",
    "prerelease": false,
    "published_at": "2026-11-30T12:00:00Z",
    "assets": [
      {"name": "readme.txt", "browser_download_url": "https://example.test/readme"},
      {
        "name": "Apollo-1.2.3-win64-portable.zip",
        "browser_download_url": "https://example.test/apollo.zip",
        "digest": "sha256:abcdef",
        "size": 1234
      }
    ]
  })json");

  const auto parsed = updates::release_from_json(release, false);
  ASSERT_TRUE(parsed.has_value());
  EXPECT_EQ(parsed->version, "1.2.3");
  EXPECT_EQ(parsed->name, "Apollo 1.2.3");
  EXPECT_EQ(parsed->download_name, "Apollo-1.2.3-win64-portable.zip");
  EXPECT_EQ(parsed->download_url, "https://example.test/apollo.zip");
  EXPECT_EQ(parsed->digest, "sha256:abcdef");
  EXPECT_EQ(parsed->size, 1234);
}

TEST(UpdatesReleaseTest, KeepsReleaseWithoutAPortableAsset) {
  const auto release = nlohmann::json::parse(R"json({
    "tag_name": "v1.2.3",
    "name": "Apollo 1.2.3",
    "assets": []
  })json");

  const auto parsed = updates::release_from_json(release, true);
  ASSERT_TRUE(parsed.has_value());
  EXPECT_TRUE(parsed->prerelease);
  EXPECT_TRUE(parsed->download_url.empty());
  EXPECT_TRUE(parsed->digest.empty());
}

TEST(UpdatesDigestTest, AcceptsPrefixedAndCaseInsensitiveDigests) {
  constexpr std::string_view digest = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
  EXPECT_TRUE(updates::digest_matches("sha256:" + std::string {digest}, digest));
  EXPECT_TRUE(updates::digest_matches("SHA256:" + std::string {digest}, "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF"sv));
  EXPECT_FALSE(updates::digest_matches("sha256:" + std::string {digest}, "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210"sv));
  EXPECT_FALSE(updates::digest_matches("", digest));
}

TEST(UpdatesDigestTest, HashesAFileInStandardSha256Order) {
  const auto path = std::filesystem::temp_directory_path() / "apollo-update-sha256-abc.txt";
  {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    ASSERT_TRUE(file.good());
    file << "abc";
  }

  std::string digest;
  std::string error;
  ASSERT_TRUE(updates::sha256_file(path.string(), digest, error)) << error;
  EXPECT_EQ(digest, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

  std::error_code remove_error;
  std::filesystem::remove(path, remove_error);
}

TEST(UpdatesDigestTest, HashesFilesLargerThanOneReadBuffer) {
  const auto path = std::filesystem::temp_directory_path() / "apollo-update-sha256-large.bin";
  {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    ASSERT_TRUE(file.good());
    const std::string content(256 * 1024, 'A');
    file.write(content.data(), static_cast<std::streamsize>(content.size()));
  }

  std::string digest;
  std::string error;
  ASSERT_TRUE(updates::sha256_file(path.string(), digest, error)) << error;
  EXPECT_EQ(digest, "97a2fc5541dcc9c06b99b2a84c34961fa0c3af20dba3968df2f96a56c6bc00c9");

  std::error_code remove_error;
  std::filesystem::remove(path, remove_error);
}

TEST(UpdatesDigestTest, ReportsMissingFilesWithoutThrowing) {
  const auto path = std::filesystem::temp_directory_path() / "apollo-update-sha256-missing.bin";
  std::error_code remove_error;
  std::filesystem::remove(path, remove_error);

  std::string digest;
  std::string error;
  EXPECT_FALSE(updates::sha256_file(path.string(), digest, error));
  EXPECT_FALSE(error.empty());
}

TEST(UpdatesStatusTest, ReportsCurrentVersionAndPlatform) {
  const auto status = updates::status();
  EXPECT_EQ(status.at("current_version").get<std::string>(), PROJECT_VERSION);
  EXPECT_EQ(status.at("platform").get<std::string>(), SUNSHINE_PLATFORM);
  EXPECT_TRUE(status.at("status").get<bool>());
  EXPECT_FALSE(status.at("checking").get<bool>());
}

TEST(UpdatesNetworkTest, FetchesGitHubReleaseDataWhenExplicitlyEnabled) {
  if (std::getenv("APOLLO_TEST_UPDATE_NETWORK") == nullptr) {
    GTEST_SKIP() << "Set APOLLO_TEST_UPDATE_NETWORK=1 to run the GitHub release check";
  }

  ASSERT_TRUE(updates::check_now());
  const auto status = updates::status();
  EXPECT_FALSE(status.at("stable").is_null());
  EXPECT_FALSE(status.at("checked_at").get<std::string>().empty());
}
