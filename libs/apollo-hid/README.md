# Apollo HID

> **Repositorio privado:** https://github.com/leonidas10009/apollo-HID
>
> **Estado:** Fases 1-5 implementadas en código. Driver **UMDF2 + VHF** y cliente
> con todos los perfiles integrados: **generic**, **DualShock 4**, **DualSense/
> Edge nativo**, **Xbox 360/One/Series/Elite (XUSB/XInput)**, **Switch Pro** y
> **Steam Controller/Deck**. **Protocolo 3** con slots por cliente, multi-controller (hasta 8
> mandos) y feedback asíncrono (inverted call) con cola acotada. Cliente/core
> **0.7.5** y driver **0.1.5.9 instalado** incluyen identidad Apollo con
> namespace, registro global de identidad, SET_FEATURE/0x22, traza segura,
> propiedad XUSB, el harness libScePad y el endurecimiento XUSB del
> 2026-12-06. **Instalación 2026-12-07:** driver **0.1.5.9** en
> `ROOT\SYSTEM\0001` **OK**, catálogo **Valid**, con conformidad **92/92 + fuzz
> 5.000** contra el propio 0.1.5.9; la pasada retiró **10** devnodes Apollo y
> el dry-run posterior quedó **0**. XUSB ownership-check y 5 s con identidad
> `045E:02E0` pasaron en slot 0 (caps, packets, rumble y LED). 0.1.5.9 mantiene
> la identidad Xbox One S Bluetooth `045E:02E0` y añade el hardening legacy/XUSB.
> El servicio Apollo está **Running/Automatic** y los
> puertos `47984/47989/47990/48010` escuchan con Web UI **401**. El host
> desplegado es el build XUSB nuevo (SHA-256
> `396336D6E573952E6B2F7B9651B76AF368709CE47FA6EAD388E520C2407346F3`,
> 238.844.749 B; reporta `1.0.4-dirty` hasta el bump de 1.0.5). Quedan **24
> devnodes USB/BT no presentes (no son 24 mandos)**, que no se tocan. La evidencia 77/77 de
> 0.1.5.4 queda como histórica. El instalador NSIS de Apollo incluye este
> paquete como componente opcional **Apollo HID Gamepad**; el staging de CPack
> y el `project.nsi` están verificados y falta la prueba en VM limpia.
>
> **Test signing (2026-12-06):** estaba activo (`Yes`); se desactivó con
> `bcdedit /set {current} testsigning off` y BCD quedó en **No**, pendiente del
> próximo reinicio. El paquete es UMDF2 con CAT autofirmado confiado y no lo
> necesita; falta confirmar `ROOT\SYSTEM\0001` tras el reinicio. Secure Boot
> sigue **desactivado**.
>
> **Revisión legacy 2026-12-07:** el driver en fuente pasa a **0.1.5.9** con
> aislamiento del stack ViGEmBus/libvirtualhid, limpieza automática conservadora,
> seqlock XUSB reiniciado, `WAIT_FOR_INPUT` en desconexión, purga de colas en
> teardown, comprobación de hardware ID XUSB, `ReadIndex` fail-fast, feedback por
> `WAIT_OUTPUT`, bloqueo VHF fuera del mutex y test puro de exclusión de físicos.
> El equipo ya tiene **0.1.5.9 instalado** y validado; ver
> [REVISION-LEGACY-2026-12-07.md](docs/REVISION-LEGACY-2026-12-07.md). El
> hallazgo principal: **el driver no heredó el fallo legacy de mandos físicos**;
> el riesgo sigue en `Apollo-master`/`ViGEmBus refunded` y en la opción
> `vigembus` del host.
>
> **Revisión XUSB 2026-12-06:** el mando virtual Xbox usaba el ContainerID nulo;
> en builds actuales de Windows `xinput1_4` entonces omite el **slot 0** (el
> primer pad aparecía en el slot 1). El cliente 0.7.5 pasa un ContainerID
> estable por índice, espera a que el companion arranque antes de dar el mando
> por creado, retira fantasmas `SWD\ROOT\APOLLO000x` y el reaper del host
> incluye esa fase. **Prueba XUSB PASS:** `container index 0`,
> `XInputGetState(0)=0`, slots 1-3 `1167`, packets `1→…→1126`, rumble
> `117/58`, LED `0x6`; la limpieza retiró el fantasma viejo y el del test.
> **Hallazgo posterior:** `XInputGetCapabilities(0)` devolvía `SubType=0`
> (UNKNOWN); SDL3 descarta esos mandos aunque `XInputGetState` funcione.
> 0.1.5.8 fija Type=1, SubType=1, Flags=`0x0002` y ProductVersion=`0x0000` en
> las respuestas XUSB; el perfil `xone` usa `045E:02E0` (Xbox One S Bluetooth).
> `apollo-xusb360 --identity 045E:02E0` confirma que
> `XInputGetCapabilitiesEx` coincide con el mando físico (VID/PID/version,
> subtype, flags, botones `0xF3FF`, vibración `255/255`). SDL3 3.4.8 enumera el
> pad virtual como `Xbox One S Controller`; su GUID en slot 0 es
> `0300fa675e040000e002000000007801`, el mismo del físico. El análisis completo
> está en [docs/XBOX-ONE-S-BT-045E-02E0.md](docs/XBOX-ONE-S-BT-045E-02E0.md).
>
> **Identidad y coexistencia:** VHF no expone strings HID (serial, producto,
> fabricante); `VHF_CONFIG.InstanceID` es el identificador PnP, no el serial que
> lee `HidD_GetSerialNumberString`. Por eso un mando físico y uno virtual del
> mismo perfil pueden confundirse en SDL/Steam. El análisis completo, el modelo
> de amenazas, la arquitectura de dos planos (VHF para compatibilidad, HID
> minidriver/USB-IP para identidad real) y el plan de pruebas están en
> [REVISION-IDENTIDAD-2026-12-04.md](docs/REVISION-IDENTIDAD-2026-12-04.md).
>
> **Compatibilidad real:** PS5/DualSense usa el layout nativo USB 0x01, el
> descriptor real de 273 B, el output 0x02, feature reports de calibración/
> pairing/firmware y un encoder BT 0x31; el hardware Bluetooth ya está validado
> con input, touchpad, IMU, batería, RGB, LEDs, rumble y gatillos. **El 2026-12-05
> el DualSense virtual funcionó en un emulador y en Ghost of Tsushima (“va
> perfecto”, reportado por el usuario).** Faltan Steam y el detalle de feedback/
> gatillos adaptativos en juego.
> Xbox 360/One/Series/Elite usan el **companion XUSB/XInput** propio; la ruta
> ViGEmBus/libvirtualhid es **legacy y no debe usarse** (rompe mandos físicos con
> Code 10). DS4 incluye USB, Bluetooth
> 0x11, output y feature
> reports; el touchpad ya está corregido. Ver
> [AUDIT-2026-11-29.md](docs/AUDIT-2026-11-29.md).
>
> **Integración Apollo:** `gamepad_driver = apollohid` está configurado en el host, con `ApolloHidBackend`, descripciones dinámicas por backend en 22 idiomas y aviso de Virtual HID Broker suprimido para Apollo HID. Falta validación en juegos/Steam y pruebas de producción. Última actualización: **2026-12-05**.
>
> **Ciclo de vida PnP:** la identidad estable evita crear un devnode por
> proceso, pero `VhfDelete` no borra el devnode: lo deja como Code 45. El
> teardown retira el devnode exacto con `DIF_REMOVE` y el primer `create()` del
> servicio ejecuta un reaper de no presentes. Criterio de aceptación: **0 nodos
> VHF Apollo Code 45** tras 1.000 ciclos y tras matar/reiniciar el servicio. Ver
> [PHANTOM-NODES-ROOT-CAUSE.md](docs/PHANTOM-NODES-ROOT-CAUSE.md).

## Repositorio

- **Remoto:** <https://github.com/leonidas10009/apollo-HID> (privado).
- **Rama principal:** `main`.
- **Tags de release:** `v0.7.1` (cliente/core) y `v0.1.5.3` (driver) apuntan al
  mismo commit de release `a29adf7` (2026-12-01). La rama `main` avanzó después
  con correcciones de feedback Bluetooth para DS4 y DualSense; esas correcciones
  todavía no tienen tag/versionado nuevo.
- **CI:** GitHub Actions para MinGW y MSVC, consumidor del paquete CMake y
  workflow manual del paquete UMDF; ver [docs/CI.md](docs/CI.md). En la
  verificación del 2026-12-07: **20/20 MSVC** y **19/19 MinGW UCRT64** (incluye
  `identity` y `devnode-cleanup-policy`; conformidad omitida sin elevación).
- **Clonar:**

  ```powershell
  git clone https://github.com/leonidas10009/apollo-HID.git
  cd apollo-HID
  ```

- **Historial inicial:** baseline `0.2.1`/`0.1.2.1`, modelo de firma UMDF,
  implementación nativa de DualSense, feature reports de PS4/PS5 y actualización
  de estado a `0.4.0`/`0.1.4.0`, feedback asíncrono `0.5.0`/`0.1.5.0` y la
  puerta de conformidad `0.6.0`/`0.1.5.1` y Switch Pro nativo `0.7.0`/`0.1.5.2`.
- **No se versionan** binarios, certificados privados (`*.pfx`, `*.pvk`), logs de
  build ni directorios `cmake-build-*`; ver `.gitignore`.

El estado de instalación, las validaciones más recientes y los pendientes de
producción están en [docs/STATUS.md](docs/STATUS.md). Los resultados de pruebas
indicados allí son evidencia fechada; no sustituyen una ejecución sobre cambios
locales sin confirmar.

## Objetivo

Crear el backend virtual propio de **ApolloInput Nova** para Windows usando
**UMDF2 + Virtual HID Framework (VHF)**, sin depender de ViGEmBus ni de la
licencia de Virtual HID Broker.

Perfiles objetivo:

- Xbox 360/One/Series/Elite (XUSB companion; ViGEmBus/libvirtualhid **legacy,
  no usar**)
- Xbox Elite: palancas no GIP (XUSB no las expone)
- DualShock 4
- DualSense
- DualSense Edge (palancas)
- Switch Pro
- Steam Controller
- Steam Deck
- Generic HID

Capacidades objetivo: rumble, trigger rumble, LEDs, batería, IMU, touchpad,
palancas, gatillos adaptativos y reportes HID de salida.

## Estado actual (2026-12-07)

| Elemento | Estado |
|---|---|
| Driver | **0.1.5.9 instalado y OK** en este equipo (`ROOT\SYSTEM\0001`), UMDF **2.23**, VHF + XUSB. Mantiene la identidad Xbox One S Bluetooth `045E:02E0` y añade hardening legacy/XUSB: reaper conservador, seqlock reset, `WAIT_FOR_INPUT` en desconexión, purga de colas, `ReadIndex` fail-fast y flags wired. |
| Protocolo | **3** — slots por cliente, `AUTO_SLOT`, limpieza por handle, `WAIT_OUTPUT` con cola acotada; compatible con drivers 2 vía polling |
| Paquete instalado | **0.1.5.9**, `ROOT\SYSTEM\0001` **OK**, `DriverVersion 0.1.5.9`, publicado como `oem18.inf`, firma local autofirmada y catálogo **Valid**. Conformidad **92/92 + fuzz 5.000** contra 0.1.5.9; la pasada retiró **10 devnodes Apollo** y la limpieza posterior quedó **0 Apollo / 0 huérfanos**. Quedan 24 devnodes HIDClass no presentes (no son 24 mandos), no Apollo |
| Perfiles implementados | `generic`, `dualshock4`, `dualsense`, `dualsense_edge`, `xbox_one`, `xbox_series`, `xbox_elite`, `switch_pro`, `steam_controller`, `steam_deck` |
| Cliente | **0.7.5**; `Client::open/create/create_pad/destroy/submit/read_output/wait_output/device_info`; handle overlapped y lecturas concurrentes con el envío de input. `destroy`/`close` retiran el devnode PnP exacto, `open` ejecuta el reaper de arranque (padres e hijos Apollo por contenedor/padre, más XUSB) y `reap_stale_devnodes()` permite al host repetir la limpieza mientras el servicio sigue vivo; la fase XUSB `SWD\ROOT\APOLLO000x` está incluida y los huérfanos ambiguos quedan para `apollo-hid-cleanup --orphans`. El host Apollo usa `create_compatible_with_identity` con clave durable |
| Identidad | **Nuevo**: `IdentityId` de 128 bits, `InstanceID` PnP `APOLLO-HID-<32 hex>`, `ContainerID` namespaced, registro global en el driver, rechazo de duplicados, RNG para serial vacío. **El serial HID sigue vacío con VHF**; ver el informe [REVISION-IDENTIDAD-2026-12-04.md](docs/REVISION-IDENTIDAD-2026-12-04.md) |
| Coexistencia física/virtual | **Pendiente de política de host**: VHF no publica strings/serial HID; un físico y un virtual del mismo perfil pueden confundirse en SDL/Steam. Ver informe de identidad |
| Multi-controller | **Hasta 8 mandos**, uno o varios clientes; herramienta `apollo-hid-multipad` |
| Tests locales (2026-12-07) | **20/20 MSVC** (incluye `identity`, `device-identity`, `devnode-cleanup`, `devnode-cleanup-policy` y `xusb360`; `driver-conformance` se omite sin elevación) y **19/19 MinGW UCRT64** (incluye `identity`, `devnode-cleanup`, `devnode-cleanup-policy` y `xusb360`; `device-identity` es solo MSVC) |
| Conformidad (2026-12-07) | **PASS 92/92** contra **0.1.5.9 instalado** + fuzz 5.000, incluidos identidad, features DualSense, contrato IOCTL, cierre de sesión con HID abierto y leftover de crash. La pasada retiró **10** devnodes Apollo; dry-run posterior **0**. XUSB ownership-check PASS y 5 s con identidad `045E:02E0` PASS (slot 0, caps, packets, rumble/LED). Ver [docs/CONFORMANCE.md](docs/CONFORMANCE.md) |
| libScePad | **Ghost of Tsushima PASS 2026-12-05** con build 0.3.2/driver 0.1.5.5 (reportado por el usuario). Harness 2026-12-04 con 0.1.5.4: `type=2`, `bus=1`, `connected=1`, touchpad e input cambiante. Quedan `joy.cpl`/Steam y feedback detallado |
| CI | **GitHub Actions**: MinGW UCRT64 y MSVC en cada push/PR, consumidor del paquete CMake; `Driver package` manual en runner self-hosted con WDK. Ver [docs/CI.md](docs/CI.md) |
| Driver log | `VHF ready` + `VhfReadReportSubmit status=0x0` confirmados en generic/DS4 |
| Validación HID | Generic/DS4 histórico y DS4/DS5 físico BT: 64/78 B con ejes. DS4 BT 2026-12-03: input/DirectInput, features `0x02/0xA3`, LED y rumble; touchpad/click/IMU/batería históricos 2026-12-01, no repetidos; `0x12` error 87. Xbox 1708 BT: HID 16 B y XInput validado. Switch Pro: `0x30` de 64 B. Ver [VALIDATION-MATRIX.md](docs/VALIDATION-MATRIX.md) |
| `ReadFile`/DirectInput | **ReadFile validado con los 10 perfiles virtuales**: creación, VID/PID y reportes HID cambiantes. Pro Controller físico `057E:2009` por BT: 128 muestras DirectInput con cambios de ejes/botones. SDL/Steam/juegos y espejo físico→virtual siguen pendientes |
| Probador visual | `apollo-hid-pad.exe`: mando físico → mando virtual |
| Touchpad físico | Raw Input DS4/DS5 (USB/BT) implementado; DS4/DS5 BT con evidencia histórica 2026-12-01 (coordenadas, rango completo y click). La sesión DS4 del 2026-12-03 no repitió la captura táctil. Ver [VALIDATION-MATRIX.md](docs/VALIDATION-MATRIX.md) |
| Feedback DS4/DS5 | Offsets corregidos; DS4 BT (`hw_control=0xC3`) con LED/rumble y DS5 BT (`release_leds` + `valid0=0x03`/`valid2=0x04`) con LED/rumble/gatillos validados en hardware. El bridge del host reenvía los bloques crudos de gatillos, el modo off y las paradas de rumble; Artemis PC los aplica por SDL y Artemis TV 1.0.6 añade una ruta BT experimental. **Ghost of Tsushima 2026-12-05**: el input del DualSense virtual funciona; falta confirmar por separado rumble/adaptativos en juego/Steam |
| Multi-pad validado | **8 genéricos**, **4 DS4** con `--per-client`, todos los slots 0 por cliente; cierre de un cliente no afecta al otro; matar el proceso limpia sus mandos |
| Enumeración verificada | `generic`, DS4, DS5, Xbox Series, Switch Pro y Steam enumeran con VID/PID correcto. DS5 y Switch Pro usan layout nativo; **Xbox 360/One/Series/Elite usan el companion XUSB/XInput** desde el 2026-12-06. Switch: `057E:2009`, input `0x30` de 64 B validado |
| **Compatibilidad PS5/Xbox** | **PS5:** layout nativo USB 0x01, descriptor real de 273 B, output 0x02, gatillos, touchpad/IMU/batería, feature reports 0x05/0x09/0x20 y encoder BT 0x31 con CRC. Físico BT validado (touchpad, click, IMU, batería, LED, rumble y gatillos); Steam/juego pendientes. **Xbox One/Series/Elite:** el host crea un **XUSB/XInput nativo** con identidad `045E:02E0/0B12/0B00`; el ContainerID por índice corrige el slot 0 y `create()` espera al companion. Físico Xbox 1708 BT validado por XInput (botones, D-pad, sticks, LT/RT y rumble L/R); RT de esta unidad llega a 243/255. **A/B resuelto:** era el layout Switch del mando BSP-D8; `Y + A + Home` lo devolvió a Xbox; ver [INCIDENT-BSP-D8-ABXY-2026-12-06.md](docs/INCIDENT-BSP-D8-ABXY-2026-12-06.md). **Xbox 360:** XInput nativo vía XUSB companion; **PASS sintético `045E:028E`** (misma ruta XUSB que Xbox One), hardware/game **N/A**. Ver [XBOX-INPUT.md](docs/XBOX-INPUT.md) y [XUSB360.md](docs/XUSB360.md) |
| Concurrencia VHF | Puerta atómica sin mutex durante `VhfReadReportSubmit`; reentrancia segura |
| Firma local | Certificado autofirmado confiado en `LocalMachine\Root` y `TrustedPublisher`; UMDF x64 no requiere test signing para uso propio |
| Modo de pruebas | **Desactivado el 2026-12-06** (`testsigning No` en BCD); el cambio se aplica al reiniciar. Pendiente confirmar `ROOT\SYSTEM\0001 = OK` tras el reinicio |
| Firma distribución | CAT firmado por **OV** de CA pública, **SignPath Foundation (0 €, repo público)** o **autofirmado con confianza en el instalador (0 €, con advertencia)**; EV/atestación solo para kernel, ARM64, S Mode o Windows Update. Ver [SIGNING.md](docs/SIGNING.md) |
| Integración Apollo | **Desplegado 2026-12-06:** ApolloInput Nova **0.4.0** con el camino Xbox nativo XUSB/XInput y `Backend::reap_stale_devices()`. Host **0.7.5** desplegado (SHA-256 `396336D6...7346F3`, 238.844.749 B, `1.0.4-dirty`), driver **0.1.5.9**, servicio Running y Web 401. **Prueba XUSB PASS:** `container index 0`, `XInputGetState(0)=0`, slots 1-3 `1167`, packets `1→126→…→1126`, rumble `117/58`/parada y LED `0x6`; `XInputGetCapabilitiesEx` coincide con el mando físico. Fritchii Player 0 detecta/mapea el pad virtual `045E:0B12` (2026-12-06); falta juego/Steam. **A/B resuelto:** era el layout Switch del mando BSP-D8; `Y + A + Home` lo devolvió a Xbox; ver [INCIDENT-BSP-D8-ABXY-2026-12-06.md](docs/INCIDENT-BSP-D8-ABXY-2026-12-06.md). El instalador NSIS de Apollo incluye el paquete **0.1.5.8** como componente opcional **Apollo HID Gamepad** |

Validado en generic/DS4 (histórico):

- el driver se instala y arranca con estado `OK`;
- el cliente crea y destruye un controlador genérico;
- Windows enumera el gamepad VHF (`HID\HID_DEVICE_SYSTEM_VHF\...`);
- el driver recibe el estado y llama a `VhfReadReportSubmit` correctamente;
- la API HID de Windows devuelve informes de 7 bytes con el stick y el botón A
  cambiando para `generic`;
- la API HID devuelve informes de 64 bytes para `dualshock4` con sticks,
  gatillos, botones, touchpad, IMU y batería;
- el flujo `ReadFile` entrega **7 y 64 bytes** respectivamente, con el report ID
  en el primer byte (el bug de VHF que enviaba solo el payload está corregido);
- **DirectInput** enumera ambos mandos y muestra ejes/botones en vivo;
- el feedback DS4 se decodifica con el layout USB 0x05 corregido (2026-11-22);
  falta confirmarlo con un juego real.

Falta la confirmación visual en `joy.cpl`/Steam. **Ghost of Tsushima validó el
DualSense virtual en un juego real el 2026-12-05**; el feedback/adaptativos
detallados siguen pendientes. DirectInput ya está validado con
`apollo-hid-dinput`.

## Cobertura por perfil

| Perfil | Implementación | ¿Total? |
|---|---|---|
| DualShock 4 | USB + BT 0x11 + output + feature reports | **Casi** (input/feedback BT validados; touchpad histórico; falta repetir botones/touchpad/IMU/batería y joy.cpl/Steam/juego) |
| DualSense | USB 0x01 + BT 0x31 + output 0x02 + feature reports | **Casi** (hardware BT validado; **Ghost of Tsushima PASS 2026-12-05**; falta joy.cpl/Steam y feedback detallado) |
| DualSense Edge | Layout DS5 + bits raw de Fn/paddles | **Aplazado** (sin trabajo 1.x) |
| Xbox One/Series/Elite | XUSB companion + HID de compatibilidad (diagnóstico) | XInput nativo XUSB; A/B resuelto (BSP-D8 layout Switch); HID virtual, espejo y Steam pendientes |
| Switch Pro | Nativo `0x30` + `0x21`/`0x81` + SPI | Input físico BT leído y perfil virtual HID probado; SDL/Steam/juego y espejo pendientes |
| Steam Controller/Deck | HID de compatibilidad | **PASS sintético HID** 6 ejes/20 botones/1 POV; protocolo Valve nativo y Steam/hardware **N/A** (sin dispositivo) |
| Generic | HID mínimo | No (ampliación opcional) |
| Xbox 360 | XUSB companion (baseline) | **PASS sintético `045E:028E`** (XInput, caps, packets, rumble, LED); hardware/game **N/A**; ViGEmBus/libvirtualhid legacy, no usar |

Detalle y criterios de “totalidad” en
[PROFILE-MATRIX.md](docs/PROFILE-MATRIX.md). El protocolo Switch Pro nativo y el
bloqueo de Switch 2 están en [SWITCH-PRO.md](docs/SWITCH-PRO.md).

**Alcance decidido:** DualSense Edge, Xbox Adaptive y PlayStation Access quedan
aplazados. **Xbox 360/One/Series/Elite** usan XInput nativo vía el companion
XUSB; los perfiles HID de Xbox quedan como diagnóstico. **ViGEmBus/libvirtualhid
es legacy y no debe instalarse**: está implicado en Code 10 de mandos físicos.
GIP real queda fuera de alcance. No habrá perfiles por modelo para mandos de
terceros: usan `generic`. Si un dispositivo real necesita más controles, se
evaluará una sola ampliación `generic_extended` en lugar de desarrollar un perfil
por mando.

## Pila de dispositivos virtuales

Apollo HID no trabaja aislado: en una sesión real debe coordinarse con la
pantalla virtual de SudoVDA, el companion XUSB y ApolloInput Nova. El orden de
creación/destrucción, los fallbacks y la política de pantalla principal están en
[docs/VIRTUAL-DEVICE-STACK.md](docs/VIRTUAL-DEVICE-STACK.md).

## Limitaciones conocidas (2026-12-03)

- **PS5/DualSense:** el layout nativo USB 0x01, el descriptor real, el output
  0x02, los feature reports y el encoder Bluetooth 0x31 están implementados y
  cubiertos por tests. **Ghost of Tsushima PASS 2026-12-05**; faltan Steam,
  `joy.cpl` y el detalle de feedback/adaptativos.
  El paquete instalado es **0.1.5.9** (descriptor nativo, feature reports y
  Switch Pro nativo de 64 B); 0.1.5.4 queda como evidencia histórica.
- **Xbox One/Series/Elite:** desde el 2026-12-06 el host ya no crea el perfil
  HID para estos mandos: `gamepad = xone/xseries/elite` usa el companion
  **XUSB/XInput** con identidad `045E:02E0/0B12/0B00`. El paquete 0.1.5.9
  instalado mantiene el **ContainerID no nulo**, la espera de arranque del
  companion, la retirada de fantasmas `SWD\ROOT\APOLLO000x` y añade el
  hardening XUSB. El **Xbox 1708 físico por Bluetooth**
  (`045E:02E0`) está validado por XInput: A/B/X/Y, LB/RB, View/Menu, LS/RS,
  D-pad, sticks, LT `0..255`, RT `0..243` con pulsación a fondo (tope de esta
  unidad) y rumble L/R. Guide no se expone por XInput, el 1708 no tiene Share y
  la batería no se publica por Bluetooth. El rumble de gatillo no se pudo probar
  en el mando físico BT. **Validado standalone:** el pad virtual aparece en
  **slot 0**, packets, rumble y LED; la limpieza retira fantasmas. **WGI/GameInput
  en Windows 11 26100 sigue devolviendo 0** aunque el pad está presente y
  `UpperFilters=xinputhid`. El paquete instalado fija Type=1, SubType=1,
  Flags=`0x0002` y versión `0x0000`, y el perfil `xone` reporta `045E:02E0`;
  `XInputGetCapabilitiesEx` coincide con el mando físico y SDL3 3.4.8 lo
  enumera como `Xbox One S Controller`. **Incidencia A/B resuelta (2026-12-06):**
  era el **layout Switch del mando BSP-D8** (`Y + A + Home`), no el host ni el
  cliente. Fritchii Player 0 detecta/mapea el pad virtual `045E:0B12`
  (`engine:sdl`, GUID `030000005e040000120b000000007801`), A/B/X/Y correctos;
  el synthetic bus de Microsoft queda habilitado para WGI. Faltan juego
  nativo/Steam/`joy.cpl` y el espejo físico→virtual. Ver
  [INCIDENT-BSP-D8-ABXY-2026-12-06.md](docs/INCIDENT-BSP-D8-ABXY-2026-12-06.md).
- **DS4:** USB, BT 0x11, output y feature reports implementados. La sesión BT
  del 2026-12-03 validó input/DirectInput, features `0x02/0xA3`, LED y rumble;
  botones, touchpad/click, IMU y batería no se repitieron y el feature `0x12`
  devolvió error 87. Falta validarlo en un juego.
- **Toolchain:** el core y los tests tienen CI; el paquete WDK se compila a mano
  en un runner self-hosted. El paquete **0.1.5.9** está instalado con el ACL de
  desarrollo (autofirmado); el catálogo es **Valid**. Falta el ACL de producción
  y la firma de distribución. La firma local es autofirmada; para distribuir a
  cualquier Windows x64 sirven **OV**, **SignPath Foundation** (0 €, repo
  público) o **autofirmado con confianza en el instalador** (0 €, con
  advertencia), no EV.
- **Feedback:** la ruta asíncrona (`WAIT_OUTPUT`, protocolo 3) está implementada
  y validada históricamente con 0.1.5.4 instalado (timeout, `busy`, cancelación
  y destroy durante wait) por `apollo-hid-conformance`.

El detalle y la evidencia están en
[AUDIT-2026-11-29.md](docs/AUDIT-2026-11-29.md).

## Incidencia Bluetooth HID (estado al 2026-11-21)

En esa sesión, los mandos PS4, PS5 y Xbox estaban **emparejados y conectados**
por Bluetooth (`ConnectionStatus = Connected`), pero Windows creaba sus HID con
**Error 10** y `HidBth` registraba “fuera del rango o no responde”. XInput
devolvía 0 mandos y DirectInput solo veía el mando virtual.

- En esa sesión se descartó un conflicto con ViGEmBus, Apollo HID y el bus
  sintético de Xbox. **En 2026-12-06 se volvió a observar Code 10 con
  ViGEmBus/libvirtualhid instalado**; el stack legacy se retiró y el XInput
  físico volvió tras resetear/re-emparejar el mando. No instalar el stack legacy
  (ver
  [INCIDENT-BSP-D8-ABXY-2026-12-06.md](docs/INCIDENT-BSP-D8-ABXY-2026-12-06.md)).
- Reiniciar Bluetooth, borrar los HID en error y reemparejar no lo arregló.
- `hidbth.sys` se actualizó el **11/11/2026** con **KB5132061**; el rollback se
  ejecutó (DISM 3010) y quedaba **reiniciar**.
- Workaround: conectar el mando por **USB**.

Si los HID siguen en Error 10, revisar
[BLUETOOTH-HID-ISSUE.md](docs/BLUETOOTH-HID-ISSUE.md). Estado de la sesión:
[CONTINUE-HERE.md](docs/CONTINUE-HERE.md).

## Por qué no basta ViGEmBus

ViGEmBus es un driver kernel EOL que solo emula **Xbox 360** y **DualShock 4**.
No se puede ampliar desde ApolloInput Nova ni desde el host:

- no crea DualSense, Edge, Switch Pro, Elite ni Steam;
- no expone gatillos adaptativos, palancas, batería o LEDs de esos perfiles;
- añadir PDOs nuevos exige modificar el driver kernel y firmarlo.

`libvirtualhid` (Virtual HID Broker) sí crea DS5, Switch Pro y Xbox One/Series,
pero requiere una licencia de pago y no cubre Elite/Edge/Steam. Apollo HID nace
como alternativa **MIT**, en modo usuario y con driver propio firmable.

## DualSense nativo (PS5)

El perfil `dualsense` (054C:0CE6) usa el layout nativo capturado de un mando
real, no el layout de compatibilidad de DS4:

| Reporte | Tamaño | Contenido |
|---|---:|---|
| USB input `0x01` | 64 B | sticks 1-4, L2/R2 5-6, secuencia 7, botones 8-10, gyro 16-21, accel 22-27, timestamp 28-31, temperatura 32, touch 33-40, status 53-55 |
| USB output `0x02` | 48 B | flags, motores 2-3, lightbar/player LEDs 43-46, bloques de gatillo de 11 B en 10 y 21 |
| BT input `0x31` | 78 B | cabecera de 2 B + payload común + CRC32 con seed `0xA1` |
| BT output `0x31` | 78 B | tag `0x10`, secuencia, payload común + CRC32 con seed `0xA2` |
| Feature `0x05` / `0x09` / `0x20` | 41 / 20 / 64 B | calibración neutra, pairing/MAC y firmware |

DS4 añade el input BT `0x11` de 78 B, el output USB `0x05`/BT `0x11` y los
feature reports `0x02` (calibración), `0x12` (pairing) y `0xA3` (firmware).

El descriptor HID es el de 273 bytes del DualSense USB real (ejes X/Y/Z/Rz/Rx/Ry,
15 botones y vendor blob). El perfil `dualsense_edge` usa el mismo layout y
mapea `paddle1/2` a los back paddles y `paddle3/4` a Fn1/Fn2.

La API portable añade `encode_dualsense()`, `encode_dualsense_edge()`,
`encode_dualsense_bluetooth()`, `encode_dualsense_output()` y los builders
`make_trigger_effect_*()` (feedback, weapon, vibration, bow, galloping,
machine). Los tests `apollo-hid-dualsense` verifican bytes, CRC, gating de flags
y límites.

El paquete instalado es **0.1.5.9**, con el descriptor nativo. El código 0.1.5.4
añadió el feature `0x22` y acepta `SET_FEATURE 0x08` (Set Bluetooth Control).
Los feature reports de calibración, pairing y firmware se sirven desde `EvtVhfGetFeature`;
0x08 no aplica ajustes de audio/microfono.

## Xbox: decisión de identidad

Apollo HID usa **UMDF2 + VHF** para HID y un **companion XUSB** separado para
XInput. La decisión y sus consecuencias están en
[docs/XBOX-INPUT.md](docs/XBOX-INPUT.md):

- **Xbox 360/One/Series/Elite XInput:** Apollo HID XUSB companion.
- **ViGEmBus/libvirtualhid:** legacy y **no usar**; implicado en Code 10 de
  mandos físicos.
- **HID/DirectInput:** Apollo HID con los perfiles Xbox (diagnóstico).
- **GIP real** (Xbox One/Series, impulse triggers, paddles) queda fuera de
  alcance: requiere otro stack USB/dispositivo.
- Si XInput es obligatorio y el backend correspondiente no está disponible, se
  devuelve un error claro; nunca se entrega un HID que no responde a XInput.

Auditoría reproducible:

```powershell
.\cmake-build-apollo-hid\apollo-hid-xbox.exe 5 xbox_series
```

Resultado esperado en esta máquina: DirectInput **6 ejes, 20 botones, 1 POV**;
XInput slots 0-3 **1167** (0 conectados). Feedback sintético:

```powershell
.\cmake-build-apollo-hid\apollo-hid-write.exe --xbox
```

mientras `apollo-hid-test 8 xbox_series` está activo. El reporte de salida 0x03
decodifica `rumble 34/17` y `trigger_rumble 51/68`.

> **XUSB experimental validado:** el módulo `driver/xusb360` + `Xusb360Pad`
> implementa un companion XUSB mínimo para Xbox 360 (XInput real), dentro del
> **mismo `apollohid.inf`/CAT** (un solo paquete, publicado como `oemNN.inf`).
> Validado:
> `XInputGetState(0)=0`, estado/packet/ejes/
> botones cambiantes, rumble sintético `117/58`, **4/4 pads XInput** y limpieza
> al cerrar/matar. Pendiente juego/joy.cpl/hot-unplug. Ver
> [docs/XUSB360.md](docs/XUSB360.md).
>
> **Alternativa estratégica:** **HIDMaestro** es MIT y ya implementa XInput/XUSB,
> identidades byte-exactas y 344 perfiles. Antes de ampliar el companion propio,
> hay que hacer el spike descrito en
> [docs/HIDMAESTRO-EVALUATION.md](docs/HIDMAESTRO-EVALUATION.md).

## Arquitectura

```text
Apollo host
    │
    ├── gamepad_driver = apollohid
    │       │
    │       └── ApolloInput Nova
    │               └── ApolloHidBackend
    │                       │
    │                       └── apollo-hid-client (C++ user mode)
    │                               │  IOCTL
    │                               ▼
    │                       apollohid_umdf.dll (UMDF2 + VHF)
    │                               │
    │                               └── HID devices visibles para juegos
    │                       apollo_xusb360.dll (companion UMDF2 XUSB)
    │                               │
    │                               └── XInput (Xbox 360, 4 slots)
    │
    ├── legacy: ViGEmBus/libvirtualhid (NO usar; rompe mandos físicos con Code 10)
    └── fallback: Virtual HID Broker (teclado/ratón, si está licenciado)
```

## Estructura

```text
apollo HID/
├── CMakeLists.txt
├── README.md · CHANGELOG.md · LICENSE · THIRD_PARTY.md
├── .github/workflows/{ci,driver}.yml
├── include/apollo/hid/
│   ├── client.hpp · device_interface.hpp · driver_version.hpp
│   ├── devnode_cleanup.hpp · device_identity.hpp · identity.hpp
│   ├── error.hpp · output_queue.hpp · profile.hpp · protocol.hpp
│   ├── report.hpp · slots.hpp · switch_pro.hpp · version.hpp
│   └── xusb360.hpp · xusb360_contract.h
├── src/core/
│   ├── descriptors.cpp/.hpp · profile.cpp · report.cpp
│   └── slots.cpp · switch_pro.cpp
├── src/client/
│   ├── client_win32.cpp · devnode_cleanup_win32.cpp
│   ├── device_identity_win32.cpp · driver_version_win32.cpp
│   └── xusb360_win32.cpp
├── driver/
│   ├── CMakeLists.txt · apollohid.inf.in · apollohid.rc.in
│   ├── driver.cpp · device.cpp/.hpp · ioctl.cpp · trace.hpp
│   └── xusb360/ (apollo_xusb360.c · .rc.in · CMakeLists.txt)
├── tools/
│   ├── apollo-hid-test · multipad · isolation · read · write
│   ├── apollo-hid-features · wait · switch · xbox · dinput
│   ├── apollo-hid-conformance, apollo-hid-scepad · apollo-hid-pad
│   ├── apollo-hid-identity (físico vs virtual, serial/container/conflictos)
│   ├── apollo-hid-cleanup (retira devnodes Apollo no presentes)
│   └── apollo-xusb360 · xinput_loader.hpp
├── tests/
│   ├── protocol · profile · report · report_format · descriptor
│   ├── output_queue · slots · driver_version · client_compile
│   ├── dualsense · playstation · xbox · switch · xusb360 · fuzz
│   ├── devnode_cleanup · identity · device_identity
│   ├── enable_asserts.hpp
│   └── package/
├── cmake/apollo-hid-config.cmake.in
├── scripts/
│   ├── dev-sign-and-install.ps1 · dev-uninstall.ps1
│   ├── install-driver-admin.{cmd,ps1} · sign-release.ps1
│   ├── cleanup-phantom-apollo.ps1
│   ├── verify.ps1 · check-docs.ps1
├── integration/
│   ├── README.md
│   └── apollo_input/ (bundle Nova 0.4.0)
├── docs/
│   ├── ARCHITECTURE · STATUS · PROFILE-MATRIX · PROTOCOL
│   ├── CONFORMANCE · RELEASE-READINESS · PRODUCTION-READINESS
│   ├── VALIDATION-MATRIX · SECURITY · SIGNING
│   ├── XBOX-INPUT · XUSB360 · SWITCH-PRO · VIRTUAL-DEVICE-STACK
│   ├── INTEGRATION · CI · ROADMAP · HIDMAESTRO-EVALUATION
│   ├── CORRECCIONES-PENDIENTES · CONTINUE-HERE
│   └── AUDIT-2026-11-29 (histórica) · revisiones 11-21/11-22
├── LICENSES/HIDMaestro-MIT.txt
└── cmake-build-*/ (ignorados)
```

> Vista de alto nivel; la lista completa y actualizada está en `git ls-files`.
> Los directorios `cmake-build-*`, binarios, logs y certificados privados no se
> versionan.

## Compilar cliente, core y tests

Con MSYS2 UCRT64:

```bash
cmake -S . -B cmake-build-apollo-hid -G Ninja
cmake --build cmake-build-apollo-hid --parallel
ctest --test-dir cmake-build-apollo-hid --output-on-failure
```

Resultado actual (2026-12-07): **20/20 en MSVC** (incluye `xusb360`,
`apollo-hid-identity`, `apollo-hid-device-identity`,
`apollo-hid-devnode-cleanup` y `apollo-hid-devnode-cleanup-policy`) y
**19/19 en MinGW UCRT64**. La conformidad real se ejecutó contra **0.1.5.9**
con **92/92 + fuzz 5.000**; 0.1.5.9 está instalado y validado, y XUSB pasó
ownership-check y 5 s con identidad `045E:02E0`. Los tests fuerzan
`#undef NDEBUG` mediante
`tests/enable_asserts.hpp` para que `assert()` siga activo también en Release.

Verificación reproducible:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\verify.ps1
powershell -ExecutionPolicy Bypass -File .\scripts\verify.ps1 -Driver
```

## Compilar el driver

Requiere Visual Studio + WDK. El driver usa **UMDF 2.23** para ser compatible
con Windows 11 build 26100 (el WDK 28000 también incluye 2.35, pero el sistema
actual solo ofrece 2.23).

```bat
set "VSLANG=1033"
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
set "CMAKE=C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"

"%CMAKE%" -S . -B cmake-build-apollo-hid-msvc -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DAPOLLO_HID_BUILD_DRIVER=ON ^
  -DAPOLLO_HID_UMDF_VERSION=2.23 ^
  -DAPOLLO_HID_ENABLE_TRACE=OFF ^
  -DCMAKE_CXX_COMPILER=cl

"%CMAKE%" --build cmake-build-apollo-hid-msvc --target apollohid_package --parallel
```

`VSLANG=1033` evita que la regla RC de CMake confunda el prefijo localizado
“Nota: inclusión del archivo:” con argumentos de `rc.exe` (falla con `RC1107`).
Si el directorio de build se configuró sin esa variable, bórralo y reconfigura.

Salida:

```text
cmake-build-apollo-hid-msvc/driver/package/apollohid_umdf.dll
cmake-build-apollo-hid-msvc/driver/package/apollohid.inf
cmake-build-apollo-hid-msvc/driver/package/apollohid.cat
```

Para producción añade una ACL al dispositivo (el ejemplo principal queda abierto
para desarrollo):

```powershell
-DAPOLLO_HID_DEVICE_SDDL="D:P(A;;GA;;;SY)(A;;GA;;;BA)"
```

La opción `-DAPOLLO_HID_PRODUCTION_ACL=ON` genera ese ACL y
`scripts/verify.ps1 -Driver -ProductionAcl` compila y verifica el paquete. El
ACL del companion XUSB es distinto: `xinput1_4` lo abre desde el proceso del
juego, así que restringirlo a SYSTEM/Administradores rompería XInput; su
decisión de seguridad está documentada en [docs/SECURITY.md](docs/SECURITY.md).

Para equipos con 8 mandos, `-DAPOLLO_HID_UMDF_HOST_SHARING=ProcessSharingEnabled`
reduce el número de procesos WUDFHost, a costa de perder el aislamiento por
dispositivo; valídalo con 8 pads antes de usarlo en producción. El valor por
defecto sigue siendo `ProcessSharingDisabled`.

Detalles en [docs/SECURITY.md](docs/SECURITY.md).

## Usar el cliente desde otro proyecto

`apollo-hid-core` y `apollo-hid-client` se pueden instalar como paquete CMake:

```powershell
cmake --install cmake-build-apollo-hid --prefix C:\apollo-hid
```

```cmake
find_package(apollo-hid CONFIG REQUIRED)
target_link_libraries(mi_host PRIVATE apollo::hid::client)
```

Targets exportados: `apollo::hid::protocol`, `apollo::hid::core` y
`apollo::hid::client`. El paquete incluye headers, librerías y configuración de
versión (`SameMajorVersion`).

## Firmar e instalar (servidor propio)

Apollo HID es **UMDF2 + VHF**: el DLL propio corre en modo usuario y VHF ya es
de Microsoft. En Windows 10/11 **x64** puedes instalarlo con un certificado
autofirmado confiado en la máquina, **sin test signing y sin desactivar Secure
Boot**. Es la ruta gratuita para tu propio servidor.

La forma más sencilla es hacer clic derecho en
`scripts\install-driver-admin.cmd` → **Ejecutar como administrador**. El
lanzador pide UAC si hace falta y deja la ventana abierta para que puedas leer
el resultado.

Antes de instalar, comprueba que no queda el stack legacy (solo lectura):

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\check-legacy-stack.ps1
```

El instalador ejecuta esta comprobación y avisa si encuentra ViGEmBus o
libvirtualhid. Para una instalación de producción, usa
`-RequireCleanLegacyStack` para que falle en lugar de avisar.

```powershell
# Alternativa desde una consola ya elevada.
# Detén apollo.exe antes de reinstalar: el script se niega si sigue en marcha.
powershell -ExecutionPolicy Bypass -File .\scripts\dev-sign-and-install.ps1
```

Si necesitas reinstalar mientras Apollo sigue abierto, usa `-Force` sabiendo que
sus mandos virtuales se perderán hasta que reinicies el servidor.

El script:

1. crea o reutiliza el certificado `CN=Apollo HID Development`;
2. lo confía en `LocalMachine\Root` y `LocalMachine\TrustedPublisher`;
3. firma el DLL;
4. regenera el catálogo con `Inf2Cat` **después** de firmar el DLL;
5. firma el catálogo;
6. elimina dispositivos/paquetes anteriores;
7. instala una sola instancia del driver;
8. verifica que el dispositivo raíz quede en `OK`.

El script **no activa test signing**. Si tu equipo lo tenía activo de sesiones
anteriores, puedes apagarlo y reiniciar cuando te venga bien:

```powershell
bcdedit /set testsigning off
shutdown /r /t 0
```

Después del reinicio, comprueba que el dispositivo sigue `OK`.

### Distribución a otros Windows x64

Para que el paquete funcione en cualquier Windows 10/11 **x64** sin que el
usuario instale un certificado, firma el catálogo con un certificado de
**code signing OV** de una CA pública. No necesitas EV ni Partner Center para
UMDF x64. El orden es:

```text
DLL → Inf2Cat → CAT → firmar CAT → verificar
```

```powershell
# Certificado OV en el almacén
.\scripts\sign-release.ps1 -CertificateThumbprint "0123...EF"

# O con PFX
$password = Read-Host -AsSecureString "PFX password"
.\scripts\sign-release.ps1 -PfxPath .\apollo-hid-ov.pfx -PfxPassword $password
```

El script genera el paquete firmado, un CAB, un ZIP y un manifiesto SHA256 en
`cmake-build-apollo-hid-msvc\driver\package\dist`. Para la ruta OV **no subas el
CAB a Partner Center**: el CAB solo se usa si necesitas firma de Microsoft.

### Cuándo sí hace falta Microsoft (EV + atestación)

Solo si hay un componente **kernel**, si el destino es **ARM64**, **Windows 10
S Mode**, **Windows Update** o una política **WDAC** que exija un firmante de
Microsoft. En ese caso:

1. certificado **EV** de code signing;
2. cuenta de **Partner Center / Hardware Dev Center**;
3. firmar el DLL y el catálogo con `sign-release.ps1`;
4. subir el CAB a **atestación de Microsoft** (o WHQL si aplica);
5. probar el paquete firmado por Microsoft en un Windows limpio con Secure Boot;
6. **no volver a firmar** el catálogo después.

El modelo completo, costes, matriz de compatibilidad y verificación están en
[docs/SIGNING.md](docs/SIGNING.md).

Compatibilidad actual: **Windows 10 2004+ / Windows 11 x64** (INF
`NTamd64.10.0...19041`, UMDF 2.23). ARM64 requiere un paquete ARM64 aparte;
Windows 7/8 no son compatibles con VHF/UMDF 2.23 y Windows 10 anterior a 2004
necesita un rebuild con una UMDF más antigua.

Desinstalar:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\dev-uninstall.ps1
```

## Probar con un mando real (probador visual)

`apollo-hid-pad.exe` abre una ventana que refleja un mando físico en el mando
virtual. Es la forma recomendada para probar PS4, PS5 y Xbox:

```powershell
.\cmake-build-apollo-hid\apollo-hid-pad.exe
```

- Detecta mandos **PS4/PS5 por DirectInput** y **Xbox por XInput**.
- Reescanea automáticamente cada 2 s; **F5** o el botón **Reescanear** fuerza la
  detección. Los mandos aparecen como botones clicables en la parte inferior.
- Al arrancar elige un mando de Sony si existe; si no, un XInput; si no, teclado.
- **F1** cambia el perfil virtual entre todos los perfiles integrados
  (`generic`, DS4, DS5/Edge, Xbox One/Series/Elite, Switch Pro, Steam
  Controller/Deck). Para el perfil Xbox Series, pulsa F1 hasta que el badge
  muestre **Xbox Series HID (045E:0B12)**; la captura externa se hace con
  `apollo-hid-dinput 60 045E 0B12`.
- **F2** cambia la entrada física (teclado, cada mando XInput, cada mando DInput).
- **F4** recalibra los gatillos de un mando DirectInput.
- **F5** reescanea mandos conectados y muestra cuántos ha encontrado.
- Con la entrada **Teclado + ratón**, arrastra los sticks o el panel táctil.
- El **touchpad físico de PS4/PS5** se lee por Raw Input y se muestra en el panel;
  también se envía al mando virtual DS4. Funciona por USB y Bluetooth; falta
  validarlo en hardware cuando Windows recupere el HID Bluetooth.
- El **rumble** del mando Xbox se reenvía al mando físico cuando el juego envía
  feedback.

Si abajo aparece **“Sin mandos físicos”**, conecta el mando por USB o Bluetooth,
comprueba que no esté conectado a la tablet/móvil y pulsa **F5**. Si el HID de
Bluetooth está en Error 10, usa USB y consulta
[BLUETOOTH-HID-ISSUE.md](docs/BLUETOOTH-HID-ISSUE.md).

Abre `joy.cpl` en paralelo para confirmar que el mando virtual se mueve igual.

## Probar varios mandos simultáneos

`apollo-hid-multipad.exe` crea entre 1 y 8 mandos virtuales y anima cada uno con
un patrón distinto:

```powershell
# 4 mandos desde un único handle de control (slots automáticos 0..3)
.\cmake-build-apollo-hid\apollo-hid-multipad.exe 30 4 generic

# 4 mandos DS4, cada uno con su propio handle (prueba el aislamiento por cliente)
.\cmake-build-apollo-hid\apollo-hid-multipad.exe 30 4 ds4 --per-client

# DualSense nativo y perfiles de compatibilidad; Switch Pro requiere responder
.\cmake-build-apollo-hid\apollo-hid-multipad.exe 30 2 ds5
.\cmake-build-apollo-hid\apollo-hid-multipad.exe 30 2 xseries
.\cmake-build-apollo-hid\apollo-hid-switch.exe 30
.\cmake-build-apollo-hid\apollo-hid-multipad.exe 30 2 steam
```

Durante la prueba, `joy.cpl` debe mostrar los 4 mandos y cada uno debe moverse de
forma independiente. Cerrar uno de los handles de `--per-client` no debe borrar
los demás.

Las herramientas leen la versión instalada desde la propiedad PnP del driver y
rechazan **0.1.0.5** antes de abrir un handle, porque ese driver borra todos los
mandos al cerrar cualquier cliente. Instala **0.1.5.9** o posterior.

También se puede crear más de un mando desde el cliente:

```cpp
auto client = apollo::hid::Client::open(&error);
auto created0 = client->create_pad(apollo::hid::Profile::generic);
auto created1 = client->create_pad(apollo::hid::Profile::dualshock4);
// created0->slot y created1->slot se usan en submit(), wait_output(), etc.

// Feedback asíncrono (protocolo 3); con un driver 2 usar read_output().
if (const auto feedback = client->wait_output(created0->slot, 50, &error)) {
  // decodificar feedback->report con parse_feedback()
}
```

Los slots son **por handle**: dos procesos pueden usar el slot 0 a la vez sin
colisionar. El límite global del driver es de 8 controladores.

## Probar el mando genérico

El tester crea un controlador genérico durante N segundos:

```powershell
# Añadir el runtime de MSYS2 al PATH o ejecutar desde una shell UCRT64
$env:PATH = "C:\Users\Leonidas\msys64\ucrt64\bin;" + $env:PATH
.\cmake-build-apollo-hid\apollo-hid-test.exe 60
```

Mientras corre, abrir `joy.cpl` o **Configuración → Dispositivos → Controladores
de juego**. El tester envía movimiento en el stick izquierdo y pulsaciones del
botón A.

Lectura HID externa:

```powershell
# Ruta HidD_GetInputReport
.\cmake-build-apollo-hid\apollo-hid-read.exe 10

# Ruta ReadFile, la usada por DirectInput/joy.cpl
.\cmake-build-apollo-hid\apollo-hid-read.exe 10 --readfile

# Verificación DirectInput (ejes, botones y POV en vivo)
.\cmake-build-apollo-hid\apollo-hid-dinput.exe 10 1209 0001
```

Perfil DualShock 4:

```powershell
.\cmake-build-apollo-hid\apollo-hid-test.exe 60 ds4
.\cmake-build-apollo-hid\apollo-hid-read.exe 10 054C 09CC --readfile
.\cmake-build-apollo-hid\apollo-hid-dinput.exe 10 054C 09CC
```

Feature reports de un DualSense virtual (calibración, pairing, firmware):

```powershell
.\cmake-build-apollo-hid\apollo-hid-features.exe 054C 0CE6 05 09 20 22
```
`0x22` y `--set-08` funcionaron con el driver 0.1.5.4 instalado (histórico); el
paquete actual **0.1.5.9** está instalado y `OK`.

Handshake de `libScePad` (requiere el SDK de Sony y el driver instalado):

```powershell
.\cmake-build-apollo-hid\apollo-hid-scepad.exe 5
```

Feedback sintético DS4 (mientras el tester está activo):

```powershell
.\cmake-build-apollo-hid\apollo-hid-write.exe
```

Feedback DS5 físico con color RGB explícito:

```powershell
# Cable USB: report 0x02; Bluetooth: report 0x31 + CRC
.\cmake-build-apollo-hid\apollo-hid-write.exe --ds5 --color FF0000
.\cmake-build-apollo-hid\apollo-hid-write.exe --ds5 --color 00FF00
.\cmake-build-apollo-hid\apollo-hid-write.exe --ds5 --color 0000FF
```

La franja RGB lateral cambia de color; los indicadores de jugador inferiores
son LEDs blancos independientes.

Para comprobar un motor DS4 Bluetooth con un pulso más fuerte:

```powershell
.\cmake-build-apollo-hid\apollo-hid-write.exe 054C 05C4 `
  --color FF0000 --strong-rumble
```

Feedback asíncrono (protocolo 3; `apollo-hid-write` en otra consola):

```powershell
.\cmake-build-apollo-hid\apollo-hid-wait.exe 20 ds4
```

Con un driver 2 el comando informa que no hay `IOCTL_WAIT_OUTPUT` y termina
correctamente, sin crear un mando virtual. `apollo-hid-wait 1 generic --force`
crea un mando y comprueba que el driver 2 rechaza el IOCTL con
`Error::not_supported` (sin colgarse).

## Nodos fantasma y ciclo de vida PnP

`VhfDelete` retira el dispositivo virtual, pero Windows conserva el devnode como
**Code 45**. La solución tiene tres capas: identidad estable (misma clave ⇒ mismo
devnode), retirada `DIF_REMOVE` en el teardown y reaper de no presentes al
arrancar el servicio. Diagnóstico y recuperación manual:

```powershell
# Comprueba que SetupAPI ve todos los fantasmas (no modifica nada)
.\cmake-build-apollo-hid\apollo-hid-cleanup.exe --count-all

# Dry-run: cuenta solo los devnodes Apollo no presentes
.\cmake-build-apollo-hid\apollo-hid-cleanup.exe

# Limpia los devnodes Apollo no presentes (requiere elevación)
.\cmake-build-apollo-hid\apollo-hid-cleanup.exe --execute

# Limpia hijos VHF huérfanos (padre root/empty) de perfiles Apollo
.\cmake-build-apollo-hid\apollo-hid-cleanup.exe --orphans
.\cmake-build-apollo-hid\apollo-hid-cleanup.exe --orphans --execute

# Limpia solo una identidad concreta
.\cmake-build-apollo-hid\apollo-hid-cleanup.exe --filter APOLLO-HID-<32 hex> --execute
```

Criterio de aceptación: tras 1.000 ciclos crear/destruir y tras matar el
proceso, el dry-run debe devolver **0 Apollo**. Los devnodes físicos y de otros
productos no se tocan. Detalle en
[PHANTOM-NODES-ROOT-CAUSE.md](docs/PHANTOM-NODES-ROOT-CAUSE.md).

## Limitaciones actuales

- Perfiles implementados: `generic`, `dualshock4`, `dualsense`/`edge`,
  `xbox_one`/`series`/`elite`, `switch_pro`, `steam_controller`/`steam_deck`.
- DS4, DS5 y Switch Pro usan layouts nativos; Xbox y Steam usan descriptores HID
  de **compatibilidad**, no bit-exactos a los protocolos del fabricante. Hay que
  validarlos en Steam/juegos antes de considerarlos finales.
- Los perfiles Xbox HID **no son XUSB/XInput por sí mismos**; el XInput nativo
  se obtiene con el companion XUSB. ViGEmBus/libvirtualhid es legacy y **no
  debe instalarse** (implicado en Code 10 de mandos físicos). La política está
  en [docs/XBOX-INPUT.md](docs/XBOX-INPUT.md) y se audita con
  `apollo-hid-xbox`.
- `WAIT_OUTPUT` (inverted call) está implementado y validado históricamente con
  0.1.5.2/0.1.5.3/0.1.5.4 (timeout, `busy`, cancelación). El cliente mantiene polling para
  drivers 2. El paquete 0.1.5.2/0.1.5.3 corrige además el error opaco de slot duplicado y
  añade Switch Pro nativo.
- No hay envío de feedback al mando físico del cliente; el parser y el reporte
  de salida ya funcionan.
- El bundle `ApolloHidBackend` está en `integration/apollo_input`; el host actual
  (`_update/Apollo-git`) lo selecciona con `gamepad_driver = apollohid`. La
  validación en juegos/Steam sigue pendiente.
- El paquete instalado usa el ACL de desarrollo; la opción
  `APOLLO_HID_PRODUCTION_ACL=ON` genera el ACL SYSTEM+Administrators, pero falta
  aplicarlo y probar el acceso denegado. El companion XUSB conserva `WD` porque
  `xinput1_4` lo abre desde el juego; ver `docs/SECURITY.md`.
- Falta confirmar visualmente `joy.cpl`/Steam; DirectInput y `ReadFile` ya están
  validados con las herramientas del proyecto.
- El probador visual lee el **touchpad** de PS4/PS5 por Raw Input, pero no el
  IMU del mando físico; el panel táctil con ratón sigue disponible en modo
  teclado.
- El touchpad físico DS4/DS5 tiene validación histórica por Bluetooth
  (2026-12-01: coordenadas, rango completo y click); la sesión DS4 del
  2026-12-03 no repitió esa captura. Ver
  [VALIDATION-MATRIX.md](docs/VALIDATION-MATRIX.md).
- El feedback de rumble/LED y los bloques crudos de gatillos adaptativos de
  DS4/DS5 se reenvían al cliente por ApolloInput y `apollo_feedback`; falta
  validarlo en un juego real. El reenvío físico a Xbox sigue siendo XInput.
- La firma local es autofirmada. Para distribución x64: **OV** de CA pública,
  **SignPath Foundation** (0 €, repo público) o **autofirmado con confianza en
  el instalador** (0 €, con advertencia); EV/atestación solo para kernel, ARM64,
  S Mode o Windows Update.
- Test signing no es necesario para UMDF x64 si el certificado está confiado; si
  se usó, desactívalo al terminar.

## Pendientes

El detalle completo, prioridades, criterios de salida y estimación están en
[docs/RELEASE-READINESS.md](docs/RELEASE-READINESS.md). Resumen:

1. Validar visualmente en `joy.cpl`/Steam y con un juego/emulador el feedback,
   el touchpad, el IMU y el **Xbox virtual en slot 0** (el standalone ya pasa).
2. Probar sueño/reanudación, hot-unplug y estrés de 8 mandos durante horas.
3. Validar en juegos/Steam la integración desplegada de `ApolloHidBackend`
   con `gamepad_driver = apollohid`, selección por perfil y fallback.
4. Validar latencia, cancelación y estrés de la lectura asíncrona y de la cola
   de eventos.
5. Cerrar seguridad de producción: aplicar la ACL y probar acceso permitido/
   denegado con una cuenta no elevada.
6. Validar los perfiles avanzados en Steam/juegos y ajustar descriptores.
7. Completar HD Rumble y validar los gatillos adaptativos en juegos/Steam con
   hardware físico.
8. Crear instalador y probar upgrade/uninstall en máquina limpia.
9. Decidir el modelo de firma: autofirmado para el servidor propio o una
   distribución pequeña; **SignPath Foundation** (0 €) si se publica el repo;
   OV para distribución amplia/comercial; EV/atestación solo si se requiere
   kernel/ARM64/S Mode.
10. Configurar el runner self-hosted con WDK y el job de firma de release.
11. Cerrar el ciclo de vida PnP con driver real: 1.000 ciclos, kill/restart y
    **0 nodos VHF Apollo Code 45**; ver
    [PHANTOM-NODES-ROOT-CAUSE.md](docs/PHANTOM-NODES-ROOT-CAUSE.md).

## Documentación

- [Estado del proyecto](docs/STATUS.md)
- [Revisión legacy y hardening 2026-12-07](docs/REVISION-LEGACY-2026-12-07.md)
- [Revisión de estado y plan 2026-12-05](docs/REVISION-ESTADO-2026-12-05.md)
- [Nodos fantasma: causa raíz y solución](docs/PHANTOM-NODES-ROOT-CAUSE.md)
- [Incidente XUSB/emulador 2026-12-06](docs/INCIDENT-EMULATOR-XUSB-2026-12-06.md)
- [Gatillos adaptativos de PS5: diagnóstico y corrección](docs/PS5-ADAPTIVE-TRIGGERS.md)
- [Plan de teclado/raton propio](docs/KEYBOARD-MOUSE-PLAN.md)
- [Revisión estructural completa 2026-12-03](docs/REVISION-ESTRUCTURAL-2026-12-03.md)
- [Matriz de validación](docs/VALIDATION-MATRIX.md)
- [Validación de otros mandos 2026-12-05](docs/VALIDATION-OTHER-CONTROLLERS-2026-12-05.md)
- [Pruebas pendientes 2026-12-06](docs/PENDING-VALIDATION-2026-12-06.md)
- [Producción: criterios Go/No-Go](docs/PRODUCTION-READINESS.md)
- [Correcciones y pendientes](docs/CORRECCIONES-PENDIENTES.md)
- [CI y paquete del driver](docs/CI.md)
- [Changelog](CHANGELOG.md)
- [Arquitectura](docs/ARCHITECTURE.md)
- [Protocolo IOCTL](docs/PROTOCOL.md)
- [Matriz de perfiles](docs/PROFILE-MATRIX.md)
- [Auditoría 2026-11-29 (histórica)](docs/AUDIT-2026-11-29.md)
- [Revisión estructural 2026-11-22 (histórica)](docs/REVISION-ESTRUCTURAL-2026-11-22.md)
- [Revisión estructural 2026-11-21 (histórica)](docs/REVISION-ESTRUCTURAL-2026-11-21.md)
- [Release readiness](docs/RELEASE-READINESS.md)
- [Seguridad y ACL](docs/SECURITY.md)
- [Firma y compatibilidad Windows](docs/SIGNING.md)
- [Third-party notices](THIRD_PARTY.md)
- [Roadmap](docs/ROADMAP.md)
- [Integración con Apollo](docs/INTEGRATION.md)
- [Bundle ApolloInput Nova](integration/README.md)
- [Incidencia Bluetooth HID](docs/BLUETOOTH-HID-ISSUE.md)
- [Continuar la sesión](docs/CONTINUE-HERE.md)
- [Driver](driver/README.md)

## Referencias

- `ViGEmBus refunded\ViGEmBus-Reforged\README.md` — diseño previo del fork.
- `ViGEmBus refunded\ApolloInput-Nova-0.2.0\VIGEMBUS_NOTES.md` — límites de ViGEmBus.
- [Virtual HID Framework](https://learn.microsoft.com/windows-hardware/drivers/hid/virtual-hid-framework--vhf-)
- [UMDF2](https://learn.microsoft.com/windows-hardware/drivers/wdf/umdf-2-0)
- [libvirtualhid](https://github.com/LizardByte/libvirtualhid) — referencia de perfiles y VHF.
- [DualSenseClient](https://github.com/DualSenseClient/DualSenseClient) — referencia completa DS5 (C#, GPL-3.0).
- [dualsensectl](https://github.com/nowrep/dualsensectl) — referencia de gatillos/LEDs/CRC (C, GPL-2.0).

## Licencia

MIT para el código nuevo de este proyecto. La integración con Apollo 2026
permanece bajo GPL-3.0. ViGEmBus es BSD-3-Clause y ViGEmClient es MIT.
