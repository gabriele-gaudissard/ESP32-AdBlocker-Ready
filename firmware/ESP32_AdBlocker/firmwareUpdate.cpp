/* SPDX-License-Identifier: AGPL-3.0-or-later
 * GitHub release OTA additions to s60sc/ESP32_AdBlocker.
 */
#include "appGlobals.h"
#include "telegramConfig.h"
#include "firmwareUpdate.h"
#include "releaseVersion.h"
#include <Preferences.h>
#include <cJSON.h>
#include <esp_ota_ops.h>

namespace {
constexpr char ROOT[] = "https://github.com/gabriele-gaudissard/ESP32-AdBlocker-Ready/releases/";
constexpr char MANIFEST[] = "https://github.com/gabriele-gaudissard/ESP32-AdBlocker-Ready/releases/latest/download/firmware-manifest.json";
constexpr char ASSET[] = "ESP32_AdBlocker_S3_N16R8_OTA.bin";
SemaphoreHandle_t stateMutex;
std::atomic<bool> jobBusy{false}, otaBusy{false};
struct Release { char version[41] = {}, url[240] = {}, sha[65] = {}, notes[512] = {}; size_t size = 0; } release;
char phase[24] = "idle", message[200] = "Automatic update checks are enabled.";
char skipped[41] = {};
unsigned progressPc = 0;
uint32_t nextCheck = 45000;
bool ready = false, forceShow = false;
struct Guard { Guard(){xSemaphoreTake(stateMutex, portMAX_DELAY);} ~Guard(){xSemaphoreGive(stateMutex);} };
void state(const char* p, const char* m, unsigned pc = 0) {
  Guard lock; strlcpy(phase,p,sizeof(phase)); strlcpy(message,m,sizeof(message)); progressPc=pc;
}
bool copyFile(const char* from, const char* to) {
  File src=STORAGE.open(from,FILE_READ); if (!src) return false;
  String temporary=String(to)+".tmp";
  File dst=STORAGE.open(temporary,FILE_WRITE); if (!dst) return false;
  uint8_t buffer[512]; size_t total=0, expected=src.size(); bool ok=true;
  while (src.available()) { size_t n=src.read(buffer,sizeof(buffer)); if (!n || dst.write(buffer,n)!=n) {ok=false;break;} total+=n; }
  dst.flush(); dst.close(); src.close();
  if (!ok || total!=expected) { STORAGE.remove(temporary); return false; }
  STORAGE.remove(to); return STORAGE.rename(temporary,to);
}
bool backupSettings() {
  STORAGE.mkdir("/ota-backup");
  if (!copyFile(CONFIG_FILE_PATH,"/ota-backup/configs.txt")) return false;
  bool custom=STORAGE.exists(CUSTOM_FILE_PATH);
  if (custom && !copyFile(CUSTOM_FILE_PATH,"/ota-backup/custom.txt")) return false;
  Preferences p;
  if (!p.begin("fw-update",false)) return false;
  bool ok=p.putBool("custom",custom)>0 && p.putBool("pending",true)>0; p.end(); return ok;
}
bool allowedRedirect(const String& url) {
  if (!url.startsWith("https://")) return false;
  int end=url.indexOf('/',8); String host=end<0?url.substring(8):url.substring(8,end);
  return host=="github.com" || host=="release-assets.githubusercontent.com" || host=="objects.githubusercontent.com" || host=="github-releases.githubusercontent.com";
}
// Every hop uses certificate and hostname verification. Redirects cannot downgrade to HTTP.
bool openHttps(HTTPClient& http, NetworkClientSecure& client, String url) {
  for (int hop=0; hop<6; ++hop) {
    if (!allowedRedirect(url)) return false;
    client.useBuiltinCACertBundle(); client.setHandshakeTimeout(20);
    http.setConnectTimeout(15000); http.setTimeout(20000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    http.useHTTP10(true);
    const char* headers[]={"Location"}; http.collectHeaders(headers,1);
    if (!http.begin(client,url)) return false;
    http.addHeader("User-Agent","ESP32-AdBlocker-Ready/" APP_VER);
    http.addHeader("Accept-Encoding","identity");
    int code=http.GET();
    if (code==200) return true;
    if (code!=301 && code!=302 && code!=303 && code!=307 && code!=308) { http.end(); return false; }
    url=http.header("Location"); http.end(); client.stop();
  }
  return false;
}
class BoundedText: public Stream {
 public:
  String text; bool ok=true;
  size_t write(uint8_t b) override { return write(&b,1); }
  size_t write(const uint8_t* b,size_t n) override {
    if (!ok || text.length()+n>8192) {ok=false;return 0;}
    if (!text.concat((const char*)b,n)) {ok=false;return 0;} return n;
  }
  int available() override{return 0;} int read() override{return -1;} int peek() override{return -1;} void flush() override{}
};
const char* textItem(cJSON* obj,const char* key) { cJSON* v=cJSON_GetObjectItemCaseSensitive(obj,key);return cJSON_IsString(v)?v->valuestring:""; }
bool parseManifest(const String& input,Release& out) {
  cJSON* root=cJSON_ParseWithLength(input.c_str(),input.length()+1); if (!root) return false;
  cJSON* ota=cJSON_GetObjectItemCaseSensitive(root,"ota");
  cJSON* size=cJSON_GetObjectItemCaseSensitive(ota,"size");
  cJSON* schema=cJSON_GetObjectItemCaseSensitive(root,"schema");
  cJSON* flash=cJSON_GetObjectItemCaseSensitive(root,"flash_bytes");
  const char* version=textItem(root,"version"); ReleaseVersion::Version parsed;
  bool ok=cJSON_IsNumber(schema) && schema->valuedouble==1 && !strcmp(textItem(root,"project"),"ESP32-AdBlocker-Ready")
    && !strcmp(textItem(root,"chip"),"esp32s3") && !strcmp(textItem(root,"board"),"ESP32-S3-N16R8")
    && cJSON_IsNumber(flash) && flash->valuedouble==16777216
    && ReleaseVersion::parse(version,parsed) && parsed.stable
    && !strcmp(textItem(ota,"name"),ASSET) && cJSON_IsNumber(size)
    && size->valuedouble>0 && size->valuedouble<0x330000 && size->valuedouble==(size_t)size->valuedouble;
  String expected=String(ROOT)+"download/v"+version+"/"+ASSET;
  const char* sha=textItem(ota,"sha256");
  ok=ok && expected==textItem(ota,"url") && strlen(sha)==64;
  for (size_t i=0;ok && i<64;++i) ok=(sha[i]>='0'&&sha[i]<='9')||(sha[i]>='a'&&sha[i]<='f');
  if (ok) {
    strlcpy(out.version,version,sizeof(out.version)); strlcpy(out.url,expected.c_str(),sizeof(out.url));
    strlcpy(out.sha,sha,sizeof(out.sha));strlcpy(out.notes,textItem(root,"notes"),sizeof(out.notes));out.size=(size_t)size->valuedouble;
  }
  cJSON_Delete(root); return ok;
}
class OtaSink: public Stream {
 public:
  size_t count=0, expected; bool ok=true;
  explicit OtaSink(size_t n):expected(n) {}
  size_t write(uint8_t b) override{return write(&b,1);}
  size_t write(const uint8_t* b,size_t n) override {
    if (!ok || count+n>expected || Update.write((uint8_t*)b,n)!=n) {ok=false;return 0;}
    count+=n;
    {Guard lock; progressPc=(unsigned)(count*100/expected);}
    delay(1);return n;
  }
  int available() override{return 0;} int read() override{return -1;} int peek() override{return -1;} void flush() override{}
};
bool install(const Release& r) {
  if (!ReleaseVersion::newer(r.version,APP_VER) || !firmwareOtaAcquire()) {state("error","An OTA operation is already running, or this release is not newer.");return false;}
  bool ok=false;
  const esp_partition_t* partition=esp_ota_get_next_update_partition(nullptr);
  if (strcmp(ESP.getChipModel(),"ESP32-S3") || ESP.getFlashChipSize()!=16777216 || ESP.getPsramSize()<8*1024*1024 || !partition || r.size>partition->size) {
    state("error","This release requires ESP32-S3 N16R8 and a compatible OTA partition.");
  } else if (!backupSettings()) state("error","Could not back up settings. Nothing was installed.");
  else {
    NetworkClientSecure client; HTTPClient http;
    state("downloading","Downloading verified GitHub release. Keep power connected.");
    if (!openHttps(http,client,r.url)) state("error","GitHub download failed. Existing firmware is unchanged.");
    else if (http.getSize()>=0 && (size_t)http.getSize()!=r.size) state("error","Release size does not match the manifest.");
    else if (!Update.begin(r.size,U_FLASH) || !Update.setSHA256(r.sha)) state("error","Could not initialise the inactive OTA partition and SHA-256 verification.");
    else {
      OtaSink sink(r.size); int result=http.writeToStream(&sink);
      if (result<0 || !sink.ok || sink.count!=r.size) {
        Update.abort(); state("error","Download incomplete or SHA-256 mismatch. Existing firmware is unchanged.");
      } else {
        state("verifying","Committing verified firmware.",100);
        ok=Update.end();
        state(ok?"rebooting":"error",ok?"Update installed. Restarting; settings are retained.":"SHA-256 or firmware validation failed. Existing firmware is unchanged.",ok?100:0);
      }
    }
    http.end();client.stop();
  }
  if (!ok) {if (Update.isRunning()) Update.abort();firmwareOtaRelease();}
  return ok;
}
void worker(void* arg) {
  if (arg) {
    Release selected;{Guard lock;selected=release;}
    if (install(selected)) {delay(1800);ESP.restart();}
  } else {
    state("checking","Checking GitHub for a newer stable release.");
    NetworkClientSecure client;HTTPClient http; BoundedText body;Release found;
    bool ok=openHttps(http,client,MANIFEST);
    if (ok) {int n=http.writeToStream(&body);ok=n>0 && body.ok && parseManifest(body.text,found);}
    http.end();client.stop();
    if (!ok) state("error","Could not verify the GitHub release manifest. Check Wi-Fi and device time; existing firmware is unchanged.");
    else {
      bool newer=ReleaseVersion::newer(found.version,APP_VER);
      {Guard lock;release=found;}
      state(newer?"available":"current",newer?"A newer firmware release is available.":"You are running the latest stable firmware.");
    }
    {Guard lock;nextCheck=millis()+(ok?6UL*3600*1000:15UL*60*1000);}
  }
  jobBusy=false;vTaskDelete(nullptr);
}
bool launch(bool installJob) {
  bool idle=false;if (!jobBusy.compare_exchange_strong(idle,true)) return false;
  if (xTaskCreatePinnedToCore(worker,"GitHubOTA",12288,installJob?(void*)1:nullptr,1,nullptr,0)!=pdPASS) {
    jobBusy=false;state("error","Not enough memory to start update task.");return false;
  }
  return true;
}
}
bool firmwareOtaAcquire() {bool idle=false;return otaBusy.compare_exchange_strong(idle,true);}
void firmwareOtaRelease(){otaBusy=false;}
void firmwareUpdateInit() {
  stateMutex=xSemaphoreCreateMutex(); if (!stateMutex) return;
  Preferences p;if (p.begin("fw-update",false)) {
    p.getString("skip",skipped,sizeof(skipped));
    if (p.getBool("pending",false)) {
      bool ok=true;
      if (!STORAGE.exists(CONFIG_FILE_PATH)) ok=copyFile("/ota-backup/configs.txt",CONFIG_FILE_PATH);
      if (p.getBool("custom",false) && !STORAGE.exists(CUSTOM_FILE_PATH)) ok=copyFile("/ota-backup/custom.txt",CUSTOM_FILE_PATH)&&ok;
      if (ok) p.remove("pending"); else LOG_WRN("OTA settings recovery incomplete; backup retained");
    }
    p.end();
  }
  ready=true;
}
void firmwareUpdateTick(bool timeSynced,bool listBusy) {
#if TELEGRAM_CUSTOM_CONFIG
  return; // A credentialed per-owner build must use personal OTA updates.
#endif
  if (!ready || !timeSynced || listBusy || !netIsConnected() || jobBusy || otaBusy) return;
  bool due;{Guard lock;due=(int32_t)(millis()-nextCheck)>=0;}
  if (due) launch(false);
}
bool firmwareUpdateControl(httpd_req_t* req,const char* command) {
  if (strncmp(command,"fw",2)) return false;
  if (!ready) {httpd_resp_set_status(req,"503 Service Unavailable");httpd_resp_sendstr(req,"Updater is unavailable");return true;}
#if TELEGRAM_CUSTOM_CONFIG
  if(!strcmp(command,"fwCheck") || !strcmp(command,"fwInstall")) {
    httpd_resp_set_status(req,"409 Conflict");httpd_resp_sendstr(req,"Personal Telegram build: use personal OTA updates.");return true;
  }
#endif
  bool ok=true;
  if (!strcmp(command,"fwCheck")) {{Guard lock;forceShow=true;}ok=netIsConnected() && launch(false);}
  else if (!strcmp(command,"fwSkip")) {
    char version[41];{Guard lock;strlcpy(version,release.version,sizeof(version));}
    Preferences p;ok=version[0] && p.begin("fw-update",false);
    if (ok) {ok=p.putString("skip",version)>0;p.end();}
    if (ok) {Guard lock;strlcpy(skipped,version,sizeof(skipped));forceShow=false;}
  } else if (!strcmp(command,"fwInstall")) {
    bool available;{Guard lock;available=ReleaseVersion::newer(release.version,APP_VER);}
    ok=available && netIsConnected() && launch(true);
  } else if (strcmp(command,"fwStatus")) return false;
  if (!ok) httpd_resp_set_status(req,"409 Conflict");
  cJSON* root=cJSON_CreateObject();
  {Guard lock;
    String dns6=netMode==0?WiFi.STA.linkLocalIPv6().toString():ETH.linkLocalIPv6().toString();
    cJSON_AddStringToObject(root,"ipv6_dns",dns6.c_str());
    cJSON_AddStringToObject(root,"current",APP_VER);cJSON_AddStringToObject(root,"latest",release.version);
    cJSON_AddStringToObject(root,"phase",phase);cJSON_AddStringToObject(root,"message",message);
    cJSON_AddStringToObject(root,"notes",release.notes);cJSON_AddNumberToObject(root,"progress",progressPc);
    cJSON_AddBoolToObject(root,"available",ReleaseVersion::newer(release.version,APP_VER));
    cJSON_AddBoolToObject(root,"skipped",release.version[0] && !forceShow && !strcmp(skipped,release.version));
    cJSON_AddBoolToObject(root,"busy",jobBusy.load());
  }
  char* json=cJSON_PrintUnformatted(root);
  httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");
  httpd_resp_sendstr(req,json?json:"{}");cJSON_free(json);cJSON_Delete(root);return true;
}
