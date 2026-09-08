# Physical input contract

| State | UP / DOWN | OK |
|---|---|---|
| Display | Previous / next card on short click | Refresh on short click; fixed 2 s hold opens menu |
| Menu | Short click moves selection | Short click activates; hold returns to card |
| Management | No custom display actions | Hold opens menu and closes management when transfers finish |
| Reset confirmation | Cancel | A new 2 s hold confirms custom data reset |
| Deep sleep | DOWN wakes; UP unsupported | Wakes |
| Off | Hardware power path required | No wake promise |

Display short click, double click and long hold can be customized except `ok.long`. Menu, reset and wake behavior cannot be customized. Double-click window is 350 ms; long hold is two seconds. Normal-display short clicks are emitted after the double-click window. Menu and management clicks dispatch on debounced release without that delay. Wake keys are suppressed until release.

Reset clears custom cards, settings, ownership token and saved Wi-Fi. Original firmware recovery is a separate USB operation. Audio/NFC menu checks are diagnostics and require physical confirmation.
