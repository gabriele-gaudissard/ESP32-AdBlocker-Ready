# Regression tests

`updater_host.py` runs on a desktop C++17 compiler and downloads cJSON 1.7.19 from its official repository into the ignored build cache. It extracts the production updater functions, then tests version ordering, manifest constraints, HTTPS redirect policy and OTA failure control flow against mocks. SHA-256/TLS implementations are supplied by Espressif on hardware, not reimplemented by these tests.

The DNS simulation currently targets Windows and a GCC/Clang-compatible compiler, such as Zig:

```powershell
py tests/dns_host.py --compiler C:/path/to/zig.exe
py tests/updater_host.py --compiler C:/path/to/zig.exe
```

The harness inserts the current production DNS and TCP code at test time. Its 32 groups cover IPv4/IPv6 policy, malformed packets, fragmented and pipelined TCP, 65,535-byte answers, timeout/failover behavior, rebinding, local-client restrictions, and DDR discovery. Mock sockets exercise deterministic edge cases; separate live-board UDP/TCP tests validate network behavior.

The release test report distinguishes host checks, live DNS checks, real GitHub OTA, and configuration persistence. A successful DNS test-page score is not a guarantee of universal ad removal.
