# Release 5.2.1 validation

The following checks passed on the release code and an ESP32-S3 N16R8 test board. These are observed results, not a guarantee of every router, printer or advertisement test.

| Check | Result |
| --- | --- |
| Updater host policy and OTA control flow | **66 checks passed**: version ordering, manifest fields, HTTPS redirect restrictions, model/size limits, failed backups, partial writes and failed validation. Network/flash/hash behavior is mocked in this suite. |
| DNS host simulation | **32 groups passed**, using the current production forwarding and TCP source. |
| Live IPv4/IPv6 DNS | **34 groups passed** after GitHub OTA, including UDP/TCP, A/AAAA blocking and allowed names, DDR, fragmented/pipelined TCP, malformed input, truncation behavior, and 90-query concurrency on each address family. |
| Onboard DNS checks | **16/16 passed** after the stable update. |
| Configuration retention | All **44 preset settings** retained; persistent config values, custom rules and the saved blocklist compared with the pre-update installation. Rules and snapshot remained byte-identical. |
| Real GitHub OTA | Test build `5.2.0-rc.1` downloaded stable **5.2.1 directly from GitHub over Wi-Fi**, reached verified completion, restarted, and returned with filtering active. No PC upload was used for this installation. |
| Dashboard controls | Close dismissed the dialog; manual check showed it again; Skip dismissed the release; a manual check showed the skipped release again; Install performed the real update. |
| Release files | All **nine uploaded assets** matched the server-reported SHA-256 digest and size. The public OTA image was also downloaded and compared byte-for-byte. |
| Factory filesystem | Independently mounted with a separate LittleFS implementation. Only the sanitized snapshot and demonstration custom rules were present; no live configuration file was included. Snapshot CRC and cleared history counters verified. |
| Flash layout | Full factory image is 16 MB; app and data offsets checked; NVS, the unused OTA slot and coredump region are blank. OTA application size is **1,626,960 bytes**. |
| Private identity | Public source/factory files scanned against the original board's SSID, MAC, hostname and other identifying values; none found. |
| 3D assets | One closed base solid, one full V4 lid solid and four closed feet; correct winding and positive volume. CAD component-clearance and STEP round-trip checks passed. |
| Hosted build | GitHub Actions passed the updater suite, deterministic embedded-page check and clean Arduino-ESP32 4.0.0 compilation. |

The PC's DNS/IP settings, AdGuard settings and router configuration were not changed during this release task. RA remains as previously configured. Router DNS limitations and application-level encrypted DNS remain relevant; see [NETWORK.md](NETWORK.md).

The case has no certified physical retention or thermal result. The host mocks do not validate TLS internals or prove survival of every power-loss/flash-failure scenario. The successful real OTA verifies the normal GitHub transfer, application activation and settings-preservation path.

OTA image SHA-256:

```text
c6eec512339439991c03d3b6e96c85ebfd33239ffbc36329c2ceafd44db02423
```
