// Personal Telegram controls for ESP32_AdBlocker. AGPL-3.0-or-later.
#include "appGlobals.h"
#include "personalBot.h"
#include "botPolicy.h"
#include "timeZonePolicy.h"
#include "telegramConfig.h"
#include <Preferences.h>
#include <cJSON.h>
#include <cmath>

namespace {
portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
SemaphoreHandle_t controlMutex=nullptr;
PersonalCounters counters;
struct SavedPause { uint32_t schema=1,mode=0; int64_t until=0; } pauseState;
char errors[10][176]={};unsigned errorHead=0,errorCount=0;
std::atomic<uint32_t> revision{1};
std::atomic<bool> botStarted{false},wifiRecovered{false};
std::atomic<int> apiCode{0};std::atomic<uint32_t> apiSuccess{0};
uint32_t disconnectedAt=0,lastOutageSeconds=0;int lastWifiReason=0;
constexpr size_t USER_COUNT=sizeof(PERSONAL_TELEGRAM_USERS)/sizeof(PERSONAL_TELEGRAM_USERS[0]);
struct ChatState { int64_t id=0,panel=0; uint32_t waitingUntil=0,lastTouch=0; bool accessible=true; String lastPanel; } chats[USER_COUNT];
TaskHandle_t botTask=nullptr;
const char* jsonText(cJSON* o,const char* k){cJSON* v=cJSON_GetObjectItemCaseSensitive(o,k);return cJSON_IsString(v)?v->valuestring:"";}
int64_t jsonInt(cJSON* o,const char* k){cJSON* v=cJSON_GetObjectItemCaseSensitive(o,k);return cJSON_IsNumber(v)&&std::isfinite(v->valuedouble)&&fabs(v->valuedouble)<9e15&&floor(v->valuedouble)==v->valuedouble?(int64_t)v->valuedouble:INT64_MIN;}
void savePause(const SavedPause& p){Preferences prefs;if(prefs.begin("personal-tg",false)){prefs.putBytes("pause",&p,sizeof(p));prefs.end();}}
void setPause(uint32_t mode,int64_t until) {
  if(!controlMutex)return;
  xSemaphoreTake(controlMutex,portMAX_DELAY);
  SavedPause value;value.mode=mode;value.until=until;
  // Persist before exposing the new state. DNS never waits on the NVS mutex.
  savePause(value);portENTER_CRITICAL(&mux);pauseState=value;portEXIT_CRITICAL(&mux);
  xSemaphoreGive(controlMutex);revision.fetch_add(1);
  updateConfigVect("pauseLeft",personalPauseText().c_str());
}
bool pauseUntil(int64_t epoch) {
  int64_t now=getEpoch();if(now<1600000000 || epoch<=now || epoch>now+26*3600)return false;
  setPause(2,epoch);return true;
}
String uptimeText(){uint64_t s=esp_timer_get_time()/1000000ULL;char text[64];snprintf(text,sizeof(text),"%llu g %02llu:%02llu:%02llu",s/86400,(s/3600)%24,(s/60)%60,s%60);return String(text);}
String domainText() {
  PersonalFilterView v;personalFilterView(v);
  char recent[720];personalRecentDomains(recent,sizeof(recent));
  String text="Domini nel filtro: "+String(v.domains)+"\nUltimi domini effettivamente bloccati dall'avvio:\n";
  text+=recent[0]?recent:"Nessun dominio bloccato dall'avvio.";return text;
}
String statsText() {
  PersonalCounters c=personalCounters();char text[300];
  snprintf(text,sizeof(text),"Richieste DNS dall'avvio\nTotale: %llu\nPassate (non bloccate dal filtro): %llu\nBloccate: %llu\nAltre / non valide: %llu\n\nConteggio per richiesta, incluse cache, A/AAAA e UDP/TCP; non visite uniche.",c.total,c.allowed,c.blocked,c.other);return String(text);
}
class ResponseBuffer:public Stream {
 public:
  char* data=nullptr;size_t count=0;bool ok=true;
  ResponseBuffer(){data=(char*)ps_malloc(24577);if(!data)data=(char*)malloc(24577);ok=data!=nullptr;if(data)data[0]=0;}
  ~ResponseBuffer(){free(data);}
  size_t write(uint8_t b)override{return write(&b,1);}
  size_t write(const uint8_t* b,size_t n)override{if(!ok||count+n>24576){ok=false;return 0;}memcpy(data+count,b,n);count+=n;data[count]=0;return n;}
  int available()override{return 0;}int read()override{return -1;}int peek()override{return -1;}void flush()override{}
};
class TelegramApi {
 NetworkClientSecure client;HTTPClient http;
 int lastReported=0;
 public:
 uint32_t retryDelay=3;
 cJSON* call(const char* method,cJSON* payload) {
   if(!netIsConnected() || getEpoch()<1600000000)return nullptr;
   char* encoded=cJSON_PrintUnformatted(payload);if(!encoded)return nullptr;
   client.useBuiltinCACertBundle();client.setHandshakeTimeout(15);
   http.setReuse(true);http.setConnectTimeout(10000);http.setTimeout(18000);
   http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
   String url=String("https://api.telegram.org/bot")+PERSONAL_TELEGRAM_TOKEN+"/"+method;
   if(!http.begin(client,url)){cJSON_free(encoded);return nullptr;}
   http.addHeader("Content-Type","application/json");http.addHeader("Accept-Encoding","identity");
   int code=http.POST((uint8_t*)encoded,strlen(encoded));cJSON_free(encoded);apiCode=code;
   ResponseBuffer body;int read=code>0?http.writeToStream(&body):-1;
   cJSON* result=read>=0&&body.ok?cJSON_ParseWithLength(body.data,body.count+1):nullptr;
   http.end();
   if(result && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(result,"ok"))) {
     apiSuccess=(int64_t)getEpoch();retryDelay=3;lastReported=0;return result;
   }
   if(result && code==429) {
     int64_t wait=jsonInt(cJSON_GetObjectItemCaseSensitive(result,"parameters"),"retry_after");
     retryDelay=wait>0&&wait<300?(uint32_t)wait:30;
   }
   if(code!=200 && code!=400 && code!=403 && code!=lastReported){LOG_WRN("Telegram API communication failed (%d)",code);lastReported=code;}
   // Telegram's harmless "message not modified" response is handled by the caller.
   return result;
 }
 bool ok(cJSON* result){return result&&cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(result,"ok"));}
};
cJSON* mainKeyboard(){return cJSON_Parse(R"({"inline_keyboard":[[{"text":"⏸ Pausa","callback_data":"pause"},{"text":"⏰ Pausa fino alle…","callback_data":"until"}],[{"text":"▶️ Riprendi","callback_data":"resume"},{"text":"🌐 Domini bloccati","callback_data":"domains"}],[{"text":"⚠️ Ultimi errori","callback_data":"errors"},{"text":"🔌 Attiva / disattiva filtro","callback_data":"toggle"}]]})");}
int64_t sendText(TelegramApi& api,int64_t chat,const String& text,bool keyboard=false,cJSON* reply=nullptr) {
  cJSON* body=cJSON_CreateObject();cJSON_AddNumberToObject(body,"chat_id",(double)chat);cJSON_AddStringToObject(body,"text",text.c_str());
  if(keyboard)cJSON_AddItemToObject(body,"reply_markup",mainKeyboard());else if(reply)cJSON_AddItemToObject(body,"reply_markup",reply);
  cJSON* result=api.call("sendMessage",body);cJSON_Delete(body);
  int64_t id=api.ok(result)?jsonInt(cJSON_GetObjectItemCaseSensitive(result,"result"),"message_id"):0;
  cJSON_Delete(result);return id>0?id:0;
}
void savePanel(size_t i,int64_t id){Preferences p;if(p.begin("personal-tg",false)){char key[12];snprintf(key,sizeof(key),"panel%u",(unsigned)i);p.putLong64(key,id);p.end();}}
bool showMainPanel(TelegramApi& api,size_t i) {
  // /start must show a new, visible panel in the conversation, even when the
  // previously edited panel is far back in the chat history.
  ChatState& c=chats[i];String text=personalStatusText();
  int64_t id=sendText(api,c.id,text,true);
  if(!id)return false;
  c.panel=id;c.lastPanel=text;c.accessible=true;savePanel(i,id);return true;
}
bool updatePanel(TelegramApi& api,size_t i,bool force=false) {
  ChatState& c=chats[i];if(!c.accessible)return false;
  String text=personalStatusText();if(!force && text==c.lastPanel)return true;
  bool ok=false;
  if(c.panel>0) {
    cJSON* body=cJSON_CreateObject();cJSON_AddNumberToObject(body,"chat_id",(double)c.id);cJSON_AddNumberToObject(body,"message_id",(double)c.panel);
    cJSON_AddStringToObject(body,"text",text.c_str());cJSON_AddItemToObject(body,"reply_markup",mainKeyboard());
    cJSON* result=api.call("editMessageText",body);cJSON_Delete(body);
    ok=api.ok(result) || (result && strstr(jsonText(result,"description"),"message is not modified"));
    if(result && jsonInt(result,"error_code")==403)c.accessible=false;
    cJSON_Delete(result);
  }
  if(!ok && c.accessible) {
    int64_t id=sendText(api,c.id,text,true);if(id){c.panel=id;savePanel(i,id);ok=true;}
    else if(apiCode==400 || apiCode==403)c.accessible=false;
  }
  if(ok)c.lastPanel=text;return ok;
}
void acknowledge(TelegramApi& api,const char* id,const char* text) {
  if(!id[0])return;cJSON* body=cJSON_CreateObject();cJSON_AddStringToObject(body,"callback_query_id",id);cJSON_AddStringToObject(body,"text",text);
  cJSON* result=api.call("answerCallbackQuery",body);cJSON_Delete(body);cJSON_Delete(result);
}
void requestTime(TelegramApi& api,size_t i) {
  chats[i].waitingUntil=millis()+5*60000;
  sendText(api,chats[i].id,"Scrivi l'orario HH:MM, per esempio 01:00. Uso il fuso configurato sull'ESP. Se l'orario è già passato, scelgo domani. Scrivi /annulla per annullare.",false,cJSON_Parse(R"({"force_reply":true,"input_field_placeholder":"HH:MM — fuso ESP","selective":true})"));
}
void action(TelegramApi& api,size_t i,const char* cmd,const char* callbackId="") {
  ChatState& c=chats[i];c.accessible=true;c.lastTouch=millis();
  acknowledge(api,callbackId,"Comando ricevuto");
  if(!strcmp(cmd,"start")){c.waitingUntil=0;showMainPanel(api,i);return;}
  if(!strcmp(cmd,"toggle")){c.waitingUntil=0;PersonalFilterView v;personalFilterView(v);personalSetEnabled(!v.enabled);}
  else if(!strcmp(cmd,"enable")){c.waitingUntil=0;personalSetEnabled(true);}
  else if(!strcmp(cmd,"disable")){c.waitingUntil=0;personalSetEnabled(false);}
  else if(!strcmp(cmd,"pause")){c.waitingUntil=0;personalPauseForever();}
  else if(!strcmp(cmd,"resume")){c.waitingUntil=0;personalResume();}
  else if(!strcmp(cmd,"until")){requestTime(api,i);return;}
  else if(!strcmp(cmd,"errors")){sendText(api,c.id,personalErrorsText());return;}
  else if(!strcmp(cmd,"domains")){sendText(api,c.id,domainText());return;}
  else if(!strcmp(cmd,"stats")){sendText(api,c.id,statsText());return;}
  else if(strcmp(cmd,"status") && strcmp(cmd,"start"))return;
  updatePanel(api,i,true);
}
void handleUpdate(TelegramApi& api,cJSON* update) {
  cJSON* callback=cJSON_GetObjectItemCaseSensitive(update,"callback_query");
  cJSON* message=callback?cJSON_GetObjectItemCaseSensitive(callback,"message"):cJSON_GetObjectItemCaseSensitive(update,"message");
  if(!message)return;
  cJSON* from=cJSON_GetObjectItemCaseSensitive(callback?callback:message,"from");cJSON* chat=cJSON_GetObjectItemCaseSensitive(message,"chat");
  int64_t sender=jsonInt(from,"id"),chatId=jsonInt(chat,"id");
  if(!BotPolicy::authorized(sender,chatId,jsonText(chat,"type"),PERSONAL_TELEGRAM_USERS,USER_COUNT))return;
  size_t i=0;while(i<USER_COUNT && chats[i].id!=sender)++i;if(i==USER_COUNT)return;
  ChatState& c=chats[i];c.accessible=true;c.lastTouch=millis();
  if(callback) {action(api,i,jsonText(callback,"data"),jsonText(callback,"id"));return;}
  if(!BotPolicy::freshMessage(jsonInt(message,"date"),getEpoch()))return;
  String text=jsonText(message,"text");text.trim();if(text.length()>80)return;
  if(text=="/annulla"){c.waitingUntil=0;sendText(api,c.id,"Inserimento orario annullato.");return;}
  if(text=="/start" || text=="/menu"){c.waitingUntil=0;action(api,i,"start");return;}
  if(text=="/stato" || text=="/status"){c.waitingUntil=0;action(api,i,"status");return;}
  if(text=="/attiva"){action(api,i,"enable");return;}
  if(text=="/disattiva"){action(api,i,"disable");return;}
  if(text=="/pausa"){action(api,i,"pause");return;}
  if(text=="/riprendi"){action(api,i,"resume");return;}
  if(text=="/errori"){action(api,i,"errors");return;}
  if(text=="/domini"){action(api,i,"domains");return;}
  if(text=="/richieste"){action(api,i,"stats");return;}
  if(text=="/fino"){requestTime(api,i);return;}
  bool explicitTime=text.startsWith("/fino ");
  if(explicitTime || (c.waitingUntil && (int32_t)(c.waitingUntil-millis())>0)) {
    String clock=explicitTime?text.substring(6):text;clock.trim();int64_t until=TimeZonePolicy::nextTime(clock.c_str(),getEpoch());
    if(!until || !pauseUntil(until)){sendText(api,c.id,"Orario non valido. Usa HH:MM nel fuso dell'ESP; l'orologio deve essere sincronizzato. Gli orari inesistenti nel cambio dell'ora non vengono spostati automaticamente.");return;}
    c.waitingUntil=0;updatePanel(api,i,true);return;
  }
  sendText(api,c.id,"Usa i pulsanti del pannello oppure /stato, /pausa, /fino HH:MM, /riprendi, /errori, /domini, /richieste.");updatePanel(api,i,true);
}
void botWorker(void*) {
  TelegramApi api;int64_t offset=0;uint32_t seenRevision=0,lastPanelTick=0;bool initialised=false;
  Preferences p;if(p.begin("personal-tg",true)){offset=p.getLong64("offset",0);for(size_t i=0;i<USER_COUNT;++i){chats[i].id=PERSONAL_TELEGRAM_USERS[i];char key[12];snprintf(key,sizeof(key),"panel%u",(unsigned)i);chats[i].panel=p.getLong64(key,0);}p.end();}
  while(true) {
    if(personalPauseDeadline()>0 && !personalPauseActive() && getEpoch()>1600000000)personalResume();
    if(!netIsConnected() || getEpoch()<1600000000){vTaskDelay(pdMS_TO_TICKS(1000));continue;}
    if(!initialised) {
      cJSON* commands=cJSON_Parse(R"({"commands":[{"command":"start","description":"Apri il pannello principale"},{"command":"stato","description":"Stato e pannello di controllo"},{"command":"attiva","description":"Abilita AdBlocker, stesso switch del sito"},{"command":"disattiva","description":"Disabilita AdBlocker, stesso switch del sito"},{"command":"pausa","description":"Pausa fino alla ripresa manuale"},{"command":"fino","description":"Pausa fino a HH:MM, fuso ESP"},{"command":"riprendi","description":"Riprendi il filtro"},{"command":"errori","description":"Ultimi avvisi ed errori"},{"command":"domini","description":"Numero e ultimi domini bloccati"},{"command":"richieste","description":"Richieste DNS dall'avvio"}]})");
      cJSON* result=api.call("setMyCommands",commands);cJSON_Delete(commands);cJSON_Delete(result);
      for(size_t i=0;i<USER_COUNT;++i){chats[i].id=PERSONAL_TELEGRAM_USERS[i];updatePanel(api,i,true);}
      initialised=true;
    }
    uint32_t rev=revision.load();bool recovered=wifiRecovered.exchange(false);
    if(rev!=seenRevision || recovered || (millis()-lastPanelTick>15000)) {
      for(size_t i=0;i<USER_COUNT;++i)if(chats[i].accessible)updatePanel(api,i);
      seenRevision=rev;lastPanelTick=millis();
    }
    cJSON* body=cJSON_CreateObject();cJSON_AddNumberToObject(body,"offset",(double)offset);cJSON_AddNumberToObject(body,"limit",1);cJSON_AddNumberToObject(body,"timeout",8);
    cJSON_AddItemToObject(body,"allowed_updates",cJSON_Parse("[\"message\",\"callback_query\"]"));
    cJSON* response=api.call("getUpdates",body);cJSON_Delete(body);
    if(api.ok(response)) {
      cJSON* updates=cJSON_GetObjectItemCaseSensitive(response,"result");cJSON* entry=nullptr;
      cJSON_ArrayForEach(entry,updates) {
        int64_t id=jsonInt(entry,"update_id");if(id<offset || id<0)continue;
        offset=id+1;
        cJSON* callback=cJSON_GetObjectItemCaseSensitive(entry,"callback_query");
        cJSON* msg=callback?cJSON_GetObjectItemCaseSensitive(callback,"message"):cJSON_GetObjectItemCaseSensitive(entry,"message");
        cJSON* from=cJSON_GetObjectItemCaseSensitive(callback?callback:msg,"from");cJSON* chat=cJSON_GetObjectItemCaseSensitive(msg,"chat");
        if(!BotPolicy::authorized(jsonInt(from,"id"),jsonInt(chat,"id"),jsonText(chat,"type"),PERSONAL_TELEGRAM_USERS,USER_COUNT))continue;
        Preferences saved;
        // Confirm processing in NVS before applying a control, so a reboot cannot replay it.
        if(!saved.begin("personal-tg",false))continue;
        bool persisted=saved.putLong64("offset",offset)>0;saved.end();if(persisted)handleUpdate(api,entry);
      }
    } else {vTaskDelay(pdMS_TO_TICKS(api.retryDelay*1000));}
    cJSON_Delete(response);vTaskDelay(pdMS_TO_TICKS(150));
  }
}
}

void personalDnsQuery(){portENTER_CRITICAL(&mux);++counters.total;portEXIT_CRITICAL(&mux);}
void personalStateChanged(){revision.fetch_add(1);}
void personalTick(){if(personalPauseDeadline()>0 && !personalPauseActive() && getEpoch()>1600000000)personalResume();}
void personalDnsAllowed(){portENTER_CRITICAL(&mux);++counters.allowed;portEXIT_CRITICAL(&mux);}
void personalDnsBlocked(){portENTER_CRITICAL(&mux);++counters.blocked;portEXIT_CRITICAL(&mux);}
void personalDnsOther(){portENTER_CRITICAL(&mux);++counters.other;portEXIT_CRITICAL(&mux);}
PersonalCounters personalCounters(){portENTER_CRITICAL(&mux);PersonalCounters copy=counters;portEXIT_CRITICAL(&mux);return copy;}
int64_t personalPauseDeadline(){portENTER_CRITICAL(&mux);SavedPause p=pauseState;portEXIT_CRITICAL(&mux);return p.mode==1?-1:p.mode==2?p.until:0;}
bool personalPauseActive(){int64_t until=personalPauseDeadline();return until<0 || (until>0 && (getEpoch()<1600000000 || getEpoch()<until));}
void personalPauseForever(){setPause(1,0);}
void personalResume(){setPause(0,0);}
bool personalPauseMinutes(unsigned minutes){if(!minutes){personalResume();return true;}if(minutes>1440 || getEpoch()<1600000000)return false;return pauseUntil((int64_t)getEpoch()+minutes*60);}
String personalPauseText(){int64_t until=personalPauseDeadline();if(!personalPauseActive())return "Off";if(until<0)return "In pausa (fino a ripresa manuale)";char when[48];TimeZonePolicy::format(until,when,sizeof(when));return String("In pausa fino al ")+when;}
void personalInit() {
  controlMutex=xSemaphoreCreateMutex();Preferences p;
  if(p.begin("personal-tg",false)) {
    // A corrected/new personal build gets one fresh attempt. Repeated failures
    // of the same build still use the existing crash-loop safe mode.
    if(p.getString("guardVersion","")!=APP_VER){personalClearCrashGuard();p.putString("guardVersion",APP_VER);}
    if(p.getBytesLength("pause")==sizeof(pauseState))p.getBytes("pause",&pauseState,sizeof(pauseState));
    if(pauseState.schema!=1 || pauseState.mode>2)pauseState=SavedPause{};
    if(!p.getBool("migrated",false)) {
      if(PERSONAL_INITIAL_PAUSE_UNTIL>0){pauseState.mode=2;pauseState.until=PERSONAL_INITIAL_PAUSE_UNTIL;p.putBytes("pause",&pauseState,sizeof(pauseState));}
      p.putBool("migrated",true);
    }
    p.end();
  }
}
void personalRecordLog(uint8_t level,const char* line) {
  if((level!=LOG_LEVEL_ERROR && level!=LOG_LEVEL_WARN) || !line)return;
  const char* safe=line;
  if((PERSONAL_TELEGRAM_TOKEN[0]&&strstr(line,PERSONAL_TELEGRAM_TOKEN)) || (ST_Pass[0]&&strstr(line,ST_Pass)) || (Auth_Pass[0]&&strstr(line,Auth_Pass)))safe="[dettagli sensibili rimossi]";
  char stamp[48];int64_t now=getEpoch();if(now>1600000000)TimeZonePolicy::format(now,stamp,sizeof(stamp));else snprintf(stamp,sizeof(stamp),"Avvio +%lus",millis()/1000);
  portENTER_CRITICAL(&mux);snprintf(errors[errorHead],sizeof(errors[0]),"%s | %s",stamp,safe);errorHead=(errorHead+1)%10;if(errorCount<10)++errorCount;portEXIT_CRITICAL(&mux);
}
String personalErrorsText() {
  char (*copy)[176]=(char(*)[176])ps_malloc(10*176);
  if(!copy)copy=(char(*)[176])malloc(10*176);
  if(!copy)return "Memoria insufficiente per copiare gli errori.";
  unsigned count;
  portENTER_CRITICAL(&mux);count=errorCount;for(unsigned i=0;i<count;++i)strlcpy(copy[i],errors[(errorHead+9-i)%10],sizeof(copy[i]));portEXIT_CRITICAL(&mux);
  String text="Ultimi avvisi ed errori dall'avvio (più recenti prima):\n";if(!count)text+="Nessun errore registrato.";
  for(unsigned i=0;i<count;++i){text+=copy[i];text+='\n';}free(copy);return text;
}
void personalWifiEvent(int event,int reason) {
  if(event==ARDUINO_EVENT_WIFI_STA_DISCONNECTED || event==ARDUINO_EVENT_WIFI_STA_LOST_IP) {
    portENTER_CRITICAL(&mux);disconnectedAt=millis();lastWifiReason=reason;portEXIT_CRITICAL(&mux);
    char msg[100];snprintf(msg,sizeof(msg),"Connessione Wi-Fi persa (codice %d)",reason);personalRecordLog(LOG_LEVEL_WARN,msg);revision.fetch_add(1);
  } else if(event==ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    portENTER_CRITICAL(&mux);bool lost=disconnectedAt>0;if(lost){lastOutageSeconds=(millis()-disconnectedAt)/1000;disconnectedAt=0;}portEXIT_CRITICAL(&mux);
    if(lost){wifiRecovered=true;revision.fetch_add(1);}
  }
}
String personalStatusText() {
  PersonalFilterView v;personalFilterView(v);PersonalCounters c=personalCounters();String state;
  if(!netIsConnected())state="ERRORE CONNESSIONE WI-FI — offline";
  else if(startupFailure[0])state=String("ERRORE AVVIO: ")+startupFailure;
  else if(!v.enabled)state="Filtro disattivato dal pannello";
  else if(personalPauseActive())state=personalPauseText();
  else if(v.updating)state="Aggiornamento liste in corso";
  else if(!v.ready || !v.domains)state="Errore: lista di blocco non disponibile";
  else state="ATTIVO";
  char counts[240];snprintf(counts,sizeof(counts),"\n\nDomini nel filtro: %lu\nRichieste dall'avvio: %llu\nPassate: %llu\nBloccate: %llu\nAltre/non valide: %llu",(unsigned long)v.domains,(unsigned long long)c.total,(unsigned long long)c.allowed,(unsigned long long)c.blocked,(unsigned long long)c.other);
  String text=String("ESP32 AdBlocker — Pannello principale\nStato: ")+state+counts+"\nAcceso da: "+uptimeText()+"\nWi-Fi: "+(netIsConnected()?"connesso":"non connesso");
  uint32_t outage;int reason;portENTER_CRITICAL(&mux);outage=lastOutageSeconds;reason=lastWifiReason;portEXIT_CRITICAL(&mux);
  if(outage || reason)text+="\nUltima interruzione Wi-Fi: "+String(outage)+" s (codice "+String(reason)+")";
  if(netIsConnected())text+=String("\nPannello: http://")+formatIPstr();
  if(getEpoch()>1600000000){char when[48];TimeZonePolicy::format(getEpoch(),when,sizeof(when));text+=String("\nStato aggiornato al: ")+when;}
  text+=String("\nFuso orario ESP: ")+timezone+"\nIl pannello IP e il bot condividono orari, controlli e contatori.";return text;
}
void personalBotStart(){if(!PERSONAL_TELEGRAM_TOKEN[0] || PERSONAL_TELEGRAM_USERS[0]<=0)return;bool expected=false;if(!botStarted.compare_exchange_strong(expected,true))return;if(xTaskCreatePinnedToCore(botWorker,"PersonalTelegram",12288,nullptr,1,&botTask,0)!=pdPASS){botStarted=false;LOG_ERR("Personal Telegram task could not start");}}
bool personalWebControl(httpd_req_t* req,const char* command,const char* value) {
  if(!strcmp(command,"tzProbe")) {
    char* end=nullptr;int64_t now=strtoll(value,&end,10);
    if(!end || *end!=',' || now<1600000000 || now>4102444800LL){httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Expected UTC epoch,HH:MM");return true;}
    int hour,minute;if(!TimeZonePolicy::parse(end+1,hour,minute)){httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid clock time");return true;}
    int64_t next=TimeZonePolicy::nextTime(end+1,now);char local[64],future[64];TimeZonePolicy::format(now,local,sizeof(local));TimeZonePolicy::format(next,future,sizeof(future));
    cJSON* root=cJSON_CreateObject();cJSON_AddStringToObject(root,"timezone",timezone);cJSON_AddStringToObject(root,"local",local);
    cJSON_AddNumberToObject(root,"next_utc",(double)next);cJSON_AddStringToObject(root,"next_local",next?future:"");
    cJSON_AddNumberToObject(root,"daily_utc",(double)TimeZonePolicy::nextDaily(4,now));cJSON_AddNumberToObject(root,"weekly_utc",(double)TimeZonePolicy::nextWeekly(2,2,now));
    char* json=cJSON_PrintUnformatted(root);httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");httpd_resp_sendstr(req,json?json:"{}");cJSON_free(json);cJSON_Delete(root);return true;
  }
  bool ok=true,actionCommand=false;
  if(!strcmp(command,"tgEnable")){ok=!strcmp(value,"0")||!strcmp(value,"1");if(ok)personalSetEnabled(!strcmp(value,"1"));actionCommand=true;}
  else if(!strcmp(command,"personalPause")){personalPauseForever();actionCommand=true;}
  else if(!strcmp(command,"personalResume")){personalResume();actionCommand=true;}
  else if(!strcmp(command,"personalUntil")){ok=pauseUntil(TimeZonePolicy::nextTime(value,getEpoch()));actionCommand=true;}
  else if(strcmp(command,"tgStatus"))return false;
  if(!ok)httpd_resp_set_status(req,"400 Bad Request");
  PersonalCounters c=personalCounters();PersonalFilterView v;personalFilterView(v);cJSON* root=cJSON_CreateObject();
  char localClock[64];TimeZonePolicy::format(getEpoch(),localClock,sizeof(localClock));
  cJSON_AddStringToObject(root,"timezone",timezone);cJSON_AddStringToObject(root,"clock_local",localClock);
  cJSON_AddStringToObject(root,"status",personalStatusText().c_str());cJSON_AddStringToObject(root,"pause",personalPauseText().c_str());cJSON_AddBoolToObject(root,"paused",personalPauseActive());
  cJSON_AddBoolToObject(root,"enabled",v.enabled);
  cJSON_AddNumberToObject(root,"pause_until_utc",(double)personalPauseDeadline());cJSON_AddNumberToObject(root,"domains",v.domains);
  cJSON_AddNumberToObject(root,"total",(double)c.total);cJSON_AddNumberToObject(root,"allowed",(double)c.allowed);cJSON_AddNumberToObject(root,"blocked",(double)c.blocked);cJSON_AddNumberToObject(root,"other",(double)c.other);
  cJSON_AddStringToObject(root,"errors",personalErrorsText().c_str());cJSON_AddBoolToObject(root,"bot_running",botStarted.load());cJSON_AddNumberToObject(root,"telegram_http",apiCode.load());
  cJSON_AddNumberToObject(root,"telegram_last_success_utc",(double)apiSuccess.load());cJSON_AddBoolToObject(root,"ok",ok);
  cJSON_AddNumberToObject(root,"http_stack_free_bytes",uxTaskGetStackHighWaterMark(nullptr));
  if(botTask)cJSON_AddNumberToObject(root,"bot_stack_free_bytes",uxTaskGetStackHighWaterMark(botTask));
  if(actionCommand)cJSON_AddStringToObject(root,"message",ok?personalPauseText().c_str():"Orario non valido: usa HH:MM nel fuso dell'ESP.");
  char* json=cJSON_PrintUnformatted(root);httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");httpd_resp_sendstr(req,json?json:"{}");cJSON_free(json);cJSON_Delete(root);return true;
}
