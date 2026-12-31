"""Compile and execute the actual updater policy/stream/install functions with host mocks.

Pass --compiler path/to/zig.exe to use Zig's C++ compiler, or use a regular C++17 compiler.
cJSON 1.7.19 sources are fetched from the official repository into an ignored cache.
The mocks test control flow; hardware OTA and TLS are tested separately on the board.
"""
from pathlib import Path
import argparse,subprocess,urllib.request

root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',default='c++');args=parser.parse_args()
build=root/'build/updater_tests';build.mkdir(parents=True,exist_ok=True)
for name in ['cJSON.c','cJSON.h','LICENSE']:
    p=build/name
    if not p.exists():p.write_bytes(urllib.request.urlopen('https://raw.githubusercontent.com/DaveGamble/cJSON/v1.7.19/'+name).read())
actual=(root/'firmware/ESP32_AdBlocker/firmwareUpdate.cpp').read_text(encoding='utf-8')
pieces=[actual[actual.index('constexpr char ROOT'):actual.index('SemaphoreHandle_t')],
        actual[actual.index('struct Release {'):actual.index('char phase[')],
        actual[actual.index('bool allowedRedirect('):actual.index('// Every hop')],
        actual[actual.index('const char* textItem'):actual.index('class OtaSink')],
        actual[actual.index('class OtaSink'):actual.index('void worker(')]]
prefix=r'''
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include <cstring>
#include <cstdint>
#include "cJSON.h"
#include "releaseVersion.h"
#define APP_VER "5.2.0-rc.1"
#define U_FLASH 0
struct String {
 std::string v; String(){} String(const char* x):v(x?x:""){} String(std::string x):v(x){}
 bool startsWith(const char* x)const{return v.rfind(x,0)==0;}
 int indexOf(char c,int n=0)const{auto p=v.find(c,n);return p==std::string::npos?-1:(int)p;}
 String substring(int a)const{return v.substr(a);} String substring(int a,int b)const{return v.substr(a,b-a);}
 const char* c_str()const{return v.c_str();} size_t length()const{return v.size();}
 friend bool operator==(const String&a,const char*b){return a.v==b;}
 friend String operator+(const String&a,const char*b){return a.v+b;}
};
size_t strlcpy(char* d,const char* s,size_t n){if(n){std::strncpy(d,s,n);d[n-1]=0;}return std::strlen(s);}
struct Stream{virtual size_t write(uint8_t)=0;virtual size_t write(const uint8_t*,size_t)=0;virtual int available()=0;virtual int read()=0;virtual int peek()=0;virtual void flush()=0;virtual ~Stream()=default;};
struct Guard{}; unsigned progressPc=0; std::string lastPhase; bool lockHeld=false, backupOk=true, httpOk=true;
void state(const char* p,const char*,unsigned=0){lastPhase=p;}
bool firmwareOtaAcquire(){if(lockHeld)return false;lockHeld=true;return true;}void firmwareOtaRelease(){lockHeld=false;}
bool backupSettings(){return backupOk;}void delay(int){}
struct FakeESP{const char* model="ESP32-S3";size_t flash=16777216,psram=8388608;const char* getChipModel(){return model;}size_t getFlashChipSize(){return flash;}size_t getPsramSize(){return psram;}} ESP;
struct esp_partition_t{size_t size=0x330000;} part;
const esp_partition_t* esp_ota_get_next_update_partition(void*){return &part;}
struct FakeUpdate{
 bool running=false, activated=false, digestValid=true, beginOk=true, shaOk=true, shortWrite=false;int endCalls=0,abortCalls=0;
 bool begin(size_t,int){running=beginOk;return beginOk;}bool setSHA256(const char*){return shaOk;}
 size_t write(uint8_t*,size_t n){return shortWrite?n-1:n;}
 bool end(){++endCalls;running=false;activated=digestValid;return activated;}
 bool isRunning(){return running;}void abort(){++abortCalls;running=false;}
} Update;
struct NetworkClientSecure{void stop(){}};
struct HTTPClient{int length=16;int getSize(){return length;}int writeToStream(Stream* s){uint8_t b[16]={0xe9};return s->write(b,sizeof(b));}void end(){}};
bool openHttps(HTTPClient&,NetworkClientSecure&,const char*){return httpOk;}
'''
tests=r'''
void reset(){Update=FakeUpdate{};ESP=FakeESP{};part=esp_partition_t{};lockHeld=false;backupOk=httpOk=true;lastPhase.clear();}
int main(){
 int checks=0;
 for(const char* v:{"5.2.0","6.0.0","5.2.0-rc.2"}){assert(ReleaseVersion::newer(v,APP_VER));++checks;}
 for(const char* v:{"5.2.0-rc.1","5.1.9","4.99.99","garbage","5.2","5.02.0","5.2.0-rc.01","5.2.0/evil","65536.0.0","-1.0.0"}){assert(!ReleaseVersion::newer(v,APP_VER));++checks;}
 assert(!ReleaseVersion::newer("5.2.0-rc.9","5.2.0"));assert(!ReleaseVersion::newer("5.2.0","5.2.0"));checks+=2;
 for(const char* u:{"https://github.com/x","https://release-assets.githubusercontent.com/a?b=c","https://objects.githubusercontent.com/x"}){assert(allowedRedirect(u));++checks;}
 for(const char* u:{"http://github.com/x","https://github.com.evil/x","https://github.com@evil/x","https://evil/github.com","https://github.com:443/x","https://github.com\\@evil/x","//github.com/x"}){assert(!allowedRedirect(u));++checks;}
 const char* valid=R"({"schema":1,"project":"ESP32-AdBlocker-Ready","chip":"esp32s3","board":"ESP32-S3-N16R8","flash_bytes":16777216,"version":"5.2.0","notes":"Safe plain text","ota":{"name":"ESP32_AdBlocker_S3_N16R8_OTA.bin","size":16,"sha256":"0000000000000000000000000000000000000000000000000000000000000000","url":"https://github.com/gabriele-gaudissard/ESP32-AdBlocker-Ready/releases/download/v5.2.0/ESP32_AdBlocker_S3_N16R8_OTA.bin"}})";
 Release r;assert(parseManifest(valid,r));assert(r.size==16);++checks;
 for(const char* key:{"schema","project","chip","board","flash_bytes","version","ota"}){
  auto* j=cJSON_Parse(valid);cJSON_DeleteItemFromObjectCaseSensitive(j,key);char* s=cJSON_PrintUnformatted(j);Release x;assert(!parseManifest(s,x));cJSON_free(s);cJSON_Delete(j);++checks;
 }
 for(const char* key:{"name","size","sha256","url"}){
  auto* j=cJSON_Parse(valid);cJSON_DeleteItemFromObjectCaseSensitive(cJSON_GetObjectItem(j,"ota"),key);char* s=cJSON_PrintUnformatted(j);Release x;assert(!parseManifest(s,x));cJSON_free(s);cJSON_Delete(j);++checks;
 }
 for(double size:{-1.,0.,16.5,3342336.,16777216.}){
  auto* j=cJSON_Parse(valid);cJSON_SetNumberValue(cJSON_GetObjectItem(cJSON_GetObjectItem(j,"ota"),"size"),size);char* s=cJSON_PrintUnformatted(j);Release x;assert(!parseManifest(s,x));cJSON_free(s);cJSON_Delete(j);++checks;
 }
 for(auto pair:std::vector<std::pair<std::string,std::string>>{{"esp32s3","esp32"},{"N16R8","N8R8"},{"download/v5.2.0/","download/v5.1.0/"},{"https://github.com/","http://github.com/"},{"_OTA.bin","_FACTORY_USB.bin"},{"\"version\":\"5.2.0\"","\"version\":\"5.2.0-rc.2\""}}){
  std::string s=valid;size_t p=s.find(pair.first);assert(p!=s.npos);s.replace(p,pair.first.size(),pair.second);Release x;assert(!parseManifest(s,x));++checks;
 }
 for(const char* bad:{"", "{", "[]", "null", "{\"ota\":null}"}){Release x;assert(!parseManifest(bad,x));++checks;}
 reset();assert(install(r));assert(Update.activated&&Update.endCalls==1&&lockHeld);++checks;
 reset();Update.digestValid=false;assert(!install(r));assert(!Update.activated&&!lockHeld&&lastPhase=="error");++checks;
 reset();Update.shortWrite=true;assert(!install(r));assert(!Update.activated&&Update.endCalls==0&&Update.abortCalls>0&&!lockHeld);++checks;
 reset();httpOk=false;assert(!install(r));assert(!Update.activated&&Update.endCalls==0&&!lockHeld);++checks;
 reset();backupOk=false;assert(!install(r));assert(!Update.running&&Update.endCalls==0&&!lockHeld);++checks;
 reset();ESP.model="ESP32";assert(!install(r));assert(!Update.activated&&Update.endCalls==0&&!lockHeld);++checks;
 reset();ESP.flash=8388608;assert(!install(r));assert(!Update.activated&&!lockHeld);++checks;
 reset();ESP.psram=2097152;assert(!install(r));assert(!Update.activated&&!lockHeld);++checks;
 reset();part.size=8;assert(!install(r));assert(!Update.activated&&!lockHeld);++checks;
 reset();Update.beginOk=false;assert(!install(r));assert(!Update.activated&&!lockHeld);++checks;
 reset();Update.shaOk=false;assert(!install(r));assert(!Update.activated&&!lockHeld&&Update.abortCalls);++checks;
 reset();lockHeld=true;assert(!install(r));assert(!Update.activated&&lockHeld);++checks;
 reset();strlcpy(r.version,"5.1.0",sizeof(r.version));assert(!install(r));assert(!Update.activated&&!lockHeld);++checks;
 std::printf("PASS: %d updater policy, manifest and OTA control-flow checks\n",checks);
}
'''
code=prefix+'\n'.join(pieces)+tests
(build/'updater_host.cpp').write_text(code,encoding='utf-8')
exe=build/('updater_host.exe' if __import__('os').name=='nt' else 'updater_host')
command=[args.compiler]+(['c++'] if Path(args.compiler).stem=='zig' else [])
subprocess.run(command+['-x','c++','-std=c++17','-O1','-I'+str(build),'-I'+str(root/'firmware/ESP32_AdBlocker'),str(build/'updater_host.cpp'),str(build/'cJSON.c'),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
