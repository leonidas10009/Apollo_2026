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

The Apollo host installer does not install this driver. The standalone driver
ZIP keeps this explicit opt-in and its install/uninstall scripts. For public
distribution, replace this package with a publicly trusted signed one and remove
`apollohid-dev.cer`; `install.bat` then installs it without importing a local
certificate.

## Contents and provenance

| File | Version | SHA-256 |
|---|---|---|
| `apollohid.inf` | 0.1.6.0 (INF `DriverVer` 2026-12-08) | `0443F5301E1F50DD138590D51FFBC4B318DB97CDA34C4B425437B33FC2075B1D` |
| `apollohid_umdf.dll` | 0.1.6.0 | `5924E12C4D883CB311D2442C23AABBBB0B0A79A59611F4502701379D0A7DD24A` |
| `apollo_xusb360.dll` | 0.1.6.0 | `F899BC35D5DFE195A8F4B0CFA6B667A9334ACDD49DE99D83B1EF93F726B860C5` |
| `apollohid.cat` | 0.1.6.0 | `AAEBB54F2DF86ECE5DB97502E7A77FF8B213B030B985A3CB6EA573D88821BAAF` |
| `apollohid-dev.cer` | local development | `24087B4AF303B4A5388F657084EB07F5B0FC121DBC89B72E8E1940A14CBE0452` |
| `nefconc.exe` | 1.21.1 | `6AAE68269FC7BF3C2EC7B932B7D36248200E1F421513D6770E5F85DEBC89588A` |

`SHA256SUMS.txt` contains the same hashes for automated verification.

The main HID control interface uses the production ACL:

```inf
HKR,,DeviceType,0x00010001,0x00000022
HKR,,Security,,"D:P(A;;GA;;;SY)(A;;GA;;;BA)"
```

The XUSB companion intentionally keeps `WD` (Everyone) access so `xinput1_4`
can open it from the game process. See `apollo HID/docs/SECURITY.md`.

The local certificate is `CN=Apollo HID Development`, SHA-1 thumbprint
`6ADB33104748AF91DB85BCB6D28BD502C3918143`, valid 2026-12-08 to 2029-11-21.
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
