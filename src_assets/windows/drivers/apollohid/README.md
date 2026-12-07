# Apollo HID driver package

This directory contains the Windows UMDF2 + VHF driver package for the optional
Apollo HID gamepad backend (`gamepad_driver = apollohid`).

`install.bat` creates the root-enumerated device `ROOT\APOLLO_HID` and installs
the driver with `nefconc.exe`. The XUSB companion (`ROOT\APOLLO_XUSB360`) is
created on demand by the Apollo HID client for Xbox profiles. `uninstall.bat`
removes the devices and the published driver package.

## Development certificate is opt-in

This copy is signed with a local development certificate. `install.bat` will
**not** trust it unless it is invoked with:

```bat
install.bat --allow-dev-cert
```

The Apollo NSIS component passes that flag only when the installer is built with
`-DAPOLLO_HID_BUNDLE_ALLOW_DEV_CERT=ON`. The default is `OFF`, so a normal
release installer cannot silently add a development root CA. For public
distribution, replace this package with an OV/SignPath-signed one and remove
`apollohid-dev.cer`; `install.bat` then installs it without importing a local
certificate.

## Contents and provenance

| File | Version | SHA-256 |
|---|---|---|
| `apollohid.inf` | 0.1.5.9 (INF `DriverVer` 2026-12-07) | `BEA43B99CC03FFA64ADDFE1BCA6B274579DF6373BA599D71654105BC548B8E56` |
| `apollohid_umdf.dll` | 0.1.5.9 | `01BFA932B906D26EA07BCE554BCCCEA88DBE55AE99CC1FF7591EDDC9EDBF1A68` |
| `apollo_xusb360.dll` | 0.1.5.9 | `DBA7672D91951236329DFDA9546C64E06E5FF797D2192F5D7C9A58505F70337A` |
| `apollohid.cat` | 0.1.5.9 | `5A2C7DD755E6A9C64B13CE515064B2E5C256A14BF99DAA7B37A86A375FC479C6` |
| `apollohid-dev.cer` | local development | `FF952259AC72888FCA2A5E7D61D60560D7A90A96CDFD73C6B630A9BD13D0B01B` |
| `nefconc.exe` | 1.21.1 | `6AAE68269FC7BF3C2EC7B932B7D36248200E1F421513D6770E5F85DEBC89588A` |

`SHA256SUMS.txt` contains the same hashes for automated verification.

The main HID control interface uses the production ACL:

```inf
HKR,,DeviceType,0x00010001,0x00000022
HKR,,Security,,"D:P(A;;GA;;;SY)(A;;GA;;;BA)"
```

The XUSB companion intentionally keeps `WD` (Everyone) access so `xinput1_4`
can open it from the game process. See `apollo HID/docs/SECURITY.md`.

The local certificate is `CN=Apollo HID Local Development`, SHA-1 thumbprint
`F04411A190DD962C25276DADC7A780AE6E816EA2`, valid 2026-12-07 to 2029-12-07.
`nefconc.exe` is the official
[nefarius/nefcon](https://github.com/nefarius/nefcon/releases/tag/v1.21.1)
`x64/nefconc.exe`, the same binary already bundled with SudoVDA.

## Licenses

- Apollo HID: MIT.
- nefcon: MIT (Copyright Nefarius Software Solutions e.U.).

Apollo links the Apollo HID client/core statically. Distributing Apollo binaries
therefore requires the corresponding source for that GPL-3.0 work; the driver
package in this directory is a separate MIT-licensed binary loaded by Windows.

## Distribution note

This package is development-signed so it can be installed at zero cost on a
controlled machine. For broad public distribution, replace it with a package
signed by SignPath Foundation (public repository) or a standard OV certificate;
see `apollo HID/docs/SIGNING.md`. Do not ship the development certificate in a
public release.
