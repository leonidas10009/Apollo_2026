# Apollo HID vendored client/core

This directory is a **pinned, vendored copy** of the Apollo HID client and
portable core used by the Apollo host build.

- Upstream: `https://github.com/leonidas10009/apollo-HID` (private)
- Client/core version: **0.8.0**
- Driver package expected by the host: **0.1.6.0**
- License: MIT (see `LICENSE`); third-party notices in `THIRD_PARTY.md`.

## Why it is vendored

The host must be reproducible from a clean checkout and from CI. The previous
build resolved the Apollo HID client from a sibling `../../../../apollo HID`
directory and silently disabled the backend when that directory was absent.
`libs/apollo-input` now prefers this copy and release/CI builds fail if the
backend is requested but unavailable.

## Syncing

1. Build and test the upstream Apollo HID tree.
2. Copy `include/apollo/hid`, `src/client` and `src/core` here.
3. Update `VERSION` and the driver bundle in
   `src_assets/windows/drivers/apollohid`.
4. Rebuild the host and run `ctest`.

Do not edit these files directly; make the change upstream and re-vendor.
