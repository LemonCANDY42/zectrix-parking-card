# Refresh management

The editor separates immediate actions from saved automatic rules. It preserves the existing device document; opening the new controls does not rewrite previous settings.

| User control | Device behavior |
|---|---|
| Immediately update screen | Displays the saved active page. Explicit action bypasses quiet hours. Identical pixels are skipped. Unsaved edits must be saved first. |
| Clear ghosting | Forces a complete refresh of the saved page, including the visible panel flash. Bypasses quiet hours. |
| Update after saving | The Saved trigger requests display work after a successful state commit, except during quiet hours. Saving itself always persists the document. |
| Interval | Off, common minute presets, or 60–86400 custom seconds. Checks for new display content; does not require a physical refresh if identical. |
| Daily times | Optional local device times. May coexist with interval scheduling. Input is strictly HH:MM; duplicate times are collapsed. |
| Update page clock | Enabled Clock trigger schedules the active page's time/date/datetime/weekday/elapsed overlay every minute. Does not advance parked/updated timestamps or affect pages without a live clock. |
| Charging changes | Optional automatic content check when external-power/charging state changes. |
| Quiet hours | Suppresses automatic save/charge/clock/schedule updates. Supports crossing midnight; equal start/end disables suppression. Explicit device/client actions still work. |

The old Button and Client trigger checkboxes were misleading: these commands are explicit and already bypass the trigger mask. They are no longer presented as switches; existing bits remain compatible. These explicit actions also bypass per-card automatic rules.

The settings page shows a draft/current rule summary and the device's reported next timed check. Daily/quiet times use the device's fixed UTC offset; China and Singapore use +480 minutes. An unsynchronized device cannot schedule absolute times. Saving configuration and syncing time are separate actions.

Management access and authorization surfaces stay visible during background schedule/clock/charge events. A save that permits display updating, an explicit client refresh, or returning to the card can replace the access surface. Quiet-hour suppression does not imply a deferred save-trigger queue; later scheduled checks follow the configured schedule.

For a static parking page, update-after-save with intervals/daily/clock disabled is sufficient. This is explanatory guidance, not an automatic preset that silently changes an existing device.

## Per-card rules

A missing `card.refresh` inherits all six refresh fields from device settings. A present object is a complete override of interval, daily times, trigger mask and quiet hours; there is no field-by-field fallback. Timezone, buttons, sound and power-management remain device settings. Only the selected card participates in scheduling. Switching cards resets the interval anchor; changing the active card interval starts a new interval from the save time.

Choose “单独配置此卡片” under page display settings to copy the current device defaults, then edit them. Returning to “继承设备设置” removes the override. New digital/analog clock templates and adding a clock enable the Clock trigger on that card alone. Existing cards are unchanged until saved. The overview shows device defaults and the card section shows its effective rules.

Clock widgets support digital/analog time, 12/24-hour digital time, date, weekday, recorded parking time, last configuration-save time, and elapsed parking hours/minutes. Date and weekday may accompany time. No seconds are scheduled. A missing timestamp displays `--:--`; elapsed time never goes negative. Date/weekday may receive minute checks, but unchanged pixels do not refresh the panel. One dynamic overlay is supported per BW card; gray cards remain static.

Only `parking.start` records a parking timestamp; saving a card or syncing time no longer starts parking implicitly. Parking/save timestamps survive deep sleep in RTC memory, but do not survive a cold restart.
