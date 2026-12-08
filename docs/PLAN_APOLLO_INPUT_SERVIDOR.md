# Integración ApolloInput Nova en el host Apollo

> Estado actualizado: **2026-12-06**. Este documento describe el backend del host Windows; no implica cambios necesarios en Artemis ni Artemis TV.

## Estado

ApolloInput Nova 0.4.1 está enlazado desde `libs/apollo-input` en el build Windows y Apollo HID está disponible como backend explícito:

```ini
gamepad_driver = apollohid
```

La selección es opt-in y no altera `gamepad_driver = all`. Los backends Virtual HID Broker y ViGEmBus mantienen sus rutas existentes. La opción requiere Apollo HID 0.1.0.6 o posterior (protocolo 2); la versión validada en este equipo es 0.1.5.9 (protocolo 3), incluida como componente opcional **Apollo HID Gamepad** en el instalador NSIS de Apollo. CMake usa las fuentes vendorizadas en `libs/apollo-hid`; un clon limpio falla si el backend se pide y no están.

En este equipo `gamepad_driver = apollohid` está configurado y el servicio está desplegado. La Web UI muestra descripciones y perfiles dinámicos por backend en los 22 idiomas soportados, y el aviso de pago de Virtual HID Broker se suprime cuando Apollo HID está seleccionado.

## Funciones conectadas

- Perfiles HID genérico, DS4/DualSense/Edge, Xbox One/Series/Elite, Switch Pro y Steam Controller/Deck.
- Creación, rebind y desconexión individual por slot.
- Botones, paddles, sticks y gatillos; deadzones configurables del host.
- Selección automática a partir del tipo/capacidades del cliente y preferencias PlayStation para sensores/touchpad.
- Eventos de touchpad e IMU, más rumble y LED compatibles con la API de ApolloInput.
- Elección en la pestaña **Entrada** y validación del valor desde configuración.

El perfil Xbox 360 usa el companion XUSB/XInput (`045E:028E`). Los perfiles Xbox One/Series/Elite usan XUSB/XInput con identidad por perfil; los perfiles HID de Xbox son solo diagnóstico. ViGEmBus/libvirtualhid es legacy y no debe usarse.

## Límites actuales

- La API de feedback usada por el adaptador no expone batería ni efectos de gatillo adaptativo.
- El build del host y el build de la Web UI se completaron en MSYS2 UCRT64 el 2026-12-03.
- La ruta integrada aún requiere prueba con mando físico: botones, sticks, touch/movimiento, feedback, múltiples mandos y desconexión.
- La suite CTest del host no se ejecutó localmente para esta integración; el workflow nativo del repositorio corre CTest al publicar en `main`.
- El proyecto del driver Apollo HID conserva su propio ciclo de firma y publicación; el instalador NSIS de Apollo incluye el paquete 0.1.5.9 como componente opt-in.

## Referencias de implementación

- Build y enlace: `cmake/compile_definitions/common.cmake` y `libs/apollo-input/CMakeLists.txt`.
- Selección, ciclo de vida y traducción de eventos: `src/platform/windows/input.cpp`.
- Opción restringida y normalización de perfiles: `src/config.h` y `src/config.cpp`.
- Interfaz: `src_assets/common/assets/web/configs/tabs/Inputs.vue`.
- Configuración: `docs/configuration.md`.
- Matriz de compatibilidad y limitaciones HID: `docs/controller-compatibility.md` y `docs/apollo-input.md`.

## Verificación antes de ampliar el soporte

- [x] CMake configura el backend Apollo HID desde la copia vendorizada `libs/apollo-hid` (o `APOLLO_INPUT_APOLLO_HID_DIR` en builds independientes).
- [x] Build Windows del ejecutable Apollo.
- [x] Build de producción de la Web UI.
- [x] La opción de driver y los perfiles aparecen en configuración.
- [x] `gamepad_driver = apollohid` configurado y servicio del host desplegado en este equipo.
- [x] Descripciones dinámicas por backend en 22 idiomas y aviso de pago suprimido para Apollo HID.
- [ ] Prueba de host con Apollo HID instalado: mandos simples y múltiples.
- [ ] Verificar DS4/DualSense touchpad e IMU, rumble/LED y liberación al desconectar.
- [ ] Confirmar que XInput permanece disponible por ViGEmBus.