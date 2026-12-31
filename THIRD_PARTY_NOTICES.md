# Credits and licenses

## Firmware

Based on [s60sc/ESP32_AdBlocker](https://github.com/s60sc/ESP32_AdBlocker), GNU Affero General Public License v3. Original copyright headers are retained. Contributors acknowledged upstream include dateno1, blueheart001, PoloB12, mrcodetastic and chihafuyu. This fork is independent of the original author.

Arduino-ESP32 and ESP-IDF dependencies retain their respective licenses and are installed through the Espressif toolchain. Source: [espressif/arduino-esp32](https://github.com/espressif/arduino-esp32).

## Preloaded blocklist data

The factory filesystem includes a compact snapshot derived from these upstream lists, plus four upstream allow entries and a small demonstration custom rule file:

- [HaGeZi DNS blocklists, Pro](https://github.com/hagezi/dns-blocklists): GPL-3.0; license in [hagezi_LICENSE.txt](third_party/hagezi_LICENSE.txt). Source list: `adblock/pro.txt` in the upstream repository; normal updates use its jsDelivr mirror.
- [AdGuard DNS filter](https://github.com/AdguardTeam/AdGuardSDNSFilter): GPL-3.0; license in [AdguardTeam_LICENSE.txt](third_party/AdguardTeam_LICENSE.txt). Distributed source filter: [Filters/filter.txt](https://adguardteam.github.io/AdGuardSDNSFilter/Filters/filter.txt).

Upstream list contents and counts change independently of firmware releases. The snapshot is a sorted, prefix-compressed representation, with historical query counters cleared. Its metadata and SHA-256 are in `firmware/ESP32_AdBlocker/extras/distribution/preset.json`. The snapshot decoder and editable domain export tool are included for access to its corresponding domain data. No endorsement by either list maintainer is implied.

## Enclosure

The parametric case and V4 modifications in this repository are provided under AGPL-3.0, alongside the firmware. Print settings are suggestions; fit and latch retention depend on the exact board, printer and material.
