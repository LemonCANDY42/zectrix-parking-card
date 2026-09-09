# NOTE4 network modes

The device menu owns network selection. The same authenticated Web/RPC service is used in all three modes; the firmware does not bridge the two router networks or provide Internet routing.

| Device menu | Radio mode | Access path |
|---|---|---|
| Device hotspot | AP only | Scan the left Wi-Fi QR and confirm joining NOTE4-Manager, then scan the right management URL QR (or enter the shown password/address manually) |
| Mobile Wi-Fi (U60 Pro) | Station only | Join the same U60 network; use the DHCP address shown by NOTE4 |
| Home Wi-Fi (Xiaomi) | Station only | Join the same home LAN; use the DHCP address shown by NOTE4 |

The entry is **Wi-Fi + Web management** in the main device menu. UP/DOWN selects an option; OK selects; a two-second OK hold returns from the network submenu to its parent. The hotspot remains available as a manual recovery path when router credentials are wrong or unavailable. An unconfigured router profile reports failure without creating a hotspot automatically; Bluetooth management remains available.

## Configure once

1. Open device hotspot: scan **1. Join Wi-Fi**, confirm the network connection, then scan **2. Open manager**. Complete normal device authorization using the displayed access code. Bluetooth management can be enabled separately from the device menu.
2. In the shared console, open **设备管理**, then **配置移动与家庭 Wi-Fi**.
3. Select the mobile or home profile and enter its SSID/password. An empty password preserves the existing password only when the SSID is unchanged. Explicitly select the open-network checkbox for a network without a password.
4. Save. The current management session is not disconnected. Return to the device menu and select the intended mode to apply it.

Changing one profile preserves the other. Clearing a profile clears its SSID and password but preserves cards. Passwords are neither returned by network.get nor included in card imports/exports. Network configuration has its own revision: stale updates are rejected, and the editor must reload profiles before retrying.

Profiles are saved together in one NVS value (`net_profiles`) and published to runtime only after a successful write/commit. A write error blocks further profile edits until reboot and reread rather than claiming a confirmed save. They are not compiled into firmware. NVS is not encrypted on this device; physical Flash backups must remain private. The original single Wi-Fi configuration, if present, migrates into the Home slot without initiating a connection. Normal custom-data reset clears both profiles and legacy credentials.

## Discovery and connection state

The management screen shows the selected mode, status, SSID, current IPv4 address and a URL QR code with a four-module quiet zone. It displays `http://note4.local` when mDNS initialization succeeded and an IP is available. The IP/QR path remains available when multicast name discovery is blocked or a hostname conflict occurs. mDNS availability is a service-start status, not proof that every client can resolve it.

Station mode uses DHCP. For a stable IP, reserve the device address on the router; the firmware does not assume that the gateway is the device address or force a static subnet. Association is attempted at most three times with a one-second retry delay, inside a 30-second connection/DHCP deadline. A disconnect after success begins one new bounded recovery window. Failure retains credentials and prompts use of the device hotspot through the menu; it does not switch to another saved router silently. Obtaining an IP does not test Internet access, because Internet is unnecessary.

The ESP32-S3 requires a compatible 2.4 GHz SSID. Clients may use the same router's 5 GHz band if the LAN is bridged. Guest isolation, wireless-client isolation or separate VLANs can prevent access even though both devices are associated; use a common LAN or the device hotspot.

Management keeps the access screen visible while background charge/clock/schedule events occur. Connection changes redraw it through the shared partial-refresh owner, without renewing idle time. Default management idle timeout remains five minutes; explicit powered-management settings remain supported. Deep sleep provides no Web service or remote wake.

## Scope and acceptance

Router NFC one-touch joining and a NOTE4 NFC URL shortcut are not implemented by this change. NFC remains a separately tested future convenience, not a prerequisite for these modes.

Host tests cover join/recovery bounds, DHCP timeout, allowed HTTP Host names, profile isolation/redaction, secret-preserving updates, persistence serialization and revision conflicts. The shared editor was checked with a localhost fixture at a 390×844 viewport. This fixture is not device authentication or radio acceptance. AP discovery, both routers, DHCP, mDNS, real QR scanning, reconnects and all management transitions still require physical acceptance. The user has currently paused Mac Wi-Fi switching and iPhone device use.

Dependencies: Espressif mDNS 1.9.1 and QR code 0.1.0~2, resolved and hashed in firmware/dependencies.lock. See the official [mDNS component](https://components.espressif.com/components/espressif/mdns/versions/1.9.1) and [QR component](https://components.espressif.com/components/espressif/qrcode/versions/0.1.0~2).

## Hotspot dual QR display

The hotspot screen presents two numbered QR codes with four-module quiet zones in 132 px boxes. The left code follows the [ZXing Wi-Fi format](https://github.com/zxing/zxing/wiki/Barcode-Contents#wi-fi-network-config-android-ios-11) and includes the device hotspot SSID/password with field escaping; the right code is only the management HTTP URL. Password, address and access code remain readable as a manual fallback. Scanning the URL does not bypass authorization. The pinned QR encoder is called directly because the Espressif convenience wrapper logs payload text. No QR payload is logged by the renderer. Mobile/home modes keep a single management URL QR.

## Browser origin handling

Pages requested under captive-portal or other unrecognized hostnames redirect to the current device IP before loading the editor. RPC still requires an allowed device Host and a matching HTTP Origin when supplied; default port 80 and hostname case are normalized. Opaque/null origins and foreign sites remain rejected. HTTP 403 responses identify the host/origin rejection and include only the request host/origin for troubleshooting; no access code, token or request body is returned.

## Safari and device switches

Management QR codes encode the complete local `http://` URL. The device does not serve HTTPS or supply a trusted TLS certificate. Safari's HTTPS-first navigation or HTTP warning can affect entry; changing the string to HTTPS does not add server TLS. Do not present a browser-warning bypass as an implementation fix. The user supplied a 2026-09-09 Code Scanner screenshot: navigation to the LAN address was blocked with “Navigation failed because the request was for an HTTP URL with HTTPS-Only enabled”. A same-session check received HTTP 200 from the shown LAN address, while TCP 443 refused connection. This establishes HTTP availability and lack of HTTPS at that moment, not successful phone entry or a TLS implementation. The user subsequently confirmed that manually entering the complete HTTP URL in Safari opens the console. Apple documents the HTTP warning in its [iPhone guide](https://support.apple.com/en-ie/guide/iphone/iphfba2ed790/ios) and HTTPS-first fallback in [Safari 18.2](https://webkit.org/blog/16301/webkit-features-in-safari-18-2/).

The device's Settings menu exposes current Bluetooth/Wi-Fi on/off controls. Entering a disabled management transport prompts before enabling. Wi-Fi mode changes and radio-off actions refuse to interrupt active transfers; names/passwords are edited through the authenticated Web console. See [buttons](buttons.md).

[WebKit issue 284559](https://bugs.webkit.org/show_bug.cgi?id=284559) records the same error for localhost links, with explicit manual `http://` entry as a workaround. Its localhost fix does not establish that the user's private-LAN Code Scanner path is fixed. Manual entry of the full HTTP address directly in Safari is user-confirmed as working; the native BLE App is another entry point. Do not rewrite the management QR to HTTPS unless a real TLS listener and trust strategy are implemented.

## User-selected HTTP scope

The user requires Safari entry, declines additional certificates, and prefers retaining HTTP. Do not replace the QR with an App URL or provision a local CA/TLS trust profile under this scope. The briefly drafted, unbuilt HTTPS changes were removed; no keys/certificates were generated, no trust settings changed, and no replacement firmware was installed. Apple's Safari setting at Settings > Apps > Safari > Privacy & Security > Not Secure Connection Warning controls HTTP warnings. Turning it off is a phone-wide setting, not a NOTE4-only exception; the user must choose that setting change and rescan to establish whether it resolves this Code Scanner path. Manual full HTTP entry remains confirmed; direct scanning is not yet accepted.
