// Runs in the authenticated HTTP task, never in dnsTask. Loopback exercises the actual
// lwIP listener/worker on the device and avoids transparent DNS proxies on a test PC.
#pragma once
static bool selfWrite(int fd, const uint8_t* p, int len) {
  while (len) { int n = send(fd, p, len, 0); if (n <= 0) return false; p += n; len -= n; }
  return true;
}
static bool selfRead(int fd, uint8_t* p, int len) {
  while (len) { int n = recv(fd, p, len, 0); if (n <= 0) return false; p += n; len -= n; }
  return true;
}
static int selfConnect(bool v6 = false) {
  int fd = socket(v6 ? AF_INET6 : AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  struct timeval tv = {7, 0};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  struct sockaddr_in dst = {};
  dst.sin_family = AF_INET; dst.sin_port = htons(DNS_DEFAULT_PORT);
  dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  struct sockaddr_in6 dst6 = {};
  dst6.sin6_family = AF_INET6; dst6.sin6_port = htons(DNS_DEFAULT_PORT);
  dst6.sin6_addr.s6_addr[15] = 1;
  if (connect(fd, v6 ? (struct sockaddr*)&dst6 : (struct sockaddr*)&dst,
              v6 ? sizeof(dst6) : sizeof(dst)) < 0) { close(fd); return -1; }
  return fd;
}
static int selfQuery(uint8_t* q, const char* host, uint16_t type, uint16_t id) {
  memset(q, 0, 12); wr16(q, id); q[2] = 1; wr16(q + 4, 1);
  int pos = 12;
  while (*host) {
    const char* dot = strchr(host, '.');
    int len = dot ? dot - host : strlen(host);
    if (len < 1 || len > 63 || pos + len + 6 > 300) return 0;
    q[pos++] = len; memcpy(q + pos, host, len); pos += len;
    host += len + (dot ? 1 : 0);
  }
  q[pos++] = 0; wr16(q + pos, type); wr16(q + pos + 2, 1);
  return pos + 4;
}
static int selfResponse(int fd, uint8_t* r, int cap) {
  uint8_t prefix[2];
  if (!selfRead(fd, prefix, 2)) return 0;
  int len = rd16(prefix);
  return len >= 12 && len <= cap && selfRead(fd, r, len) ? len : 0;
}
static bool selfSend(int fd, const uint8_t* q, int len, bool split = false) {
  uint8_t frame[302]; wr16(frame, len); memcpy(frame + 2, q, len);
  if (split) {
    if (!selfWrite(fd, frame, 1)) return false;
    vTaskDelay(pdMS_TO_TICKS(20));
    return selfWrite(fd, frame + 1, len + 1);
  }
  return selfWrite(fd, frame, len + 2);
}
static bool selfMatch(const uint8_t* r, int len, const uint8_t* q, int qlen) {
  return len >= 12 && (r[2] & 0x80) && rd16(r) == rd16(q) && questionEnd(r, len) == qlen && sameQuestion(r, qlen, q, qlen);
}
static bool selfZero(const uint8_t* r, int len, int qlen, int alen) {
  int t;
  if (len < qlen + 12 + alen || rd16(r + 6) != 1 || rrAt(r, qlen, len, &t) != len || rd16(r + t + 8) != alen) return false;
  for (int i = 0; i < alen; i++) if (r[t + 10 + i]) return false;
  return rd32(r + t + 4) == SYNTH_TTL;
}
void dnsSelfTest(char* out, size_t cap) {
  size_t used = 0;
  int passed = 0, total = 0;
  auto report = [&](const char* name, bool ok) {
    total++; if (ok) passed++;
    if (used < cap) { int n = snprintf(out + used, cap - used, "%s %s\n", ok ? "PASS" : "FAIL", name); if (n > 0) used += (size_t)n; }
  };
  uint8_t q[300], other[300];
  uint8_t* r = (uint8_t*)ps_malloc(4096);
  if (!r) { snprintf(out, cap, "FAIL diagnostic reply allocation\n"); return; }
  int fd = selfConnect();
  int qlen = selfQuery(q, "hotjar.com", TYPE_A, 7101);
  int n = fd >= 0 && selfSend(fd, q, qlen, true) ? selfResponse(fd, r, 4096) : 0;
  report("TCP fragmented prefix + blocked A + TTL from this firmware", selfMatch(r, n, q, qlen) && selfZero(r, n, qlen, 4));
  if (fd >= 0) close(fd);
  fd = selfConnect();
  qlen = selfQuery(q, "example.com", TYPE_A, 7102);
  int olen = selfQuery(other, "hotjar.com", TYPE_AAAA, 7103);
  bool a = false, b = false;
  bool sent = fd >= 0 && selfSend(fd, q, qlen) && selfSend(fd, other, olen);
  if (sent) for (int i = 0; i < 2; i++) {
    n = selfResponse(fd, r, 4096);
    if (selfMatch(r, n, q, qlen) && !(r[3] & 15) && rd16(r + 6)) a = true;
    if (selfMatch(r, n, other, olen) && selfZero(r, n, olen, 16)) b = true;
  }
  report("TCP pipeline allowed A + blocked AAAA + persistent connection", a && b);
  qlen = selfQuery(q, "org", 48, 7104);
  n = fd >= 0 && selfSend(fd, q, qlen) ? selfResponse(fd, r, 4096) : 0;
  report("TCP complete DNSKEY response above 512 bytes", selfMatch(r, n, q, qlen) && n > 512 && !(r[2] & 2) && !(r[3] & 15));
  if (fd >= 0) close(fd);
  fd = socket(AF_INET, SOCK_DGRAM, 0);
  struct sockaddr_in dst = {};
  dst.sin_family = AF_INET; dst.sin_port = htons(DNS_DEFAULT_PORT); dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  struct timeval tv = {4,0};
  n = 0;
  if (fd >= 0) {
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (sendto(fd, q, qlen, 0, (struct sockaddr*)&dst, sizeof(dst)) == qlen) n = recv(fd, r, 4096, 0);
    close(fd);
  }
  report("UDP oversized reply sets TC for TCP retry", selfMatch(r, n, q, qlen) && (r[2] & 2) && n <= PLAIN_MAX);
  fd = selfConnect();
  uint8_t zero[2] = {0,0};
  n = fd >= 0 && selfWrite(fd, zero, 2) ? recv(fd, r, 1, 0) : -1;
  report("TCP invalid zero-length frame closes promptly", n == 0);
  if (fd >= 0) close(fd);
  // Keep one partial client open while another request completes, then check its deadline.
  int slow = selfConnect();
  bool slowSent = slow >= 0 && selfWrite(slow, zero, 1);
  fd = selfConnect(); qlen = selfQuery(q, "hotjar.com", TYPE_A, 7105);
  n = fd >= 0 && selfSend(fd, q, qlen) ? selfResponse(fd, r, 4096) : 0;
  report("Slow TCP client does not stall another client", slowSent && selfMatch(r, n, q, qlen) && selfZero(r, n, qlen, 4));
  if (fd >= 0) close(fd);
  uint32_t start = millis();
  n = slow >= 0 ? recv(slow, r, 1, 0) : -1;
  report("TCP partial frame expires within 6 seconds", n == 0 && millis() - start <= TCP_FRAME_MS + 1000);
  if (slow >= 0) close(slow);
  // Real IPv6 listeners, queried from ::1 inside the firmware. This avoids any
  // transparent DNS interception on a test PC and exercises both DNS transports.
  for (int type : {TYPE_A, TYPE_AAAA}) {
    fd = socket(AF_INET6, SOCK_DGRAM, 0);
    struct sockaddr_in6 dst6 = {};
    dst6.sin6_family = AF_INET6; dst6.sin6_port = htons(DNS_DEFAULT_PORT);
    dst6.sin6_addr.s6_addr[15] = 1;
    qlen = selfQuery(q, "hotjar.com", type, 7200 + type);
    n = 0;
    if (fd >= 0) {
      setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
      if (sendto(fd, q, qlen, 0, (struct sockaddr*)&dst6, sizeof(dst6)) == qlen) n = recv(fd, r, 4096, 0);
      close(fd);
    }
    report(type == TYPE_A ? "IPv6 UDP blocked A + firmware TTL" : "IPv6 UDP blocked AAAA + firmware TTL",
           selfMatch(r, n, q, qlen) && selfZero(r, n, qlen, type == TYPE_A ? 4 : 16));
  }
  fd = selfConnect(true);
  qlen = selfQuery(q, "hotjar.com", TYPE_AAAA, 7301);
  olen = selfQuery(other, "example.com", TYPE_A, 7302);
  a = b = false;
  sent = fd >= 0 && selfSend(fd, q, qlen, true) && selfSend(fd, other, olen);
  if (sent) for (int i = 0; i < 2; i++) {
    n = selfResponse(fd, r, 4096);
    if (selfMatch(r, n, q, qlen) && selfZero(r, n, qlen, 16)) a = true;
    if (selfMatch(r, n, other, olen) && !(r[3] & 15) && rd16(r + 6)) b = true;
  }
  report("IPv6 TCP fragmented prefix, pipeline, blocked/allowed", a && b);
  qlen = selfQuery(q, "org", 48, 7303);
  n = fd >= 0 && selfSend(fd, q, qlen) ? selfResponse(fd, r, 4096) : 0;
  report("IPv6 TCP complete response above 512 bytes", selfMatch(r, n, q, qlen) && n > 512 && !(r[2] & 2) && !(r[3] & 15));
  if (fd >= 0) close(fd);
  ip6_addr_t addr6 = {};
  ip6addr_aton("fe80::1234", &addr6); bool ll = localClient6(&addr6);
  ip6addr_aton("fd12:3456::1", &addr6); bool ula = localClient6(&addr6);
  ip6addr_aton("2606:4700:4700::1111", &addr6); bool globalRefused = !localClient6(&addr6);
  report("IPv6 private-client policy rejects global sources", ll && ula && globalRefused);
  // Exercise locally served DDR over the actual four listeners. No upstream
  // endpoint may be advertised, regardless of record type or question casing.
  for (bool v6 : {false, true}) for (bool tcp : {false, true}) {
    bool ok = true;
    fd = tcp ? selfConnect(v6) : socket(v6 ? AF_INET6 : AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in d4 = {};
    d4.sin_family = AF_INET; d4.sin_port = htons(DNS_DEFAULT_PORT);
    d4.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    struct sockaddr_in6 d6 = {};
    d6.sin6_family = AF_INET6; d6.sin6_port = htons(DNS_DEFAULT_PORT);
    d6.sin6_addr.s6_addr[15] = 1;
    if (fd < 0) ok = false;
    else {
      setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
      for (const char* name : {"_dns.resolver.arpa", "resolver.arpa", "X._DNS.RESOLVER.ARPA"}) {
        for (int type : {TYPE_A, TYPE_AAAA, 16, 64, 65}) {
          qlen = selfQuery(q, name, type, 7400 + type);
          n = 0;
          if (tcp) {
            if (selfSend(fd, q, qlen)) n = selfResponse(fd, r, 4096);
          } else if (sendto(fd, q, qlen, 0, v6 ? (struct sockaddr*)&d6 : (struct sockaddr*)&d4,
                            v6 ? sizeof(d6) : sizeof(d4)) == qlen) n = recv(fd, r, 4096, 0);
          ok = ok && selfMatch(r, n, q, qlen) && !(r[3] & 15) &&
               !rd16(r + 6) && !rd16(r + 8) && !rd16(r + 10) && n == qlen;
        }
      }
      close(fd);
    }
    report(v6 ? (tcp ? "IPv6 TCP DDR zone stays local (15 queries)" : "IPv6 UDP DDR zone stays local (15 queries)")
              : (tcp ? "IPv4 TCP DDR zone stays local (15 queries)" : "IPv4 UDP DDR zone stays local (15 queries)"), ok);
  }
  free(r);
  if (used < cap) snprintf(out + used, cap - used, "RESULT %d/%d; version %s; direct TCP queries %lu\n", passed, total, APP_VER, statTcpQueries);
}
