# Build and release

The tested target is **Arduino-ESP32 4.0.0**, ESP32-S3 N16R8, QIO flash, OPI PSRAM. See the [official Espressif installation guide](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html).

From the repository root, with Arduino CLI installed:

```powershell
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@4.0.0 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
py firmware/ESP32_AdBlocker/extras/embed_web.py
arduino-cli compile --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,FlashMode=qio,PartitionScheme=default_8MB,UploadSpeed=115200,CDCOnBoot=default" --build-path build/firmware --jobs 4 firmware/ESP32_AdBlocker
```

The sketch's `partitions.csv` is essential: it selects 16 MB flash, two 0x330000-byte app slots, and a 9.5 MB LittleFS partition. Do not remove it or upload an image built for another layout. The board menu's `default_8MB` label alone does not describe this custom table.

The only firmware libraries used are supplied by the Espressif core. GitHub TLS uses its built-in CA bundle. Firmware update parsing uses the SDK's cJSON; SHA-256 verification uses the core's `Update.setSHA256()` API.

## Tests

```powershell
py tests/updater_host.py --compiler c++
```

On Windows, a Zig C++ compiler can be selected with `--compiler C:/path/to/zig.exe`. The updater test compiles the actual policy, manifest parser, stream sink and install control flow against mocks. It covers rejected manifests, redirects, downgrades, board mismatches, failed backups, partial writes and failed validation. It does not simulate radio, flash hardware or TLS internals; those require board tests.

The DNS regression harness uses the actual `externalDNS.cpp` and `dnsTCP.h`; see `tests/README.md`. Before publishing a release, run both host suites, compile, verify the factory filesystem and binary layout, then perform app-only OTA on a test board and confirm settings, custom rules and blocklist persistence. Exercise the dashboard's Close/Skip/Install flow with a newer GitHub release. `/control?dnsTest=1` runs onboard DNS checks, using the existing dashboard authentication and `X-AdBlocker: 1` header for scripted requests.

## Package release assets

Find `mklittlefs` in the installed Espressif tools directory. Replace the example path below with the real executable:

```powershell
py tools/build_release.py --build-dir build/firmware --mklittlefs C:/path/to/mklittlefs.exe
```

This creates `dist/` with an OTA app, a clean full factory image, SHA-256 sums, firmware manifest, source ZIP, case ZIP, README and flash helper. The factory filesystem is built only from the public sanitized seed, never a live device backup. The full image leaves NVS and the unused OTA slot blank. The app-only image leaves existing data partitions untouched.

The included [snapshot export tool](../tools/export_snapshot.py) reconstructs the editable domain data:

```powershell
py tools/export_snapshot.py firmware/ESP32_AdBlocker/extras/distribution/factory_fs/data/blsnap.bin build/domains.txt
```

## Publishing an update

1. Change `APP_VER` and the portable preset version to a newer stable `major.minor.patch` value. Development test builds can use `major.minor.patch-rc.N`.
2. Complete the tests and build/package steps above. Review `dist/SHA256SUMS.txt` and ensure no personal files entered the source ZIP.
3. Commit source and tag the exact version, e.g. `v5.2.0`. Create a public, stable GitHub release in this repository and upload **all** `dist/` files. Include `firmware-manifest.json` and the exact `ESP32_AdBlocker_S3_N16R8_OTA.bin` filename. Mark the intended stable release as latest.
4. Verify the public `releases/latest/download/firmware-manifest.json` URL and perform a real GitHub-to-board installation on a test device before announcing it.

The updater accepts only a newer stable version, the fixed project/model, a bounded app size and an asset URL under this repository's matching `vVERSION` release. Redirects are restricted to GitHub's HTTPS release hosts. Manifest notes are displayed as text, not HTML. No GitHub token is stored in the board. Firmware and filesystem updates must not run concurrently; the shared OTA reservation protects the Arduino `Update` singleton.

App OTA retains configuration schema 13. Existing config merging remains in place for future schema changes; future migrations need explicit tests. A local pre-install backup recovers missing config/custom files after an interrupted update; it does not overwrite intact user files. The updater does not flash bootloaders, partition tables or a factory filesystem.
