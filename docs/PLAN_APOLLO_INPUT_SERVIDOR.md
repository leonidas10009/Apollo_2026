# Plan pendiente — Integrar ApolloInput Nova en el servidor Apollo

> Documento de planificación. **No se ha modificado Apollo.**
> Fecha: **2026-11-28**
> Ámbito: **host Apollo** (`_update\Apollo-git`), no el cliente Android TV.
> Repositorio de la librería: <https://github.com/leonidas10009/apollo_input>
> Cliente TV: `E:\ProyectoProgramacion\apolo_V2026\artemis_android_tv`

---

## 0. Resumen ejecutivo

`apollo_input` (ApolloInput Nova) es una **librería C++ de servidor** para crear
gamepads virtuales con perfiles y filtrado anti-drift. **No es una librería de
cliente Android** y no debe integrarse en el APK de Artemis TV.

Estado actual:

- La librería está **vendorizada** en `Apollo-git\libs\apollo-input`
  (Nova 0.3.0 / 1.0.2), pero **el host no la usa** en la ruta de streaming.
- `src/platform/windows/input.cpp` sigue usando **ViGEmBus** y
  **libvirtualhid** directamente.
- El `CMakeLists.txt` de Apollo no enlaza `apollo-input`.
- El parche oficial `apollo-streaming-precision-0.2.0.patch` **no aplica** sobre
  la revisión actual de Apollo. No se ha forzado.
- Hay un cambio local pendiente en
  `libs/apollo-input/src/backends/windows/apollo_hid_backend.cpp` que debe
  conservarse.

**Decisión:** documentar la integración para hacerla más adelante. No se toca
Apollo en esta fase.

---

## 1. Qué aporta ApolloInput Nova

- Modelo portable de gamepad: botones, sticks, gatillos, touchpads, IMU,
  paddles y botones auxiliares.
- Perfiles: Xbox 360/One/Series/Elite, DualShock 4, DualSense/Edge, Switch Pro,
  Steam Controller/Deck, genérico.
- Selección de perfil y fallback de compatibilidad.
- **Deadzone radial** de sticks y gatillos.
- **Anti-drift**: snap exacto al centro y filtrado de ruido en reposo.
- Backends:
  - **Apollo HID** (Windows, UMDF2 + VHF; perfiles extendidos).
  - **ViGEmBus** (Windows; Xbox 360 y DualShock 4).
  - **uinput** (Linux).
  - **Null** (tests).
- Tester CLI y tester visual.
- Parche de integración para el host Apollo.

---

## 2. Estado actual del host

### 2.1 Configuración

`_update\Release\config\sunshine.conf`:

```ini
gamepad_driver = vigembus
dd_configuration_option = ensure_primary
```

- `gamepad_driver` acepta actualmente: `all`, `virtualhid`, `vigembus`, `none`.
- No existe un valor `apollo_hid` en la configuración actual del host.
- Los perfiles extendidos de la librería no están expuestos en la Web UI.

### 2.2 Código del host

| Archivo | Estado |
|---|---|
| `src/platform/windows/input.cpp` | ViGEmBus + `libvirtualhid`; sin `apollo::input` |
| `src/platform/virtualhid_input.cpp` | Ruta Virtual HID; sin filtro de la librería |
| `src/input.cpp` | Parseo de `NV_MULTI_CONTROLLER_PACKET`; sin `sanitize_gamepad_state` |
| `CMakeLists.txt` | Sin `add_subdirectory(libs/apollo-input)` ni enlace |
| `libs/apollo-input/` | Vendorizado; no compilado por el host |

### 2.3 Evidencia del parche

`integration/apollo-streaming-precision-0.2.0.patch` toca:

- `docs/configuration.md`
- `src/config.cpp`, `src/config.h`
- `src/input.cpp`
- `src/platform/virtualhid_input.cpp`
- `src/platform/windows/input.cpp`
- `src_assets/common/assets/web/configs/config_tabs.json`
- `src_assets/common/assets/web/configs/tabs/Inputs.vue`
- `src_assets/common/assets/web/public/assets/locale/en.json`
- `tests/unit/platform/test_virtualhid_input.cpp`
- `tests/unit/test_config.cpp`
- `tests/unit/test_input.cpp`

Resultado de `git apply --check` en el Apollo actual:

```text
error: patch failed: src/config.cpp:906
error: patch failed: src/config.h:335
error: patch failed: src/input.cpp:88
error: patch failed: src/platform/virtualhid_input.cpp:180
error: patch failed: src/platform/windows/input.cpp:705
error: patch failed: src_assets/.../config_tabs.json:25
error: patch failed: src_assets/.../Inputs.vue:153
error: patch failed: src_assets/.../locale/en.json:326
error: patch failed: tests/unit/platform/test_virtualhid_input.cpp:532
error: patch failed: tests/unit/test_config.cpp:208
error: patch failed: tests/unit/test_input.cpp:375
```

**Motivo:** el parche está basado en una revisión anterior de Apollo; el host
actual ha divergido. No aplicar a la fuerza.

---

## 3. Por qué es servidor y no cliente

El flujo actual es:

```text
Artemis TV (Android)
  ControllerHandler
    → NvConnection.sendControllerInput(...)
      → MoonBridge JNI
        → moonlight-common-c
          → control stream cifrado
            → Apollo host
              → src/input.cpp
                → platf::gamepad_update(...)
                  → ViGEmBus / libvirtualhid
                    → juego
```

- El cliente ya envía tipo de mando, capacidades y paquetes estándar.
- El servidor decide el gamepad virtual (Xbox 360, DS4, DS5, Switch, etc.).
- `apollo_input` sustituye/mejora esa última capa del servidor.
- Portar la librería al cliente no aporta nada: es C++ de Windows/Linux y
  depende de drivers virtuales del host.

### 3.1 Qué puede seguir haciendo el cliente

- Enviar correctamente el tipo/capacidades (ya lo hace).
- Ajustar su deadzone para no duplicar el filtro del servidor.
- Corregir la fusión de ejes (`|= maxByMagnitude`) si se quiere atacar el
  “drift fantasma” también desde el cliente.
- No necesita `apollo_input`.

---

## 4. Opciones de integración

### Opción A — Portar solo el parche de precisión (recomendada primero)

Aporta:

- `gamepad_stick_deadzone` (0–30 %, defecto 3).
- `gamepad_trigger_deadzone` (0–30 %, defecto 2).
- Filtro radial de sticks y snap al centro.
- Filtro de ruido en reposo de gatillos.
- Estado neutral al reanudar una sesión pausada.
- Autoselección de Steam Controller.
- Web UI, documentación y tests.

No requiere cambiar de driver: sigue con ViGEmBus/virtualhid. Es el cambio de
menor riesgo y ataca directamente el drift residual.

### Opción B — Integrar el backend Apollo HID (perfiles extendidos)

Aporta DualSense/Edge, Xbox One/Series/Elite, Switch Pro, Steam Controller/Deck
con perfiles HID reales.

Requiere:

- Driver **Apollo HID 0.1.0.6 o superior**.
- CMake con el checkout de `apollo HID`.
- Nuevo valor/backend en `gamepad_driver` (no existe hoy).
- Pruebas de driver, limpieza de handles y compatibilidad.
- Más riesgo; hacerlo después de la Opción A.

### Opción C — Integrar la librería completa sin el parche

- Añadir `add_subdirectory(libs/apollo-input)` y enlazar `apollo::input`.
- Llamar a `sanitize_gamepad_state()` en la ruta de entrada.
- Exponer configuración y perfiles.
- Requiere portar manualmente la configuración/UI/tests del parche.

---

## 5. Plan de implementación futuro

### Fase 0 — Preparación

1. Crear rama/copia de `Apollo-git` (no trabajar sobre `main` directamente).
2. Guardar el cambio pendiente de
   `libs/apollo-input/src/backends/windows/apollo_hid_backend.cpp`.
3. Confirmar versión y commit de `libs/apollo-input` (actual: 1.0.2 /
   `be4c8434`, integración Nova 0.3.0 en `3409e9ff`).
4. Verificar que el árbol de Apollo compila antes de tocar nada.

### Fase 1 — Portar el parche de precisión

1. Leer el parche `0.2.0` y compararlo con `src/config.*`, `src/input.cpp`,
   `src/platform/windows/input.cpp`, `src/platform/virtualhid_input.cpp`.
2. Añadir las claves de configuración:
   - `gamepad_stick_deadzone`
   - `gamepad_trigger_deadzone`
3. Aplicar `sanitize_gamepad_state()` antes de enviar el estado a ViGEmBus y a
   Virtual HID, o replicar su lógica si no se enlaza la librería.
4. Enviar estado neutral al reanudar una sesión pausada.
5. Añadir autoselección `LI_CTYPE_STEAM`.
6. Actualizar Web UI:
   - `config_tabs.json`
   - `Inputs.vue`
   - `locale/en.json` (y español si existe).
7. Añadir tests unitarios:
   - `tests/unit/test_config.cpp`
   - `tests/unit/test_input.cpp`
   - `tests/unit/platform/test_virtualhid_input.cpp`

### Fase 2 — Build y pruebas con ViGEmBus

Compilar con MSYS2 UCRT64:

```powershell
C:\Users\Leonidas\msys64\msys2_shell.cmd -defterm -here -no-start -ucrt64 -c `
  "cd /e/ProyectoProgramacion/apolo_V2026/_update/Apollo-git/cmake-build-release && ninja sunshine test_sunshine"
```

Probar:

- Mando Xbox 360/Series por Bluetooth y USB.
- DualShock 4 / DualSense.
- Sticks en reposo: sin drift.
- Gatillos en reposo: sin ruido.
- Reanudar sesión pausada: estado neutral.
- Steam Controller: autoselección.
- Web UI: claves visibles y persistidas.
- Regresión de vídeo/audio/mandos.

### Fase 3 — Backend Apollo HID (opcional)

1. Confirmar driver `apollo HID` ≥ 0.1.0.6.
2. Integrar CMake y el backend.
3. Añadir valor de configuración para el backend.
4. Perfiles DualSense/Xbox Series/Switch/Steam.
5. Tests de HID, touchpad, IMU, batería y FFB.
6. Comparar con ViGEmBus y documentar diferencias.

### Fase 4 — Documentación y release

1. Actualizar `docs/configuration.md` de Apollo.
2. Actualizar `sunshine.conf` de ejemplo.
3. Documentar deadzones por defecto y su relación con la deadzone del cliente.
4. Añadir al changelog de Apollo.
5. Publicar build y notas.

---

## 6. Configuración propuesta

```ini
# Apollo host
gamepad_stick_deadzone = 3
gamepad_trigger_deadzone = 2
```

Notas:

- La deadzone del cliente Artemis es independiente (por defecto 5 %).
- Si el servidor filtra al 3 %, conviene bajar/neutralizar la del cliente para
  no sumar zonas muertas.
- Valores negativos del cliente amplifican; no usar con el filtro del servidor
  sin probar.
- La deadzone del servidor debe aplicarse **después** de la fusión de ejes y
  antes de ViGEmBus/Virtual HID.

---

## 7. Puntos de integración en el código

| Punto | Qué hacer |
|---|---|
| `src/input.cpp` | Parsear/validar el estado; llamar al filtro antes de `platf::gamepad_update` |
| `src/config.cpp/.h` | Nuevas claves y defaults; validar rangos 0–30 |
| `src/platform/windows/input.cpp` | Aplicar filtro antes de `vigem_target_x360_update` / DS4 |
| `src/platform/virtualhid_input.cpp` | Aplicar filtro antes de los perfiles HID |
| `CMakeLists.txt` | `add_subdirectory(libs/apollo-input)` y enlace si se usa la API |
| `src_assets/.../Inputs.vue` | Controles de deadzone |
| `src_assets/.../config_tabs.json` | Pestaña/entrada de configuración |
| `tests/unit/...` | Casos de centro, ruido, gatillos y reanudación |

---

## 8. Riesgos y mitigaciones

| Riesgo | Mitigación |
|---|---|
| El parche no aplica | Portar manualmente por hunks; no `git apply` a la fuerza |
| Cambio local del usuario en `apollo_hid_backend.cpp` | Copia/rama y revisión manual |
| Doble deadzone cliente+servidor | Bajar la del cliente o documentar el ajuste |
| ViGEmBus solo x360/ds4 | Mantener ViGEmBus en Fase 1; perfiles extendidos en Fase 3 |
| Driver Apollo HID antiguo | Exigir ≥ 0.1.0.6; validar versión PnP |
| Regresión de mandos | Tests + checklist de dispositivos |
| Build MSYS2/dependencias | Compilar primero el árbol sin cambios; usar UCRT64 |
| Drift por fusión del cliente | Corregir `|= maxByMagnitude` en el cliente como cambio separado |

---

## 9. Criterios de aceptación

- [ ] Apollo compila con el parche portado.
- [ ] `gamepad_stick_deadzone` y `gamepad_trigger_deadzone` se leen y persisten.
- [ ] Stick en reposo envía `0,0` exacto.
- [ ] Gatillo en reposo no envía ruido.
- [ ] Reanudar sesión envía estado neutral.
- [ ] Xbox 360/DS4 siguen funcionando con ViGEmBus.
- [ ] Virtual HID sigue funcionando.
- [ ] Web UI muestra y guarda los valores.
- [ ] Tests unitarios pasan.
- [ ] Sin regresiones de vídeo/audio/mandos.
- [ ] Documentación de Apollo actualizada.
- [ ] Cliente Artemis TV sin cambios obligatorios.

---

## 10. Referencias

- Repositorio: <https://github.com/leonidas10009/apollo_input>
- Documentación: <https://leonidas10009.github.io/apollo_input/>
- README local: `Apollo-git\libs\apollo-input\README.md`
- Parche: `integration\apollo-streaming-precision-0.2.0.patch`
- README del parche: `integration\README.md`
- API: `include/apollo/input/`
- Backends: `src/backends/`
- Tests: `tests/`
- Tester visual: `visual-tester/`
- Driver Apollo HID: `E:\ProyectoProgramacion\apolo_V2026\apollo HID` (si aplica)
- Config del host: `_update\Release\config\sunshine.conf`

---

## 11. Estado

**Pendiente.** No se ha aplicado ningún cambio a Apollo. El parche no aplica
sobre la revisión actual y debe portarse. La librería permanece vendorizada y
sin enlazar. El cliente Artemis TV no requiere cambios.
