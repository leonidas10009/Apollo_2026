/**
 * @file tests/unit/test_httpcommon.cpp
 * @brief Test src/httpcommon.*.
 */
// test includes
#include "../tests_common.h"

// standard includes
#include <filesystem>

// lib includes
#include <curl/curl.h>

// local includes
#include <src/config.h>
#include <src/crypto.h>
#include <src/httpcommon.h>

TEST(HttpCommonTest, SavedCredentialsUsePbkdf2AndReload) {
  const auto file = (std::filesystem::path(platf::appdata()) / "httpcommon_credentials_test.json").string();
  std::error_code cleanup_error;
  std::filesystem::remove(file, cleanup_error);

  const auto previous_username = config::sunshine.username;
  const auto previous_password = config::sunshine.password;
  const auto previous_salt = config::sunshine.salt;

  ASSERT_EQ(http::save_user_creds(file, "pbkdf2-user", "correct horse"), 0);
  ASSERT_EQ(http::reload_user_creds(file), 0);
  EXPECT_EQ(config::sunshine.username, "pbkdf2-user");
  EXPECT_TRUE(crypto::verify_password("correct horse", config::sunshine.password, config::sunshine.salt));
  EXPECT_FALSE(crypto::verify_password("wrong password", config::sunshine.password, config::sunshine.salt));

  config::sunshine.username = previous_username;
  config::sunshine.password = previous_password;
  config::sunshine.salt = previous_salt;
  std::filesystem::remove(file, cleanup_error);
}

struct UrlEscapeTest: BaseTest, testing::WithParamInterface<std::tuple<std::string, std::string>> {};

TEST_P(UrlEscapeTest, Run) {
  const auto &[input, expected] = GetParam();
  ASSERT_EQ(http::url_escape(input), expected);
}

INSTANTIATE_TEST_SUITE_P(
  UrlEscapeTests,
  UrlEscapeTest,
  testing::Values(
    std::make_tuple("igdb_0123456789", "igdb_0123456789"),
    std::make_tuple("../../../", "..%2F..%2F..%2F"),
    std::make_tuple("..*\\", "..%2A%5C")
  )
);

struct UrlGetHostTest: BaseTest, testing::WithParamInterface<std::tuple<std::string, std::string>> {};

TEST_P(UrlGetHostTest, Run) {
  const auto &[input, expected] = GetParam();
  ASSERT_EQ(http::url_get_host(input), expected);
}

INSTANTIATE_TEST_SUITE_P(
  UrlGetHostTests,
  UrlGetHostTest,
  testing::Values(
    std::make_tuple("https://images.igdb.com/example.txt", "images.igdb.com"),
    std::make_tuple("http://localhost:8080", "localhost"),
    std::make_tuple("nonsense!!}{::", "")
  )
);

struct DownloadFileTest: BaseTest, testing::WithParamInterface<std::tuple<std::string, std::string>> {};

TEST_P(DownloadFileTest, Run) {
  const auto &[url, filename] = GetParam();
  const std::string test_dir = platf::appdata().string() + "/tests/";
  std::string path = test_dir + filename;
  ASSERT_TRUE(http::download_file(url, path, CURL_SSLVERSION_TLSv1_0));
}

#ifdef SUNSHINE_BUILD_FLATPAK
// requires running `npm run serve` prior to running the tests
constexpr const char *URL_1 = "http://0.0.0.0:3000/hello.txt";
constexpr const char *URL_2 = "http://0.0.0.0:3000/hello-redirect.txt";
#else
constexpr const char *URL_1 = "https://httpbin.org/base64/aGVsbG8h";
constexpr const char *URL_2 = "https://httpbin.org/redirect-to?url=/base64/aGVsbG8h";
#endif

INSTANTIATE_TEST_SUITE_P(
  DownloadFileTests,
  DownloadFileTest,
  testing::Values(
    std::make_tuple(URL_1, "hello.txt"),
    std::make_tuple(URL_2, "hello-redirect.txt")
  )
);
