/**
 * @file include/apollo/hid/devnode_cleanup.hpp
 * @brief Remove Apollo VHF devnodes that Windows left as non-present.
 *
 * VHF deletes the virtual device when the client closes it, but Windows keeps
 * the PnP devnode registry information as a non-present (Code 45) entry unless
 * the application explicitly calls the device installer. Over time this fills
 * Device Manager and the PnP registry with dead controllers.
 *
 * This helper is the supported user-mode cleanup: it removes only non-present
 * VHF parents whose instance ID carries the reserved Apollo namespace, plus
 * their non-present HID children. Present devices and physical controllers are
 * never touched. The explicit orphan mode matches Apollo profile hardware IDs
 * because an orphan child has lost its namespaced parent; that heuristic can
 * also match another virtual-HID product, so orphan removal is manual/opt-in.
 * The caller needs administrator/SYSTEM privileges (SeLoadDriverPrivilege).
 */
#pragma once

#if defined(_WIN32)

  #include <cstddef>
  #include <string_view>

namespace apollo::hid {

  /**
   * @brief Result of a phantom cleanup pass.
   */
  struct PhantomCleanupResult {
    std::size_t matched = 0;  ///< Non-present Apollo devnodes selected.
    std::size_t removed = 0;  ///< Devnodes removed successfully.
    std::size_t failed = 0;  ///< Devnodes that could not be removed.
    bool enumeration_failed = false;  ///< The PnP enumeration itself failed.
  };

  /**
   * @brief Combined result of one periodic stale-devnode reap.
   */
  struct PhantomReapResult {
    PhantomCleanupResult phantoms;  ///< Apollo VHF parent/child pass.
    PhantomCleanupResult orphans;  ///< Orphan VHF child pass.
    PhantomCleanupResult xusb;  ///< Apollo XUSB software-device pass.
    bool orphans_skipped = false;  ///< True when the orphan pass was disabled.

    /**
     * @brief Total devnodes removed by every pass.
     *
     * @return Removed count.
     */
    [[nodiscard]] std::size_t removed() const noexcept {
      return phantoms.removed + orphans.removed + xusb.removed;
    }

    /**
     * @brief Total removal failures reported by every pass.
     *
     * @return Failure count.
     */
    [[nodiscard]] std::size_t failed() const noexcept {
      return phantoms.failed + orphans.failed + xusb.failed;
    }

    /**
     * @brief Whether any SetupAPI enumeration failed.
     *
     * @return True when a pass could not enumerate devices.
     */
    [[nodiscard]] bool enumeration_failed() const noexcept {
      return phantoms.enumeration_failed || orphans.enumeration_failed ||
             xusb.enumeration_failed;
    }
  };

  /**
   * @brief Remove non-present Apollo VHF and XUSB devnodes.
   *
   * This covers the VHF HID parents and children plus the
   * `SWD\ROOT\APOLLO000x` software devices created by the XUSB companion.
   * Present devices and non-Apollo devices are never touched.
   *
   * @param identity_filter Optional `APOLLO-HID-<32 hex>` suffix for the VHF
   *        parent pass. An empty filter removes every non-present Apollo VHF
   *        and XUSB devnode. A non-empty filter removes only that VHF identity
   *        and leaves XUSB phantoms alone.
   * @param execute false performs a dry run: counts matches without removing.
   * @return Counts for the pass. Callers should not treat a non-zero failed
   *         count as a fatal error when running without administrator rights;
   *         the cleanup is best effort.
   */
  PhantomCleanupResult cleanup_apollo_phantoms(std::wstring_view identity_filter = {},
                                               bool execute = true);

  /**
   * @brief Remove orphan Apollo VHF HID children with no parent.
   *
   * Older runs and raw-IOCTL tests can leave non-present
   * `HID\HID_DEVICE_SYSTEM_VHF\...` children whose recorded parent is
   * `HTREE\ROOT\0`. They cannot be matched through the parent container, so
   * this explicit recovery mode matches their hardware IDs against the Apollo
   * profile set (1209:0001, 054C:09CC/0CE6/0DF2, 045E:02D1/0B12/0B00,
   * 057E:2009, 28DE:1142/1205). It never touches present devices.
   *
   * @param execute false performs a dry run.
   * @return Counts for the pass.
   */
  PhantomCleanupResult cleanup_orphan_apollo_children(bool execute = true);

  /**
   * @brief Run one complete stale-devnode reap pass.
   *
   * This is the entry point for a host-side periodic reaper. It removes
   * non-present Apollo VHF parents and their HID children and finally removes
   * non-present `SWD\ROOT\APOLLO000x` XUSB software devices. The whole pass is
   * serialized with the other cleanup functions so a periodic reaper and a
   * client teardown cannot remove the same devnode concurrently.
   *
   * Orphan children have lost their namespaced parent, so the only available
   * marker is their Apollo-profile hardware ID. Because another VHF product
   * can use the same IDs, the automatic reaper keeps this pass disabled by
   * default. Use the explicit `cleanup_orphan_apollo_children()` tool with a
   * dry run for crash recovery.
   *
   * @param include_orphans Also run the ambiguous orphan-child pass.
   * @param execute false performs a dry run.
   * @return Combined counts for the pass.
   */
  PhantomReapResult reap_stale_devnodes(bool include_orphans = false,
                                        bool execute = true);

  /**
   * @brief Count every non-present devnode visible to SetupAPI.
   *
   * Diagnostic helper used to verify that the enumeration sees phantoms on a
   * machine. It never modifies the system.
   *
   * @return Number of non-present devnodes, or 0 when enumeration fails.
   */
  std::size_t count_nonpresent_devnodes();

  /**
   * @brief Count non-present devnodes that SetupDiOpenDeviceInfo can open.
   *
   * This is a read-only probe of the exact handle path used by the removal
   * step. It must return the same count as count_nonpresent_devnodes() on a
   * healthy machine; a lower value means the removal path cannot address some
   * phantoms and the cleanup would report failures.
   *
   * @return Number of non-present devnodes that opened successfully.
   */
  std::size_t count_openable_nonpresent_devnodes();

}  // namespace apollo::hid

#endif  // _WIN32
