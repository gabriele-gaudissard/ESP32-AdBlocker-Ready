# ESP32 AdBlocker Ready 5.3.1

- Removed the separate Telegram section and its polling from the web dashboard. Existing controls, pause status and statistics are the single web interface.
- Optional Telegram `/attiva`, `/disattiva` and the Enable/disable button operate the same persisted Enable AdBlocker setting as the original web switch. Web changes also appear in the bot panel.
- Pause/until/resume use the existing shared pause state and the original web pause indicator. A pause is separate from the master enable switch; enabling the switch does not cancel a saved pause.
- Preserves the configured timezone, Wi-Fi, rules and saved blocklist. Public images contain no Telegram credentials.

Use app-only OTA for an existing compatible installation. Based on [s60sc/ESP32_AdBlocker](https://github.com/s60sc/ESP32_AdBlocker), AGPL-3.0.
