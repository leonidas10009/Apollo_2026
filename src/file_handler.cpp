/**
 * @file file_handler.cpp
 * @brief Definitions for file handling functions.
 */

// standard includes
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <system_error>

#ifdef _WIN32
  #include <io.h>
  #include <windows.h>
#else
  #include <unistd.h>
#endif

// local includes
#include "file_handler.h"
#include "logging.h"

namespace file_handler {
  std::string get_parent_directory(const std::string &path) {
    // remove any trailing path separators
    std::string trimmed_path = path;
    while (!trimmed_path.empty() && trimmed_path.back() == '/') {
      trimmed_path.pop_back();
    }

    std::filesystem::path p(trimmed_path);
    return p.parent_path().string();
  }

  bool make_directory(const std::string &path) {
    // first, check if the directory already exists
    std::error_code error;
    if (std::filesystem::exists(path, error)) {
      return !error;
    }
    if (error) {
      BOOST_LOG(warning) << "Couldn't inspect directory [" << path << "]: " << error.message();
      return false;
    }

    std::filesystem::create_directories(path, error);
    return !error;
  }

  std::string read_file(const char *path) {
    if (!path) {
      return {};
    }

    std::error_code error;
    if (!std::filesystem::exists(path, error) || error) {
      BOOST_LOG(debug) << "Missing file: " << path;
      return {};
    }

    std::ifstream in(path);
    return std::string {(std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()};
  }

  int write_file(const char *path, const std::string_view &contents) {
    std::ofstream out(path);

    if (!out.is_open()) {
      return -1;
    }

    out << contents;

    return out.good() ? 0 : -1;
  }

  namespace {
    /**
     * @brief Implementation of the atomic write operation.
     *
     * Kept separate so the public function can convert every filesystem or
     * allocation exception into the documented `-1` return value.
     */
    int write_file_atomic_impl(const char *path, const std::string_view &contents, bool backup) {
      if (!path || *path == '\0') {
        return -1;
      }

      // Serialize atomic writers even when callers do not share a resource-specific
      // mutex. This keeps the shared `.tmp` sibling collision-free.
      static std::mutex write_mutex;
      std::scoped_lock lock {write_mutex};

      std::error_code ec;
      const std::filesystem::path target(path);
      const auto parent = target.parent_path();
      if (!parent.empty() && !std::filesystem::exists(parent, ec)) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
          BOOST_LOG(error) << "Couldn't create directory [" << parent.string() << "]: " << ec.message();
          return -1;
        }
      }

      // Keep the temporary file next to the destination so the final rename stays
      // on the same volume and is atomic with respect to readers.
      std::filesystem::path temp = target;
      temp += ".tmp";

      std::FILE *file = std::fopen(temp.string().c_str(), "wb");
      if (!file) {
        BOOST_LOG(error) << "Couldn't open temporary file [" << temp.string() << "] for writing";
        return -1;
      }

      bool ok = true;
      if (!contents.empty() && std::fwrite(contents.data(), 1, contents.size(), file) != contents.size()) {
        ok = false;
      }
      if (ok && std::fflush(file) != 0) {
        ok = false;
      }
#ifdef _WIN32
      if (ok && _commit(_fileno(file)) != 0) {
        ok = false;
      }
#else
      if (ok && fsync(fileno(file)) != 0) {
        ok = false;
      }
#endif
      if (std::fclose(file) != 0) {
        ok = false;
      }

      if (!ok) {
        BOOST_LOG(error) << "Couldn't flush temporary file [" << temp.string() << "]";
        std::filesystem::remove(temp, ec);
        return -1;
      }

      if (backup && std::filesystem::exists(target, ec) && !ec) {
        std::filesystem::path backup_path = target;
        backup_path += ".bak";
        std::filesystem::copy_file(
          target,
          backup_path,
          std::filesystem::copy_options::overwrite_existing,
          ec
        );
        if (ec) {
          // A missing backup must not turn a successful primary write into a
          // failed request; log it so the operator can investigate permissions.
          BOOST_LOG(warning) << "Couldn't create backup [" << backup_path.string() << "]: " << ec.message();
          ec.clear();
        }
      }

#ifdef _WIN32
      if (!MoveFileExW(
            temp.wstring().c_str(),
            target.wstring().c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        BOOST_LOG(error) << "Couldn't replace [" << target.string() << "]: error " << GetLastError();
        std::filesystem::remove(temp, ec);
        return -1;
      }
#else
      if (std::rename(temp.string().c_str(), target.string().c_str()) != 0) {
        BOOST_LOG(error) << "Couldn't replace [" << target.string() << "]";
        std::filesystem::remove(temp, ec);
        return -1;
      }
#endif

      return 0;
    }
  }  // namespace

  int write_file_atomic(const char *path, const std::string_view &contents, bool backup) {
    try {
      return write_file_atomic_impl(path, contents, backup);
    } catch (const std::exception &e) {
      BOOST_LOG(error) << "Atomic write failed: " << e.what();
      return -1;
    } catch (...) {
      BOOST_LOG(error) << "Atomic write failed";
      return -1;
    }
  }
}  // namespace file_handler
