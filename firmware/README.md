# Firmware workspace

ESP-IDF standalone NOTE4 manager. `main/` owns RPC, storage, radios and physical lifecycle; `components/note4_core` contains host-tested scheduling, gestures and chunk integrity; other components retain the pinned official board/display implementation.

Build the shared Web bundle before compiling. Read [build and lifecycle documentation](../docs/development-plan.md), [protocol](../docs/protocol.md) and [acceptance status](../docs/acceptance.md). Full original Flash backup and same-device verification are mandatory before first installation. This is an implementation candidate, not a hardware-accepted release.
