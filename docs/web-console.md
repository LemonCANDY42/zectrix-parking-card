# Web console organization

The device console opens on **设备管理**. Device-wide controls are primary; **页面配置** is one feature category. The same interface is served over Wi-Fi and bundled in the offline iPhone client.

- **设备管理**: battery/power, management connection, selected-page status, network address, two Wi-Fi profiles, time/parking actions, refresh/clear/sleep and expandable hardware diagnostics.
- **设备设置**: schedule, quiet hours, refresh triggers, powered management, sound and configurable buttons.
- **页面配置**: card list, import/export, content canvas, component inspector and per-page display mode/threshold/dithering.

Navigation does not discard drafts. Focused fields finish editing before switching views or saving. Settings and pages retain the existing shared document/revision save contract; the global Save changes button saves both and is disabled when there are no changes or a request is active. Saving is distinct from requesting display refresh. Page summaries distinguish unsaved drafts and revisions changed on the device.

Authorization progress belongs inside the authorization dialog. On success it is cleared, the dialog closes, and a short success notification replaces it. General notifications clear after seven seconds; authorization/network form errors remain in their active dialog. A background status poll does not display or renew an authorization prompt.

## Evidence

The localhost fixture uses explicitly fake device data. The production bundled page was exercised at the normal desktop viewport and 390×844: authorization progress/success, default device view, category navigation, page creation/rename, device setting changes, shared save and reload. This does not substitute for physical Web writes or the iPhone Bluetooth transport. Refer to acceptance.md for installed-image and device evidence.

## Refresh controls and parking templates

Refresh settings use an effective-rule summary, common interval presets, daily times, optional live-clock updates and quiet-hour explanations. Manual display update and ghost clearing remain device-management actions. See [refresh management](refresh-management.md) for exact semantics.

New page creation offers the existing layout and a dual-phone template. The dual layout places two visible phone numbers over separate `tel:` QR codes. Each QR references its own phone item by `phoneId`; editing a phone changes its dial target automatically. Duplicating a page remaps item identities and links. Removing a linked phone also removes its QR. Ordinary text QR items retain editable text and unchanged behavior. Scanning opens the phone's dial flow; the operating system may require call confirmation.

The device-hosted console uses system UI fonts so opening management needs no font downloads. Card text and clocks retain the pinned GNU Unifont/Fusion Pixel families. The browser fetches immutable, content-hashed WOFF2 assets only when page preview needs them; the native editor keeps them embedded for offline use. Hidden page previews do not load fonts. Card font selectors offer integer cell sizes. Saving regenerates every card frame using these fonts; imported or previously stored frames require a save to adopt the new appearance. The template menu includes digital and analog clocks. Clock properties include date/weekday, 12-hour time and elapsed parking time. Page display settings contain independent refresh rules with explicit device-default inheritance; see refresh management for scheduler semantics.

The **电池与续航** view shows voltage-estimated charge and charger status, a bounded history plot, observed charging sessions and duration estimates computed in browser JavaScript (also used by the iOS WebView). It identifies missing/invalid history and disconnected stale readings. “确认这台设备” sends a finite three-flash identify command. Data gates prevent forecasts from sparse, flat, charging, clock-discontinuous or mixed-usage observations. State and history ownership are defined in power-management.md.

Four additional templates provide a daily date/list, an editable three-item focus list, a black/white lighthouse and a static 16-gray mountain scene. The artworks are embedded from the official MIT-licensed reference and do not depend on network downloads.

Image components open a local crop/style workspace before insertion or replacement. See [image preparation](image-preparation.md) for formats, processing, privacy and save behavior.

DOWN hold is fixed to the device quick-status overlay; its legacy schema field is not presented as an editable selector. The full-charge LED guide now says off; no steady/dismissal setting remains.

## Phone country calling codes

The phone component offers a country/region selector and local-number input. Existing numbers remain unchanged until edited; manual mode supports legacy text and non-geographic numbers. Selecting a region uses pinned libphonenumber-js minimal metadata to normalize national prefixes, avoid duplicate calling codes and check possible length. This is not ownership or service validation. Only the composed display text is stored; linked `tel:` QR payloads continue deriving from it. No protocol fields were added.

Phone components offer explicit automatic fitting and manual size modes. Missing `autoFit` or `true` retains automatic integer-pixel fitting; changing the font-size selector sets `autoFit: false`. The panel shows the actual rendered size. Manual previews use the selected pixel size even when bounds are insufficient, show the required height and block save until the complete number fits. Explicit line breaks remain supported. The dual-phone template now uses a 24 px font in a 184x32 box. Phone sizes accept every integer from 8 to 100 px. Phone text is rasterized with the existing font at its native size, thresholded, then resized with nearest-neighbor sampling; output remains binary even on gray cards. Intermediate sizes can have uneven stroke widths inherent to pixel resampling, but no interpolation blur. Other text and firmware clock fonts keep their native steps. On device read, older phone frame caches are compared with the current renderer; a difference enables Save without writing automatically. Saving regenerates the frame while preserving phone text and linked QR payloads.
