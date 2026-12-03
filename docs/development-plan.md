# NOTE4 standalone manager

## Scope and authority

Target: monochrome ZECTRIX NOTE4, ESP32-S3, 16 MiB Flash, octal 8 MiB PSRAM, 400 × 300 e-paper. NOTE4C is excluded.

The device owns one revisioned document containing cards, packed display frames and settings. A TypeScript editor is served by the device over local HTTP and bundled in the iPhone app. The app uses CoreBluetooth and Keychain; Safari Web Bluetooth, cloud services, accounts, Codex quotas and OTA are excluded.

The Web console defaults to device management, with device settings and page configuration as separate categories. See [Web console organization](web-console.md).

The display, persistence, physical input and power transitions are serialized in the firmware main task. HTTP and BLE enqueue the same versioned RPC. Transfer admission is closed before radio shutdown. An active transfer, queued RPC or display operation prevents sleep. Background status polling does not renew the five-minute management window; actual editor interactions do.

## Reference baseline

- Official hardware/display reference: `itopinion/zectrix-note4-epd-demo`, `ca285c98ed0641f86780edb1f5ec77b0335fe649` (see `docs/reference-versions.md` for the verified full revision).
- Slate: `qiujun8023/slate`, `cf5b4ffb0b3db09cb44c058b425b77c4fa58d21e`; behavior reference only. No Slate server, database, account subsystem or source is embedded.
- ESP-IDF: v5.5.1, `fcae32885b0296b32044cb99ecbdc50d98dddb83`.

Local component copies preserve the official latch, board peripheral initialization, display initialization, busy waits and power-down APIs. The application disables the board's background button dispatcher and uses one gesture owner. A full black-and-white base is established after screen power loss and gray mode. Partial updates use byte-aligned changed rectangles and periodically fall back to full refresh.

## Build

```sh
npm ci
npm test
npm run web:build
scripts/test-native.sh
# Activate an ESP-IDF v5.5.1 environment configured for ESP32-S3 first.
idf.py -C firmware -B "$PWD/local/build" build
xcodegen generate --spec ios/project.yml
```

`npm run web:build` generates device HTML (`firmware/main/web.html.gz`), two WOFF2 assets and their URI header, plus the self-contained native `ios/NOTE4/Resources/editor.html` from the same editor. Device font asset URLs include content hashes and use private immutable browser caching; the native artifact retains embedded fonts for offline operation. These two delivery artifacts are intentionally no longer byte-identical. These generated artifacts must be rebuilt after web changes. Xcode build products belong outside cloud-synchronized Documents folders: file-provider Finder metadata can make code signing fail. Use `~/Library/Developer/Xcode/DerivedData/NOTE4Manager`.

`scripts/test-native.sh` requires a local ESP-IDF checkout for cJSON and Homebrew OpenSSL for the host-only base64 shim. It executes production scheduler/gesture/transfer code and production Store code with temporary filesystem and platform shims. It does not emulate flash electrical failure.

## USB installation and recovery

Run scripts with an isolated Python environment containing esptool 5.1.0. Both scripts read the private backup locations from `local/backup-targets.json`; copy `config/backup-targets.example.json` there and set your own paths and NAS mount pattern first. Before first installation:

```sh
python scripts/device_backup.py backup --port PORT
python scripts/device_install.py --port PORT --backup PRIVATE_BACKUP_DIRECTORY --initialize-manager
```

The backup reads all 16 MiB twice, compares SHA-256 and checks all three copies. The install verifies device identity, disabled secure boot and flash encryption, matching original backup copies and 16 MiB Flash. `--initialize-manager` explicitly replaces NVS on first installation. Later updates omit it to retain custom access and network configuration. Neither script alters eFuses.

First boot does not silently format an unreadable filesystem. In the device menu choose **Device settings → Reset manager data**, then hold OK for two seconds. This initializes custom storage; it does not restore the original firmware. Existing custom data recovery tries the current committed snapshot, then the previous valid snapshot. An incomplete staged snapshot is never authoritative.

Original firmware recovery:

```sh
python scripts/device_backup.py restore --port PORT --backup PRIVATE_BACKUP_DIRECTORY --confirm-same-device
```

The recovery script checks the same device and backup hash, writes the entire original image and verifies flash contents. Boot, mini-program connection and image push remain separate physical acceptance steps. Read [acceptance.md](acceptance.md) before calling a build a completed first release.

## Lifecycle and scheduling

- Static parking: no automatic radio start; 30 seconds idle to deep sleep; unchanged visible pixels do not refresh.
- Management: BLE and the three separate Wi-Fi modes are explicit menu actions; five minutes idle to exit/sleep. External power does not imply continuous management; an explicit setting enables it.
- Schedules: interval >= 60 seconds, up to 24 local daily times, five event flags, optional quiet window. Due triggers coalesce. Clock changes recompute the next deadline without replaying every missed interval.
- The device overlays one optional ASCII clock rectangle locally. Editable Chinese text is rasterized by the editor and transmitted with the frame. Date/time are minute-granular; parking/update regions show the recorded timestamp. Unset clock displays `--:--`.
- Deep sleep powers down display, audio, NFC and radios while holding the battery latch. DOWN and OK wake; UP is not promised. A held wake key is consumed until released.
- Shutdown intentionally releases the battery latch. USB can still power the device, so the firmware also enters deep sleep with wake sources disabled. Starting again requires the hardware power/reset path.

## Remaining release gates

Hardware capability detection, compilation, host tests and UI previews are distinct evidence. The iPhone must pass BLE tests on the physical phone, the screen must be inspected and scanned, and original firmware recovery must pass the mini-program workflow. A USB-C meter cannot establish battery-side microamp sleep current. A 24-hour observation and battery-side measurement remain required before release acceptance.

## Shared display refresh policy

Every black/white surface (cards, menu, access/PIN prompts and hardware information) uses the same successful-frame cache and byte-aligned dirty rectangle. Identical frames are skipped. A valid powered black/white base permits partial refresh; startup, loss of display power, gray-to-black/white transitions, errors, explicit ghost clearing and the conservative eight-partial cleanup interval require full refresh. The eight-partial interval is an application policy, not a driver-imposed numerical limit. The pinned driver's gray routine performs its own white preparation and invalidates its black/white shadow.

Menu and management clicks dispatch on debounced release without the 350 ms double-click window. Normal card controls retain configurable double clicks; wake-press suppression and reserved OK long press remain active. Serial display logs contain refresh type, changed dimensions, elapsed time and result, without card content. Real panel latency/ghosting acceptance remains required.

Management access details own the screen until an explicit client save/refresh. Background charge, clock and schedule events do not replace the access-code screen. Their pending reasons are consumed so suppressed UI work cannot prevent the management idle timeout. Device state is still refreshed when returning to its card.

For iPhone signing, choose the development team's identifier from the provisioning profile or Xcode account, not the identifier printed in parentheses on an Apple Development certificate. Existing Xcode-managed profiles require automatic signing. Pass the machine's team as a local build override; do not hard-code it in the public project.

Three-mode Wi-Fi behavior, configuration, discovery, migration and acceptance are documented in [network-modes.md](network-modes.md). Station modes no longer implicitly keep a hotspot running.

The device-side connection switches, hierarchy and persistent UI language are described in [physical input](buttons.md). Editor refresh controls follow [refresh management](refresh-management.md). Generate label/font changes with `scripts/generate-ui-font.py`; the pinned source font and license are documented in that script and `licenses/NOTE4_UI_FONT_LICENSE.txt`.

### Device UI typography

The healthy root menu uses NOTE4 UI Menu (Fusion Pixel proportional Simplified Chinese 12px, integer scale 2) for the 24px title only. Options use NOTE4 UI Body at native 16px for thinner strokes, with 29px row spacing; all eight entries fit the 400×300 panel in both languages. Submenus, management/access screens and diagnostics use NOTE4 UI Body (GNU Unifont native 16px; 32px headings). When storage is unhealthy the root menu uses the compact body layout to retain the ninth diagnostic line. Font changes do not change card/canvas typography.

The generator verifies pinned font SHA256 values and bounds before writing both subsets. It includes printable ASCII and firmware labels, not arbitrary CJK SSIDs; unsupported characters render as `?`. `scripts/test-native.sh` checks both language menus, footer widths, fallback measurement and drawing bounds.

### iPhone BLE readiness and editor controls

The native transport owns BLE readiness: a powered-on central, locally attached connected peripheral, RX/TX discovery, and a successful authenticated TX read are all required. Pairing/system connection alone is insufficient. Scanning merges `retrieveConnectedPeripherals(withServices:)` with advertisements, and newly retrieved peripherals still attach through `connect`. A previously attached session re-discovers services without cancelling itself. Stale peripheral/characteristic callbacks are ignored; disconnect, failures and service invalidation invalidate readiness.

The local WebKit bridge exposes `connection` (ready/connecting/disconnected). The editor gates authorization on it and checks it before background status RPC; a disconnected session makes no repeating RPC attempts. Token possession is not connection state. A BLE management summary reflects the BLE transport rather than the Wi-Fi mode. References: [Apple connected peripherals](https://developer.apple.com/documentation/corebluetooth/cbcentralmanager/retrieveconnectedperipherals(withservices:)) and [service invalidation](https://developer.apple.com/documentation/corebluetooth/cbperipheraldelegate/peripheral(_:didmodifyservices:)).

QR properties expose a content-source selector: independent text/link or a phone component on the same page. Switching to phone stores only `phoneId`, validates the target, and removes stale independent text; switching to text snapshots the current resolved payload. Existing templates/documents are not migrated on open. The document and firmware validation schema is unchanged.

## Shared fonts, clocks and per-card refresh (2026-09-09)

The shared editor and all card text now use the same pinned Unifont/Fusion Pixel families as device UI. Digital/analog templates, 12-hour mode, date/weekday and elapsed parking time use matching native/browser pixel renderers. Complete card refresh overrides inherit device settings when absent. Parking now starts only through the explicit parking action. See protocol and refresh-management for the schema and lifecycle details. Validation includes native pixel parity, persisted overrides, browser mobile editing and signed device builds. Physical panel/timer acceptance is recorded separately in acceptance.md.

## Battery observations and LED ownership (2026-09-09)

The device owns bounded durable power observations separately from card configuration. The web/iOS editor derives charging sessions and estimates locally. Power state, prediction limitations, GPIO evidence, sampling/wake behavior and the single LED writer are specified in [power management](power-management.md). Native tests exercise production persistence/recovery, official charge decoding and LED pattern behavior; frontend tests reject misleading forecasts. App version is 0.3.0 (5).

The template selector adds editable daily/focus layouts and two MIT-licensed official 400×300 artworks. Community integrations still require adaptation; the current firmware does not run Slate/TRMNL backends or fetch private third-party content.
