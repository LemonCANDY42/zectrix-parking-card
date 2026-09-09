# Acceptance evidence — 2026-09-09

Status: **in progress, not a completed first release**.

| Gate | Evidence | Status |
|---|---|---|
| Original recovery image | Two complete 16 MiB reads matched; local, iCloud local directory and verified NAS mount copies read back identically | Passed; iCloud remote synchronization unverified |
| Security/identity | ESP32-S3 revision 0.2, 16 MiB Flash, 8 MiB PSRAM; disabled secure boot and flash encryption checked before writing | Passed |
| Core logic | Native production lifecycle, scheduler, gesture and CRC/chunk tests | Passed |
| Store recovery | Production Store under filesystem shims: stale revisions, incomplete staging, interrupted rotation, corrupt current and failed staging | Passed; not electrical power-cut testing |
| Web model/raster | Eight Vitest cases; TypeScript check and gzip build | Passed |
| Browser display | Desktop and 390 px mobile viewport; default parking card rendered, card creation/copy/rename exercised | Passed for preview |
| QR image | Apple Vision decoded the final 400 × 300 BW preview, including both placeholder numbers | Passed for raster; screen scan pending |
| iPhone application | NOTE4 scheme built and launched on iPhone 17 Pro simulator, iOS 26.5; bundled page rendered | Simulator render passed; real-device launch also passed |
| iPhone signing | Corrected the development-team selection and used existing automatic signing; NOTE4 installed and launched on the connected iPhone | Passed for install/launch; further phone use paused by user |
| Firmware build | ESP-IDF v5.5.1, ESP32-S3; bootloader and app linked; app fits 6 MiB partition | Passed |
| USB installation | Bootloader, partition table, initial NVS and app written with per-segment device hash validation | Passed for write integrity |
| Hardware boot | PSRAM memory test, RTC and NFC initialization observed; initial menu draw exposed task stack overflow; corrected by heap-owned canvases and large-stack-frame compile check | Corrected build reflashed; user confirmed short OK press wakes into the functional menu. A complete post-fix trace reached normal deep sleep; later USB installation also succeeded |
| Physical editor chains | Device menu authorization, Web via AP/LAN, iPhone offline BLE transfer, duplicate/disconnect/concurrent-client paths | Pending |
| Display and power | On-screen alignment and QR scan, partial/full/gray transitions, buttons, wake suppression, sleep without reboot loops | Pending |
| Recovery rehearsal | Full original flash rewrite, verify, original boot, mini-program connection/image push, then reinstall custom firmware | Pending |
| Energy and duration | Battery-side current and BLE/refresh energy plus 24-hour static/scheduled observation | Pending; available USB-C meter cannot establish battery-side microamp current |

Private backups and raw device logs are excluded from source control and public reports. Compile, preview and detection results are not substituted for real display, radio, restore or power acceptance.

User additionally confirmed the Wi-Fi management screen displays its connection details and five-minute idle notice. A complete captured boot trace reached `entering deep sleep; scheduled=0` at approximately 33 seconds without another reset or stack overflow. A subsequent boot after user interaction mounted custom storage without the previous LittleFS error.

The latest installed image includes BLE cleanup, strict state validation and the other post-crash fixes. The shared display refresh optimization (all B/W surfaces, unchanged-frame skip, menu click delay removal) has been built, written and verified on the same device. The first captured full frame took 1165 ms; three consecutive menu arrow partial refreshes covered 8 × 31 pixels and each took 753 ms in the captured run. The user confirmed partial navigation and the reserved long-OK menu entry. These few observations do not establish latency percentiles or long-run ghosting behavior. Native tests cover unchanged frames, menu arrow bounds, bottom-right pixel alignment, missing base and immediate menu click/long-press behavior. Broader screen transitions and long-run ghosting remain unverified.

Management access-page background-refresh suppression has compiled, been written and verified. Its new boot completed without the earlier stack overflow; physical confirmation that the access screen stays visible is pending. One earlier write was interrupted by USB unplugging; the subsequent complete write verified every segment successfully.

Mac hotspot connection and further iPhone device use are paused at the user's request. The Mac Wi-Fi was not switched. The installed phone app is left in place; its Bluetooth transport has not been hardware-accepted.

Current installed image hashes:

```text
8ee36423702f2438e4494d4b01345118ec25e7cdf3746d42aa31a8c064e0109d  bootloader.bin
37d280933d6cbbe68b669cff7594c189d79797074a617a4e463e322c414ae766  partition-table.bin
efaf8025a5a365071b5738367f0a35d881d16100305e39ce543974c156c0ac48  note4_manager.bin
```

## Three-mode networking follow-up

Three explicit menu modes, two private revisioned profiles, bounded station reconnection, DHCP address/URL QR display and mDNS discovery have been implemented and built. Native network policy/profile tests passed; the Web suite now has 11 passing tests. The new profile dialog was checked using a localhost fixture, including a 390×844 layout and preserving an existing password without reading it back. These are implementation/preview results, not router acceptance. USB installation of this follow-up completed with all segment hashes verified, after rechecking the three original backup copies and device identity/security. Existing NVS was preserved. The installed hashes above describe this three-mode image. The user confirmed all three menu options and the Device hotspot IP/QR screen display normally. Router association and end-to-end management acceptance remain pending.

The captured three-mode boot identified the new 13:39:29 application build, passed the PSRAM memory test, initialized RTC/NFC and completed a 400×300 full draw in 1163 ms. No panic appeared in the captured segment; USB disconnected before a sleep marker, so this trace alone does not prove the final sleep transition.

## Hotspot dual QR follow-up

The production canvas renderer and pinned QR encoder produced a 400×300 placeholder-credential preview. Apple Vision independently decoded both the Wi-Fi payload and management URL from this exact raster. Manual password/address/access-code fallbacks and numbered labels were visually checked. USB installation completed with all segment hashes verified after original-backup and same-device preflight checks; existing NVS was preserved. Physical dual-code display and scan acceptance remain pending.

## First phone Web authorization failure

The user confirmed the dual-code page displays normally and the phone can join the hotspot. Submitting the access code reports the generic connection error, with no device approval prompt, both from the automatic Wi-Fi window and from the management QR in Safari. This is an unresolved failure, not successful Web acceptance. The frontend previously mapped every non-2xx HTTP response to a lost-connection message. A diagnostic update now distinguishes HTTP 400/403/431/503 and retains other status codes; five transport regression cases pass (16 Web tests total). The actual response status and root cause still require device reproduction.

The diagnostic HTTP-error build (source 1ca789f) was installed with segment verification, preserving NVS. The phone reproduction result is pending.

The phone reproduction confirmed HTTP 403. The original handler has two possible rejection branches, so the exact branch is not yet established. A follow-up adds canonical device-IP redirects for foreign-host page requests, normalizes default-port/DNS-case comparison, and returns host/origin diagnostics when rejecting RPC. Native cases cover accepted default ports and rejected foreign/null origins; six transport cases pass. This remains a candidate fix until phone authorization succeeds.

The origin follow-up (source 32fccc8) was installed with segment verification, preserving NVS; phone retest is pending.

## Successful authorization and device-first console follow-up

The user confirmed that after the origin-handling update the phone successfully completed device authorization and entered the Web interface. This confirms the tested connection flow, although the exact original Host/Origin variant was not captured. Editing/saving a physical device remains a separate gate. The user also confirmed the dual-code page displays normally.

A lingering authorization notification was reproduced in the UI: the old global toast never cleared after success. Authorization progress now stays inside the dialog, is cleared on success, and a timed success notification replaces it. The console now defaults to device management with separate device-settings and page-configuration views. The production bundle passed localhost UI checks for authorization completion, 390×844 layout, category switching, page rename, setting edits, shared save and reload. Web model/transport tests (17) passed. The console update (source 2cf42a2) was installed with all segment hashes verified after original-backup and same-device checks, preserving NVS. The new console layout/notification behavior has browser-fixture evidence; its phone display remains to be confirmed.

## Device controls, language, dual-phone template and refresh UI follow-up

The user confirmed Home Wi-Fi (Xiaomi) configuration and LAN management worked. The earlier Bluetooth report was clarified as a discoverability/controls concern, not a nonresponsive menu. Offline iPhone BLE transfer remains unaccepted. Safari's first-navigation error remains unverified because its exact text was unavailable; no trusted HTTPS service has been added.

The new implementation adds live radio controls, disabled-radio enable prompts, explicit menu parents, persistent Chinese/English UI language, and Bluetooth connection-state feedback. Switching or disabling a radio closes transfer admission and refuses active transfers. Wi-Fi does not automatically start BLE. Returning to the card/menu idle timeout still closes management.

The production Chinese hotspot render was inspected and both example QR payloads decoded using Apple Vision. The production Web bundle was exercised with fake localhost state at desktop and 390×844: interval/quiet summaries, custom interval, invalid daily time blocking and corrected save, dual-phone creation/edit, duplicate/save/read. Saved documents retained independent phone links, a 15000-byte raster and prior refresh settings. Both template QRs decoded from the browser screenshot as separate tel: numbers. Twenty-one Web tests, native lifecycle/store/profile tests (including linked-phone validation), public-file verification, TypeScript/bundle build and the ESP-IDF firmware build passed. Physical control/language/phone checks for this follow-up await retest.

The follow-up at source d1c6564 was installed successfully after the user reconnected/woke the device. The installer rechecked all three original backup copies, device identity and security state, then verified every written segment. Existing NVS was preserved. The current installed hashes above identify this image; successful installation is not yet physical menu/language/BLE acceptance.

### 2026-09-09 UI font update — installed; physical appearance pending

User selected the 24px Fusion Pixel root menu and 16px GNU Unifont dense screens. Production renderer previews confirm both language menus fit and hotspot text remains separate from both QR codes. Native core, Store, network-profile and new font/layout checks pass. ESP-IDF v5.5.1 build passes. Original backup and installed-device identity checks remain required for installation. Installed after the user connected USB: all three original backup copies, device identity and security state passed verification; all written segments passed verification. NVS was preserved. App SHA256: `2e178130b18c0ea19c9452967c971dcb02f16b4eb96ed1ecea6489912c8ab465`. Physical font appearance remains pending.

### 2026-09-09 App refresh and lighter menu options

The user requested the iPhone App be updated to the current shared editor and root-menu options be lighter than the heading. The 24px Fusion Pixel title is retained; menu entries now use native 16px GNU Unifont, with both language layouts checked. App version is 0.1.1 (2), with the rebuilt shared editor containing the existing dual-phone and refresh-management changes. Web tests (21), shared-editor build and native lifecycle/Store/network/font checks pass. App 0.1.1 (2) was signed, installed on the connected iPhone via XcodeBuildMCP, and its bundled editor was byte-compared with the current firmware editor (SHA256 `b812c03b837cdc14bea1c2674da98c0e459d49aebfb2867c9a50e86567755a55`). After the user unlocked the iPhone, XcodeBuildMCP launch succeeded. Firmware source `ebabf41` was installed after the user connected USB; all three backup copies, identity and security passed checks, all written segments passed verification, and NVS was preserved. Firmware app SHA256: `61bc3c5949ffc58cced00f70a962854ca5901d4c8bf646567d12194111f8b916`. Physical menu appearance and the complete BLE edit workflow remain user/device acceptance items.

### 2026-09-09 BLE readiness fix and explicit QR source controls

User reported “蓝牙未连接” in the authorization dialog/error toast after pairing. Source review found authorization could run before an app-local ready channel, status RPC kept polling stale tokens after disconnection, and discovery omitted already system-connected peripherals. App 0.1.2 (3) corrects readiness ownership/gating and native discovery/callback handling; this does not equate pairing with app authorization.

22 Web tests pass, including QR source switching and derived-payload behavior. Production bundled editor was exercised via a local fake WebKit bridge: authorization disabled with zero RPC while disconnected; enabled after ready; claim/read reached connected; simulated disconnection stopped RPC over multiple poll intervals. QR source dropdown was switched to phone and back to text, and the 390px-wide layout has no horizontal overflow. These are UI integration checks, not physical BLE proof. Signed device build passes. App 0.1.2 (3) installed and launched successfully via XcodeBuildMCP; its editor matches the generated bundle (SHA256 `3fe6523de063b5f9d82ae26203c83547dd3eaf580d19c4a2a2047e85990c05a9`). Firmware source `63f475f` was installed after the user connected USB: three original backups, identity/security and all written segments passed verification; NVS was preserved. App binary SHA256: `9327462df6ffbb12a46829b6523c9b7d0b05f83aa66187f69f21f4bc5631cf3a`. Physical BLE authorization retest remains pending.

### 2026-09-09 Shared fonts, clocks and per-card refresh

33 Web tests pass, including nine byte-for-byte browser/production-native clock raster fixtures and elapsed boundary cases. Native lifecycle, storage, network and font checks pass; overrides persist through Store reload and old cards inherit defaults. The production bundled editor was checked at 390px using a fake WebKit bridge: both fonts load locally, digital/analog templates render, independent interval/daily rules save and reread, and a second card returns to inheritance without changing global settings. No horizontal overflow. These checks do not prove physical BLE transport or minute-by-minute panel scheduling. Shared editor and firmware builds pass; App version for this update is 0.2.0 (4). Firmware source `548d040` was installed after the user connected/woke the device: all three original backup copies, identity/security and all three written segments passed verification; NVS was preserved. Firmware SHA256: `0fb69614ddd95b4c18dac5c5acba8050848897090e1ad42c1a43e48e19efbb65`. App 0.2.0 (4) installed successfully; its editor equals the firmware resource (SHA256 `1343ccf3af2f511e3255eae089960ee3ab32dfdec3162ced1ec9876b58afa666`).

### 2026-09-09 Battery history, LED and curated cards

Source `8f47323`: 39 Web tests pass, including sparse/noisy/invalid-history prediction refusal, charging-session derivation and the existing clock raster fixtures. Native production history codec/recovery/capacity/clear and charger/LED-policy tests pass alongside existing lifecycle/storage/font checks. The production bundled editor was exercised through a synthetic local WebKit bridge: complete and empty histories, disconnect staleness/disabled identify, a single identify RPC, 390px layout without horizontal overflow, and create/save of all four curated cards. These are synthetic UI checks, not observed battery-life or physical BLE evidence. Shared editor and ESP-IDF builds pass.

App **0.3.0 (5)** installed and launched successfully after the user unlocked the phone. Firmware resource, iOS source resource and built App editor match byte-for-byte (SHA256 `5c31adcf90b89bcc97b19bdccb71680a25796ab427ecbbaddefaa112675f3f96`). App executable SHA256: `94d94ee6ebbad487d7ecd0025f89b53f46aea3c507ce5b61cff22424995151dd`. Final firmware SHA256: `1d37098f592e965da7e8a268803686d29ee6d7f381ec3637f675b58bcbebd07c`. Firmware source `8f47323` installed successfully after USB connection. Three original backup copies, same-device identity and security checks passed; all three written segments were hash-verified and NVS was preserved.

Physical charging/full/unplug behavior, LED appearance, battery-side power consumption and predictive accuracy remain unverified. Firmware records observations; estimates execute only in client JavaScript. Four templates are available: daily date/checklist, focus checklist, official MIT lighthouse and mountain artwork.

Post-install serial observation: charge state 4 (full), battery valid, 4148 mV, estimated 100%, history revision 2, saved=1. This confirms decoded status and successful persistence only; LED optical appearance and endurance remain pending.

### Full-charge indicator dismissal

Source `56f4046`: any debounced physical press dismisses the full-charge steady LED without consuming the gesture. Leaving full or rebooting resets dismissal; temporary event flashes return to off while dismissed. Existing native power/lifecycle checks, TypeScript/editor and firmware/App builds passed. Firmware installed with backup/identity/security and three segment hash checks, preserving NVS. Firmware SHA256 `2f3b0c74c4f4bfc967c3c6fe8873781ebf4d47cf7c4c034a2acd2033eb83a081`; shared editor SHA256 `ff7ad6f1ec6649ab52d7a8ae772e21e50a30d55bff312ce8b8038baaefa28137` verified against the built App. App version `0.3.1 (6)`. Physical button-to-light behavior remains pending observation.

App 0.3.1 (6) installed and launched successfully.

### 2026-09-09 Local image preparation

Source `0457d54`: 45 Web tests pass. Production editor checks used local synthetic device state: five distinct style outputs, contain/cover and rotate/flip/reset controls, a 1,621,158-byte input, corrupt-input Apply rejection, cancellation without saved-state changes, gray style disabled on clock cards, 390×844 layout (342px client/scroll width, 826px dialog height), and save/reread. A saved gray PNG decoded by the browser matches the 400×300 processing preview byte-for-byte; its source is 80514 characters and its packed card frame is 60000 bytes. Final production bundle also passed binary image save/reread. These checks do not prove physical phone picker/BLE transfer or panel appearance.

App **0.4.0 (7)** built and installed; automatic launch was blocked by the iPhone lock screen. Firmware resource, iOS resource and installed-build editor match (SHA256 `122256aeb52b61867b1bfd4efaee9fa1cdca7da370e286ce35a2d731cb8b98d4`). Firmware source `0457d54` installed after original backups/identity/security verification, with all three written segments verified and NVS preserved. Firmware SHA256 `6357074694f435939edcbc65a0467f4ef9de339b481672f72f855c8d51d5c277`.

### Code Scanner HTTP navigation diagnosis

2026-09-09: user screenshot supplies the previously missing Safari error text: HTTP navigation blocked with HTTPS-Only enabled when arriving from Code Scanner. A read-only probe to the displayed LAN endpoint received HTTP 200 and partial page data; HTTPS TCP 443 refused connection. The HTTP body probe was bounded to five seconds and is not a complete download/performance test. Current firmware generates complete HTTP URL QRs and serves no TLS. No QR/protocol or browser-security-setting change was made. The user confirmed that entering the complete HTTP URL manually in Safari opens the console. This accepts the manual browser entry workaround, while Code Scanner direct entry remains unresolved.


## Local HTTPS and iPhone trust profile (2026-09-09)

Source `c6036ce`: native lifecycle/storage/network/power checks pass, including HTTPS Origin/default-port/cross-scheme rejection cases. The private ECDSA certificate verifies against its root for both note4.local and 192.168.4.1. ESP-IDF 5.5.1 build passes in `local/build-https`; binary size 0x33be00 fits the existing 6 MiB application partition. Firmware installed with all three original backup copies, device identity/security and three written segments verified; NVS preserved. Firmware SHA256 `910267698b2b4ac0f6932ed8d61bfe1ace0e5720e0a1350bab091b0753394788`. The editor and iPhone App 0.4.0 (7) are unchanged.

The root key stays outside the repository/firmware. The device key is embedded only in this private local build; it must not be published. The public mobileconfig profile contains only the root certificate. Server certificate expires 2027-09-09 10:45 UTC. Physical service activation/TLS/Web transfer, iPhone profile installation/full trust and Code Scanner entry remain pending; a post-install probe timed out resolving note4.local while awaiting the user reopening management. No Mac network switching or phone trust mutation was performed.


## Management first-load optimization (2026-09-09)

The user confirmed installing/trusting the NOTE4 profile and eventually opening HTTPS. A certificate-verified device request returned HTTP 200 and all 1,921,648 bytes of the original compressed page in 41.364 s (TLS 0.707 s, first byte 0.729 s). The public profile HTTP route returned 1,684 bytes in 0.157 s. This establishes working TLS with a large, slow page transfer; the single sample is not a latency distribution.

Source `03dedf1` separates the exact original WOFF2 bytes from device HTML. Compressed initial HTML is now 102,410 bytes, 94.7% smaller. Console UI uses system fonts; hidden card previews do not request fonts. Original card fonts remain required before save and are served from content-hashed private-cacheable URLs. Native delivery stays self-contained. Wi-Fi modem sleep is disabled only during the existing management lifecycle; active-session energy is unmeasured.

45 Web tests, TypeScript/build, exact font-byte/hash-URL/native-embedding checks and ESP-IDF build pass. A browser loaded the actual generated HTML through a local static fixture and showed the complete unconnected management interface. This is UI evidence, not a physical network speed measurement. Firmware SHA256 `78f7dd2f6f60fcfbd39ce63f7dea84e41af5dcbf80a12b01479dee3e3e4008a8` installed with backup/identity/security and segment checks; NVS preserved. The existing root/server certificate is retained; iPhone App 0.4.0 (7) is not reinstalled. Physical optimized HTML returned HTTP 200 with exact build-byte equality in 9.362 s and 11.625 s. The second sample spent 5.005 s resolving mDNS, 0.870 s from resolved name through TLS, and 5.734 s transferring the body after first byte. These two samples are directional checks, not a stable percentile or iPhone timing. A font request returned the expected MIME type/length but exposed duplicate cache headers; source `cf3a11d` fixes this by emitting one policy. It rebuilt and installed with verified segments, preserving NVS, final firmware SHA256 `ac2c48ea59c5d4885b50d51c1276f99e8e87b276fee66e22bc57d98c1f33ab2a`. The original-font download remained slow (753,664 of 911,932 bytes at a 50 s timeout); first-time page preview may still wait for fonts. Full physical font transfer/browser-cache reuse and final single-policy response await device reopening; no success is claimed for that incomplete transfer.


## DOWN-hold quick status and full-charge LED removal (2026-09-09)

Runtime source `8ef683a`, test follow-up `9420578`: full-charge steady LED base/dismissal state/hook are deleted. Charging breath and finite events remain. Fixed DOWN hold toggles the upper-right 152 × 88 px status snapshot for ten seconds, preserving B/W and gray background pixels. A DOWN-caused wake recognizes the continuously held wake press after startup; ordinary short wake and other wake sources remain suppressed until release. The panel distinguishes wake/active/powered-idle observations and uses conservative history-based runtime or charging-completion ranges. Legacy schema-1 down.long remains accepted but ignored; clients show the fixed action.

Native checks pass for long-hold precedence, short/other wake rejection, full-charge off baseline/event return, estimator parity against ten browser fixtures, current-context/stale/invalid refusal, and overlay bounds in both frame formats/languages. 46 Web tests and TypeScript/build pass; the generated native 400×300 status fixture was visually checked. This is renderer/source evidence, not physical panel/button proof. ESP-IDF build passes. Firmware SHA256 `982645f1611f353520f7b318f363e52130bc6bc7f5b908ff22b4e3a24854ad51` installed with all three original backup copies, device identity/security and three written segments verified; NVS preserved. HTTPS key/certificate retained.

App 0.5.0 (8) built and installed through XcodeBuildMCP (NOTE4 project/scheme, existing NOTE4Manager DerivedData and connected iPhone). Built native editor equals its source resource, SHA256 `522c1d2a27d290d61ed7ac9772c860408841334e19af4f93baa85b4f32b7420b`; device HTML intentionally uses separate original-font assets. Automatic launch was blocked by the locked iPhone. Physical full-charge LED state, sleep-to-status hold, ten-second restoration and real forecast usefulness await user confirmation. An unrelated untracked `ios/NOTE4 2.xcodeproj` appeared during the task and was left untouched/uncommitted.

## Status refresh investigation — 2026-09-09

The user confirms the DOWN hold opens the panel, but faint flashing continues after the apparent image settles. The first trace contained only two 152x88 partial updates (762/766 ms); another trace contained a 7069 ms gray frame, a 1244 ms full B/W frame and two 761/766 ms partial updates. The user reports no card switching. These logs do not identify the refresh origin, so no cause or fix is claimed. A diagnostic build adds surface, overlay lifecycle and button-event logs without changing refresh behavior. It was installed and verified with existing NVS and backup checks preserved. SHA256: `2bf1becdcf37d07f51335022be8eb90972626a09bce7281abead912380e18862`. A controlled hold/show/hide trace subsequently recorded DOWN LongPress, a B/W status show, a 152x88 partial refresh in 761 ms, auto-hide after 10 seconds and another 152x88 partial refresh in 765 ms, with no extra refresh. The user confirmed no large refresh in this run. An earlier attempt was recorded as a short click followed by a full card refresh. The diagnostic build changes logging only: the earlier faint-flashing report is not claimed fixed, and gray-card / post-sleep behavior is not covered by this successful B/W run. iPhone App remains 0.5.0 (8).

The subsequent controlled single-click trace recorded DOWN Click, then one gray card refresh (`gray=1`, 60000 bytes), taking 7065 ms. The user identified the symptom as edge flickering after the apparent full refresh and chose to retain grayscale and accept the current refresh process. This closes this investigation by accepted behavior, not a flicker fix. The exact physical source of edge flicker was not independently isolated; no waveform, border-register or card conversion changes were made.

## Phone calling-code editor — 2026-09-09

Country/region plus local-number input is implemented in the shared editor, backed by libphonenumber-js 1.13.12 minimal metadata. The saved phone text remains the sole QR source; no protocol migration. Fifty Web tests pass, covering prefix handling, mismatched calling codes, legacy preservation and display/dial parity. A local browser check exercised country-first entry followed by a complete number; native tel input values were visually verified. Full iPhone BLE save/readback and real dialing were not exercised. Web/type checks, firmware build and XcodeBuildMCP device build passed. App 0.5.1 (9) installed successfully. Firmware installed and verified with original backups and NVS preserved: SHA256 `1f7b999c41cba5087c8fb8f8fbfd8c9b9ab52f684a2aa3972a9cf1720aeeaa3c`. Native editor SHA256 `2c96ee8fce4e2a08f1c2e3f36ad57fa1651124aabb02992cdb081780b0ec44e3`.

## Complete phone-number layout — 2026-09-09

The user screenshot exposed a prefixed phone number wrapping below a one-line 180x30 box and being clipped. Phone layout now chooses a fitting native integer font scale, preserves explicit lines, includes bold overhang and refuses impossible bounds instead of dropping digits. The stored number and QR binding are unchanged. On read, mismatched phone frame caches enable Save; only an explicit save rewrites the device frame. Fifty-four Web tests pass. A real-browser raster fixture using the shipped fonts verifies `+86 13800138000` fits on one line in the existing 180x30 dual-phone box, at 16 px, and the screenshot was inspected. This uses synthetic numbers, not the user screenshot number. Web/type checks and firmware/iOS builds passed. App 0.5.2 (10) installed successfully; firmware installed and verified preserving NVS/certificate, SHA256 `47115381b96f7aef362ad3c88012bd60acb863fecab5f297f9e47bdfcfd1c740`. Native editor SHA256 `86a081d891a2d4648416f2cf04b21a38044d06633be61aed4851215cb17fa6ae`. User card re-save and physical panel confirmation remain pending.

## Explicit manual phone size — 2026-09-09

The user reported that changing font size had no visible effect: automatic fitting silently overrode the requested size. Phone items now have explicit auto/manual modes through optional boolean `autoFit` (default automatic). Choosing a font size switches to manual; preview renders the requested native scale and reports insufficient bounds while save blocks clipped output. The actual rendered size is shown. The new dual-phone template uses 32 px with a 32 px-high box. In the real browser UI, selecting 32 then 48 px changed the actual-size indicator and preview; an overflowing 48 px phone blocked save; increasing the box height from 50 to 107 px removed the warning while retaining 48 px. Synthetic test numbers only. Fifty-seven Web tests and all native checks pass; firmware and iOS builds pass. App 0.5.3 (11) and firmware were installed and verified, preserving NVS/certificate. Firmware SHA256 `a5e347fd5bd0a472a4ee1c0c67932282f6da8c24cda48ec80c141727beebbf86`; native editor SHA256 `931ba56717caf473a6a61aebb5652833ef41df246fcad1e1246ec96c1982cdba`. User-specific layout re-save and physical panel confirmation remain pending.

## Intermediate phone pixel sizes — 2026-09-09

Phone sizes now accept every integer from 8 through 100 px. Manual mode preserves the selected size; automatic mode searches in 1 px steps. Existing font shapes are rasterized at native size, thresholded to binary alpha, then nearest-neighbor resized. Pixel resampling can produce uneven stroke widths but does not add interpolation blur. The default dual-phone layout is now 24 px in 184x32 bounds, accommodating a country prefix. Stored phone text and QR payloads remain unchanged; other text/clock sizing is unchanged. Fifty-eight Web tests pass. Real-browser fixtures at 20/24/28 px report matching actual sizes, different ink counts (785/1128/1251), no warnings and exclusively black/white pixels even in gray mode; screenshots were inspected. An actual UI keyboard edit to 24 shows “实际显示：24 px · 手动字号”. Builds passed. Firmware SHA256 `21c0b94f704378420a46230137dff0ad2ffef290f8563c6b9eafc0ae504a27be`; native editor SHA256 `1dd5988af5438cd6b113b9323342227aa9689ed16ee8881f3d3f0dc7ff86aa65`.

App 0.5.4 (12) and firmware installed successfully and verified with original backup checks; NVS and certificate preserved. User-specific re-save and physical display confirmation remain pending.
