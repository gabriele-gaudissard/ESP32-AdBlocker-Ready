# ESP32 AdBlocker Ready 5.3.0

- One configured POSIX time zone for firmware, the IP dashboard and optional Telegram. New installations default to Italy, CET/CEST; existing saved time zones are retained.
- DST-aware “pause until”, daily blocklist refresh and weekly restart calculations. Missing spring times are rejected for pauses, and repeated autumn times select the next future occurrence.
- Shared persistent pause controls, per-boot DNS request counts, recent errors and optional private Telegram control panel. `/start` opens a new main panel with passed/blocked/other requests; the inline keyboard has five controls.
- Public firmware includes **no bot token or personal IDs**. To enable your own bot, use the ignored `telegramSecrets.example.h` template and compile a personal build. Public release packaging rejects filled credential files.
- Existing IPv4/IPv6 UDP/TCP filtering, HaGeZi Pro + AdGuard DNS, saved lists, verified GitHub OTA, and full V4 case remain available.

Use the **FACTORY_USB** image only for a clean first installation. Existing compatible installations use the **OTA** app image to retain configuration and data. A credentialed per-owner Telegram build uses personal OTA updates.

See [time-zone and Telegram setup](https://github.com/gabriele-gaudissard/ESP32-AdBlocker-Ready/blob/main/docs/TIMEZONES.md) and [validation](https://github.com/gabriele-gaudissard/ESP32-AdBlocker-Ready/blob/main/docs/VALIDATION.md).

Based on [s60sc/ESP32_AdBlocker](https://github.com/s60sc/ESP32_AdBlocker), with the original contributors credited in the README. AGPL-3.0 firmware; separate blocklist license notices included.
