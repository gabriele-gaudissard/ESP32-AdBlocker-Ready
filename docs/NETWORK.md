# Network setup

## Keep clients automatic

Configure the router to distribute the ESP32's DNS address. Leave PCs and phones on automatic IP/DNS so other Wi-Fi networks continue using their normal settings. Do not set a global Windows adapter override for a portable laptop just to use this home filter.

## 1. Reserve an IPv4 address

Find the board's current IP and MAC in the router's device list. Add a **DHCP reservation**, sometimes called static lease or DHCP binding. Reserve an unused address within the router's supported reservation range. Reboot/reconnect the board and verify that it retains that address.

Example only: router `192.168.1.1`, mask `255.255.255.0`, ESP32 `192.168.1.13`. Use your own subnet. Avoid duplicate addresses and never reserve a gateway/network/broadcast address.

Alternatively set `ST_ip`, `ST_gw` and `ST_sn` on the board, keeping that address outside the dynamic pool or reserved. DHCP reservation is usually simpler. The board's `ST_ns1` / `ST_ns2` are its **upstream** DNS servers; retain `1.1.1.1` / `1.0.0.1` unless you deliberately choose another upstream. Do not point the board's upstream back at itself or a router that forwards to it.

## 2. Advertise the IPv4 DNS

In the router's LAN DHCP server settings, set primary DNS to the reserved ESP32 IPv4 address. If **ISP DNS** enables automatic provider DNS for clients, select **Off/manual** and use the explicit ESP32 address. Leave secondary empty/disabled as the router supports. `0.0.0.0` means empty only on routers that document that behavior.

A secondary external DNS can bypass the filter even while the ESP32 is healthy. Some routers inject their own address automatically. Inspect the received DNS list; two duplicate ESP32 entries are not proof that the router stopped injecting another resolver.

## 3. Keep IPv6 working and advertise its DNS

Keep **RA (Router Advertisements) enabled** and the normal prefix/SLAAC configuration active. Turning off all RA can remove automatic IPv6 addresses/default routes, which is broader than changing DNS.

Read **this board's IPv6 DNS address** from its dashboard (or authenticated `/status`, field `ipv6_dns`). It is usually a stable link-local `fe80::…` address derived from the interface. Use the complete address in the router's manual LAN IPv6 DNS entries. A Windows scope such as `%15` belongs to the local PC interface and must not be copied into the router field unless that router explicitly requires its own interface syntax.

If the router supports RA **RDNSS**, advertise the ESP32 there. If it distributes DNS through **DHCPv6**, configure the same address there too and retain appropriate RA flags for the router's IPv6 mode. Support varies across clients; some rely on RDNSS and do not use DHCPv6 DNS. Keep the existing address/prefix configuration unless the router's documentation requires a change.

Disable **automatic ISP/router DNS advertisement** only if it can be controlled independently of RA/address configuration. Remove unused DNS2/DNS3 entries. If the router cannot advertise only the intended IPv6 DNS, some devices may still use the router or ISP resolver. The firmware cannot override an advertisement from the router. Keep IPv6/RA functional and document that limitation rather than promising exclusive filtering.

Link-local addresses work only on the local link. An isolated guest Wi-Fi or another VLAN may not reach the board. A routed stable ULA/global address needs an appropriate network design and firewall rules; do not publish DNS to the Internet.

## 4. Renew and test

Reconnect Wi-Fi on clients, or renew their DHCP lease, then clear stale DNS/browser caches where necessary. No permanent client changes are required when the router advertises DNS correctly.

In Windows PowerShell, replacing the example IPv4 address:

```powershell
ipconfig /all
nslookup -type=A doubleclick.net 192.168.1.13
nslookup -type=A www.wikipedia.org 192.168.1.13
nslookup -type=A doubleclick.net
```

The direct blocked query should return `0.0.0.0`; an allowed domain should resolve normally. Also test the default resolver, not only direct queries. IPv6 blocked AAAA results are `::`. Check the dashboard's live request/blocked counters while testing. A test-page percentage is not a measurement of every advertisement on the Internet.

If direct ESP32 tests work but ordinary browsing does not filter, inspect all DNS servers received through both address families. Explicit Secure DNS/Private DNS, VPN policies and another DNS server can bypass the board. DHCP does not disable those application policies.

## When the board is off

With the ESP32 as the only usable DNS server, new lookups stop when it is off. With another resolver advertised, browsing can continue but filtering is not exclusive. Standard DHCP DNS lists do not provide strict primary/standby behavior. Automatic health-based failover must be supported by the router or another DNS service; this ESP32 firmware alone cannot guarantee it.
