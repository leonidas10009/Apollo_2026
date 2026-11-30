/**
 * @file src/updates.cpp
 * @brief Apollo release checking and assisted update support.
 */
// standard includes
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

// lib includes
#include <curl/curl.h>

// local includes
#include "config.h"
#include "crypto.h"
#include "file_handler.h"
#include "httpcommon.h"
#include "logging.h"
#include "system_tray.h"
#include "updates.h"
#include "utility.h"

#ifdef _WIN32
  #include "platform/windows/utf_utils.h"

  #include <Windows.h>
#endif

using namespace std::literals;

namespace updates {
  namespace {
    constexpr auto RELEASES_LATEST_URL = "https://api.github.com/repos/leonidas10009/Apollo_2026/releases/latest"sv;  ///< Latest stable release API endpoint.
    constexpr auto RELEASES_URL = "https://api.github.com/repos/leonidas10009/Apollo_2026/releases?per_page=10"sv;  ///< Recent releases API endpoint.
    constexpr auto USER_AGENT = "Apollo-2026-Updater/1.0"sv;  ///< User agent for GitHub requests.
    constexpr auto CHECK_INTERVAL = 24h;  ///< Delay between automatic update checks.

    constexpr auto PORTABLE_ASSET_SUFFIX = "portable.zip"sv;  ///< Portable package suffix published in release assets.

    /**
     * @brief Mutable update state shared with the HTTP API and tray notifier.
     */
    struct state_t {
      std::optional<release_t> stable;
      std::optional<release_t> prerelease;
      std::optional<release_t> update;
      std::chrono::system_clock::time_point checked_at;
      std::string error;
      bool checking {};
      bool applying {};
      std::string apply_message;
      std::string notified_version;
    };

    std::mutex state_mutex;
    std::mutex check_mutex;
    state_t state;

    // Keep the assisted-update worker joinable instead of detaching it. A
    // detached worker can outlive the globals it uses during process shutdown,
    // which turns an orderly exit into undefined behavior.
    std::mutex apply_mutex;
    std::jthread apply_worker;
    std::atomic<bool> apply_finished {true};

    /**
     * @brief Parsed numeric and suffix components of an Apollo version.
     */
    struct parsed_version_t {
      std::vector<long long> numbers;
      std::string suffix;
      bool dirty {};
    };

    /**
     * @brief Remove a single leading `v` from a version tag.
     *
     * @param version Version text.
     * @return Version without the tag prefix.
     */
    std::string_view strip_version_prefix(std::string_view version) {
      if (!version.empty() && (version.front() == 'v' || version.front() == 'V')) {
        version.remove_prefix(1);
      }
      return version;
    }

    /**
     * @brief Parse dot-separated numeric components and the pre-release suffix.
     *
     * @param version Version text.
     * @return Parsed version components.
     */
    parsed_version_t parse_version(std::string_view version) {
      version = strip_version_prefix(version);
      parsed_version_t result;

      const auto dash = version.find('-');
      const auto core = version.substr(0, dash);
      const auto suffix = dash == std::string_view::npos ? std::string_view {} : version.substr(dash + 1);

      result.suffix = std::string {suffix};
      result.dirty = result.suffix == "dirty";

      if (!core.empty()) {
        size_t start = 0;
        while (start <= core.size()) {
          const auto dot = core.find('.', start);
          const auto token = core.substr(start, dot == std::string_view::npos ? std::string_view::npos : dot - start);
          long long value = 0;
          if (!token.empty()) {
            const auto *begin = token.data();
            const auto *end = begin + token.size();
            const auto [ptr, ec] = std::from_chars(begin, end, value);
            if (ec != std::errc {} || ptr != end) {
              value = 0;
            }
          }
          result.numbers.push_back(value);
          if (dot == std::string_view::npos) {
            break;
          }
          start = dot + 1;
        }
      }

      return result;
    }

    /**
     * @brief Compare two pre-release suffix strings using semver-like rules.
     *
     * @return Positive when @p candidate is newer, negative when older, zero when equal.
     */
    int compare_prerelease(std::string_view candidate, std::string_view current) {
      size_t candidate_start = 0;
      size_t current_start = 0;

      while (candidate_start <= candidate.size() || current_start <= current.size()) {
        const auto candidate_dot = candidate.find('.', candidate_start);
        const auto current_dot = current.find('.', current_start);
        const auto candidate_token = candidate.substr(
          candidate_start,
          candidate_dot == std::string_view::npos ? std::string_view::npos : candidate_dot - candidate_start
        );
        const auto current_token = current.substr(
          current_start,
          current_dot == std::string_view::npos ? std::string_view::npos : current_dot - current_start
        );

        if (candidate_token.empty() && current_token.empty()) {
          return 0;
        }
        if (candidate_token.empty()) {
          return -1;
        }
        if (current_token.empty()) {
          return 1;
        }

        long long candidate_number = 0;
        long long current_number = 0;
        const auto candidate_numeric = std::from_chars(
          candidate_token.data(),
          candidate_token.data() + candidate_token.size(),
          candidate_number
        );
        const auto current_numeric = std::from_chars(
          current_token.data(),
          current_token.data() + current_token.size(),
          current_number
        );
        const bool candidate_is_number = candidate_numeric.ec == std::errc {} && candidate_numeric.ptr == candidate_token.data() + candidate_token.size();
        const bool current_is_number = current_numeric.ec == std::errc {} && current_numeric.ptr == current_token.data() + current_token.size();

        if (candidate_is_number && current_is_number) {
          if (candidate_number != current_number) {
            return candidate_number > current_number ? 1 : -1;
          }
        } else if (candidate_is_number != current_is_number) {
          return candidate_is_number ? -1 : 1;
        } else {
          const auto comparison = candidate_token.compare(current_token);
          if (comparison != 0) {
            return comparison > 0 ? 1 : -1;
          }
        }

        if (candidate_dot == std::string_view::npos && current_dot == std::string_view::npos) {
          return 0;
        }
        candidate_start = candidate_dot == std::string_view::npos ? candidate.size() + 1 : candidate_dot + 1;
        current_start = current_dot == std::string_view::npos ? current.size() + 1 : current_dot + 1;
      }

      return 0;
    }

    /**
     * @brief Convert a system clock time point to an ISO-8601 UTC string.
     */
    std::string iso8601(const std::chrono::system_clock::time_point time_point) {
      const auto time = std::chrono::system_clock::to_time_t(time_point);
      std::tm tm {};
#ifdef _WIN32
      gmtime_s(&tm, &time);
#else
      gmtime_r(&time, &tm);
#endif
      char buffer[32] {};
      std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &tm);
      return buffer;
    }

    /**
     * @brief Return the current UTC time as an ISO-8601 string.
     */
    std::string now_iso8601() {
      return iso8601(std::chrono::system_clock::now());
    }

    /**
     * @brief Check whether this build supports assisted updates.
     */
    constexpr bool apply_supported() {
#ifdef _WIN32
      return true;
#else
      return false;
#endif
    }

    /**
     * @brief Return the directory containing the running Apollo executable.
     */
    std::filesystem::path install_dir() {
#ifdef _WIN32
      std::array<wchar_t, 32768> buffer {};
      const auto length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
      if (length == 0 || length >= buffer.size()) {
        return {};
      }
      return std::filesystem::path {buffer.data()}.parent_path();
#else
      return {};
#endif
    }

    /**
     * @brief Convert a filesystem path to UTF-8 for logging and process arguments.
     */
    std::string path_to_utf8(const std::filesystem::path &path) {
#ifdef _WIN32
      return utf_utils::to_utf8(path.wstring());
#else
      return path.string();
#endif
    }

    /**
     * @brief Serialize a cached release for the Web UI.
     */
    nlohmann::json release_json(const release_t &release) {
      nlohmann::json output;
      output["version"] = release.version;
      output["tag_name"] = "v" + release.version;
      output["name"] = release.name;
      output["body"] = release.body;
      output["html_url"] = release.html_url;
      output["download_url"] = release.download_url;
      output["download_name"] = release.download_name;
      output["digest"] = release.digest;
      output["size"] = release.size;
      output["prerelease"] = release.prerelease;
      output["published_at"] = release.published_at;
      return output;
    }

    /**
     * @brief Read the result written by the update script.
     */
    nlohmann::json read_last_result() {
      try {
        const auto root = install_dir();
        if (root.empty()) {
          return nullptr;
        }

        const auto status_path = root / "updates" / "last-update.json";
        std::error_code error;
        if (!std::filesystem::exists(status_path, error) || error) {
          return nullptr;
        }

        const auto content = file_handler::read_file(path_to_utf8(status_path).c_str());
        return content.empty() ? nlohmann::json {nullptr} : nlohmann::json::parse(content);
      } catch (const std::exception &e) {
        BOOST_LOG(warning) << "Unable to read update status: "sv << e.what();
        return nullptr;
      } catch (...) {
        BOOST_LOG(warning) << "Unable to read update status"sv;
        return nullptr;
      }
    }

    /**
     * @brief Write the last update result for the Web UI.
     *
     * @return True when the status file was persisted.
     */
    bool write_last_result(std::string_view result, std::string_view message, std::string_view version) {
      try {
        const auto root = install_dir();
        if (root.empty()) {
          return false;
        }

        nlohmann::json output;
        output["state"] = result;
        output["message"] = message;
        output["version"] = version;
        output["updated_at"] = now_iso8601();

        // write_file_atomic creates the parent directory and never leaves a
        // truncated status file behind if the disk fills up.
        const auto status_path = root / "updates" / "last-update.json";
        if (file_handler::write_file_atomic(path_to_utf8(status_path).c_str(), output.dump(2), false) != 0) {
          BOOST_LOG(warning) << "Unable to persist update status"sv;
          return false;
        }
        return true;
      } catch (const std::exception &e) {
        BOOST_LOG(warning) << "Unable to persist update status: "sv << e.what();
        return false;
      } catch (...) {
        BOOST_LOG(warning) << "Unable to persist update status"sv;
        return false;
      }
    }

    /**
     * @brief Mark the current background update as failed.
     */
    void fail_update(std::string message) {
      {
        const std::scoped_lock lock {state_mutex};
        state.applying = false;
        state.apply_message.clear();
        state.error = message;
      }

      write_last_result("failed"sv, message, {});
      BOOST_LOG(error) << "Update failed: "sv << message;
    }

    /**
     * @brief Initialize libcurl exactly once for all update requests.
     */
    void ensure_curl_initialized() {
      static std::once_flag curl_init_once;
      std::call_once(curl_init_once, []() {
        curl_global_init(CURL_GLOBAL_DEFAULT);
      });
    }

    /**
     * @brief libcurl callback that appends a response body to a string.
     *
     * Exceptions must never cross a C callback boundary; returning a short
     * count makes libcurl fail the request instead of terminating the process.
     */
    size_t write_string_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
      try {
        auto &output = *static_cast<std::string *>(userdata);
        output.append(ptr, size * nmemb);
        return size * nmemb;
      } catch (...) {
        return 0;
      }
    }

    /**
     * @brief libcurl callback that writes a downloaded file.
     */
    size_t write_file_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
      // fwrite returns elements written; libcurl expects bytes.
      return std::fwrite(ptr, size, nmemb, static_cast<std::FILE *>(userdata)) * size;
    }

    /**
     * @brief Perform a GitHub API request.
     */
    bool http_get_json(const std::string_view url, nlohmann::json &output, std::string &error) {
      ensure_curl_initialized();

      CURL *curl = curl_easy_init();
      if (!curl) {
        error = "Unable to initialize the HTTP client";
        return false;
      }

      std::string body;
      const std::string url_string {url};
      const std::string user_agent {USER_AGENT};
      curl_slist *headers = nullptr;
      headers = curl_slist_append(headers, "Accept: application/vnd.github+json");
      headers = curl_slist_append(headers, "X-GitHub-Api-Version: 2022-11-28");

      curl_easy_setopt(curl, CURLOPT_URL, url_string.c_str());
      curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
      curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
      curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
      curl_easy_setopt(curl, CURLOPT_USERAGENT, user_agent.c_str());
      curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
      curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
      curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
      curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
      curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_string_cb);
      curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
#ifdef _WIN32
      curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, CURLSSLOPT_NATIVE_CA);
#endif

      const auto result = curl_easy_perform(curl);
      long status = 0;
      curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
      curl_slist_free_all(headers);
      curl_easy_cleanup(curl);

      if (result != CURLE_OK) {
        error = std::format("GitHub request failed: {}", curl_easy_strerror(result));
        return false;
      }
      if (status < 200 || status >= 300) {
        error = std::format("GitHub API returned HTTP {}", status);
        return false;
      }

      try {
        output = nlohmann::json::parse(body);
      } catch (const std::exception &e) {
        error = std::format("GitHub returned invalid JSON: {}", e.what());
        return false;
      }

      return true;
    }

    /**
     * @brief Download a release asset to disk.
     */
    bool download_to_file(const std::string &url, const std::string &file, std::string &error) {
      try {
        const auto parent = std::filesystem::path {file}.parent_path();
        if (!parent.empty() && !file_handler::make_directory(path_to_utf8(parent))) {
          error = std::format("Unable to create update directory: {}", path_to_utf8(parent));
          return false;
        }
      } catch (const std::exception &e) {
        error = std::format("Unable to create update directory: {}", e.what());
        return false;
      } catch (...) {
        error = "Unable to create update directory";
        return false;
      }

      std::FILE *output = std::fopen(file.c_str(), "wb");
      if (!output) {
        error = std::format("Unable to open update file: {}", file);
        return false;
      }

      ensure_curl_initialized();
      CURL *curl = curl_easy_init();
      if (!curl) {
        std::fclose(output);
        error = "Unable to initialize the download client";
        return false;
      }

      const std::string user_agent {USER_AGENT};
      curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
      curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
      curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
      curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
      curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
      curl_easy_setopt(curl, CURLOPT_USERAGENT, user_agent.c_str());
      curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 30L);
      curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1024L);
      curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 120L);
      curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_file_cb);
      curl_easy_setopt(curl, CURLOPT_WRITEDATA, output);
#ifdef _WIN32
      curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, CURLSSLOPT_NATIVE_CA);
#endif

      const auto result = curl_easy_perform(curl);
      long status = 0;
      curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
      curl_easy_cleanup(curl);
      std::fclose(output);

      if (result != CURLE_OK) {
        std::filesystem::remove(file);
        error = std::format("Update download failed: {}", curl_easy_strerror(result));
        return false;
      }
      if (status < 200 || status >= 300) {
        std::filesystem::remove(file);
        error = std::format("Update download returned HTTP {}", status);
        return false;
      }

      return true;
    }

    /**
     * @brief Compute the SHA-256 digest of a file.
     */
    bool sha256_file(const std::string &file, std::string &digest, std::string &error) {
      std::ifstream input(file, std::ios::binary);
      if (!input) {
        error = std::format("Unable to read update file: {}", file);
        return false;
      }

      const std::string content {
        std::istreambuf_iterator<char> {input},
        std::istreambuf_iterator<char> {}
      };
      if (input.bad()) {
        error = std::format("Unable to read update file: {}", file);
        return false;
      }

      digest = util::hex(crypto::hash(content)).to_string();
      return true;
    }

    /**
     * @brief Reject release versions that are unsafe to use in file names.
     *
     * The tag is passed to the PowerShell helper and used in log, extraction
     * and backup paths. Git refs already forbid most separators, but an
     * untrusted API response must not be able to escape the updates directory.
     */
    bool is_safe_release_version(const std::string_view version) {
      if (version.empty() || version.size() > 64) {
        return false;
      }
      return std::all_of(version.begin(), version.end(), [](const unsigned char character) {
        return std::isalnum(character) != 0 || character == '.' || character == '-' || character == '_';
      });
    }

#ifdef _WIN32
    /**
     * @brief Check whether the current process is running as the Apollo service.
     */
    bool is_current_process_service() {
      SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
      if (!manager) {
        return false;
      }

      SC_HANDLE service = OpenServiceW(manager, L"ApolloService", SERVICE_QUERY_STATUS);
      if (!service) {
        CloseServiceHandle(manager);
        return false;
      }

      SERVICE_STATUS_PROCESS status {};
      DWORD needed = 0;
      const auto result = QueryServiceStatusEx(
        service,
        SC_STATUS_PROCESS_INFO,
        reinterpret_cast<LPBYTE>(&status),
        sizeof(status),
        &needed
      );
      CloseServiceHandle(service);
      CloseServiceHandle(manager);
      return result && status.dwProcessId == GetCurrentProcessId();
    }

    /**
     * @brief Check whether Apollo can replace files in its installation directory.
     */
    bool can_write_install_dir() {
      const auto root = install_dir();
      if (root.empty()) {
        return false;
      }

      const auto probe = root / ".apollo-update-write-test";
      std::ofstream output(probe, std::ios::binary | std::ios::trunc);
      if (!output) {
        return false;
      }
      output << "test";
      output.close();

      std::error_code error;
      std::filesystem::remove(probe, error);
      return true;
    }

    /**
     * @brief Quote one Windows command-line argument.
     */
    std::wstring quote_argument(const std::wstring &argument) {
      if (argument.empty()) {
        return L"\"\"";
      }
      if (argument.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
        return argument;
      }

      std::wstring result = L"\"";
      for (auto iterator = argument.begin();; ++iterator) {
        size_t backslashes = 0;
        while (iterator != argument.end() && *iterator == L'\\') {
          ++iterator;
          ++backslashes;
        }

        if (iterator == argument.end()) {
          result.append(backslashes * 2, L'\\');
          break;
        }

        if (*iterator == L'"') {
          result.append(backslashes * 2 + 1, L'\\');
          result.push_back(L'"');
        } else {
          result.append(backslashes, L'\\');
          result.push_back(*iterator);
        }
      }
      result.push_back(L'"');
      return result;
    }

    /**
     * @brief Build a Windows command line from separate arguments.
     */
    std::wstring build_command_line(const std::vector<std::wstring> &arguments) {
      std::wstring result;
      for (size_t index = 0; index < arguments.size(); ++index) {
        if (index != 0) {
          result.push_back(L' ');
        }
        result += quote_argument(arguments[index]);
      }
      return result;
    }

    /**
     * @brief Launch the PowerShell update helper detached from the service.
     */
    bool spawn_update_script(const release_t &release, const std::filesystem::path &zip_path, std::string &error) {
      const auto root = install_dir();
      if (root.empty()) {
        error = "Unable to determine the Apollo installation directory";
        return false;
      }

      if (!is_safe_release_version(release.version)) {
        error = "The release version contains unsupported characters";
        return false;
      }

      std::error_code exists_error;
      const auto script = root / "scripts" / "update-apollo.ps1";
      if (!std::filesystem::exists(script, exists_error) || exists_error) {
        error = "The update helper script is missing; reinstall Apollo before updating";
        return false;
      }

      // Resolve PowerShell from the system directory rather than relying on
      // CreateProcess's PATH search, which can be influenced by the working
      // directory or a stale environment.
      std::array<wchar_t, MAX_PATH> system_directory {};
      const auto system_length = GetSystemDirectoryW(system_directory.data(), static_cast<UINT>(system_directory.size()));
      std::filesystem::path powershell;
      if (system_length > 0 && system_length < system_directory.size()) {
        powershell = std::filesystem::path {system_directory.data()} /
                     "WindowsPowerShell" / "v1.0" / "powershell.exe";
      }
      exists_error.clear();
      if (powershell.empty() || !std::filesystem::exists(powershell, exists_error) || exists_error) {
        error = "Windows PowerShell was not found; the assisted update cannot run";
        return false;
      }

      const auto status_path = root / "updates" / "last-update.json";
      const auto use_service = is_current_process_service();

      std::vector<std::wstring> arguments {
        powershell.wstring(),
        L"-NoProfile",
        L"-NonInteractive",
        L"-ExecutionPolicy",
        L"Bypass",
        L"-File",
        utf_utils::from_utf8(path_to_utf8(script)),
        L"-RootDir",
        utf_utils::from_utf8(path_to_utf8(root)),
        L"-ZipPath",
        utf_utils::from_utf8(path_to_utf8(zip_path)),
        L"-Version",
        utf_utils::from_utf8(release.version),
        L"-ServiceName",
        L"ApolloService",
        L"-StatusPath",
        utf_utils::from_utf8(path_to_utf8(status_path)),
        L"-UseService",
        use_service ? L"1" : L"0",
        L"-ProcessId",
        std::to_wstring(GetCurrentProcessId()),
        L"-DelaySeconds",
        L"5",
      };

      auto command_line = build_command_line(arguments);
      std::vector<wchar_t> mutable_command_line(command_line.begin(), command_line.end());
      mutable_command_line.push_back(L'\0');

      STARTUPINFOW startup_info {};
      startup_info.cb = sizeof(startup_info);
      PROCESS_INFORMATION process_info {};

      const auto working_directory = utf_utils::from_utf8(path_to_utf8(root));
      if (!CreateProcessW(
            nullptr,
            mutable_command_line.data(),
            nullptr,
            nullptr,
            FALSE,
            // ApolloService runs apollo.exe inside a job object with
            // JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE. Without this flag the update
            // helper is killed when Stop-Service stops the service, which
            // leaves the installation half-updated and Apollo stopped.
            CREATE_NEW_PROCESS_GROUP | CREATE_NO_WINDOW | CREATE_BREAKAWAY_FROM_JOB,
            nullptr,
            working_directory.c_str(),
            &startup_info,
            &process_info
          )) {
        error = std::format("Unable to start the update helper (Windows error {})", GetLastError());
        return false;
      }

      CloseHandle(process_info.hThread);
      CloseHandle(process_info.hProcess);
      return true;
    }
#else
    bool is_current_process_service() {
      return false;
    }

    bool can_write_install_dir() {
      return false;
    }

    bool spawn_update_script(const release_t &, const std::filesystem::path &, std::string &error) {
      error = "Automatic updates are only available on Windows";
      return false;
    }
#endif

    /**
     * @brief Download, verify, and launch an update in a background thread.
     */
    void perform_apply(release_t release) {
      try {
        const auto root = install_dir();
        if (root.empty()) {
          fail_update("Unable to determine the Apollo installation directory");
          return;
        }

        const auto updates_dir = root / "updates";
        if (!file_handler::make_directory(path_to_utf8(updates_dir))) {
          fail_update("Unable to create the update directory");
          return;
        }

        auto file_name = std::filesystem::path {release.download_name}.filename();
        if (file_name.empty()) {
          file_name = std::filesystem::path {release.download_url}.filename();
        }

        const auto zip_path = updates_dir / file_name;
        std::string error;

        {
          const std::scoped_lock lock {state_mutex};
          if (!state.applying) {
            return;
          }
          state.apply_message = "Downloading update...";
        }

        if (!download_to_file(release.download_url, path_to_utf8(zip_path), error)) {
          fail_update(error);
          return;
        }

        std::string actual_digest;
        if (!sha256_file(path_to_utf8(zip_path), actual_digest, error)) {
          fail_update(error);
          return;
        }

        if (!digest_matches(release.digest, actual_digest)) {
          std::error_code remove_error;
          std::filesystem::remove(zip_path, remove_error);
          fail_update("The downloaded update failed SHA-256 verification");
          return;
        }

        if (!spawn_update_script(release, zip_path, error)) {
          fail_update(error);
          return;
        }

        write_last_result("applying"sv, "Installing update..."sv, release.version);

        {
          const std::scoped_lock lock {state_mutex};
          state.applying = false;
          state.apply_message = "Update started";
        }
      } catch (const std::exception &e) {
        fail_update(std::string {"Update failed: "} + e.what());
      } catch (...) {
        fail_update("Update failed with an unknown error");
      }
    }
  }  // namespace

  bool version_greater(const std::string_view candidate, const std::string_view current) {
    const auto candidate_version = parse_version(candidate);
    const auto current_version = parse_version(current);

    const auto count = std::max(candidate_version.numbers.size(), current_version.numbers.size());
    for (size_t index = 0; index < count; ++index) {
      const auto candidate_number = index < candidate_version.numbers.size() ? candidate_version.numbers[index] : 0;
      const auto current_number = index < current_version.numbers.size() ? current_version.numbers[index] : 0;
      if (candidate_number != current_number) {
        return candidate_number > current_number;
      }
    }

    if (current_version.dirty) {
      return false;
    }
    if (candidate_version.suffix.empty() && current_version.suffix.empty()) {
      return false;
    }
    if (candidate_version.suffix.empty()) {
      return true;
    }
    if (current_version.suffix.empty()) {
      return false;
    }

    return compare_prerelease(candidate_version.suffix, current_version.suffix) > 0;
  }

  std::optional<release_t> release_from_json(const nlohmann::json &release, const bool prerelease) {
    if (!release.is_object()) {
      return std::nullopt;
    }

    const auto tag = release.value("tag_name", std::string {});
    if (tag.empty()) {
      return std::nullopt;
    }

    release_t result;
    result.version = std::string {strip_version_prefix(tag)};
    result.name = release.value("name", tag);
    result.body = release.value("body", std::string {});
    result.html_url = release.value("html_url", std::string {});
    result.prerelease = release.value("prerelease", prerelease);
    result.published_at = release.value("published_at", std::string {});

    if (release.contains("assets") && release["assets"].is_array()) {
      for (const auto &asset : release["assets"]) {
        const auto name = asset.value("name", std::string {});
        if (!name.ends_with(PORTABLE_ASSET_SUFFIX)) {
          continue;
        }

        result.download_url = asset.value("browser_download_url", std::string {});
        result.download_name = name;
        result.digest = asset.value("digest", std::string {});
        result.size = asset.value("size", static_cast<std::int64_t>(0));
        break;
      }
    }

    return result;
  }

  bool digest_matches(const std::string_view expected, const std::string_view actual) {
    auto normalize = [](std::string_view value) {
      if (const auto colon = value.find(':'); colon != std::string_view::npos) {
        value = value.substr(colon + 1);
      }
      std::string output {value};
      std::transform(output.begin(), output.end(), output.begin(), [](const unsigned char character) {
        return static_cast<char>(std::tolower(character));
      });
      return output;
    };

    const auto normalized_expected = normalize(expected);
    const auto normalized_actual = normalize(actual);
    return normalized_expected.size() == 64 &&
           normalized_actual.size() == 64 &&
           normalized_expected == normalized_actual;
  }

  nlohmann::json status() {
    nlohmann::json output;
    output["status"] = true;
    output["current_version"] = std::string {PROJECT_VERSION};
    output["current_dirty"] = std::string_view {PROJECT_VERSION}.contains("dirty");
    output["platform"] = std::string {SUNSHINE_PLATFORM};
    output["notify_pre_releases"] = config::sunshine.notify_pre_releases;
    output["apply_supported"] = apply_supported();
    output["last_result"] = read_last_result();

    {
      const std::scoped_lock lock {state_mutex};
      output["checking"] = state.checking;
      output["applying"] = state.applying;
      output["apply_message"] = state.apply_message;
      output["error"] = state.error;
      output["checked_at"] = state.checked_at.time_since_epoch().count() == 0 ? std::string {} : iso8601(state.checked_at);
      output["stable"] = state.stable ? release_json(*state.stable) : nlohmann::json {nullptr};
      output["prerelease"] = state.prerelease ? release_json(*state.prerelease) : nlohmann::json {nullptr};
      output["update_available"] = state.update.has_value();
      output["update"] = state.update ? release_json(*state.update) : nlohmann::json {nullptr};
      output["can_apply"] =
        apply_supported() &&
        state.update.has_value() &&
        !state.update->download_url.empty() &&
        state.update->download_url.starts_with("https://github.com/") &&
        !state.update->digest.empty() &&
        (!state.update->prerelease || config::sunshine.notify_pre_releases) &&
        !state.applying &&
        !state.checking;
    }

    return output;
  }

  bool check_now() {
    std::unique_lock check_lock {check_mutex, std::try_to_lock};
    if (!check_lock.owns_lock()) {
      return false;
    }

    {
      const std::scoped_lock lock {state_mutex};
      if (state.checking) {
        return false;
      }
      state.checking = true;
      state.error.clear();
    }

    // Every exit path must release the checking flag, including an unexpected
    // allocation or formatting failure inside the JSON/tray code.
    auto checking_guard = util::fail_guard([]() {
      const std::scoped_lock lock {state_mutex};
      state.checking = false;
    });

    try {
      nlohmann::json stable_tree;
      nlohmann::json releases_tree;
      std::string stable_error;
      std::string releases_error;

      const auto stable_ok = http_get_json(RELEASES_LATEST_URL, stable_tree, stable_error);
      const auto releases_ok = http_get_json(RELEASES_URL, releases_tree, releases_error);

      std::optional<release_t> stable;
      std::optional<release_t> prerelease;

      try {
        if (stable_ok) {
          stable = release_from_json(stable_tree, false);
        }
        if (releases_ok && releases_tree.is_array()) {
          for (const auto &release : releases_tree) {
            if (!release.is_object() || release.value("draft", false) || !release.value("prerelease", false)) {
              continue;
            }
            prerelease = release_from_json(release, true);
            if (prerelease) {
              break;
            }
          }
        }
      } catch (const std::exception &e) {
        const std::scoped_lock lock {state_mutex};
        state.error = std::format("Unable to parse release data: {}", e.what());
      }

      std::optional<release_t> update;
      if (stable && version_greater(stable->version, PROJECT_VERSION)) {
        update = stable;
      }
      if (config::sunshine.notify_pre_releases && prerelease &&
          version_greater(prerelease->version, PROJECT_VERSION) &&
          (!update || version_greater(prerelease->version, update->version))) {
        update = prerelease;
      }

      bool notify = false;
      std::string notify_version;

      {
        const std::scoped_lock lock {state_mutex};
        if (stable_ok) {
          state.stable = std::move(stable);
        }
        if (releases_ok) {
          state.prerelease = std::move(prerelease);
        }
        if (stable_ok || releases_ok) {
          state.update = std::move(update);
          state.checked_at = std::chrono::system_clock::now();
          state.error = stable_ok && releases_ok ? std::string {} : (stable_ok ? releases_error : stable_error);
        } else {
          state.error = stable_error.empty() ? releases_error : stable_error;
        }

        if (state.update && state.update->version != state.notified_version) {
          state.notified_version = state.update->version;
          notify_version = state.update->version;
          notify = true;
        }
      }

      if (notify) {
        system_tray::update_tray_update_available(notify_version);
      }

      return stable_ok && releases_ok;
    } catch (const std::exception &e) {
      const std::scoped_lock lock {state_mutex};
      state.error = std::string {"Unable to check for updates: "} + e.what();
      return false;
    } catch (...) {
      const std::scoped_lock lock {state_mutex};
      state.error = "Unable to check for updates";
      return false;
    }
  }

  bool apply_async(const std::string_view version, const bool allow_dirty, std::string &error) {
    if (!apply_supported()) {
      error = "Automatic updates are only available on Windows";
      return false;
    }

    // Serialize update starts and reap a completed worker before replacing it.
    std::scoped_lock apply_lock {apply_mutex};
    if (apply_worker.joinable()) {
      if (!apply_finished.load(std::memory_order_acquire)) {
        error = "An update is already in progress";
        return false;
      }
      apply_worker.join();
    }

    std::optional<release_t> release;
    {
      const std::scoped_lock lock {state_mutex};
      if (state.applying) {
        error = "An update is already in progress";
        return false;
      }
      if (!state.update) {
        error = "No cached update is available; check for updates first";
        return false;
      }
      if (state.update->version != version) {
        error = "The selected update is no longer available";
        return false;
      }
      release = *state.update;
    }

    if (!version_greater(release->version, PROJECT_VERSION)) {
      error = "The selected release is not newer than the installed version";
      return false;
    }
    if (release->download_url.empty() || release->digest.empty()) {
      error = "The release does not include a verified Windows portable package";
      return false;
    }
    if (!release->download_url.starts_with("https://github.com/")) {
      error = "The release download URL is not trusted";
      return false;
    }
    if (release->prerelease && !config::sunshine.notify_pre_releases) {
      error = "Pre-release updates are disabled";
      return false;
    }
    if (std::string_view {PROJECT_VERSION}.contains("dirty") && !allow_dirty) {
      error = "This is a local development build. Confirm the replacement to continue";
      return false;
    }
    if (!can_write_install_dir()) {
      error = "Apollo cannot write to its installation directory; run as a service or administrator";
      return false;
    }

    {
      const std::scoped_lock lock {state_mutex};
      state.applying = true;
      state.apply_message = "Downloading update...";
    }

    release_t selected_release = std::move(*release);
    apply_finished.store(false, std::memory_order_release);
    try {
      apply_worker = std::jthread([release = std::move(selected_release)]() mutable {
        try {
          perform_apply(std::move(release));
        } catch (...) {
          fail_update("Update failed with an unknown error");
        }
        apply_finished.store(true, std::memory_order_release);
      });
    } catch (const std::exception &e) {
      apply_finished.store(true, std::memory_order_release);
      {
        const std::scoped_lock lock {state_mutex};
        state.applying = false;
        state.apply_message.clear();
      }
      error = std::string {"Unable to start the update worker: "} + e.what();
      return false;
    }

    return true;
  }

  void shutdown() {
    std::scoped_lock apply_lock {apply_mutex};
    if (apply_worker.joinable()) {
      apply_worker.join();
    }
  }

  void run(const std::stop_token stop_token) {
    for (int second = 0; second < 15 && !stop_token.stop_requested(); ++second) {
      std::this_thread::sleep_for(1s);
    }

    while (!stop_token.stop_requested()) {
      // check_now is exception-safe, but keep the long-lived checker alive even
      // if a future change introduces a throwing path.
      try {
        check_now();
      } catch (...) {
        const std::scoped_lock lock {state_mutex};
        state.error = "The update checker encountered an unexpected error";
      }

      const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(CHECK_INTERVAL).count();
      for (int second = 0; second < seconds && !stop_token.stop_requested(); second += 5) {
        std::this_thread::sleep_for(5s);
      }
    }
  }
}  // namespace updates
