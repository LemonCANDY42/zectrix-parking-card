# NOTE4 network modes

The device menu owns network selection. The same authenticated Web/RPC service is used in all three modes; the firmware does not bridge the two router networks or provide Internet routing.

| Device menu | Radio mode | Access path |
|---|---|---|
| Device hotspot | AP only | Scan the left Wi-Fi QR and confirm joining NOTE4-Manager, then scan the right management URL QR (or enter the shown password/address manually) |
| Mobile Wi-Fi (U60 Pro) | Station only | Join the same U60 network; use `https://note4.local` with the provisioned HTTPS build |
| Home Wi-Fi (Xiaomi) | Station only | Join the same home LAN; use `https://note4.local` with the provisioned HTTPS build |

The entry is **Wi-Fi + Web management** in the main device menu. UP/DOWN selects an option; OK selects; a two-second OK hold returns from the network submenu to its parent. The hotspot remains available as a manual recovery path when router credentials are wrong or unavailable. An unconfigured router profile reports failure without creating a hotspot automatically; Bluetooth management remains available.

## Configure once

1. Open device hotspot: scan **1. Join Wi-Fi**, confirm the network connection, then scan **2. Open manager**. Complete normal device authorization using the displayed access code. Bluetooth management can be enabled separately from the device menu.
2. In the shared console, open **设备管理**, then **配置移动与家庭 Wi-Fi**.
3. Select the mobile or home profile and enter its SSID/password. An empty password preserves the existing password only when the SSID is unchanged. Explicitly select the open-network checkbox for a network without a password.
4. Save. The current management session is not disconnected. Return to the device menu and select the intended mode to apply it.

Changing one profile preserves the other. Clearing a profile clears its SSID and password but preserves cards. Passwords are neither returned by network.get nor included in card imports/exports. Network configuration has its own revision: stale updates are rejected, and the editor must reload profiles before retrying.

Profiles are saved together in one NVS value (`net_profiles`) and published to runtime only after a successful write/commit. A write error blocks further profile edits until reboot and reread rather than claiming a confirmed save. They are not compiled into firmware. NVS is not encrypted on this device; physical Flash backups must remain private. The original single Wi-Fi configuration, if present, migrates into the Home slot without initiating a connection. Normal custom-data reset clears both profiles and legacy credentials.

## Discovery and connection state

The management screen shows the selected mode, status, SSID, current IPv4 address and a URL QR code with a four-module quiet zone. A provisioned HTTPS build encodes `https://note4.local` in station mode and `https://192.168.4.1` in hotspot mode. Unprovisioned builds retain HTTP. If multicast discovery is blocked or the hostname conflicts, select the device hotspot for the certificate-covered IP path. Arbitrary DHCP IPs are not covered by the certificate. mDNS availability is a service-start status, not proof that every client can resolve it.

Station mode uses DHCP. For a stable IP, reserve the device address on the router; the firmware does not assume that the gateway is the device address or force a static subnet. Association is attempted at most three times with a one-second retry delay, inside a 30-second connection/DHCP deadline. A disconnect after success begins one new bounded recovery window. Failure retains credentials and prompts use of the device hotspot through the menu; it does not switch to another saved router silently. Obtaining an IP does not test Internet access, because Internet is unnecessary.

The ESP32-S3 requires a compatible 2.4 GHz SSID. Clients may use the same router's 5 GHz band if the LAN is bridged. Guest isolation, wireless-client isolation or separate VLANs can prevent access even though both devices are associated; use a common LAN or the device hotspot.

Management keeps the access screen visible while background charge/clock/schedule events occur. Connection changes redraw it through the shared partial-refresh owner, without renewing idle time. Default management idle timeout remains five minutes; explicit powered-management settings remain supported. Deep sleep provides no Web service or remote wake.

## Scope and acceptance

Router NFC one-touch joining and a NOTE4 NFC URL shortcut are not implemented by this change. NFC remains a separately tested future convenience, not a prerequisite for these modes.

Host tests cover join/recovery bounds, DHCP timeout, allowed HTTP Host names, profile isolation/redaction, secret-preserving updates, persistence serialization and revision conflicts. The shared editor was checked with a localhost fixture at a 390×844 viewport. This fixture is not device authentication or radio acceptance. AP discovery, both routers, DHCP, mDNS, real QR scanning, reconnects and all management transitions still require physical acceptance. The user has currently paused Mac Wi-Fi switching and iPhone device use.

Dependencies: Espressif mDNS 1.9.1 and QR code 0.1.0~2, resolved and hashed in firmware/dependencies.lock. See the official [mDNS component](https://components.espressif.com/components/espressif/mdns/versions/1.9.1) and [QR component](https://components.espressif.com/components/espressif/qrcode/versions/0.1.0~2).

## Hotspot dual QR display

The hotspot screen presents two numbered QR codes with four-module quiet zones in 132 px boxes. The left code follows the [ZXing Wi-Fi format](https://github.com/zxing/zxing/wiki/Barcode-Contents#wi-fi-network-config-android-ios-11) and includes the device hotspot SSID/password with field escaping; the right code is only the management URL. Password, address and access code remain readable as a manual fallback. Scanning the URL does not bypass authorization. The pinned QR encoder is called directly because the Espressif convenience wrapper logs payload text. No QR payload is logged by the renderer. Mobile/home modes keep a single management URL QR.

## Browser origin handling

Pages requested under captive-portal or other unrecognized hostnames redirect to the current device IP before loading the editor. RPC still requires an allowed device Host and a matching Origin for the actual transport when supplied; HTTP port 80, HTTPS port 443 and hostname case are normalized. An HTTP Origin is rejected by HTTPS and vice versa. Opaque/null origins and foreign sites remain rejected. HTTP 403 responses identify the host/origin rejection and include only the request host/origin for troubleshooting; no access code, token or request body is returned.

## Safari HTTPS and certificate trust

The user selected real HTTPS with a one-time private CA trust profile on 2026-09-09, superseding the earlier HTTP-only scope. The Code Scanner previously blocked HTTP before navigation; manually entering the full HTTP address was user-confirmed as working. A provisioned build now starts an ESP-IDF HTTPS server on 443 alongside the existing HTTP bootstrap/compatibility server on 80. Both are limited to open management sessions, keep normal application authorization, and stop with the network owner. They have separate control ports and bounded connection counts. Network switching still refuses active RPC transfers.

Generate per-device material with `scripts/prepare-local-https.py /absolute/private/new-directory`, then pass `-DNOTE4_TLS_DIR=/absolute/private/new-directory` to the firmware build. The directory must be new; the script never replaces an existing CA. The root private key stays on the maintenance Mac. Only the device certificate, device private key and public trust profile enter the local firmware. Never publish that binary or the private directory. No partition/NVS migration is needed. An empty build option retains HTTP; clear the cached option explicitly when producing a public/unprovisioned build.

The ECDSA P-256 root lasts five years and has DNS/IP constraints for `note4.local` and `192.168.4.1`. The server certificate lasts one year, has serverAuth usage and both SAN entries. Renew the server certificate using the same root before expiry and rebuild/reinstall; do not regenerate the root for routine renewal. Replacing a root requires installing/trusting a new profile on each phone. Removing the NOTE4 profile revokes that phone's trust. Physical Flash access can expose the server key; original and custom firmware backups remain private.

First-time iPhone setup:

1. Open management and join the same network. Manually enter `http://note4.local/note4.mobileconfig` in Safari; on the device hotspot use `http://192.168.4.1/note4.mobileconfig`. A verified public copy of the profile can also be transferred from the maintenance Mac.
2. Allow profile download, then install **NOTE4 Local HTTPS** in Settings > General > VPN & Device Management.
3. Enable **NOTE4 Local Root** in Settings > General > About > Certificate Trust Settings.
4. Rescan the device's HTTPS QR. This still requires the normal device access code/authorization.

Apple requires the separate trust switch for manually installed profiles; downloading/installing alone is insufficient. See [Apple certificate trust instructions](https://support.apple.com/en-au/102390) and [ESP-IDF 5.5.1 HTTPS server](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/api-reference/protocols/esp_https_server.html). Phone trust and successful Safari scanning require physical acceptance; desktop certificate verification alone does not prove them.

The device Settings menu exposes Bluetooth/Wi-Fi controls. Entering a disabled transport prompts before enabling it. Names/passwords remain editable through the authenticated console; see [buttons](buttons.md).

## Interactive transfer performance

Management disables Wi-Fi modem sleep while Wi-Fi is active, reducing per-packet latency on local routers. The existing idle timeout, explicit shutdown and deep-sleep owner still stop the radio; active-session energy use can increase and is not measured here. The device HTML is gzip-compressed separately from the already-compressed WOFF2 fonts. Font paths contain a content digest, remain guarded by open management, and allow private immutable caching for one year. HTML/RPC remain no-store. Console UI uses system fonts and hidden previews do not request card fonts, so the initial management view does not wait for full CJK fonts. Saving card frames still waits for the original fonts; device font/rendering behavior is preserved.
