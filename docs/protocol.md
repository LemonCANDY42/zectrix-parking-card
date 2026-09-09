# NOTE4 RPC v1

All RPC mutations execute on one main-task queue. HTTP and BLE use identical JSON envelopes:

```json
{"v":1,"id":"unique-client-request-id","op":"state.get","token":"private-token","payload":{}}
```

Replies have matching `v` and `id`, boolean `ok`, and either `data` or `error`. Limits: eight cards, 32 components/card, 768 KiB committed JSON. Frame encoding: 400 × 300 row-major; BW 15,000 bytes, MSB first (1 = white); gray 60,000 bytes, high nibble first (0 = black, 15 = white). Frames are base64 within the document. One BW clock overlay is allowed per card. Unicode editable content remains in the document; only the packed frame and optional clock raster are displayed.

## Authorization

The user opens management physically. `claim.begin` with `payload.code` matching the screen returns `claimId` and asks for physical OK. `claim.poll` with that ID returns `approved` and, after approval, a private token. Claims expire after 60 seconds. Tokens persist in device NVS and per-device iPhone Keychain; Web keeps its token in sessionStorage. Factory data reset revokes the token. APIs do not use CORS; host and origin are checked, and simple cross-site POST types are rejected. HTTP is local plaintext over the user-selected LAN or password-protected device AP; never port-forward it.

## Operations

| Operation | Payload | Result / behavior |
|---|---|---|
| `capabilities` | `{}` | Protocol and resource limits; honest hardware acceptance status |
| `status` | `{}` | Device state, revision, displayedRevision, cardVisible, power/clock/storage state; does not renew management idle timeout |
| `activity` | `{}` | Explicit editor interaction; renews management window |
| `state.get` | `{}` | Complete authoritative editable state |
| `state.put` | `{expectedRevision, state}` | Validates, stages, syncs and commits; increments revision; stale revision returns `revision_conflict` |
| `refresh` / `clear` | `{}` | Schedules a coalesced update / full update; response does not promise completion |
| `sleep` | `{}` | Sleeps once transfer, write and display activity is complete |
| `time.set` | `{epoch}` | Sets system time and RTC, recalculates scheduler |
| `parking.start` | `{}` | Records current parking timestamp |
| `network.get` | `{}` | `{revision,healthy,mobile:{ssid,hasPassword},home:{ssid,hasPassword},active}`; never returns passwords |
| `network.configure` | `{profile:"mobile" or "home",expectedRevision,ssid,password?}` | Updates one saved profile for its next management window; omitted password preserves it only for unchanged SSID; empty password explicitly means open network; empty SSID clears the profile |
| `diagnostics` | `{}` | RTC/NFC reads and LED command; confirm physically |
| `audio.test` | `{}` | Output request and microphone RMS; confirm physically |

HTTP endpoint: `POST /api/v1/rpc`, `Content-Type: application/json`. The page is a self-contained gzip resource. No third-party asset host or data endpoint is required. `displayedRevision == revision && cardVisible` is necessary to report “on screen”; upload success alone is insufficient.

State updates use optimistic concurrency. On a lost save reply, read current state; never blindly overwrite using a new revision. Repeated BLE chunks are accepted only if bytes match. Repeated finalization returns the same prepared transport reply; a new complete RPC is a new operation, so `state.put` retries with the old expected revision conflict instead of silently overwriting. Explicit refresh/clock commands are naturally repeatable; `parking.start` records the retry's current timestamp.

## BLE transport

Service `F4280001-A6FE-4CF1-9CD4-67BABE014000`; RX write-with-response `F4280002-…`; TX read `F4280003-…`. Both characteristics require encrypted, authenticated LE Secure Connections pairing. Device displays the six-digit iOS pairing PIN. Application authorization above is also required.

All integers are unsigned 32-bit little-endian; CRC is IEEE CRC32. Packet operations:

1. RX `[1, total:4, crc:4]`: start one request, bounded allocation.
2. RX `[2, offset:4, bytes…]`: contiguous append; identical duplicate chunks accepted; gaps/conflicting duplicates rejected.
3. RX `[3]`: verify size/CRC and enqueue RPC. Repeat while processing/ready does not execute again.
4. TX control `[status:1, responseSize:4, responseCRC:4]`: 0 idle, 1 receiving, 2 processing, 3 ready, 4 error.
5. RX `[4, offset:4]`, then TX `[5, offset:4, up to 180 response bytes]` retrieves data.
6. RX `[5]` switches TX back to control.
7. RX `[6]` ends/aborts a completed or receiving transfer; processing work cannot be aborted mid-commit.

With-response writes provide per-chunk acknowledgment. The app validates offsets and response CRC, then sends 6. A 15-second packet timeout or disconnect drops partial transport data. A started main-task commit is allowed to finish; disconnect never frees a queued request still in use. Radio closure waits for active transport ownership to end. No wireless wake from deep sleep or OTA is provided.

## Network profiles and discovery

`status.network` contains `mode` (`off`, `hotspot`, `mobile`, `home`), `state` (`off`, `connecting`, `connected`, `failed`), SSID, current address, failure reason, attempt count and `mdns` readiness. No saved password is exposed. HTTP RPC accepts the current IP or `note4.local` (case-insensitive, optional port 80), while retaining the existing same-origin check and authorization token.

Network revisions are independent of card revisions. `network_revision_conflict` requires rereading profiles; `network_profile_required` rejects the previous ambiguous single-profile API. `network_save_failed` means persistence was not confirmed: reboot and reread before editing again. The active radio credentials are a session snapshot and never change under an in-flight transfer. Switching modes is a physical menu action. See [network modes](network-modes.md).

## Linked phone QR and local UI state

A QR item may optionally contain `phoneId`, the id of a phone item in the same card. The editor derives its QR payload as `tel:` plus the phone's digits (optional leading +; ASCII whitespace, parentheses and hyphens are removed). Valid targets have 3–20 digits. Both document validators reject missing/non-phone targets and malformed numbers. These QR items do not carry a separately editable payload; plain QR text remains unchanged. The firmware continues displaying the supplied validated raster.

Status adds optional `bluetooth` (Off, Starting, Ready to connect, Pairing, Connected, Bluetooth failed) and `language` (`zh`/`en`). Language is device-local NVS state, independently changed through the physical menu; card imports/exports do not change it.

## Card fonts, clock styles and refresh overrides

Optional `item.font` selects `unifont` (default, 16px cell) or `fusion` (12px cell). Rendering rounds `fontSize` to the nearest positive integer cell scale; existing 8–100 values remain accepted. Static text is rasterized using embedded complete fonts at save time. Existing stored frames keep their old appearance until resaved.

A clock's `format` is `time`, `date`, `datetime`, `weekday`, `parked`, `updated`, or `elapsed`. Optional `clockStyle` is `digital` (default) or `analog` (time/datetime only); booleans `hour12`, `showDate`, `showWeekday` default false. Elapsed output is total hours and two-digit minutes since parking.start. Clock time and weekday use the global fixed timezone offset. `status` includes epoch-second `parkedAt` and `updatedAt` (0 if absent) for preview parity.

Optional `card.refresh` contains all of `intervalSeconds`, `dailyMinutes`, `triggerMask`, `quietEnabled`, `quietStart`, `quietEnd`, with the same bounds as settings. Omission means device-default inheritance; null/partial objects are invalid. Only the active card's effective rules feed the scheduler. The schema remains 1; older firmware rejects new clock formats, so deploy firmware and the shared editor together.

## Battery observations and indicator

`status` includes `chargeState` (0 battery / 1 precharge / 2 charging / 3 topping off / 4 full / 5 battery absent / 6 fault), `chargeFull`, `batteryAbsent`, `chargeFault`, `powerHistoryHealthy`, `powerHistoryRevision`, and `powerNextSample` (epoch seconds, 0 when unavailable). `batteryPercent` is the official voltage-based estimate; `batteryValid` excludes absent batteries and implausible ADC voltage. Status reads use the main task's cached measurement.

Authenticated `power.history` returns `{schema:1, revision, capacity:512, healthy, samples}`. Every sample is `[sequence, epoch, boot, uptimeSeconds, millivolts, percent, chargeState, radioContext, reason]`. `percent=-1` is unavailable; epoch 0 means unsynchronized. radioContext bits 1/2 indicate enabled Wi-Fi/BLE. Reasons: 0 periodic, 1 stable state/context transition, 2 cold start, 3 explicit clock adjustment. Sequence orders records even when time changes. This separate observation history does not mutate card revisions; polling it does not extend the main-task management timeout. History is limited to 512 observations and retains a recoverable prior committed file. Reset manager data clears it.

Authenticated `identify` requests three brief LED flashes and returns status; a reply proves command receipt, not optical confirmation. LED baseline is charging breath / otherwise off, including full. Connection or authorization indications are finite and revert to that baseline. The requested device status overlay can compute conservative runtime/time-to-full ranges from its existing history, using the same gates as the browser. No prediction is persisted or returned as a new RPC contract. See power-management.md and buttons.md; schema-1 `buttons.down.long` is retained as an ignored legacy field.

Phone items may include optional boolean `autoFit`: absent/true selects automatic phone fitting; false preserves the chosen font size. Phone fontSize supports every integer from 8 through 100; no additional persisted fields are required. Other item types reject this field. It is editor layout metadata; firmware displays the saved raster and retains this field through state round trips. Schema version remains 1; existing phone items remain compatible.
