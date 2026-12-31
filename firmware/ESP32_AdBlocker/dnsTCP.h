// Included by externalDNS.cpp: shares filtering, cache, counters and rebinding policy.
// Only dnsTask owns these sockets. Every socket is nonblocking; no per-client task.
// Three simultaneous clients; pipelined messages are processed in order with backpressure.
// Questions are bounded to QUERY_MAX; answers may use the full 65535-byte DNS TCP frame.
#pragma once

#define TCP_CLIENTS 3
#define TCP_IDLE_MS 15000
#define TCP_FRAME_MS 5000
enum TcpPhase : uint8_t { TCP_QUERY, TCP_CONNECT, TCP_SEND_UP, TCP_LEN_UP, TCP_BODY_UP, TCP_REPLY };
struct TcpClient {
  int fd = -1, up = -1;
  Peer peer = {};
  TcpPhase phase = TCP_QUERY;
  uint32_t deadline = 0, hash = 0;
  uint32_t lastReply = 0;
  int have = 0, want = 2, sent = 0, replyLen = 0, qlen = 0, qEnd = 0;
  uint8_t srv = 0, tries = 0;
  bool capTtl = false;
  uint8_t query[QUERY_MAX + 2] = {};
  uint8_t small[QUERY_MAX + 2] = {};
  uint8_t* large = NULL;
};
static TcpClient tcpClients[TCP_CLIENTS];
static int tcpListener = -1;
static int tcpListener6 = -1;

static bool tcpAgain() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
static uint8_t* tcpReplyBuf(TcpClient& c) { return c.large ? c.large : c.small; }
static void tcpCloseUp(TcpClient& c) { if (c.up >= 0) { close(c.up); c.up = -1; } }
static void tcpClearReply(TcpClient& c) { free(c.large); c.large = NULL; }
static void tcpClose(TcpClient& c) {
  tcpCloseUp(c);
  if (c.fd >= 0) close(c.fd);
  tcpClearReply(c);
  c.fd = -1;
}
static bool tcpNonblock(int fd) {
  int flags = fcntl(fd, F_GETFL, 0);
  return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}
static void tcpSend(const uint8_t* data, int len, const Peer* cli) {
  if (!cli->tcp || cli->tcp > TCP_CLIENTS) return;
  TcpClient& c = tcpClients[cli->tcp - 1];
  if (c.fd < 0 || len < 12 || len > 65535) return;
  // Forwarded large answers are already in the reply buffer. Synthetic/cache replies fit small.
  uint8_t* out = tcpReplyBuf(c);
  if (data != out + 2) {
    if (len + 2 > (int)sizeof(c.small)) { tcpClose(c); return; }
    memmove(out + 2, data, len);
  }
  wr16(out, len);
  c.replyLen = len + 2;
  c.sent = 0;
  c.phase = TCP_REPLY;
  c.deadline = millis() + TCP_FRAME_MS;
}
static void tcpError(TcpClient& c, uint8_t code = 2) {
  tcpCloseUp(c);
  tcpClearReply(c);
  sendError(c.query + 2, c.qEnd, &c.peer, code);
}
static bool tcpAttempt(TcpClient& c, int srv) {
  tcpCloseUp(c);
  tcpClearReply(c);
  uint32_t addr;
  if (!serverAddr(srv, &addr)) { srv = 1 - srv; if (!serverAddr(srv, &addr)) return false; }
  c.srv = srv;
  c.tries++;
  c.up = socket(AF_INET, SOCK_STREAM, 0);
  if (c.up < 0 || !tcpNonblock(c.up)) { tcpCloseUp(c); return false; }
  struct sockaddr_in dst = {};
  dst.sin_family = AF_INET;
  dst.sin_port = htons(DNS_DEFAULT_PORT);
  dst.sin_addr.s_addr = addr;
  int rc = connect(c.up, (struct sockaddr*)&dst, sizeof(dst));
  if (rc < 0 && errno != EINPROGRESS && errno != EWOULDBLOCK) { tcpCloseUp(c); return false; }
  c.phase = rc == 0 ? TCP_SEND_UP : TCP_CONNECT;
  c.sent = 0;
  c.have = 0;
  c.want = 2;
  c.deadline = millis() + UP_TIMEOUT_MS;
  return true;
}
static void tcpRetry(TcpClient& c) {
  if (c.tries < UP_TRIES && tcpAttempt(c, otherServer(c.srv))) return;
  tcpError(c);
}
static void tcpForward(const uint8_t* q, int len, int qEnd, uint32_t hash, bool capTtl, const Peer* cli) {
  TcpClient& c = tcpClients[cli->tcp - 1];
  if (len > QUERY_MAX) { sendError(q, qEnd, cli, 2); return; }
  // q is already c.query + 2, retaining the original ID and exact question for validation.
  c.qlen = len;
  c.qEnd = qEnd;
  c.hash = hash;
  c.capTtl = capTtl;
  c.tries = 0;
  wr16(c.query, len);
  statForwarded++;
  if (!tcpAttempt(c, primarySrv)) tcpRetry(c);
}
static bool tcpValidReply(TcpClient& c, const uint8_t* r, int len) {
  if (len < 12 || !(r[2] & 0x80) || (r[2] & 0x78) || rd16(r) != rd16(c.query + 2)) return false;
  int qe = questionEnd(r, len);
  if (qe < 0 || !sameQuestion(r, qe, c.query + 2, c.qEnd)) return false;
  int off = qe, t;
  for (int i = 0; i < rrTotal(r); i++) { off = rrAt(r, off, len, &t); if (off < 0) return false; }
  return off == len;
}
static void tcpComplete(TcpClient& c) {
  uint8_t* r = tcpReplyBuf(c) + 2;
  int len = c.want - 2;
  tcpCloseUp(c);
  if (!tcpValidReply(c, r, len)) { tcpRetry(c); return; }
  srvTimeouts[c.srv] = 0;
  uint8_t rcode = r[3] & 15;
  if ((rcode == 2 || rcode == 5 || (r[2] & 2)) && c.tries < UP_TRIES) { tcpRetry(c); return; }
  int qe = questionEnd(r, len);
  if (rebindProtect && hasPrivateAnswer(r, len, qe)) {
    char name[MAX_HOSTNAME];
    if (parseDNSname(c.query + 2, 12, name, sizeof(name), c.qlen) > 0 && !rebindAllowed(name)) {
      statRebind++;
      r[3] &= 0xD0; // clear RCODE and AD: the answer was modified
      wr16(r + 6, 0); wr16(r + 8, 0); wr16(r + 10, 0);
      len = qe;
    }
  }
  if (c.capTtl) capTtls(r, len, qe, PAUSE_TTL);
  else cachePut(c.hash, r, len, qe);
  memcpy(r + 12, c.query + 14, qe - 12);
  tcpSend(r, len, &c.peer);
}
static bool tcpBegin() {
  tcpListener = socket(AF_INET, SOCK_STREAM, 0);
  if (tcpListener < 0) return false;
  int yes = 1;
  setsockopt(tcpListener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
  struct sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(DNS_DEFAULT_PORT);
  addr.sin_addr.s_addr = INADDR_ANY;
  if (!tcpNonblock(tcpListener) || bind(tcpListener, (struct sockaddr*)&addr, sizeof(addr)) < 0 || listen(tcpListener, TCP_CLIENTS) < 0) {
    close(tcpListener); tcpListener = -1; return false;
  }
  tcpListener6 = socket(AF_INET6, SOCK_STREAM, 0);
  if (tcpListener6 < 0) { close(tcpListener); tcpListener = -1; return false; }
  setsockopt(tcpListener6, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
  struct sockaddr_in6 addr6 = {};
  addr6.sin6_family = AF_INET6;
  addr6.sin6_port = htons(DNS_DEFAULT_PORT);
  if (setsockopt(tcpListener6, IPPROTO_IPV6, IPV6_V6ONLY, &yes, sizeof(yes)) < 0 ||
      !tcpNonblock(tcpListener6) || bind(tcpListener6, (struct sockaddr*)&addr6, sizeof(addr6)) < 0 ||
      listen(tcpListener6, TCP_CLIENTS) < 0) {
    close(tcpListener6); close(tcpListener); tcpListener6 = tcpListener = -1; return false;
  }
  return true;
}
static void tcpPoll() {
  if (tcpListener < 0) return;
  // Under pressure reclaim an idle persistent connection, never an in-flight reply.
  // Otherwise three idle browser connections would hold new clients for 15 seconds.
  int target = -1;
  for (int i = 0; i < TCP_CLIENTS; i++) if (tcpClients[i].fd < 0) { target = i; break; }
  if (target < 0) for (int i = 0; i < TCP_CLIENTS; i++) {
    TcpClient& c = tcpClients[i];
    // A just-accepted connection or a queued next query is NOT idle. Evicting it
    // before recv() had a chance to run caused resets in concurrent real clients.
    if (c.phase != TCP_QUERY || c.have || !c.lastReply || millis() - c.lastReply < 1000) continue;
    uint8_t peek;
    int readable = recv(c.fd, &peek, 1, MSG_PEEK);
    if (readable >= 0 || !tcpAgain()) continue;
    if (target < 0 || (int32_t)(c.deadline - tcpClients[target].deadline) < 0) target = i;
  }
  if (target >= 0) do {
    struct sockaddr_storage from = {};
    socklen_t sl = sizeof(from);
    int fd = accept(tcpListener, (struct sockaddr*)&from, &sl);
    if (fd < 0 && tcpListener6 >= 0) {
      sl = sizeof(from);
      fd = accept(tcpListener6, (struct sockaddr*)&from, &sl);
    }
    if (fd < 0) break;
    Peer peer = {};
    bool permitted = false;
    if (from.ss_family == AF_INET) {
      auto* v4 = (struct sockaddr_in*)&from;
      peer.ip = v4->sin_addr.s_addr; peer.port = ntohs(v4->sin_port);
      const uint8_t* ip = (const uint8_t*)&peer.ip;
      permitted = isPrivate4(ip) || (ip[0] == 100 && (ip[1] & 0xC0) == 64);
    } else if (from.ss_family == AF_INET6) {
      auto* v6 = (struct sockaddr_in6*)&from;
      peer.v6 = true; peer.port = ntohs(v6->sin6_port);
      memcpy(peer.ip6.addr, &v6->sin6_addr, 16);
      ip6_addr_set_zone(&peer.ip6, v6->sin6_scope_id);
      permitted = localClient6(&peer.ip6);
    }
    if (!permitted || !tcpNonblock(fd)) { close(fd); statRefused++; break; }
    TcpClient& c = tcpClients[target];
    tcpClose(c);
    c.fd = fd;
    c.peer = peer; c.peer.tcp = (uint8_t)(target + 1);
    c.phase = TCP_QUERY;
    c.have = 0; c.want = 2; c.qlen = 0; c.qEnd = -1;
    c.lastReply = 0;
    c.deadline = millis() + TCP_IDLE_MS;
  } while (false);
  for (TcpClient& c : tcpClients) {
    if (c.fd < 0) continue;
    if ((int32_t)(millis() - c.deadline) >= 0) {
      if (c.phase >= TCP_CONNECT && c.phase <= TCP_BODY_UP) { serverTimedOut(c.srv); tcpRetry(c); }
      else tcpClose(c);
      continue;
    }
    int n = 0;
    switch (c.phase) {
    case TCP_QUERY:
      n = recv(c.fd, c.query + c.have, c.want - c.have, 0);
      if (n <= 0) { if (!n || !tcpAgain()) tcpClose(c); break; }
      if (!c.have) c.deadline = millis() + TCP_FRAME_MS; // absolute deadline, not extended by dribbling bytes
      c.have += n;
      if (c.have == 2 && c.want == 2) {
        int len = rd16(c.query);
        if (len < 12 || len > QUERY_MAX) { tcpClose(c); break; }
        c.want = len + 2;
      } else if (c.have == c.want) {
        c.qlen = c.want - 2;
        // Same filtering/cache/synthetic errors as UDP. QR frames are invalid on this endpoint.
        if (c.query[4] & 0x80) { tcpClose(c); break; }
        handleClient(c.query + 2, c.qlen, &c.peer);
        if (c.phase == TCP_QUERY) tcpClose(c); // no silent/reused incomplete frame
      }
      break;
    case TCP_CONNECT: {
      fd_set w, e; FD_ZERO(&w); FD_ZERO(&e); FD_SET(c.up, &w); FD_SET(c.up, &e);
      struct timeval tv = {};
      int rc = select(c.up + 1, NULL, &w, &e, &tv);
      if (rc < 0) { if (!tcpAgain()) tcpRetry(c); break; }
      if (rc > 0) {
        int err = 0; socklen_t el = sizeof(err);
        if (getsockopt(c.up, SOL_SOCKET, SO_ERROR, &err, &el) < 0 || err) tcpRetry(c);
        else c.phase = TCP_SEND_UP;
      }
      break;
    }
    case TCP_SEND_UP:
      n = send(c.up, c.query + c.sent, c.qlen + 2 - c.sent, 0);
      if (n <= 0) { if (!n || !tcpAgain()) tcpRetry(c); break; }
      c.sent += n;
      if (c.sent == c.qlen + 2) { c.phase = TCP_LEN_UP; c.have = 0; c.want = 2; }
      break;
    case TCP_LEN_UP:
    case TCP_BODY_UP: {
      uint8_t* out = tcpReplyBuf(c);
      n = recv(c.up, out + c.have, c.want - c.have, 0);
      if (n <= 0) { if (!n || !tcpAgain()) tcpRetry(c); break; }
      c.have += n;
      if (c.phase == TCP_LEN_UP && c.have == 2) {
        int len = rd16(out);
        if (len < 12) { tcpRetry(c); break; }
        c.want = len + 2;
        if (c.want > (int)sizeof(c.small)) {
          c.large = (uint8_t*)ps_malloc(c.want);
          if (!c.large) { tcpError(c); break; }
          memcpy(c.large, c.small, 2);
        }
        c.phase = TCP_BODY_UP;
      } else if (c.phase == TCP_BODY_UP && c.have == c.want) tcpComplete(c);
      break;
    }
    case TCP_REPLY:
      n = send(c.fd, tcpReplyBuf(c) + c.sent, c.replyLen - c.sent, 0);
      if (n <= 0) { if (!n || !tcpAgain()) tcpClose(c); break; }
      c.sent += n;
      if (c.sent == c.replyLen) {
        tcpClearReply(c);
        c.phase = TCP_QUERY; c.have = 0; c.want = 2; c.qEnd = -1;
        c.lastReply = millis();
        c.deadline = millis() + TCP_IDLE_MS;
      }
      break;
    }
  }
}
