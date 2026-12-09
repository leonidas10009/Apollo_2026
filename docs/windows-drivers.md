# Windows drivers

Apollo's host and its Windows kernel drivers have separate installation and
update lifecycles. The Windows host installer bundles SudoVDA for virtual
displays. It does not install Apollo HID.

## Apollo HID gamepad driver

Download the x64 UMDF2 + VHF package from the
[Apollo 1.0.10 testing prerelease](https://github.com/leonidas10009/Apollo_2026/releases/tag/v1.0.10-rc.1),
along with its [SHA-256 file](https://github.com/leonidas10009/Apollo_2026/releases/download/v1.0.10-rc.1/SHA256SUMS-Apollo-HID-Driver.txt).
The host can start and stream without this driver. Install it only when using
`gamepad_driver = apollohid`.

On Windows, Apollo checks the latest published stable or testing prerelease
Apollo HID package at startup and once every 24 hours, using the same background
release checker as Apollo host updates. The Home dashboard calls out a newer
driver when one is installed, and Troubleshooting shows the installed and latest
versions. Testing prereleases are explicitly marked as development-signed. Use
**Download driver** to get the package, then install it manually. Apollo does
not install or trust a driver certificate automatically. The Troubleshooting
refresh button performs an immediate check.

1. Extract the ZIP to a folder.
2. Verify the ZIP against the release's `SHA256SUMS-Apollo-HID-Driver.txt`.
   After extraction, verify its files against the included `SHA256SUMS.txt` and
   check `VERSION`.
3. Open an elevated Command Prompt in the extracted folder and run
   `install.bat`.
4. The development-signed package requires an explicit opt-in:
   `install.bat --allow-dev-cert`. This imports the package's development
   certificate into the local machine stores. Use this only on a machine where
   you intentionally trust that certificate. Public releases should replace it
   with a publicly trusted signed package and omit `apollohid-dev.cer`.

To remove the driver, run `uninstall.bat` from the extracted package in an
elevated Command Prompt. Removing Apollo HID does not uninstall Apollo; the host
continues running, but the Apollo HID gamepad backend cannot create controllers
until the driver is installed again.

Run `scripts/package-apollohid-driver.ps1` to build this ZIP independently of
the host, or `scripts/package-release.ps1` to build the host and driver assets
together. The driver build rebuilds `apollohid_package` from the private
`apollo HID` source repository using the production ACL, signs the generated
files with a local development certificate (CurrentUser store first, then
LocalMachine), and never installs the driver. The matching public certificate
is included in the ZIP for explicit opt-in installation. It checks that the
package version matches the INF, the vendored client/core and both DLL
resources. It produces these three files for the Apollo GitHub release:

- `Apollo-HID-Driver-win64.zip`
- `SHA256SUMS-Apollo-HID-Driver.txt`
- `Apollo-HID-Driver-release.json`

Upload all three assets to the same **published** GitHub release as the host.
The checker selects the highest driver version across stable and prerelease
releases. The manifest is required for Apollo's daily driver version check; it
contains the driver version, ZIP filename, ZIP SHA-256 and size. The server
matches its digest and size against GitHub's release asset metadata before it
announces an update. For example, from the artifact directory:

```powershell
  gh release upload v1.0.10-rc.1 `
  .\Apollo-HID-Driver-win64.zip `
  .\SHA256SUMS-Apollo-HID-Driver.txt `
  .\Apollo-HID-Driver-release.json
```

Replace the example tag with the Apollo release tag being published.
Do not upload only the ZIP: without the manifest, the server will not report a
driver version or offer the package. Verify the SHA file and ZIP after upload.
The prepared `v1.0.10-rc.1` / driver `0.1.6.0` candidate is a testing
prerelease signed by a development certificate. It is for controlled manual
installations only; do not describe it as production-ready. A stable/general
release requires a publicly trusted code-signing certificate and the remaining
gates in the private driver's `docs/PRODUCTION-READINESS.md`.
