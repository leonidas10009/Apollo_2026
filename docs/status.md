# Apollo 2026 — current status

## Current release v1.0.10 (2026-12-09)

The host installer, portable ZIP, Apollo HID manual-install ZIP, manifest, and
SHA-256 files were rebuilt from the v1.0.10 release commit on `main`, which
supersedes `v1.0.10-rc.1`. The HID package is
driver **0.1.6.0**, built with the production ACL and signed with a local
development certificate. Apollo checks stable and testing prerelease driver
manifests at startup and every 24 hours, then offers only a manual download.
The release is for controlled use; the driver is not production-ready or
generally distributed. Stable publication remains gated on a publicly
trusted OV signature and the validation in the private driver's readiness docs.

> Last updated: **2026-12-09**.
> Release and validation state for the current host source. Historical deployment
> checks below remain dated and are not presented as current-machine checks.
>
> **Current machine state (2026-12-09 18:42):**
> `ApolloService` is **Running / Automatic**; ports `47984/47989/47990/48010`
> are listening. The deployed host is **1.0.10-dirty**, SHA-256
> `C4CB7193BA7B25C1254781C7687F11BD61B2065E98023566E1FA0A59C53DCFB4`,
> 238,996,837 B. It is the working-tree build from tag `0596d9a9` plus the
> 2026-12-09 build/docs fixes. The deployed Web UI is `index-D_V1gbwT.js` and
> the sidecar feedback DLL is installed:
> `2EDBF9D7FBBD8DFA76CCE75A9B72078EA3D0DFE19E06FC64EF98CB3375225DBE`.
>
> The **v1.0.10** release tag supersedes `v1.0.10-rc.1` (`0596d9a9`) and points
> at a clean `main` commit that includes `85ab07fd` (Xbox GIP feedback
> sidecar), `f0aeaef0` (separate stable/prerelease HID update checks),
> `1ec6da2e` (CI/config fixes) and the tray-icon CI fix. The clean `1.0.10`
> build is published in the `v1.0.10` release and is functionally identical to
> the deployed `1.0.10-dirty` binary. The clean release build is
> `316DC69B097FE7E9512019627ACD7E0EB3D34C3DA82472D301E1B5E07EC34364`
> (238,996,325 B).
>
> Driver **0.1.6.0** is installed (`ROOT\SYSTEM\0001 = OK`, `oem18.inf`).
> GIP rumble is **not validated** yet; the sidecar is started per USB/IP app and
> is not running when no such session is active. Deployment backup:
> `deploy-backups\manual-2026-12-09-host-ui-sidecar` (host, Web UI and sidecar;
> previous host `29D2260E...E95AAD`, previous sidecar `50749798...05DCE`).
>
> **Previous state (2026-12-09 05:46, superseded):** host `29D2260E...E95AAD`,
> 238,962,820 B, Web UI `index-B9IE1PuG.js` (2026-12-04), sidecar DLL
> `50749798...05DCE`.
> `npm audit --omit=dev` currently reports **5 moderate** vulnerabilities in
> `vue-i18n`/`@intlify` (GHSA-786j-gfwp-vhm5, SSR escaping) and **0
> high/critical**; the fix (11.4.27) is outside the pinned range and has not
> been applied.
>
> Host CTest on the current build passes after the 2026-12-09 fixes:
> **974 tests / 960 passed / 14 skipped / 0 failed**. Three blockers were
> reproduced and fixed: the test target was missing the vendored
> `libs/apollo-hid/include` path (`src/updates.cpp` could not find
> `apollo/hid/driver_version.hpp`); `gamepad_backend`/`gamepad_identity` were
> missing from `configuration.md`, `config_tabs.json` and `en.json`; and the
> tray visual test only received SVG sources, so run `48366616252` failed on
> the missing `apollo.ico` asset, and its assertions still used stale upstream
> tray labels. The icons and label expectations are fixed on `main` and
> validated by the `CI` and `Native Windows` workflows.
>
> **Previous state (2026-12-08 17:55, superseded):**
> `ApolloService` is **Running / Automatic**. The deployed host is
> **1.0.10-dirty**, SHA-256
> `B2D4FFCFE3FA86231CCD2FA89827BA767AE474849D4C83133F9FAE51EAB6F9E0`,
> 238,901,568 B; `ctest` passes (`test_sunshine` 100%). It adds three changes on
> top of 1.0.7:
>
> 1. **Separate HID/XUSB ContainerIDs (1.0.8).** The composite HID sibling and
>    the XUSB companion shared the HID serial's container. The `xinputhid` upper
>    filter on the XUSB node then drained the HID input queue:
>    `HidD_GetInputReport` returned the latest report, but `ReadFile`
>    (SDL2/HIDAPI, DirectInput, joy.cpl) completed **zero** reads. The XUSB now
>    uses its per-index container and the HID keeps the serial-derived one.
>    Verified with `apollo-hid-read 45e:0b12 --readfile` returning live 17-byte
>    reports.
> 2. **RetroBat hotplug recreation (1.0.9/1.0.10).** EmulationStation opens
>    virtual HID pads once at startup and does not attach a reader to pads that
>    predate its input subsystem. Apollo recreates the retained pads ~25 s after
>    launching the `retrobat` app. The recreation is serialized with
>    `input_t::recreating_gamepads` and client packets are dropped while it runs.
>    Log verified: one `Recreating virtual gamepad [0]` and a live `ReadFile`
>    afterwards.
> 3. **Validation:** a synthetic composite pad created by
>    `apollo-input-controller-tester selftest --profile xbox_series --backend
>    apollo_hid` was detected by ES and moved the UI (3D SEN / 2048), proving the
>    HID profile and ES mapping work. The live client pad is detected by ES but
>    the final button test is pending; the last 1.0.10 run disconnected at
>    17:52:41 before the button test. Open blocker and next steps:
>    `INCIDENT-COMPOSITE-GAMEPAD-2026-12-08.md`.
>
> Backups: 1.0.9 in `deploy-backups\manual-2026-12-08-1.0.10-serialized`, 1.0.8
> in `manual-2026-12-08-1.0.9-hotplug`, 1.0.7 in
> `manual-2026-12-08-1.0.8-container`. Driver **0.1.5.9 is unchanged** and
> `ROOT\SYSTEM\0001 = OK`. The integration rule (do not share a ContainerID
> between the VHF HID and the `xinputhid`-filtered XUSB node) is documented in
> `apollo HID/docs/INCIDENT-HID-XUSB-CONTAINER-2026-12-08.md`.
>
> **Previous state (1.0.7, superseded):** `ApolloService` is
> **Running / Automatic**; ports `47984/47989/47990/48010` are listening and
> the Web UI on 47990 returns **401** unauthenticated. The Apollo HID driver
> **0.1.5.9** is installed (`ROOT\SYSTEM\0001 = OK`, local self-signed dev
> certificate; live package keeps the development ACL). The deployed host is
> now **1.0.7-dirty**, SHA-256 `E3D8C843...D1F478E`, 238.873.185 B. It keeps
> the 1.0.6 fixes (automatic PlayStation selection picks DualShock 4; `gamepad
> = x360` accepted with Apollo HID; feedback queue captured by value) and adds
> the **composite Xbox pad**: each Xbox 360/One/Series/Elite virtual controller
> now creates a HID sibling (Xbox Series descriptor, `045E:0B12`) plus the
> XUSB/XInput companion under one container GUID, fed from the same state.
> Host suite **test_sunshine passed (100%)**; ApolloInput core tests pass. The
> previous 1.0.6 live binary is backed up in
> `deploy-backups\manual-2026-12-08-composite` (1.0.4 is in
> `deploy-backups\manual-2026-12-08-ds4-auto`). The machine keeps
> `gamepad = xone` globally and per-app `gamepad = auto` for RetroBat.
> Conformance **92/92 + fuzz 5.000** was run against 0.1.5.7; **0 Apollo
> phantoms** remain. **DualSense virtual validated in an emulator and Ghost
> of Tsushima on 2026-12-05** (user report). **XUSB standalone** works:
> identity `045E:02E0` for the `xone` profile, `XInputGetState(0)=0` when no
> physical pad occupies slot 0, packets, rumble and LED;
> `XInputGetCapabilitiesEx` matches the physical pad.
> **Fritchii Player 0 maps the Apollo pad `045E:0B12`**; a real emulator/game
> session and Steam validation remain pending. The A/B swap was the BSP-D8
> Switch layout, not Apollo. See the sibling
> `apollo HID/docs/INCIDENT-BSP-D8-ABXY-2026-12-06.md`. A crash-style HID
> ghost (2 Apollo + 1 orphan) was removed by the running service in **30 s**;
> the dry-run returned 130 non-present, 0 Apollo, 0 orphans.
> **2026-12-08 15:10:** RetroBat detected the virtual pad without any button
> press; the host logged `CLIENT CONNECTED` at 15:10:54.240 and
> `Apollo HID gamepad 0 profile xseries via XUSB/XInput` at 15:10:54.357.
> PS4/DS4 revalidation with the new client remains pending.
>
> **RetroBat/EmulationStation note (2026-12-08):** ES uses SDL2, and the
> RetroBat SDL2 2.32.8 enumerates **0 joysticks** for an XUSB/XInput-only
> Apollo pad even when XInput slot 0 is connected. A physical Xbox controller
> does not have this problem because it exposes both a HID collection and the
> XUSB interface. The 1.0.7 composite backend mirrors that: Xbox profiles
> create a HID sibling with the Xbox Series descriptor (`045E:0B12`) for
> SDL/DirectInput plus the XUSB companion for XInput. The initial 1.0.7 build
> shared one container GUID; **1.0.8+ separates them** because `xinputhid`
> drained the HID `ReadFile` queue. The host submits every state update to both
> siblings and deduplicates feedback. The `retrobat` app is back to
> `gamepad = auto`; a DS4 client still receives a native DualShock 4 HID pad.
>
> **Validation 2026-12-08 16:15 (historical, superseded by 1.0.10):** the composite is confirmed at the
> device/API layer. The VHF HID and XUSB companion share container
> `{BFDA546E-0934-53C9-82CB-0748BCDADB68}`; RetroBat's SDL2 2.32.8 enumerates
> and **opens** the pad (`Xbox Series X Controller`, `045E:0B12`, 6 axes,
> 16 buttons). ES matches input configs by exact GUID and SDL's HIDAPI GUID
> includes a CRC16 of the device name, so the virtual pad needs
> `0300115b5e040000120b000000056800` instead of the XInput-style
> `030000005e040000120b000000056800`; that mapping was added to
> `es_input.cfg` (backup `es_input.cfg.bak-2026-12-08-apollo-composite`).
> **Historical blocker:** the live XInput state was reported neutral while the
> pad existed. That observation was superseded: XInput was later confirmed live,
> and the real blocker was the dead HID `ReadFile` queue caused by the shared
> ContainerID. Full evidence, fixes and the remaining live-pad validation:
> `INCIDENT-COMPOSITE-GAMEPAD-2026-12-08.md`. WIP commits (not pushed):
> `_update/Apollo-git` `9e83019e`, `apollo HID` `21a6bcf`.
>
> **Test signing (2026-12-06):** this machine had **test signing enabled**; it
> was set to **No** with `bcdedit /set {current} testsigning off` and takes
> effect on the next reboot. The Apollo HID package is UMDF2 with a locally
> trusted self-signed catalog and does not require test signing; verify
> `ROOT\SYSTEM\0001 = OK` after the reboot. Secure Boot remains **off**.

## Release

| Item | Value |
|---|---|
| Product | Apollo 2026 |
| Version | **1.0.10 current release published** (supersedes `1.0.10-rc.1` and `1.0.4`); 1.0.4 artifacts remain available; 1.0.5 RC unpublished |
| Upstream base | Sunshine `2026.1116.25010` (`5716a2ac`) |
| Git tag | **`v1.0.10`** (annotated) on `main`; `v1.0.10-rc.1` remains at `0596d9a9` as history |
| GitHub release | https://github.com/leonidas10009/Apollo_2026/releases/tag/v1.0.10 |
| Windows executable | `apollo.exe` (internal CMake target `sunshine`) |
| Publisher metadata | Apollo 2026 — https://github.com/leonidas10009/Apollo_2026 |
| License | GPL-3.0-only |

### Published release artifacts (1.0.10)

Published 2026-12-09 as the **current release**. The installer and portable ZIP include
the self-contained `apollo-identityd` sidecar. The Apollo HID driver is a
separate download (`Apollo-HID-Driver-win64.zip`, 0.1.6.0) and is not installed
by the host installer.

The rebuilt 1.0.10 assets replace the `1.0.10-rc.1` files. Sizes and SHA-256
values are published in `SHA256SUMS-1.0.10.txt`,
`SHA256SUMS-Apollo-HID-Driver.txt` and `Apollo-HID-Driver-release.json` on the
release page. The deployed `apollo.exe` is the `C4CB7193...DCFB4` working-tree
build of the same source; the release asset is its clean `1.0.10` build.

### Published stable release artifacts (1.0.4)

| Artifact | Size | SHA-256 |
|---|---:|---|
| `Apollo-1.0.4-win64-setup.exe` (NSIS) | 45,986,336 bytes | `c2cdfe68e02911e771817e4b11cffe3e116da9b275867c3bb0e9bd131b77cd49` |
| `Apollo-1.0.4-win64-portable.zip` | 63,146,915 bytes | `b811627d6293561cb9beae0a4626b539d64cba0ecaf063766202bfb0e07fab72` |

Both packages are produced by CPack. The installer and portable ZIP include
`LICENSE`, `NOTICE`, `CREDITS.md`, the Apollo HID MIT notice, web assets, the
SudoVDA package, setup scripts, tools, `version` and `zlib1.dll`. The published
1.0.4 binaries and installer are unsigned.

### Release candidate artifacts (1.0.5, not published, not deployed)

Built from commit `9ba0cb3799d62573c0fefa1d878a2c524461bfb0` with a clean tree:

| Artifact | Size | SHA-256 |
|---|---:|---|
| `Apollo-1.0.5-win64-setup.exe` (NSIS, dev-signed) | 46,190,552 bytes | `af274fb63f22c16027af91bf15c34a86bb587afc15439674e87505a645a6a525` |
| `Apollo-1.0.5-win64-portable.zip` (dev-signed binaries) | 63,901,169 bytes | `aa3f37896e232fcd55ce9ff8e99c20904ef067c29c55e724bd2e3ad43d23cf36` |

- Host build: `apollo.exe` **1.0.5**, 238,845,263 bytes, SHA-256
  `F0A512106FEAD0A8E0DE9D14A532F62793797B05634C9A6F6A5B615DE6F1FDC5`.
- Host tests: **972 tests / 958 pass / 14 skipped / 0 failed**.
- Installer and portable executables are signed with the local development
  certificate `CN=Apollo HID Local Development` (`F044...`), SHA-256 and RFC 3161
  timestamp. They verify as `Valid` only where that self-signed certificate is
  trusted; a public release still requires OV/SignPath signing.
- The Apollo HID driver component is disabled by default. The bundled 0.1.5.9
  package uses the production `SYSTEM + Administrators` ACL and requires
  `--allow-dev-cert` because it is development-signed.
- The live service and the 1.0.4-dirty binary were not replaced; the 1.0.5
  artifacts are local only.

> **Local hotfix (2026-12-04/05):** `main` contains `fe7579c7`
> (`fix(input): invert Y axes for Apollo HID gamepads`). The deployed 0.3.2
> build reports `1.0.4-dirty` and SHA-256 `57B508C2...C3ABA8`; the tag `v1.0.4`
> and its published assets do not include the hotfix. The previous live binary
> (`CE8B83E5...C312E6`) is preserved in
> `deploy-backups\manual-2026-12-05\apollo.exe`; the older hash
> `7E4BC519...A4EE` belongs to `apollo.exe.bak-before-vhid-warning-20261204`.
> `apollo.exe.bak-before-y-axis-fix-20261204-011847` is truncated at
> 108.774.420 B and must not be used for rollback. A 1.0.5 release is pending
> validation of the emulator/game stick direction. The host binary statically
> links Apollo HID client/core code from the private sibling checkout. The
> 1.0.5 source tree replaces that checkout with the pinned copy in
> `libs/apollo-hid`. At the time of this hotfix the UMDF2 driver package was not
> included; install Apollo HID 0.1.5.5 or newer separately.

> **Driver packaging (current since 1.0.10):** the NSIS installer and portable
> ZIP no longer bundle or install the Apollo HID UMDF2 package. The release
> script builds `Apollo-HID-Driver-win64.zip` (**0.1.6.0**) from the private
> driver repository with the production ACL and a development signature, then
> publishes the ZIP, its SHA-256 file and the release manifest separately.
> Apollo starts without the driver; `gamepad_driver = apollohid` needs it.
> The host installer installs SudoVDA only.

> **Deployed Web UI (2026-12-09):** this machine is configured with
> `gamepad_driver = apollohid`; the service is running and the 0.1.6.0 driver is
> installed. The deployed bundle is `index-D_V1gbwT.js`; the Web suite is
> **19 files / 264 tests**. The previous 2026-12-04 bundle
> (`index-B9IE1PuG.js`) is preserved in the deployment backup.

## Verification for 1.0.4

| Area | Result |
|---|---|
| Windows native build | Passed locally with MSYS2 UCRT64 / GCC 16.2 / Ninja / Release; Apollo HID linked |
| Web UI production build | Vite production build passed locally on 2026-12-03 |
| Host CTest | Passed locally: **967 tests / 953 pass / 14 skipped / 0 failed** |
| Web suite | **19 files / 264 tests pass** |
| Update helper | Success and forced-failure rollback verified in an isolated sandbox; `config` preserved, version restored |
| Update package verification | 1.0.3 asset hash matches GitHub; regression tests cover standard SHA-256 order and files larger than one read buffer |
| Local deployment (historical 2026-12-04) | 1.0.4 portable package deployed with backup; at that time `ApolloService` was RUNNING and ports `47984/47989/47990/48010` were served. Later on 2026-12-05 the service was restored (see current state), after the driver was installed |
| Local Y-axis hotfix (historical 2026-12-04) | `fe7579c7` deployed after a controlled service restart; full CTest **968 tests / 954 pass / 14 skipped / 0 failed**. The file named as the pre-hotfix backup is **truncated** (108.774.420 B). The previous live binary was `1.0.4-dirty` SHA-256 `CE8B83E5...C312E6`; it is preserved in `deploy-backups\manual-2026-12-05` |
| Current state (2026-12-09 18:42) | Host **1.0.10-dirty** deployed: SHA-256 `C4CB7193BA7B25C1254781C7687F11BD61B2065E98023566E1FA0A59C53DCFB4`, 238,996,837 B; `ApolloService` Running/Automatic, four ports listening; driver **0.1.6.0** OK; Web UI `index-D_V1gbwT.js`; sidecar feedback DLL `2EDBF9D7...225DBE` installed. It is the working-tree build from tag `0596d9a9` plus the 2026-12-09 fixes. The clean **1.0.10** release build is `316DC69B097FE7E9512019627ACD7E0EB3D34C3DA82472D301E1B5E07EC34364`, 238,996,325 B; the live service still runs the functionally identical dirty build. Host CTest **974 / 960 pass / 14 skipped / 0 failed**; web suite **19 files / 264 tests**. GIP rumble validation pending. Backup: `deploy-backups\manual-2026-12-09-host-ui-sidecar`. |
| Deployment 2026-12-08 19:51 (superseded) | Host **1.0.10-dirty** deployed with the input-detection layer: SHA-256 `6D74E97B24C7194433909D3F1A8B5182F2B375997C01BC8CFCFB076F57747D34`, 238.926.818 B; `ApolloService` Running/Automatic, four ports listening, Web UI serving. `test_sunshine` **PASS**. Vendored Apollo HID **0.8.0** sources and driver bundle **0.1.6.0** (INF/catalog/hashes verified). `ApolloHidBackend` scopes `WgiCompatSession` for DS5/Edge (skipped with a physical DS5) and releases it on disconnect. Independent `apollo-hid-detect` PASS: HID/DI/Raw/WGI/SDL3 for generic/DS4/DS5/Switch/Steam; Xbox Series XUSB XInput slot 0 + WGI Gamepad + SDL3; libScePad accepts the 275-byte DualSense. Driver conformance **92/92 + fuzz 5.000** against 0.1.6.0; 22/22 client tests. Previous binary backed up as `apollo.exe.bak-before-wgi-compat-20261208-195139` |
| Deployment 2026-12-08 17:55 (superseded) | Host **1.0.10-dirty** deployed: SHA-256 `B2D4FFCFE3FA86231CCD2FA89827BA767AE474849D4C83133F9FAE51EAB6F9E0`, 238.901.568 B; `ApolloService` Running/Automatic; `ctest` passes (`test_sunshine` 100%). Xbox composite HID and XUSB now use **separate ContainerIDs** (1.0.8+): the shared container let `xinputhid` drain the HID `ReadFile` queue (`HidD_GetInputReport` returned the latest report, but SDL2/HIDAPI, DirectInput and joy.cpl got zero reads, so ES detected the pad without input). 1.0.10 recreates the retained pads once, ~25 s after launching RetroBat, serialized with `input_t::recreating_gamepads`; ES receives the pad as hotplug. `ReadFile` was verified live after the single recreation and a synthetic composite moved the ES UI (3D SEN/2048). **Open:** the live client pad is still detected by ES but the final button test after the 1.0.10 recreation is pending (the 17:52 run disconnected before the test). Full evidence: `INCIDENT-COMPOSITE-GAMEPAD-2026-12-08.md`; driver integration note: `apollo HID/docs/INCIDENT-HID-XUSB-CONTAINER-2026-12-08.md`. Driver 0.1.5.9 unchanged |
| Previous state (2026-12-08, 1.0.7) | Host **1.0.7-dirty** deployed: SHA-256 `E3D8C84362B71B99A000FA72A5E16BF5E33C9AC682C52C6C1EC201FC3D1F478E`, 238.873.185 B; `ApolloService` Running/Automatic, four ports listening, `Apollo HID gamepad driver is available`. Host CTest passed (test_sunshine 100%); ApolloInput core tests pass. Xbox 360/One/Series/Elite now create a **composite HID + XUSB/XInput pad** under one container GUID (later found to drain the HID `ReadFile` queue; 1.0.8 separates them): the HID sibling uses the Xbox Series descriptor (`045E:0B12`) so SDL2/EmulationStation/DirectInput see it, while XInput games keep the XUSB interface. The host feeds both from the same state and deduplicates feedback. Automatic PlayStation clients still select **DualShock 4**, `gamepad = x360` is accepted with `apollohid`, and the feedback callback no longer races `rebind_gamepad()`. The `retrobat` app is back to `gamepad = auto`. Driver 0.1.5.9 remains OK; cleanup reports 0 non-present Apollo devnodes and 0 orphans. Previous 1.0.6 binary backed up in `deploy-backups\manual-2026-12-08-composite`; 1.0.4 in `deploy-backups\manual-2026-12-08-ds4-auto`. Live validation: the composite is present (VHF HID + XUSB, same container `{BFDA546E-0934-53C9-82CB-0748BCDADB68}`) and RetroBat's SDL2 2.32.8 enumerates/opens it as `Xbox Series X Controller` (`045E:0B12`, 6 axes, 16 buttons). ES needs the HIDAPI GUID `0300115b5e040000120b000000056800`; the mapping was added with backup `es_input.cfg.bak-2026-12-08-apollo-composite`. **Superseded blocker:** the virtual pad state was reported neutral (XInput buttons/axes 0) while the pad existed; later captured live, and the real HID blocker was the shared-container `ReadFile` starvation. See `INCIDENT-COMPOSITE-GAMEPAD-2026-12-08.md` |
| Deployment 2026-12-07 (superseded) | Apollo HID **0.1.5.9** installed and `OK` (`ROOT\SYSTEM\0001`, development ACL); conformance **92/92 + fuzz 5.000** against 0.1.5.7, **0 remaining Apollo phantoms**. `ApolloService` **Running/Automatic**, four ports listening, Web UI **401**, `gamepad = xone`. The **corrected XUSB/reaper host build** is deployed: SHA-256 `396336D6...7346F3`, 238.844.749 B, reports `1.0.4-dirty`; final host suite **972 tests / 958 pass / 14 skipped / 0 failed**, ApolloInput core **2/2**. XUSB standalone identity `045E:02E0`, slot 0, packets, rumble and LED; `XInputGetCapabilitiesEx` matches the physical pad. **Fritchii Player 0 maps the Apollo pad `045E:0B12`**; real emulator/game and Steam validation remain pending. The A/B swap was the BSP-D8 Switch layout. Crash-style HID ghost (2 Apollo + 1 orphan) removed by the service in **30 s**. **DualSense + Ghost of Tsushima PASS 2026-12-05**; 1.000 cycles pending. Test signing set to **No** on 2026-12-06 (reboot pending); Secure Boot remains **off** |
| `git diff --check` | Clean before release |
| Release packages | CPack Windows installer and portable ZIP, plus a separate Apollo HID driver ZIP; release checksums cover all generated assets |
| Signing | Published host installers/portable ZIPs (1.0.4, 1.0.10) are unsigned. The separate Apollo HID 0.1.6.0 driver package is signed with the local development certificate; public OV/SignPath signing remains pending |
| Apollo HID host hardware | Not revalidated in this hotfix; physical multi-pad and feedback checks remain open |

## Current controller backend state

- The Apollo HID client/core remains integrated into the host. The UMDF2/VHF
  driver is distributed separately as `Apollo-HID-Driver-win64.zip`; the host
  installer does not install or remove it. Missing driver files do not prevent
  host startup, but the explicit `gamepad_driver = apollohid` backend requires
  the driver. See [Windows driver installation](windows-drivers.md).

- `gamepad_driver = apollohid` is a Windows-only explicit backend. It is not
  included in the existing `all` policy. On this machine it is configured in
  `sunshine.conf`; the service is Running, driver **0.1.6.0** is installed and
  the deployed host is **1.0.10-dirty** (`C4CB7193...DCFB4`), the working-tree
  build with the 2026-12-09 fixes. The clean `v1.0.10` build is the published
  release asset; the live service still runs the equivalent working-tree build.
- ApolloInput Nova **0.4.2** adds the composite HID + XUSB Xbox path with
  separate ContainerIDs, `create_with_identity()`,
  `create_compatible_with_identity()` and `reap_stale_devices()`. The host
  calls the identity overload from `alloc_gamepad()` with
  `pad/<profile>/<globalIndex>`, so the Apollo HID instance, container and
  pairing MAC are stable across sessions instead of depending on the process
  ID. Xbox profiles create an XUSB pad whose reported VID/PID follows the
  selected profile; `reap_stale_devices()` feeds the session-end burst and the
  60 s reaper.
- Host routing supports device lifecycle, buttons, axes, triggers, configured
  deadzones, touchpad, IMU, rumble (including stops), LED and raw
  adaptive-trigger feedback.
- The Web UI describes the selected backend dynamically, including profile
  support, in all 22 locales. Apollo HID is presented as the free backend and
  Virtual HID Broker paid notices are suppressed for it. The deployed UI asset
  is still the 2026-12-04 bundle.
- Xbox 360/One/Series/Elite profiles use the Apollo HID XUSB companion by
  default and expose XInput. Xbox apps explicitly configured with
  `gamepad_backend = usbip` use the GIP identity sidecar instead; SDL3
  frontends such as RetroBat/Eden require that path. The composite HID and
  XUSB siblings use **separate ContainerIDs** (1.0.8+). ViGEmBus remains a
  legacy fallback for Xbox 360 and DualShock 4 only.
- Battery updates are not forwarded by the host adapter. Rumble, LED and raw
  adaptive-trigger feedback are forwarded; GIP rumble through the sidecar is
  still unvalidated. The Android TV route is experimental. Driver and host
  hardware validation remain open.

## Previously verified host state
### 2026-12-04 — Apollo HID Y-axis hotfix (local, unreleased)

- **Symptom:** in the emulator, the left stick was inverted on the forward/back
  axis while the rest of the virtual DualSense worked. The right stick had the
  same inversion.
- **Root cause:** Sunshine/Moonlight sends sticks in XInput convention (positive
  Y is up). `apollo::input::GamepadState` stores the native HID convention
  (positive Y is down). `apollo_gamepad_state()` copied `lsY`/`rsY` directly, so
  the Apollo HID DS4/DS5 encoders received an inverted Y. The `virtualhid`
  backend already inverted during encoding and was not affected.
- **Fix:** `src/platform/windows/input.cpp` now converts both Y axes with
  `xinput_to_hid_y()`, saturating `INT16_MIN` to `INT16_MAX` to avoid overflow.
  The helper is documented in `src/platform/windows/input.h`.
- **Regression test:** `InputAxisConversionTest.ConvertsXInputYToHidAxis` covers
  neutral, positive and INT16_MIN values.
- **Verification:** full CTest **968 tests / 954 pass / 14 skipped / 0 failed**.
- **Deployment (historical):** controlled service restart on 2026-12-04;
  service was RUNNING and ports `47984/47989/47990/48010` were listening. The
  file `apollo.exe.bak-before-y-axis-fix-20261204-011847` is **truncated**
  (108.774.420 B), so it is not a valid rollback. The current live binary is the
  0.3.2 build, SHA-256 `57B508C2...C3ABA8`; the previous binary
  `CE8B83E5...C312E6` is preserved in `deploy-backups\manual-2026-12-05`.
  `7E4B...A4EE` belongs to `apollo.exe.bak-before-vhid-warning-20261204`.
- **Validated 2026-12-05:** DualSense virtual works in an emulator and **Ghost of
  Tsushima** (user report, "va perfecto"). The remaining gate is the other
  controller profiles, 1.000 cycles/kill/restart, and a publicly signed 1.0.5
  release.

### 2026-12-04 — DualSense adaptive-trigger feedback (local, unreleased)

- **Symptom:** a game using a virtual DualSense could not reproduce trigger
  resistance; rumble sometimes kept running after the game stopped it.
- **Root cause:** the Apollo HID backend reduced trigger effects to
  `mode + strength` and dropped the raw 11-byte blocks and the explicit off
  mode. `apollo_feedback()` had no `adaptive_trigger` case, and zero-motor
  rumble reports were filtered out before reaching the client.
- **Fix:** `libs/apollo-input` 0.3.1/0.3.2 preserves both raw trigger blocks and the
  valid mask and forwards rumble stops. `src/platform/windows/input.cpp` sends
  `set_adaptive_triggers` with the raw blocks. The PS5 descriptor, VID/PID and
  input path are unchanged.
- **Clients:** Artemis PC already applied the packet (off-by-one fixed in
  `setAdaptiveTriggers`); Artemis TV 1.0.6 adds the experimental Bluetooth
  output route.
- **Verification:** host `test_sunshine` 1/1, Apollo HID 15/15, ApolloInput 1/1,
  Artemis TV 67/67; full builds pass.
- **Pending:** validate in a real game and on the Android TV hardware.

### 2026-12-05 — ApolloInput 0.3.2 stable Apollo HID identity (local, unreleased)

- **Change:** `Backend::create_with_identity()` and
  `create_compatible_with_identity()` carry a durable key through profile
  fallback. The host calls the latter from `alloc_gamepad()` with
  `pad/<profile>/<globalIndex>`, so the Apollo HID serial, VHF InstanceID,
  container and pairing MAC no longer rotate with the process ID.
- **Why:** the previous `next_serial()` used PID + counter. Every process
  created a new VHF devnode and left the old one as a Code 45 phantom. Stable
  identity is the first half of the fix; explicit PnP teardown is still
  required for the last non-present devnode (tracked in the sibling
  `apollo HID` project).
- **Phantom devnodes:** the embedded Apollo HID client now retires the exact
  non-present `APOLLO-HID-<hex>` VHF parent and its HID child with `DIF_REMOVE`
  from `destroy()`/`close()`, and the first `open()` of the service reaps
  leftovers from a crash or forced kill. Only non-present Apollo devnodes are
  touched. The manual cleanup script remains as recovery. Driver/1.000-cycle
  validation is pending.
- **Verification:** ApolloInput core tests **2/2 passed** (identity propagation
  through fallback and legacy empty-key path); host `test_sunshine` CTest
  **1/1 passed**; `apollo.exe` rebuilt. No driver was installed, so the runtime
  identity and phantom lifecycle paths are not yet exercised.

### 2026-12-03 — 1.0.4 updater verification fix (released)

- **Root cause:** `updates.cpp` hashed the portable ZIP with
  `util::hex(crypto::hash(...))`, which emits the digest bytes in reverse order.
  Every assisted update failed SHA-256 verification even though the GitHub asset
  was intact.
- **Fix:** incremental OpenSSL hashing in standard lowercase order, size
  validation, a handoff lock that prevents overlapping installers, cancellation
  of in-flight downloads during shutdown, and an orphaned `applying` status that
  is reported as a failure after a restart.
- **Helper:** extracts and validates the package before stopping Apollo, mirrors
  every package entry except `config`/`updates`, writes `version`, restores only
  the entries it replaced, removes entries introduced by a failed attempt, and
  prunes update artifacts older than 30 days.
- **Verification:** CTest **967 tests / 953 pass / 14 skipped / 0 failed**; web
  suite **19 files / 263 tests pass**; helper success and forced-failure rollback
  verified in an isolated sandbox.
- **Deployment:** the live installation was upgraded manually from 1.0.2-dirty to
  1.0.4. Because the old hash verifier is the broken component, the first
  corrected build could not be installed through the assisted path.

### 2026-11-30 — structural review pass (deployed)

A follow-up review rebuilt and retested the update, Web UI and GameStream
authentication changes:

- CTest: **964 tests / 950 pass / 14 skipped / 0 failed**.
- Web: **19 files / 262 tests pass**; `npm run build` succeeds; `npm audit`
  reports 0 vulnerabilities.
- The review build is `1.0.2-dirty` and was deployed locally after the source
  was committed as `b802f46b` (`Harden security, persistence and update flow`).
  The previous binary and update helper were preserved as timestamped backups
  under `Release` and `Release\scripts`.
- Fixes in the review build: the assisted-update helper breaks away from the
  service job object before stopping Apollo; update status writes and worker
  lifetime are exception-safe; the TLS identity cache refreshes active
  connections and disables TLS 1.3 tickets; the CSP keeps the GameDB cover
  picker and release-note images working; and Web UI credential persistence now
  fails visibly instead of reporting success.
- Post-deployment verification: `ApolloService` RUNNING, ports
  `47984/47989/47990/48010` listening, Web UI response carries the new
  CSP/HSTS/nosniff headers, and no new `Application Error` events were logged.

### 2026-11-29 — `/serverinfo` stability incident (resolved)

After deploying the first hardening build, a paired Artemis client could make
Apollo crash-loop on `GET /serverinfo`:

- **Symptom:** `apollo.exe` exited with `0xc0000005` in
  `nvhttp::serverinfo<SunshineHTTPS>`; the service stayed up but re-launched the
  child repeatedly, so the host disappeared from the client.
- **Root cause:** the per-connection TLS identity cache was keyed with
  `SSL_get_fd()`. Boost.Asio can use a memory BIO, where that descriptor is not
  usable; the lookup returned `nullptr` and `serverinfo` dereferenced it.
- **Fix:** the verified certificate is passed from `handle_handshake`, keyed by
  the ASIO socket endpoint (the same endpoint returned by
  `Request::remote_endpoint()`), and every `/serverinfo`/client-certificate
  handler fails closed on a missing record.
- **Verification:** `NvhttpServerinfoTest.MissingCertificateFailsClosedWithoutDereferencing`
  and `PairedCertificateAddsPermissionAndCommands` pass; the full suite is
  `964/950/14/0`; the live service serves `/serverinfo` with HTTP 200, registers
  mDNS and has no new Apollo `Application Error` events.
- **Invariant for future changes:** never reintroduce a process-wide
  `last_verified_named_cert`; never derive connection identity from
  `SSL_get_fd()`; `/serverinfo` must not dereference a missing client record.

## Implemented features

- Sunshine 2026 streaming core and CMake/build system.
- Apollo branding, `ApolloService`, `apollo.exe`, Apollo icons.
- Web UI (Vue 3 SPA) with sidebar shell, dashboard, command palette and themes.
- Client management: permissions, display-mode override, legacy ordering,
  virtual-display policy, connect/disconnect commands, unpair, disconnect.
  New clients default to Launch Apps plus all input types (`0x07001F00`).
- Update checks: daily GitHub release check, dashboard and top-bar status, and a
  system-tray notification once per release.
- Assisted Windows updates: portable ZIP download, SHA-256 verification, backup,
  service restart and rollback on failure. See [updates.md](updates.md).
- Complete Spanish localization catalog, including the update UI and permission
  pages.
- App management: create/edit/delete, covers, launch/close, manual ordering,
  drag-and-drop, Alphabetize, Save Order, `.art` launcher export.
- Pairing: legacy PIN and OTP with QR, manual host/port, 3-minute expiry.
- Global prep/state/server commands.
- Remote server commands without a stream: authenticated `POST /servercmd?index=N`,
  used by Artemis for shutdown/restart/cancel actions.
- Virtual display via SudoVDA, including HDR and per-client identity.
- Gamepad backends:
  - Virtual HID Broker (libvirtualhid) with license management.
  - ViGEmBus fallback for Xbox 360/DS4.
- Gamepad precision: configurable stick/trigger deadzones, radial filtering,
  center snap, resume neutralization and Steam Controller detection.
- Application posters scaled without cropping (contained image plus blurred
  backdrop) and a curated Featured Apps page with Artemis 2026.
- Input tab status panel for ApolloInput Nova, including the active host
  backend, precision values and Virtual HID Broker profile requirements.
- Virtual-input status/license UI and release/download links.
- Quit/restart, logs, permissions, troubleshooting.
- Windows installer with SudoVDA auto-install and firewall setup.

## Drivers and backends

### SudoVDA (virtual display)

- Bundled in the installer and portable package.
- Installed on this machine; device `SudoMaker Virtual Display Adapter`
  (`ROOT\DISPLAY\0000`).
- Still needs a real stream test for HDR, refresh and isolation.

### ViGEmBus (gamepads)

- BSD-3-Clause, EOL (1.22.0, 2023) but signed and working.
- Installed as the free fallback for Xbox 360 and DualShock 4.
- The new `libs/apollo-input` library tests it end-to-end: create virtual pad,
  read through XInput, press A, move stick, release, and DualSense → DualShock 4
  fallback.
- Does not support Xbox One/Series, DualSense, Switch Pro or adaptive triggers.

### Virtual HID Broker (libvirtualhid)

- Installed and compatible (`2026.914.1218.10`).
- License state: **unlicensed**; the broker is running and the API returns
  purchase/manage URLs.
- A paid machine license is required for driver-backed devices. Apollo cannot
  bundle or bypass it: the broker/driver use the LizardByte Source-Available
  License 1.0, which prohibits redistribution and circumvention.

### Apollo HID (native driver, host backend integrated)

- **Current code (2026-12-07):** driver **0.1.5.9 installed and OK**
  (`ROOT\SYSTEM\0001`, local self-signed certificate; the live package keeps the
  development ACL), client/core **0.7.5 vendored** in `libs/apollo-hid`, protocol
  3, up to 8 pads. ApolloInput Nova **0.4.2** with stable identity, Xbox
  XUSB/XInput profiles, client-owned PnP cleanup and `reap_stale_devices()` is
  wired in the host. Xbox 360/One/Series/Elite use the native XUSB companion;
  the selected profile sets the reported VID/PID. The host frees a pad, reaps
  immediately and triggers a one-second retry burst for 30 s; a 60 s reaper
  remains as the long-stop. The reaper skips while a controller is active and
  performs one SetupAPI enumeration per pass.
- **Windows installer:** the 1.0.5 RC NSIS package bundles the **0.1.5.9**
  production-ACL UMDF2 package as the optional **Apollo HID Gamepad** component
  (`src_assets/windows/drivers/apollohid`). The component is disabled by
  default; the development-signed package requires `--allow-dev-cert` and the
  build option `APOLLO_HID_BUNDLE_ALLOW_DEV_CERT=ON`. CPack staging and the
  generated `project.nsi` were verified; a clean-VM
  install/upgrade/uninstall and ACL test is still pending. The package can also
  be installed separately.
- **Verification evidence:** Apollo HID CTest **19/19 MSVC** and **18/18
  MinGW** (2026-12-06); conformance **92/92 + fuzz 5.000** against 0.1.5.7, with
  **4 Apollo devnodes + 1 orphan child removed** and **0 VHF
  Apollo/children**. The conformance suite has not been repeated against
  0.1.5.9. The checks cover session close with an open game HID and a
  crash-style raw leftover. On 2026-12-06 a non-elevated CTest had left 72
  parents + 36 orphans; elevated cleanup returned 130 non-present devnodes and
  **0 Apollo / 0 orphans**. The conformance tool now skips with exit 77 when not
  elevated.
- **Host binary:** the corrected XUSB/reaper build is deployed live (SHA
  `396336D6...7346F3`, 238.844.749 B, reports `1.0.4-dirty`). The **1.0.5 RC**
  built from `9ba0cb37` passed **972 tests / 958 pass / 14 skipped / 0 failed**;
  its installer and portable binaries are signed with the local development
  certificate but were **not deployed**. DualSense/Ghost of Tsushima were
  validated on the live build. A crash-style HID ghost (2 Apollo + 1 orphan) was
  removed by the running service in **30 s**, and the dry-run returned 130
  non-present / 0 Apollo / 0 orphans. **Fritchii Player 0** maps the Apollo pad
  `045E:0B12` and the A/B swap was the BSP-D8 Switch layout. Pending: real
  emulator/game session, DS4/Xbox/Switch/Steam, `joy.cpl`/Steam, feedback
  detail, 1.000 cycles, clean-VM ACL test and public OV signing. Full list in
  `apollo HID/docs/PENDING-VALIDATION-2026-12-06.md` and
  `INCIDENT-BSP-D8-ABXY-2026-12-06.md`.
- **Historical (2026-11-29, driver 0.1.2.1):** client/core **0.2.1**, protocol 2;
  9/9 driver/library tests passed at that time. The bullets below are that
  historical evidence, not the current package.
- Verified on 2026-11-29:
  - **PS5/DualSense**: enumerates as `054C:0CE6`, 64-byte HID reports and
    DirectInput. It is a **compatibility HID**, not the native DualSense layout:
    triggers, buttons, IMU, touchpad and battery are at DS4 offsets. Adaptive
    triggers are approximate, and there is no Bluetooth `0x31` report.
  - **Xbox One/Series**: enumerates as `045E:02D1/0B12`, 17-byte HID reports and
    DirectInput (6 axes / 20 buttons / 1 POV). **XInput does not see it**
    (`XInputGetState` = 1167); use ViGEmBus for XInput.
  - **DS4**: the most mature profile, but the touchpad encoding is shifted one
    byte from the public layout.
- References for a future native DualSense profile:
  [DualSenseClient](https://github.com/DualSenseClient/DualSenseClient)
  (C#, GPL-3.0): input/output framing, 47-byte output payload, 11-byte adaptive
  trigger blocks and Bluetooth CRC seeds; and
  [dualsensectl](https://github.com/nowrep/dualsensectl) (C, GPL-2.0): all
  adaptive-trigger modes, LEDs, audio and CRC32 in a compact CLI. Use them as
  **specifications/references**; direct code reuse in the MIT `apollo HID`
  driver would require a license decision (the Apollo host itself is GPL-3.0).
- Full driver audit: `apollo HID/docs/AUDIT-2026-11-29.md` (kept with the driver
  project, outside this repository).

### `libs/apollo-input`

ApolloInput Nova **0.4.2**, a standalone MIT library with a portable gamepad
model, profiles, compatibility fallback, anti-drift, stable identity, native
XUSB/XInput Xbox profiles and Apollo HID/ViGEmBus/uinput/null backends. The vendored copy in `libs/apollo-input`
builds and passes its two tests; the host calls
`create_compatible_with_identity()` with `pad/<profile>/<globalIndex>`. The Apollo HID backend uses the native UMDF2 + VHF driver,
supports all built-in profiles (PS5 is native; Xbox uses the XUSB/XInput
companion; Switch/Steam use compatibility HID descriptors), and creates one
client handle per virtual device. **Implemented does not mean native for every
profile:** Switch and Steam still use compatibility descriptors. See
[apollo-input.md](apollo-input.md) and the controller compatibility study in
[controller-compatibility.md](controller-compatibility.md).

The Apollo streaming host has the ApolloInput precision patch applied:

- `gamepad_stick_deadzone` and `gamepad_trigger_deadzone`;
- radial stick filtering and exact center snap;
- trigger resting-noise filtering;
- neutral gamepad state when a paused session resumes;
- `LI_CTYPE_STEAM` handling and paddle mapping preparation.

On Windows, Apollo now links `apollo::input` and exposes Apollo HID as the
explicit `gamepad_driver = apollohid` option. The host handles per-slot device
lifecycle, input state, touch, motion and feedback. The `all` policy still
selects only Virtual HID Broker and ViGEmBus; Apollo HID remains an explicit
choice. On this machine the service is running with Apollo HID selected. Game,
Steam and hardware verification remain outstanding; Xbox 360/One/Series/Elite
use the XUSB/XInput companion.

## Known limitations and open work

| Priority | Item | Notes |
|---|---|---|
| Low | Deployed binary provenance | The live host is the working-tree build `C4CB7193...DCFB4` (`1.0.10-dirty`); the clean **1.0.10** release build (`316DC69B...4364`) is published in the `v1.0.10` release with green CI. Both are the same source; the service stays on the dirty build until the next validated redeploy. |
| High | Real pairing/streaming with Artemis | Firewall/Private network, credentials, PIN/OTP, video/audio/input, close session |
| High | SudoVDA stream validation | Resolution, HDR, refresh, isolation |
| High | NSIS installer on a clean machine | Install, upgrade, uninstall and SudoVDA; validate Apollo HID as a separately installed driver package |
| Medium | Virtual HID Broker license | Only needed when that backend is selected; Apollo HID covers extended profiles for free |
| Medium | Code signing | Host installers/portable ZIPs (1.0.4, 1.0.10) are unsigned; the Apollo HID driver package is development-signed. Public OV/SignPath signing is still pending |
| Medium | End-to-end power actions from Artemis | Test `/servercmd` with a paired device and `server_cmd`; verify shutdown, restart and cancel |
| Medium | Apollo HID host hardware validation | Verify buttons, axes, feedback, touch/motion and clean disconnect with the installed driver; currently not covered by host CTest |
| Medium | DualSense/Edge game validation | Native USB `0x01` (64 B), BT `0x31` and feature reports are implemented; touchpad/IMU/adaptive-trigger validation in a real game remains pending |
| Medium | Xbox XInput/SDL3 through Apollo HID | XUSB/XInput companion validated standalone; composite HID + XUSB uses separate ContainerIDs (1.0.8+). The USB/IP GIP path is validated for RetroBat/Eden on 2026-12-08 (SDL2/SDL3, XInput slot 0, two pads). The 2026-12-09 feedback sidecar (`2EDBF9D7...225DBE`) is installed and logged an elevated USB/IP session on 2026-12-09. **Open:** GIP rumble validation and exact per-model identity; see `apollo HID/docs/PENDING-2026-12-08.md` |
| Medium | Driver source control and CI | `apollo HID` has its own Git repository and CI workflows; production ACL, signing and hardware cleanup remain open |
| Medium | Native CI + release automation | Native Windows CTest runs on `main`/manual dispatch; signed release automation is still manual |
| Low | macOS `vt_software` | Not tested on macOS hardware |
| Low | UHID backend / SDL3 test backend | Planned in `apollo-input` |
| Low | Linux/macOS native validation | Windows is the tested platform |

## How to run a real test

1. Install Apollo with `Apollo-1.0.10-win64-setup.exe` (current release,
   unsigned) or `Apollo-1.0.4-win64-setup.exe` (previous stable), or extract
   the matching portable ZIP. Release assets are published on the
   `v1.0.10` GitHub release; local copies are in `_update\dist`.
2. Open `https://<host>:47990/welcome` and create credentials.
3. Allow `apollo.exe` in Windows Firewall and use a Private network profile.
4. Add the host in Artemis (automatic discovery or manual IP).
5. Pair with PIN or OTP; confirm the client appears in **Clients**.
6. Launch **Desktop** or **Steam Big Picture**; verify video, audio and input.
7. Close the session and check that the virtual display/processes are removed.
8. For gamepads:
   - ViGEmBus fallback: select the ViGEmBus backend in **Configuration → Input**;
   - or activate a Virtual HID Broker license in **Troubleshooting**;
   - tune `gamepad_stick_deadzone` and `gamepad_trigger_deadzone` if a physical
     controller drifts at rest.

## Documentation

- [Getting started](getting_started.md)
- [Configuration](configuration.md)
- [Troubleshooting](troubleshooting.md)
- [API](api.md)
- [Building](building.md)
- [apollo-input](apollo-input.md)
- [Controller compatibility](controller-compatibility.md)
- [Changelog](changelog.md)
