# Physical input contract

| State | UP / DOWN | OK |
|---|---|---|
| Display | Previous / next card on short click; DOWN hold 2 s shows status | Refresh on short click; fixed 2 s hold opens menu |
| Menu | Short click moves selection | Short click activates; hold returns one level (root returns to card) |
| Management | No custom display actions | Hold opens menu while retaining current radios for settings |
| Reset confirmation | Cancel | A new 2 s hold confirms custom data reset |
| Deep sleep | DOWN wakes; keep holding for status; UP unsupported | Wakes |
| Off | Hardware power path required | No wake promise |

Display short click, double click and long hold can be customized except `ok.long` and `down.long`. Menu, reset and wake behavior cannot be customized. Double-click window is 350 ms; long hold is two seconds. Normal-display short clicks are emitted after the double-click window. Menu and management clicks dispatch on debounced release without that delay. Wake keys are suppressed until release, except the fixed continuous DOWN-hold status gesture described below.

Reset clears custom cards, settings, ownership token and saved Wi-Fi. Original firmware recovery is a separate USB operation. Audio/NFC menu checks are diagnostics and require physical confirmation.

The Wi-Fi menu contains Device hotspot, Mobile Wi-Fi (U60 Pro), Home Wi-Fi (Xiaomi), Wi-Fi off, Configure networks and Back. UP/DOWN and immediate OK clicks navigate it; long OK returns to the parent. Configuration saves do not switch the live connection; selecting a different mode applies its saved profile.

Device settings contains live Bluetooth and Wi-Fi switches, Language, Reset manager data and Back. Disabled management entries ask for an OK click to enable; UP/DOWN cancels. Wi-Fi startup selects a mode; the Configure networks page explains how to enter names/passwords through the Web console. Wi-Fi management does not implicitly enable Bluetooth. Bluetooth management displays startup/advertising/pairing/connected status and iPhone-app instructions; Safari has no Bluetooth transport.

Radio changes close new transfer admission and refuse to interrupt an active transfer or authorization. Entering a menu retains an existing management session so its switches reflect real state. Authorization overlays restore that menu after approval/rejection/expiry; enable/reset confirmation dialogs reject competing authorization requests as busy. Returning to the card, 30 seconds of menu inactivity, sleep and shutdown close management after transfers finish. Radio switches are current-session controls, not persistent always-on preferences; sleep never keeps the radios on.

Language defaults to Simplified Chinese until an explicit English preference is saved. The Language submenu always displays both 简体中文 and English; selection applies immediately and persists in device NVS. It does not translate or rewrite custom card content. UI text uses a licensed CJK bitmap subset; arbitrary custom SSID characters outside that subset may appear as question marks. Reset is under Device settings and preserves the separately stored display-language preference.

## Quick status

A fixed two-second DOWN hold in Display toggles a 152 × 88 px snapshot at (240, 8). It hides after ten seconds, or when another screen replaces it; the underlying frame is restored without editing/saving the card. B/W and gray backgrounds are supported. The existing display owner chooses the waveform; a wake may need a full refresh to restore controller state.

A DOWN-caused deep-sleep wake can recognize that same continuously held press after initialization. A short wake press produces no extra click or status action. Other wake keys retain release suppression. From deep sleep, keep DOWN held until status appears; boot/charger initialization adds latency. UP is not a supported deep-sleep wake pin. Menus, authorization and management retain their own key handling. Sleep remains available in the root menu; `down.long` is no longer a customizable sleep shortcut.

The panel shows estimated battery percentage and charging/full/battery/fault state, whether this press woke deep sleep or the processor was already active/power-idle, and one conservative duration range (time to full while charging, runtime otherwise). Icons show enabled Wi-Fi, Bluetooth, scheduled refresh and audible sound; a slash means off/muted. These are a snapshot, not a persistent real-time indicator. Hiding the panel does not mean the processor has entered sleep: the existing 30-second idle rule applies; external power uses powered idle.

The eight-field schema-1 button object retains its legacy `down.long` value for existing-client/import compatibility, but firmware ignores it. Current clients omit its selector and show the fixed status action. Changing that legacy value cannot override the fixed input contract.

The full-charge steady LED and dismissal state have been deleted. Charging still breathes; full and battery baselines are off. Temporary connection/authorization/identify signals remain finite.
