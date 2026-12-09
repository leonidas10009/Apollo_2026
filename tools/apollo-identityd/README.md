# Apollo identity sidecar

`apollo-identityd` is the host-side bridge that gives Apollo virtual controllers a
real USB/IP identity through HIDMaestro. It is used for Xbox profiles that VHF cannot
expose as a GIP interface (SDL3/Eden/RetroBat).

## Build

From this directory:

```powershell
.\build.ps1
```

The default build is self-contained (`win-x64`), so the target machine does not need
a .NET runtime. `.\build.ps1 -FrameworkDependent` produces the small build used during
development; it requires the .NET 10 runtime.

The output is written to `out\` and is installed next to `apollo.exe` as
`apollo-identityd\`.

## Runtime

- One named pipe instance per controller; only `xbox-*` profiles are accepted.
- The pipe ACL allows SYSTEM, Administrators and the sidecar's own user.
- The sidecar exits when its parent host process exits (`--parent <pid>`).
- Logs: `C:\ProgramData\Apollo\identityd.log`.
- USB/IP transport: usbip-win2 0.9.8.1, installed on demand through
  `HMContext.InstallUsbipBackend()`.

## Dependencies

- [HIDMaestro](https://github.com/hifihedgehog/HIDMaestro) 2.4.2, MIT. The release
  `HIDMaestro.Core.dll` is vendored in `lib/`.
- usbip-win2 0.9.8.1, BSD-2-Clause, carried by HIDMaestro.
- See `LICENSE-HIDMaestro.txt` and `THIRD-PARTY-NOTICES.txt`.

## Security

The sidecar only creates gamepad profiles whose id starts with `xbox-`. It never
accepts descriptors, product strings or VID/PID values from the client; the host
chooses a catalog profile and the sidecar validates it.
