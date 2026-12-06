# Apollo HID driver package

This directory contains the Windows UMDF2 + VHF driver package for the optional
Apollo HID gamepad backend (`gamepad_driver = apollohid`).

`install.bat` imports the bundled self-signed certificate into the local
machine's `Root` and `TrustedPublisher` stores, creates the root-enumerated
device `ROOT\APOLLO_HID`, and installs the driver with `nefconc.exe`. The XUSB
companion (`ROOT\APOLLO_XUSB360`) is created on demand by the Apollo HID client
for Xbox profiles. `uninstall.bat` removes the devices and the published driver
package; it deliberately leaves the certificate in the stores.

## Contents and provenance

| File | Version | SHA-256 |
|---|---|---|
| `apollohid.inf` | 0.1.5.8 (INF `DriverVer` 2026-12-06) | `3C7D4C0B1D5736A1DF57010D466CB20918A86736E640F008C031262737A17F4C` |
| `apollohid_umdf.dll` | 0.1.5.8 | `87C57159B3B6024700A7988E9088E86E3587A9FC1FD0A68E561DC520EABB5C89` |
| `apollo_xusb360.dll` | 0.1.5.8 | `1E1519E054D53FB48FFAC99237BB264129E96FFC5AA1FCDC79A8AA23642DF85C` |
| `apollohid.cat` | - | `9E2C66B0515500725B5AB971D500482D7ED29329C7F620859F3622D58B7B1283` |
| `apollohid-dev.cer` | - | `24087B4AF303B4A5388F657084EB07F5B0FC121DBC89B72E8E1940A14CBE0452` |
| `nefconc.exe` | 1.21.1 | `6AAE68269FC7BF3C2EC7B932B7D36248200E1F421513D6770E5F85DEBC89588A` |

The package is built from the private `apollo HID` project. The certificate is
self-signed (`CN=Apollo HID Development`, SHA-1 thumbprint
`6ADB33104748AF91DB85BCB6D28BD502C3918143`, valid 2026-11-21 to 2029-11-21).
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

This package is self-signed so it can be installed at zero cost. The Apollo
installer runs elevated and imports the certificate before installing the
driver. For broad public distribution, replace the package with one signed by
SignPath Foundation (public repository) or a standard OV certificate; see
`apollo HID/docs/SIGNING.md`.
