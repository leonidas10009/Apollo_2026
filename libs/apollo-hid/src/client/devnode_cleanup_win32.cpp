/**
 * @file src/client/devnode_cleanup_win32.cpp
 * @brief Remove non-present Apollo VHF devnodes through SetupAPI.
 *
 * VhfDelete only reports the virtual device as missing; Windows keeps the PnP
 * devnode (and its HID child) in the registry as a non-present Code 45 entry.
 * The supported cleanup is SetupDiCallClassInstaller(DIF_REMOVE), which is what
 * Device Manager and DevCon use to uninstall a device. This file deliberately
 * avoids pnputil/devcon so the host service can perform the cleanup in-process.
 */
#include <apollo/hid/devnode_cleanup.hpp>

#include "devnode_cleanup_policy.hpp"

#ifdef _WIN32

  #include <windows.h>
  #include <setupapi.h>
  #include <cfgmgr32.h>

  #include <algorithm>
  #include <cwchar>
  #include <cwctype>
  #include <iterator>
  #include <mutex>
  #include <string>
  #include <string_view>
  #include <utility>
  #include <vector>

namespace apollo::hid {
  namespace {

    constexpr std::wstring_view XUSB_HARDWARE_ID = L"ROOT\\APOLLO_XUSB360";

    /// DEVPKEY_Device_Parent. Declared locally so this translation unit does
    /// not need initguid.h (which would duplicate the devpkey definitions).
    constexpr DEVPROPKEY PARENT_PROPERTY = {
      {0x4340a6c5, 0x93fa, 0x4706, {0x97, 0x2c, 0x7b, 0x64, 0x80, 0x08, 0xa5, 0xa7}},
      8,
    };

    /// DEVPKEY_Device_ContainerId.
    constexpr DEVPROPKEY CONTAINER_PROPERTY = {
      {0x8c7ed206, 0x3f8a, 0x4827, {0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c}},
      2,
    };

    /**
     * @brief One enumerated devnode.
     */
    struct Devnode {
      std::wstring instance_id;  ///< PnP instance ID.
      std::wstring parent_id;  ///< Parent instance ID, when available.
      std::vector<std::wstring> hardware_ids;  ///< Hardware IDs, for orphan mode.
      GUID container {};  ///< Device container, inherited by the HID child.
      bool has_container = false;  ///< True when container is valid.
      bool present = false;  ///< True when the devnode is currently present.
    };

    /**
     * @brief Case-insensitive character comparison for ASCII device IDs.
     */
    bool equal_ascii(wchar_t left, wchar_t right) noexcept {
      return detail::equal_ascii(left, right);
    }

    /**
     * @brief Check whether a device ID contains a token.
     */
    bool contains(std::wstring_view text, std::wstring_view token) noexcept {
      return detail::contains_ascii(text, token);
    }

    /**
     * @brief Check whether the devnode is currently present.
     *
     * CM_Get_DevNode_Status fails with CR_NO_SUCH_DEVINST for a phantom. A
     * present device with a non-zero problem code (for example Error 10) is
     * still present and must never be removed by this helper.
     */
    bool is_present(DEVINST instance) noexcept {
      DWORD status = 0;
      DWORD problem = 0;
      const auto result = CM_Get_DevNode_Status(&status, &problem, instance, 0);
      if (result == CR_NO_SUCH_DEVINST) {
        return false;
      }
      if (result != CR_SUCCESS) {
        // An unknown status is not proof that the devnode is absent. Treat it
        // as present so a transient SetupAPI/CM error can never cause a live
        // Apollo controller to be removed.
        return true;
      }
      return problem != 45;  // CM_PROB_PHANTOM
    }

    /**
     * @brief Read DEVPKEY_Device_Parent for a devnode.
     */
    std::wstring read_parent(HDEVINFO set, SP_DEVINFO_DATA &info) {
      DEVPROPTYPE type = 0;
      DWORD required = 0;
      if (!SetupDiGetDevicePropertyW(set,
                                     &info,
                                     &PARENT_PROPERTY,
                                     &type,
                                     nullptr,
                                     0,
                                     &required,
                                     0) ||
          required < sizeof(wchar_t)) {
        return {};
      }

      std::vector<wchar_t> buffer(required / sizeof(wchar_t) + 1, L'\0');
      if (!SetupDiGetDevicePropertyW(set,
                                     &info,
                                     &PARENT_PROPERTY,
                                     &type,
                                     reinterpret_cast<PBYTE>(buffer.data()),
                                     static_cast<DWORD>(buffer.size() * sizeof(wchar_t)),
                                     &required,
                                     0) ||
          type != DEVPROP_TYPE_STRING) {
        return {};
      }
      return buffer.data();
    }

    /**
     * @brief Read DEVPKEY_Device_ContainerId for a devnode.
     */
    bool read_container(HDEVINFO set, SP_DEVINFO_DATA &info, GUID &value) {
      DEVPROPTYPE type = 0;
      DWORD required = 0;
      GUID buffer {};
      if (!SetupDiGetDevicePropertyW(set,
                                     &info,
                                     &CONTAINER_PROPERTY,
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
     * @brief Read the multi-sz hardware IDs of a devnode.
     */
    std::vector<std::wstring> read_hardware_ids(HDEVINFO set, SP_DEVINFO_DATA &info) {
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
     * @brief Check whether the hardware IDs carry one of the Apollo profiles.
     *
     * Used only by the explicit orphan-recovery mode. Normal teardown matches
     * the parent container, which is namespaced and unique.
     */
    bool has_apollo_hardware_id(const std::vector<std::wstring> &ids) noexcept {
      std::vector<std::wstring_view> views;
      views.reserve(ids.size());
      for (const auto &id : ids) {
        views.emplace_back(id);
      }
      return detail::has_apollo_profile_hardware_id(views);
    }

    /**
     * @brief Check whether one hardware ID matches exactly.
     *
     * @param ids Hardware IDs of one devnode.
     * @param expected Expected hardware ID.
     * @return True when any ID matches case-insensitively.
     */
    bool has_hardware_id(const std::vector<std::wstring> &ids,
                         std::wstring_view expected) noexcept {
      return std::any_of(ids.begin(), ids.end(), [expected](const auto &id) {
        return id.size() == expected.size() &&
               std::equal(id.begin(), id.end(), expected.begin(), equal_ascii);
      });
    }

    /**
     * @brief Check whether a devnode is an Apollo XUSB software device.
     *
     * The instance ID alone is not enough: it must also carry the Apollo XUSB
     * hardware ID, so a different product that happens to use the same
     * `APOLLO` prefix is never removed.
     *
     * @param device Enumerated devnode.
     * @return True for a non-present Apollo XUSB devnode.
     */
    bool is_apollo_xusb(const Devnode &device) noexcept {
      return !device.present &&
             detail::is_apollo_xusb_instance(device.instance_id) &&
             has_hardware_id(device.hardware_ids, XUSB_HARDWARE_ID);
    }

    /**
     * @brief Check whether two GUIDs are equal.
     */
    bool same_guid(const GUID &left, const GUID &right) noexcept {
      return left.Data1 == right.Data1 && left.Data2 == right.Data2 &&
             left.Data3 == right.Data3 &&
             std::equal(std::begin(left.Data4), std::end(left.Data4), std::begin(right.Data4));
    }

    /**
     * @brief Enumerate all devnodes, including non-present ones.
     *
     * @param devices Receives the enumeration.
     * @return True when the SetupAPI enumeration succeeded.
     */
    bool enumerate_all(std::vector<Devnode> &devices) {
      HDEVINFO set = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES);
      if (set == INVALID_HANDLE_VALUE) {
        return false;
      }

      for (DWORD index = 0;; ++index) {
        SP_DEVINFO_DATA info {};
        info.cbSize = sizeof(info);
        if (!SetupDiEnumDeviceInfo(set, index, &info)) {
          break;
        }

        wchar_t id[MAX_DEVICE_ID_LEN] {};
        if (CM_Get_Device_IDW(info.DevInst, id, MAX_DEVICE_ID_LEN, 0) != CR_SUCCESS) {
          continue;
        }

        Devnode device;
        device.instance_id = id;
        device.present = is_present(info.DevInst);
        if (!device.present) {
          if (detail::is_vhf_child_instance(device.instance_id)) {
            device.parent_id = read_parent(set, info);
            device.hardware_ids = read_hardware_ids(set, info);
            device.has_container = read_container(set, info, device.container);
          } else if (detail::is_vhf_parent_instance(device.instance_id)) {
            device.has_container = read_container(set, info, device.container);
          } else if (detail::is_apollo_xusb_instance(device.instance_id)) {
            device.hardware_ids = read_hardware_ids(set, info);
          }
        }
        devices.push_back(std::move(device));
      }

      SetupDiDestroyDeviceInfoList(set);
      return true;
    }

    /**
     * @brief Check whether an instance ID is an Apollo VHF parent.
     */
    bool is_apollo_parent(std::wstring_view instance_id,
                          std::wstring_view identity_filter) noexcept {
      return detail::is_apollo_vhf_parent_instance(instance_id, identity_filter);
    }

    /**
     * @brief Result of removing one devnode.
     */
    enum class RemoveOutcome {
      removed,
      skipped,
      failed,
    };

    /**
     * @brief Remove one non-present devnode with DIF_REMOVE.
     *
     * Re-checks presence after opening the devnode: another thread may have
     * recreated the same identity between enumeration and removal. A present
     * device is always skipped, even if it was a phantom when enumerated.
     *
     * @param instance_id Device instance ID.
     * @return Removal outcome.
     */
    RemoveOutcome remove_one(std::wstring_view instance_id) {
      HDEVINFO set = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES);
      if (set == INVALID_HANDLE_VALUE) {
        return RemoveOutcome::failed;
      }

      SP_DEVINFO_DATA info {};
      info.cbSize = sizeof(info);
      const std::wstring id(instance_id);
      if (!SetupDiOpenDeviceInfoW(set, id.c_str(), nullptr, 0, &info)) {
        const auto error = GetLastError();
        SetupDiDestroyDeviceInfoList(set);
        // A concurrent cleanup may have removed it already.
        return error == ERROR_NO_SUCH_DEVINST || error == ERROR_NOT_FOUND
                 ? RemoveOutcome::removed
                 : RemoveOutcome::failed;
      }

      if (is_present(info.DevInst)) {
        SetupDiDestroyDeviceInfoList(set);
        return RemoveOutcome::skipped;
      }

      bool ok = SetupDiCallClassInstaller(DIF_REMOVE, set, &info) != FALSE;
      if (!ok) {
        const auto error = GetLastError();
        ok = error == ERROR_NO_SUCH_DEVINST || error == ERROR_NOT_FOUND;
      }
      SetupDiDestroyDeviceInfoList(set);
      return ok ? RemoveOutcome::removed : RemoveOutcome::failed;
    }

    /**
     * @brief Serialize full cleanup passes within this process.
     *
     * The host runs a periodic reaper while device teardown may also be
     * removing a devnode. Sharing one mutex avoids two SetupAPI walks racing
     * on the same parent/child pair.
     *
     * @return Process-wide cleanup mutex.
     */
    std::mutex &cleanup_mutex() {
      static std::mutex mutex;
      return mutex;
    }

  }  // namespace

  std::size_t count_nonpresent_devnodes() {
    std::vector<Devnode> devices;
    if (!enumerate_all(devices)) {
      return 0;
    }
    return static_cast<std::size_t>(
      std::count_if(devices.begin(), devices.end(), [](const auto &device) {
        return !device.present;
      }));
  }

  std::size_t count_openable_nonpresent_devnodes() {
    std::vector<Devnode> devices;
    if (!enumerate_all(devices)) {
      return 0;
    }

    std::size_t opened = 0;
    for (const auto &device : devices) {
      if (device.present) {
        continue;
      }
      HDEVINFO set = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES);
      if (set == INVALID_HANDLE_VALUE) {
        continue;
      }
      SP_DEVINFO_DATA info {};
      info.cbSize = sizeof(info);
      if (SetupDiOpenDeviceInfoW(set, device.instance_id.c_str(), nullptr, 0, &info)) {
        ++opened;
      }
      SetupDiDestroyDeviceInfoList(set);
    }
    return opened;
  }

  namespace {

    PhantomCleanupResult cleanup_orphan_apollo_children_unlocked(bool execute) {
      PhantomCleanupResult result;
      std::vector<Devnode> devices;
      if (!enumerate_all(devices)) {
        result.enumeration_failed = true;
        return result;
      }

      std::vector<std::wstring> targets;
      for (const auto &device : devices) {
        if (device.present || !detail::is_vhf_child_instance(device.instance_id) ||
            !has_apollo_hardware_id(device.hardware_ids)) {
          continue;
        }
        // Only the documented orphan shape: no parent or root re-parenting.
        if (!device.parent_id.empty() && !contains(device.parent_id, L"HTREE\\ROOT\\0")) {
          continue;
        }
        targets.push_back(device.instance_id);
      }

      result.matched = targets.size();
      if (!execute) {
        return result;
      }
      for (const auto &target : targets) {
        switch (remove_one(target)) {
          case RemoveOutcome::removed:
            ++result.removed;
            break;
          case RemoveOutcome::failed:
            ++result.failed;
            break;
          case RemoveOutcome::skipped:
            break;
        }
      }
      return result;
    }

    PhantomCleanupResult cleanup_apollo_phantoms_unlocked(std::wstring_view identity_filter,
                                                          bool execute) {
      PhantomCleanupResult result;
      std::vector<Devnode> devices;
      if (!enumerate_all(devices)) {
        result.enumeration_failed = true;
        return result;
      }

      std::vector<std::wstring> parents;
      std::vector<GUID> parent_containers;
      for (const auto &device : devices) {
        if (!device.present && is_apollo_parent(device.instance_id, identity_filter)) {
          parents.push_back(device.instance_id);
          if (device.has_container) {
            parent_containers.push_back(device.container);
          }
        }
      }

      std::vector<std::wstring> xusb;
      if (identity_filter.empty()) {
        for (const auto &device : devices) {
          if (is_apollo_xusb(device)) {
            xusb.push_back(device.instance_id);
          }
        }
      }

      std::vector<std::wstring> children;
      for (const auto &device : devices) {
        if (device.present || !detail::is_vhf_child_instance(device.instance_id)) {
          continue;
        }

        // The child inherits the parent's ContainerID. This is more reliable
        // than DEVPKEY_Device_Parent, which can be reset to HTREE\ROOT\0 when
        // the VHF parent is removed.
        const auto container_match = device.has_container &&
          std::any_of(parent_containers.begin(), parent_containers.end(), [&](const auto &candidate) {
            return same_guid(candidate, device.container);
          });

        const auto parent_match = !device.parent_id.empty() &&
          std::find_if(parents.begin(), parents.end(), [&](const auto &candidate) {
            return candidate.size() == device.parent_id.size() &&
                   std::equal(candidate.begin(), candidate.end(), device.parent_id.begin(), equal_ascii);
          }) != parents.end();

        if (container_match || parent_match) {
          children.push_back(device.instance_id);
        }
      }

      result.matched = children.size() + parents.size() + xusb.size();
      if (!execute) {
        return result;
      }

      // Remove the HID children first, then the VHF parents. DIF_REMOVE on a
      // parent does not guarantee that non-present children are removed.
      const auto apply = [&result](std::wstring_view id) {
        switch (remove_one(id)) {
          case RemoveOutcome::removed:
            ++result.removed;
            break;
          case RemoveOutcome::failed:
            ++result.failed;
            break;
          case RemoveOutcome::skipped:
            break;
        }
      };

      for (const auto &child : children) {
        apply(child);
      }
      for (const auto &parent : parents) {
        apply(parent);
      }
      for (const auto &instance : xusb) {
        apply(instance);
      }
      return result;
    }

    /**
     * @brief Reap every stale Apollo devnode with one SetupAPI enumeration.
     *
     * The periodic host reaper calls this while it is idle. Walking the device
     * tree once for parents, attached children and orphan children keeps the
     * background cost to one enumeration per pass.
     *
     * @param include_orphans Also remove root-parented Apollo VHF children.
     * @param execute false performs a dry run.
     * @return Combined counts for the pass.
     */
    PhantomReapResult reap_stale_devnodes_unlocked(bool include_orphans, bool execute) {
      PhantomReapResult result;
      if (!include_orphans) {
        result.orphans_skipped = true;
      }

      std::vector<Devnode> devices;
      if (!enumerate_all(devices)) {
        result.phantoms.enumeration_failed = true;
        if (include_orphans) {
          result.orphans.enumeration_failed = true;
        }
        result.xusb.enumeration_failed = true;
        return result;
      }

      std::vector<std::wstring> parents;
      std::vector<GUID> parent_containers;
      for (const auto &device : devices) {
        if (!device.present && is_apollo_parent(device.instance_id, {})) {
          parents.push_back(device.instance_id);
          if (device.has_container) {
            parent_containers.push_back(device.container);
          }
        }
      }

      std::vector<std::wstring> xusb;
      for (const auto &device : devices) {
        if (is_apollo_xusb(device)) {
          xusb.push_back(device.instance_id);
        }
      }

      std::vector<std::wstring> attached_children;
      std::vector<std::wstring> orphan_children;
      for (const auto &device : devices) {
        if (device.present || !detail::is_vhf_child_instance(device.instance_id)) {
          continue;
        }

        const auto container_match = device.has_container &&
          std::any_of(parent_containers.begin(), parent_containers.end(), [&](const auto &candidate) {
            return same_guid(candidate, device.container);
          });

        const auto parent_match = !device.parent_id.empty() &&
          std::find_if(parents.begin(), parents.end(), [&](const auto &candidate) {
            return candidate.size() == device.parent_id.size() &&
                   std::equal(candidate.begin(), candidate.end(), device.parent_id.begin(), equal_ascii);
          }) != parents.end();

        if (container_match || parent_match) {
          attached_children.push_back(device.instance_id);
        } else if (include_orphans && has_apollo_hardware_id(device.hardware_ids) &&
                   (device.parent_id.empty() || contains(device.parent_id, L"HTREE\\ROOT\\0"))) {
          orphan_children.push_back(device.instance_id);
        }
      }

      result.phantoms.matched = parents.size() + attached_children.size();
      result.orphans.matched = orphan_children.size();
      result.xusb.matched = xusb.size();
      if (!execute) {
        return result;
      }

      const auto apply = [](std::wstring_view id, PhantomCleanupResult &stats) {
        switch (remove_one(id)) {
          case RemoveOutcome::removed:
            ++stats.removed;
            break;
          case RemoveOutcome::failed:
            ++stats.failed;
            break;
          case RemoveOutcome::skipped:
            break;
        }
      };

      for (const auto &child : attached_children) {
        apply(child, result.phantoms);
      }
      for (const auto &child : orphan_children) {
        apply(child, result.orphans);
      }
      for (const auto &parent : parents) {
        apply(parent, result.phantoms);
      }
      for (const auto &instance : xusb) {
        apply(instance, result.xusb);
      }
      return result;
    }

  }  // namespace

  PhantomCleanupResult cleanup_orphan_apollo_children(bool execute) {
    std::lock_guard lock(cleanup_mutex());
    return cleanup_orphan_apollo_children_unlocked(execute);
  }

  PhantomCleanupResult cleanup_apollo_phantoms(std::wstring_view identity_filter,
                                               bool execute) {
    std::lock_guard lock(cleanup_mutex());
    return cleanup_apollo_phantoms_unlocked(identity_filter, execute);
  }

  PhantomReapResult reap_stale_devnodes(bool include_orphans, bool execute) {
    std::lock_guard lock(cleanup_mutex());
    return reap_stale_devnodes_unlocked(include_orphans, execute);
  }

}  // namespace apollo::hid

#endif  // _WIN32
