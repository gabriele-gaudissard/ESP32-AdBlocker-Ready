# Time zones and optional Telegram

Firmware schedules, pauses, timestamps, the IP dashboard and Telegram now use the **same configured time zone**. Unix timestamps and saved pause deadlines remain UTC; presentation and wall-clock input use the configured POSIX `TZ` rules. Changing the zone does not change the system clock or extend an already saved deadline.

New installations default to Italy:

```text
CET-1CEST,M3.5.0,M10.5.0/3
```

This selects CET in winter and CEST in summer. Existing installations retain their saved setting; choose the string above in **Edit Config → Settings → Time zone** for Italy, then Save. A timezone edit applies immediately and survives reboot after saving. The dashboard shows its local clock, abbreviation and configured zone.

Other POSIX examples: `UTC0`, `IST-5:30` (India), `EST5EDT,M3.2.0,M11.1.0` (US Eastern), and `AEST-10AEDT,M10.1.0,M4.1.0/3` (Sydney). POSIX offset signs are reversed relative to the usual UTC-offset notation. Geographic names such as `Europe/Rome` are not a substitute for the POSIX rule string on this firmware. See [Espressif system-time documentation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/system_time.html).

“Pause until HH:MM” selects the next occurrence in the configured zone, including tomorrow when the time has passed. A nonexistent spring clock-change time is rejected; for the repeated autumn hour, the next future occurrence is selected. Daily list refresh and weekly restart calculations also use local calendar dates across DST changes rather than adding a fixed number of UTC hours.

## Optional Telegram build

The public prebuilt firmware contains **no Telegram token or personal IDs**. DNS filtering, the shared control panel, saved pauses and time-zone handling work without Telegram.

To enable your own bot, copy `firmware/ESP32_AdBlocker/telegramSecrets.example.h` to the ignored `telegramSecrets.h`, enter your own token and positive private user/chat IDs, and compile a personal OTA image. Only the configured private sender/chat pairs can use the bot. Do not share or commit a filled credential file or a credentialed firmware image. Packaging a public release refuses to run when that file is present.

A credentialed build disables public GitHub OTA checks/installations, so a generic release cannot overwrite its private configuration. Use personal app-only OTA for that build. Run one polling device per bot token.

`/start` opens a new main panel with state, domains, passed/blocked/other requests since boot and the device zone. The inline controls are Pause, Pause until, Resume, Blocked domains, Latest errors and Enable/disable filter. `/attiva` and `/disattiva` operate the existing web Enable AdBlocker switch. The same pause engine and counters drive the IP dashboard. Both authorized users must start their bot once. Without Wi-Fi/Internet, Telegram cannot reply; the last panel is timestamped and disconnections appear after reconnection.

The web dashboard has no separate Telegram section. Its original switch, pause field, statistics and status refresh directly from the same firmware state. Pauses are separate from the master enable flag.
