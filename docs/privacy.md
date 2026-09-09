# Privacy guide

The public repository contains only placeholder contact details. The real values live in `local/parking-card.config.json`, which `.gitignore` excludes from Git.

Use this sequence:

1. Copy `config/parking-card.example.json` into `local/parking-card.config.json`.
2. Enter the primary number, backup number, message, and optional public page URL in the local file.
3. Run `npm run render:local`.
4. Push the generated PNG or SVG to the device from `local/generated/`.

Check these commands before every commit:

```bash
git status --short
git check-ignore local/parking-card.config.json
```

`git status --short` must not list files below `local/`. The `git check-ignore` command must report that the local configuration is ignored.

## Standalone manager

Cards, image data, contact details and configuration reside on the device. The device is the authoritative state owner. Browsers and the offline iPhone editor do not contact a project server or analytics service. Exported JSON includes editable personal content and must be handled as private data. iPhone exports use the system share sheet and remove the temporary file afterward. Browser tokens use sessionStorage; native tokens are per-device, non-synchronizing Keychain items accessible only while unlocked. Wi-Fi credentials are stored in device NVS.

The local HTTP management interface uses application authorization and a protected AP when not on an existing LAN. A per-device provisioned build also offers local HTTPS with a private CA trust profile; see network-modes.md. Neither transport is a public internet service. The CA private key must remain outside Git and firmware; the device key is embedded only in private local builds, which must not be published. Flash backups include original credentials and must stay in the private backup locations, outside Git and maintenance-document synchronization. Physical custom reset revokes manager access but does not restore original firmware.

The mobile/home Wi-Fi profiles are private NVS data, separate from card exports. Public API responses expose SSID and password-presence flags only. The management URL QR code contains only the device address, not a password, token or access code. The separate hotspot Wi-Fi QR intentionally contains the same hotspot SSID/password shown on screen; it does not contain either saved router profile or a management token. The renderer does not log QR payloads. Device NVS is not encrypted; keep all Flash backups private.
