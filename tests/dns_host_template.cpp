
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cstddef>
#include <cerrno>
#include <climits>
#include <vector>
#include <deque>
#include <map>
#include <string>
#include <algorithm>
#include <cassert>
#include <fcntl.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#undef FD_SET
#undef FD_ZERO
#undef FD_ISSET
#define FD_ZERO(p) ((p)->fd_count=0)
#define FD_SET(f,p) ((p)->fd_array[(p)->fd_count++]=(f))
#define CONFIG_IDF_TARGET_ESP32 0
#define IN_FILE_NAME_LEN 128
#define LOCK_TCPIP_CORE()
#define UNLOCK_TCPIP_CORE()
#define LOG_INF(...) ((void)0)
#define LOG_WRN(...) ((void)0)
#define LOG_VRB(...) ((void)0)
#ifndef EINPROGRESS
#define EINPROGRESS 115
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 2048
#endif
static uint32_t nowMs=1;
static uint32_t millis(){return nowMs;}
static uint32_t esp_random(){static uint32_t r=5;return ++r;}
static bool oom=false;
static void* ps_malloc(size_t n){return oom?nullptr:malloc(n);}
static void* ps_calloc(size_t n,size_t s){return calloc(n,s);}
static const char* fmtSize(size_t){return "test";}
static char ST_ns1[]="1.1.1.1", ST_ns2[]="1.0.0.1";
struct IPAddress {uint32_t value=0;bool fromString(const char* s){unsigned a,b,c,d;if(sscanf(s,"%u.%u.%u.%u",&a,&b,&c,&d)!=4)return false;value=a|(b<<8)|(c<<16)|(d<<24);return true;}operator uint32_t()const{return value;}};
enum DnsResult {DNS_SERVFAIL,DNS_NXDOMAIN,DNS_NODATA,DNS_RESOLVED};
static bool pauseMode=false;
static bool isDomainBlocked(const char* n,bool* p){bool hit=std::string(n)=="blocked.test";*p=hit&&pauseMode;return hit&&!pauseMode;}
using QueueHandle_t=void*;
#define pdTRUE 1
static void* xQueueCreate(int,size_t){return (void*)1;}
static int xQueueSend(void*,void*,int){return 1;}

struct ip6_addr_t { uint32_t addr[4]={}; uint8_t zone=0; };
struct ip_addr_t{uint32_t addr=0;ip6_addr_t v6;bool is6=false;};
static bool ip6_addr_cmp(const ip6_addr_t* a,const ip6_addr_t* b){return !memcmp(a->addr,b->addr,16)&&a->zone==b->zone;}
static bool ip6_addr_islinklocal(const ip6_addr_t* a){auto b=(const uint8_t*)a->addr;return b[0]==0xfe&&(b[1]&0xc0)==0x80;}
static bool ip6_addr_isuniquelocal(const ip6_addr_t* a){return (((const uint8_t*)a->addr)[0]&0xfe)==0xfc;}
static bool ip6_addr_isloopback(const ip6_addr_t* a){const uint8_t loop[16]={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1};return !memcmp(a->addr,loop,16);}
#define ip6_addr_set_zone(a,z) ((a)->zone=(z))
#define ip_addr_copy_from_ip6(d,s) do{(d).is6=true;(d).v6=(s);}while(0)

static void ip_addr_set_ip4_u32(ip_addr_t* d,uint32_t a){d->addr=a;}
struct udp_pcb{uint16_t local_port=1234;};
struct pbuf{std::vector<uint8_t> data;};
#define PBUF_TRANSPORT 0
#define PBUF_RAM 0
static std::vector<uint8_t> lastUdp;
static pbuf* pbuf_alloc(int,int n,int){auto p=new pbuf;p->data.resize(n);return p;}
static void pbuf_take(pbuf* p,const void* d,int n){memcpy(p->data.data(),d,n);}
static void pbuf_free(pbuf* p){delete p;}
static void udp_remove(udp_pcb* p){delete p;}
static int udp_sendto(udp_pcb*,pbuf* p,ip_addr_t*,uint16_t){lastUdp=p->data;return 0;}
struct FakeSock {std::deque<uint8_t> incoming;std::vector<uint8_t> outgoing;bool closed=false;bool eof=false;int maxRead=65537,maxWrite=65537;};
static std::map<int,FakeSock> fs;
static std::deque<int> accepts;
static int nextFd=10;
static bool acceptV6=false,acceptGlobal=false;
static int fake_socket(int,int,int){int f=nextFd++;fs[f]=FakeSock{};return f;}
static int fake_close(int f){fs[f].closed=true;return 0;}
static int fake_fcntl(int,int,...){return 0;}
static int fake_setsockopt(int,int,int,const void*,int){return 0;}
static int fake_getsockopt(int,int,int,void* p,int*){*(int*)p=0;return 0;}
static int fake_connect(int,const sockaddr*,int){errno=EINPROGRESS;return -1;}
static int fake_bind(int,const sockaddr*,int){return 0;}
static int fake_listen(int,int){return 0;}
static int fake_accept(int,sockaddr* a,int*){
 if(accepts.empty()){errno=EAGAIN;return -1;}int f=accepts.front();accepts.pop_front();
 if(acceptV6){auto* v=(sockaddr_in6*)a;v->sin6_family=AF_INET6;v->sin6_port=0x5555;v->sin6_scope_id=7;v->sin6_addr.u.Byte[0]=acceptGlobal?0x26:0xfe;v->sin6_addr.u.Byte[1]=acceptGlobal?0x06:0x80;v->sin6_addr.u.Byte[15]=0x42;}
 else {auto* v=(sockaddr_in*)a;v->sin_family=AF_INET;v->sin_addr.s_addr=0x0801a8c0;v->sin_port=0x5555;}return f;
}
static int fake_recv(int f,void* p,int len,int flags){auto& v=fs[f];if(v.incoming.empty()){if(v.eof)return 0;errno=EAGAIN;return -1;}int n=std::min({len,v.maxRead,(int)v.incoming.size()});for(int i=0;i<n;i++){((uint8_t*)p)[i]=v.incoming[(flags&MSG_PEEK)?i:0];if(!(flags&MSG_PEEK))v.incoming.pop_front();}return n;}
static int fake_send(int f,const void* p,int len,int){auto& v=fs[f];int n=std::min(len,v.maxWrite);v.outgoing.insert(v.outgoing.end(),(const uint8_t*)p,(const uint8_t*)p+n);return n;}
static int fake_select(int,fd_set*,fd_set*,fd_set*,timeval*){return 1;}
#define socket fake_socket
#define close fake_close
#define fcntl fake_fcntl
#define setsockopt fake_setsockopt
#define getsockopt fake_getsockopt
#define connect fake_connect
#define bind fake_bind
#define listen fake_listen
#define accept fake_accept
#define recv fake_recv
#define send fake_send
#define select fake_select
using socklen_t=int;
#define F_GETFL 3
#define F_SETFL 4
static uint16_t hostSwap16(uint16_t v) { return (uint16_t)((v << 8) | (v >> 8)); }
#define htons hostSwap16
#define ntohs hostSwap16
/* INSERT_ACTUAL_DNS */
/* INSERT_ACTUAL_TCP */

static struct udp_pcb* udpOpen(uint16_t port,void*){auto p=new udp_pcb;p->local_port=port;return p;}
static std::vector<uint8_t> query(const char* name,int type=1,uint16_t id=123){
 std::vector<uint8_t> q(12);wr16(q.data(),id);q[2]=1;wr16(q.data()+4,1);
 std::string n(name);size_t pos=0;while(pos<n.size()){auto dot=n.find('.',pos);if(dot==std::string::npos)dot=n.size();q.push_back(dot-pos);q.insert(q.end(),n.begin()+pos,n.begin()+dot);pos=dot+1;}q.push_back(0);q.push_back(type>>8);q.push_back(type);q.push_back(0);q.push_back(1);return q;
}
static std::vector<uint8_t> frame(const std::vector<uint8_t>& q){std::vector<uint8_t> x(q.size()+2);wr16(x.data(),q.size());memcpy(x.data()+2,q.data(),q.size());return x;}
static void feed(int fd,const std::vector<uint8_t>& x){fs[fd].incoming.insert(fs[fd].incoming.end(),x.begin(),x.end());}
static int client(const std::vector<uint8_t>& q={},int readMax=65537,int writeMax=65537){int f=fake_socket(0,0,0);fs[f].maxRead=readMax;fs[f].maxWrite=writeMax;if(!q.empty())feed(f,frame(q));accepts.push_back(f);return f;}
static TcpClient& slot(int fd){for(auto& c:tcpClients)if(c.fd==fd)return c;assert(false);return tcpClients[0];}
static void poll(int n=100){while(n--)tcpPoll();}
static std::vector<uint8_t> answer(const std::vector<uint8_t>& q,int size=0){
 std::vector<uint8_t> r(q.size()+16);uint8_t a[]={1,2,3,4};r.resize(synthAddress(q.data(),q.size(),1,r.data(),a,a));
 if(size){r.resize(size);wr16(r.data()+q.size()+2,16);wr16(r.data()+q.size()+10,size-q.size()-12);}
 return r;
}
static void upstream(int fd,const std::vector<uint8_t>& r,int readMax=65537){auto& c=slot(fd);assert(c.up>=0);fs[c.up].maxRead=readMax;feed(c.up,frame(r));}
static void reset(){for(auto& c:tcpClients)tcpClose(c);fs.clear();accepts.clear();nextFd=10;tcpListener=fake_socket(0,0,0);tcpListener6=fake_socket(0,0,0);acceptV6=false;acceptGlobal=false;nowMs+=20000;oom=false;pauseMode=false;memset(cache,0,CACHE_SLOTS*sizeof(CacheSlot));memset(pending,0,MAX_PENDING*sizeof(Pending));}
static void ok(const char* n){printf("PASS %s\n",n);}
int main(){dnsCacheInit();
 reset();auto q=query("blocked.test");int f=client(q,1,1);poll(200);auto r=fs[f].outgoing;assert(r.size()==q.size()+18);assert(rd16(r.data()+2)==123);assert(rd32(r.data()+r.size()-4)==0);ok("bytewise query prefix/body, partial writes, same block policy");
 reset();q=query("blocked.test",28);f=client(q);poll();r=fs[f].outgoing;assert(r.size()==q.size()+30);for(int i=r.size()-16;i<(int)r.size();i++)assert(!r[i]);ok("blocked AAAA");
 reset();q=query("allowed.test");f=client(q);poll();auto up=slot(f).up;assert(fs[up].outgoing==frame(q));upstream(f,answer(q),1);poll(500);r=fs[f].outgoing;assert(r==frame(answer(q)));ok("nonblocking TCP connect and fragmented upstream reply");
 reset();q=query("large.test",16);f=client(q);poll();auto big=answer(q,65535);upstream(f,big,43);poll(4000);assert(fs[f].outgoing==frame(big));assert(slot(f).large==nullptr);ok("65535-byte reply intact and buffer released");
 reset();q=query("blocked.test");f=client(q);feed(f,frame(query("blocked.test",28,124)));poll();r=fs[f].outgoing;int n=rd16(r.data())+2;assert(rd16(r.data()+2)==123&&rd16(r.data()+n+2)==124);assert(n+rd16(r.data()+n)+2==(int)r.size());ok("two pipelined messages and connection reuse");
 reset();int slow=client();q=query("allowed.test");f=client(q);int other=client(query("blocked.test"));poll();upstream(f,answer(q));poll();assert(!fs[other].outgoing.empty()&&!fs[f].outgoing.empty()&&fs[slow].outgoing.empty());ok("three clients, idle client does not stall others");
 reset();q=query("badup.test");f=client(q);poll();auto bad=answer(q);bad[0]^=1;upstream(f,bad);poll();assert(slot(f).tries==2);upstream(f,answer(q));poll();assert(fs[f].outgoing==frame(answer(q)));ok("mismatched upstream ID rejected, alternate server works");
 reset();q=query("timeout.test");f=client(q);poll();nowMs+=UP_TIMEOUT_MS+1;poll();assert(slot(f).tries==2);nowMs+=UP_TIMEOUT_MS+1;poll();r=fs[f].outgoing;assert((r[5]&15)==2);ok("upstream timeout and SERVFAIL, client stays usable");
 reset();q=query("memory.test",16);f=client(q);poll();oom=true;upstream(f,answer(q,3000));poll();r=fs[f].outgoing;assert((r[5]&15)==2);assert(slot(f).large==nullptr);ok("allocation failure yields SERVFAIL without leak");
 reset();q=query("rebind.test");f=client(q);poll();bad=answer(q);bad[bad.size()-4]=192;bad[bad.size()-3]=168;upstream(f,bad);poll();r=fs[f].outgoing;assert(rd16(r.data()+8)==0);ok("TCP rebinding policy shared with UDP");
 reset();f=client();poll();feed(f,{0});poll();nowMs+=TCP_FRAME_MS+1;poll();assert(fs[f].closed);ok("absolute partial-frame timeout");
 reset();f=client();poll();feed(f,{0,0});poll();assert(fs[f].closed);ok("invalid zero-length frame closed");
 reset();q=query("bad.test");q[12]=64;f=client(q);poll();r=fs[f].outgoing;assert((r[5]&15)==1);ok("invalid DNS label yields FORMERR");
 reset();q=query("blocked.test");q[2]=9;f=client(q);poll();r=fs[f].outgoing;assert((r[5]&15)==4);ok("unsupported opcode yields NOTIMP");
 reset();q=query("udp.test",16);Peer cli={0x0801a8c0,50000,0};handleClient(q.data(),q.size(),&cli);Pending* p=nullptr;for(int i=0;i<MAX_PENDING;i++)if(pending[i].used){p=pending+i;break;}assert(p);bad=answer(q,1200);wr16(bad.data(),p->upId);Peer from={p->srvAddr,53,0};handleUpstream(bad.data(),bad.size(),&from);assert((lastUdp[2]&2)&&rd16(lastUdp.data()+6)==0&&lastUdp.size()==q.size());ok("oversized UDP returns TC, never incomplete RRset as complete");
 reset();q=query("blocked.test");pauseMode=true;f=client(q);poll();bad=answer(q);upstream(f,bad);poll();r=fs[f].outgoing;assert(rd32(r.data()+2+q.size()+6)==PAUSE_TTL);ok("blocking pause and TTL cap preserved over TCP");
 reset();int pending1=client(),pending2=client(),pending3=client();poll(3);int queued=client(query("blocked.test"));poll(10);assert(!fs[pending1].closed&&!fs[pending2].closed&&!fs[pending3].closed);assert(accepts.size()==1);feed(pending1,frame(query("blocked.test")));poll(100);assert(!fs[pending1].outgoing.empty());ok("new connections awaiting first query are not evicted under pressure");
 reset();int old=client(query("blocked.test"));poll();int quiet1=client(),quiet2=client();poll(10);nowMs+=1100;feed(old,frame(query("blocked.test",28)));queued=client(query("blocked.test"));poll(100);assert(!fs[old].closed);assert(fs[old].outgoing.size()>query("blocked.test").size()+18);ok("queued next query is not evicted before recv under pressure");
 reset();old=client(query("blocked.test"));poll();quiet1=client();quiet2=client();poll(10);nowMs+=1100;queued=client(query("blocked.test"));poll(100);assert(fs[old].closed);assert(!fs[queued].outgoing.empty());ok("truly idle answered connection can be reclaimed");
 
 reset();acceptV6=true;q=query("blocked.test",28);f=client(q,1,1);poll(200);r=fs[f].outgoing;assert(r.size()==q.size()+30);assert(slot(f).peer.v6&&slot(f).peer.ip6.zone==7);for(int i=0;i<16;i++)assert(r[r.size()-16+i]==0);ok("IPv6 TCP fragmented AAAA and scope preserved");
 reset();acceptV6=true;q=query("allowed.test");f=client(q);poll();assert(slot(f).up>=0);upstream(f,answer(q));poll();r=fs[f].outgoing;assert(r.size()==q.size()+18);ok("IPv6 client forwarded via IPv4 upstream");
 reset();acceptV6=true;acceptGlobal=true;f=client(query("blocked.test"));poll();assert(fs[f].closed);ok("global IPv6 TCP client rejected");
 reset();Peer x={},y={};x.v6=y.v6=true;x.ip6.addr[0]=y.ip6.addr[0]=0x80fe;x.ip6.zone=1;y.ip6.zone=2;assert(!samePeerAddress(x,y));y.ip6.zone=1;assert(samePeerAddress(x,y));y.ip6.addr[3]=3;assert(!samePeerAddress(x,y));y.v6=false;assert(!samePeerAddress(x,y));ok("IPv6 UDP identity includes address family and zone");
 reset();x={};x.v6=true;((uint8_t*)x.ip6.addr)[0]=0xfe;((uint8_t*)x.ip6.addr)[1]=0x80;assert(localClient6(&x.ip6));((uint8_t*)x.ip6.addr)[0]=0xfd;assert(localClient6(&x.ip6));((uint8_t*)x.ip6.addr)[0]=0x26;assert(!localClient6(&x.ip6));ok("IPv6 LAN scope policy");
 
 for(bool v6:{false,true}) for(bool tcp:{false,true}) {
  for(const char* name:{"_dns.resolver.arpa","resolver.arpa","X._DNS.RESOLVER.ARPA","_DNS.RESOLVER.ARPA."}) for(int type:{1,28,16,64,65}) {
   reset();acceptV6=v6;auto request=query(name,type);uint32_t count=statForwarded;
   std::vector<uint8_t> response;
   if(tcp){int c=client(request,1,1);poll(250);auto framed=fs[c].outgoing;assert(framed.size()==request.size()+2);response.assign(framed.begin()+2,framed.end());}
   else{Peer peer={};peer.ip=0x0801a8c0;peer.port=53000;peer.v6=v6;lastUdp.clear();handleClient(request.data(),request.size(),&peer);response=lastUdp;}
   assert(response.size()==request.size() && (response[2]&0x80) && !(response[3]&15));
   assert(rd16(response.data()+6)==0 && rd16(response.data()+8)==0 && rd16(response.data()+10)==0);
   assert(rd16(response.data())==rd16(request.data()) && !memcmp(response.data()+12,request.data()+12,request.size()-12));
   assert(statForwarded==count);for(int i=0;i<MAX_PENDING;i++)assert(!pending[i].used);
  }
  ok(v6?(tcp?"IPv6 TCP DDR local, type/case/root-dot coverage":"IPv6 UDP DDR local, type/case/root-dot coverage"):(tcp?"IPv4 TCP DDR local, type/case/root-dot coverage":"IPv4 UDP DDR local, type/case/root-dot coverage"));
 }
 for(const char* name:{"notresolver.arpa","foo.notresolver.arpa","resolver.arpa.example.test","resolverXarpa","_dns.resolver.arpa.example"}) {
  reset();auto request=query(name);int c=client(request);poll();assert(slot(c).up>=0);assert(fs[slot(c).up].outgoing==frame(request));upstream(c,answer(request));poll();assert(fs[c].outgoing==frame(answer(request)));
 }
 ok("DDR label boundary does not capture ordinary domains");
 for(int type:{64,65}){reset();auto request=query("allowed.test",type);int c=client(request);poll();assert(slot(c).up>=0);assert(fs[slot(c).up].outgoing==frame(request));}
 ok("Ordinary SVCB and HTTPS questions still forwarded unchanged");
 reset();q=query("_dns.resolver.arpa",64);{
  auto target=query("one.one.one.one");std::vector<uint8_t> old(q.size()+14+target.size()-16);
  int off=replyHeader(q.data(),q.size(),old.data(),0,1);old[off++]=0xc0;old[off++]=0x0c;wr16(old.data()+off,64);off+=2;wr16(old.data()+off,1);off+=2;wr32(old.data()+off,300);off+=4;wr16(old.data()+off,2+target.size()-16);off+=2;wr16(old.data()+off,0);off+=2;memcpy(old.data()+off,target.data()+12,target.size()-16);off+=target.size()-16;assert(off==(int)old.size());
  cachePut(keyHash(q.data(),q.size(),0),old.data(),old.size(),q.size());uint8_t cached[512];assert(cacheGet(keyHash(q.data(),q.size(),0),q.data(),q.size(),cached)>0);
  Peer peer={0x0801a8c0,53000,0};lastUdp.clear();handleClient(q.data(),q.size(),&peer);assert(lastUdp.size()==q.size()&&rd16(lastUdp.data()+6)==0);
 }
 ok("Cached upstream DDR advertisement is never returned");
 reset();pauseMode=true;q=query("_dns.resolver.arpa",64);f=client(q);poll();assert(slot(f).up<0);r=fs[f].outgoing;assert(r.size()==q.size()+2&&rd16(r.data()+8)==0);
 ok("DDR remains local while ad blocking is paused");
 printf("ALL 32 HOST SIMULATION CHECKS PASSED\n");
return 0;
}
