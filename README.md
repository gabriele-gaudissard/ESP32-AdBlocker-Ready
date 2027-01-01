# ESP32 AdBlocker Ready

An improved, preconfigured fork of **[s60sc/ESP32_AdBlocker](https://github.com/s60sc/ESP32_AdBlocker)** for an **ESP32-S3 N16R8** board: 16 MB flash and 8 MB OPI PSRAM. This is an independent community fork. The original project and its contributors deserve the credit for the foundation.

Connect the board to your own Wi-Fi, reserve its IP address, and tell your router to advertise it as the DNS server. Your computers and phones can then keep their network settings automatic. Router setup is required; simply powering the board does not redirect an entire network.

## What is included

- DNS filtering over **IPv4 and IPv6, UDP and TCP**, with caching and upstream forwarding.
- **HaGeZi Pro + AdGuard DNS** blocklists already selected. The factory image includes a saved list with **279,329 blocked domains**; subsequent downloads change the count.
- A 300,000-domain target, saved blocklist recovery, daily list refresh, custom allow/block rules, pause controls, and a web dashboard.
- A local empty response for `resolver.arpa` discovery, avoiding advertisements for an upstream resolver that bypasses this filter. Ordinary HTTPS/SVCB records still work.
- Automatic GitHub firmware **checks** and an English **Update available** dialog: **Skip this version**, **Close**, or **Install**. Installation downloads the app directly from GitHub over Wi-Fi.
- App-only OTA with verified HTTPS, board/size checks and SHA-256 verification before activation. Settings, Wi-Fi credentials, custom rules and blocklist storage are retained. Configuration files are also backed up locally before a GitHub installation.
- Latest ventilated enclosure: matching base, **full V4 lid**, and four feet, with STL and editable CAD files.

No Wi-Fi credentials, personal network identity or GitHub token are included in the distributable images. Your Wi-Fi and admin credentials remain local to your board.

## Time zones and Telegram

Firmware, the IP dashboard and optional Telegram use the same configured POSIX time zone, with automatic DST. New boards default to Italy (CET/CEST); existing saved settings are retained. The public binary contains no bot token or personal IDs. Telegram is optional in a per-owner build, using the ignored credential template. See [time-zone and Telegram setup](docs/TIMEZONES.md).

## Hardware

Choose **ESP32-S3 N16R8**, with **16 MB flash / 8 MB OPI PSRAM**. Firmware releases here target this configuration and the supplied partition table. Other ESP32 variants need a separate build.

Non-affiliate shopping searches: [Amazon Italy](https://www.amazon.it/s?k=ESP32-S3+N16R8+16MB+8MB+PSRAM), [Amazon US](https://www.amazon.com/s?k=ESP32-S3+N16R8+16MB+8MB+PSRAM), [Amazon UK](https://www.amazon.co.uk/s?k=ESP32-S3+N16R8+16MB+8MB+PSRAM), [Amazon Germany](https://www.amazon.de/s?k=ESP32-S3+N16R8+16MB+8MB+PSRAM). Check the selected variant before ordering. These are searches, not endorsements of a particular seller. Board layouts differ: check the [case dimensions](case/README.md) before printing.

Use a reliable USB power supply and cable. The board must remain powered for DNS service.

## First installation: USB

Download `ESP32_AdBlocker_S3_N16R8_FACTORY_USB.bin` from the [latest release](https://github.com/gabriele-gaudissard/ESP32-AdBlocker-Ready/releases/latest). Install [Python](https://www.python.org/downloads/), connect the board using its USB/UART port, and close Serial Monitor.

In Windows PowerShell, from the folder containing the downloaded binary:

```powershell
py -m pip install --upgrade esptool
py -m esptool --chip esp32s3 --port COM6 --baud 460800 write-flash 0x0 .\ESP32_AdBlocker_S3_N16R8_FACTORY_USB.bin
```

**Replace `COM6` with the actual board port.** For example, if Device Manager shows **COM5**, use `--port COM5`. COM6 is only an example. On Linux/macOS, use `python3` and the real `/dev/ttyUSB…` or `/dev/cu.…` port. If connecting fails, hold BOOT, tap RESET, release BOOT, then retry; a slower baud rate can help.

The **factory USB image writes the entire 16 MB flash**, including a clean configuration and the initial list. Use it for first installation or an intentional factory reset. To preserve an existing installation, use the **OTA app image** instead. Never upload the full factory image to the OTA page.

Optional helper, after downloading it from the same release:

```powershell
py flash.py --port COM5 --image .\ESP32_AdBlocker_S3_N16R8_FACTORY_USB.bin --first-install
```

## Connect your Wi-Fi

1. After first boot, connect to the board's setup hotspot. Its SSID begins with `ESP32_AdBlocker`. Open `http://192.168.4.1` if the setup page does not open automatically.
2. Select your home Wi-Fi, enter its password and save. This ESP32-S3 uses **2.4 GHz Wi-Fi**. Reconnect your phone/PC to your normal network.
3. Find the new board in your router's connected-device list. Open `http://BOARD_IPV4` to access its dashboard. Keep it on your trusted LAN and set a dashboard username/password in configuration; do not expose its management page or DNS port to the Internet.
4. Confirm **Blocking** and a loaded domain count. The dashboard displays the board's IPv4 and IPv6 DNS addresses.

## Router setup: static IP and IPv4 / IPv6 DNS

See the detailed [network setup guide](docs/NETWORK.md). The essential settings are:

| Setting | Value |
| --- | --- |
| ESP32 IPv4 address | Reserve its current address for its MAC in the router's DHCP reservation/static binding page. |
| Router DHCP IPv4 DNS | The reserved ESP32 IPv4 address as primary; no external secondary if you want consistent filtering. |
| ISP DNS override | Off/manual when it would replace the DNS sent to LAN clients. |
| IPv6 router advertisements (RA) | **On**, keeping automatic IPv6 address configuration working. |
| IPv6 DNS via RA/RDNSS and/or DHCPv6 | This board's IPv6 DNS address shown on its dashboard. Suppress other DNS advertisements only where the router supports it. |
| PC/phone network settings | Automatic IP and DNS. Reconnect Wi-Fi or renew the lease after changing the router. |

Addresses such as `192.168.1.13` in examples are **examples**, not portable defaults. Use an address in your own subnet. Each board has its **own** IPv6 address; never copy another person's address. IPv6 link-local DNS requires support on the same LAN; guest networks and other VLANs may need additional router support.

An ordinary secondary DNS is **not** a standby used only when the ESP32 is off. Devices can use it at any time and bypass filtering. With only the ESP32 advertised and the board powered off, new DNS lookups can fail. Reliable automatic failover requires router support; this firmware cannot guarantee it by itself. Existing connections or cached lookups may still work.

Some routers also advertise themselves or an ISP resolver despite manual entries. Explicit browser Secure DNS, Android Private DNS, VPNs and encrypted DNS policies can also bypass local DNS. Keep RA enabled; use the troubleshooting guide rather than disabling IPv6 globally. This DNS filter cannot remove every advertisement, including ads served from the same domain as wanted content.

## Updates over Wi-Fi

Open the dashboard. Checks run after the device has network connectivity and valid time, then approximately every six hours; failed checks retry later. You can also click **Check for updates**.

- **Close** dismisses the notice in that browser session.
- **Skip this version** remembers that release on the board. A manual check can show it again.
- **Install** downloads the fixed repository's newer stable app release, verifies HTTPS, model, size and SHA-256, writes the inactive application slot and restarts. Keep power connected. No computer upload or GitHub sign-in is needed.

Updates preserve LittleFS and NVS. A local backup of configuration/custom rules is made first; missing files can be recovered on the next boot. This does not replace an independent backup and does not promise recovery from flash hardware failure. Older firmware can also be updated manually through the dashboard using `ESP32_AdBlocker_S3_N16R8_OTA.bin`.

Release files and source are available under [Releases](https://github.com/gabriele-gaudissard/ESP32-AdBlocker-Ready/releases). Firmware trusts releases published by this repository's maintainers. SHA-256 checks transfer integrity; the manifest is delivered through verified HTTPS.

## Build, print and verify

- [Time zones and optional Telegram](docs/TIMEZONES.md)
- [Build and release instructions](docs/BUILD.md)
- [Release validation results](docs/VALIDATION.md)
- [Network setup and troubleshooting](docs/NETWORK.md)
- [3D case and print settings](case/README.md)
- [Credits and third-party licenses](THIRD_PARTY_NOTICES.md)

Firmware source is in `firmware/ESP32_AdBlocker`; generated images are release assets. Test reports describe the actual release checks rather than guaranteeing a particular ad-test score.

## Credits and license

Original: **[s60sc/ESP32_AdBlocker](https://github.com/s60sc/ESP32_AdBlocker)**, including work by dateno1, blueheart001, PoloB12, mrcodetastic and chihafuyu. The original documentation is preserved in [UPSTREAM_README.md](docs/UPSTREAM_README.md). This fork adds the preconfigured distribution, IPv6/DDR fixes, GitHub update flow, installation documentation and enclosure files.

Firmware is distributed under **GNU AGPL v3**; see [LICENSE](LICENSE). Bundled blocklist data has separate GPL v3 notices in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Corresponding source is included in this repository and release source archives.
