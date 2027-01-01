from pathlib import Path
import subprocess
import argparse
parser=argparse.ArgumentParser();parser.add_argument('--compiler',default='g++');args=parser.parse_args()
root=Path(__file__).resolve().parents[1];src=root/'firmware/ESP32_AdBlocker';build=root/'build/bot_tests';build.mkdir(parents=True,exist_ok=True)
vendor=root/'build/updater_tests'
actual=(src/'personalBot.cpp').read_text(encoding='utf-8')
handler=actual[actual.index('void handleUpdate('):actual.index('void botWorker(')]
helpers=actual[actual.index('const char* jsonText('):actual.index('void savePause(')]
prefix=r'''
#include <cassert>
#include <cmath>
#include <string>
#include <vector>
#include <cstring>
#include <cstdio>
#include <climits>
#include "cJSON.h"
#include "botPolicy.h"
#include "timeZonePolicy.h"
#include <cstdlib>
#define timezone firmwareZone
char firmwareZone[]="CET-1CEST,M3.5.0,M10.5.0/3";
struct String {
 std::string v;String(){}String(const char* x):v(x?x:""){}String(std::string x):v(x){}
 template<class T> String(T n,typename std::enable_if<std::is_integral<T>::value>::type* =nullptr):v(std::to_string(n)){}
 friend String operator+(const String&a,const String&b){return String(a.v+b.v);}String& operator+=(const String&b){v+=b.v;return *this;}
 void trim(){auto a=v.find_first_not_of(" \r\n\t");auto b=v.find_last_not_of(" \r\n\t");v=a==v.npos?"":v.substr(a,b-a+1);}
 bool startsWith(const char* s)const{return v.rfind(s,0)==0;}String substring(size_t n)const{return v.substr(n);}
 size_t length()const{return v.size();}const char* c_str()const{return v.c_str();}
 bool operator==(const char* s)const{return v==s;}
};
constexpr int64_t PERSONAL_TELEGRAM_USERS[]={10001LL,10002LL};constexpr size_t USER_COUNT=2;
struct ChatState{int64_t id;uint32_t waitingUntil=0,lastTouch=0;bool accessible=false;int64_t panel=0;String lastPanel;}chats[]={{10001LL},{10002LL}};
int64_t nowEpoch=BotPolicy::epoch(2026,12,31,22),lastPause=0;uint32_t nowMillis=100000;
int64_t getEpoch(){return nowEpoch;}uint32_t millis(){return nowMillis;}
struct TelegramApi{};std::vector<std::string> actions,replies;int panels=0,requested=0;
void action(TelegramApi&,size_t i,const char* s,const char* =""){actions.push_back(std::to_string(i)+":"+s);}
int64_t sentId=900,lastSaved=0;bool sentKeyboard=false,sendFail=false;
int64_t sendText(TelegramApi&,int64_t,const String& s,bool keyboard=false){replies.push_back(s.v);sentKeyboard=keyboard;return sendFail?0:++sentId;}
void savePanel(size_t,int64_t id){lastSaved=id;}
bool pauseUntil(int64_t t){lastPause=t;return true;}void updatePanel(TelegramApi&,size_t,bool){++panels;}
void requestTime(TelegramApi&,size_t i){chats[i].waitingUntil=millis()+300000;++requested;}
struct PersonalCounters{uint64_t total=10,allowed=7,blocked=2,other=1;};
struct PersonalFilterView{uint32_t domains=100;bool enabled=true,ready=true,updating=false;};
PersonalFilterView statusView;bool connected=true,paused=false;char startupFailure[128]={};int mux=0;uint32_t lastOutageSeconds=0;int lastWifiReason=0;
#define portENTER_CRITICAL(x) ((void)0)
#define portEXIT_CRITICAL(x) ((void)0)
void personalFilterView(PersonalFilterView& view){view=statusView;}PersonalCounters personalCounters(){return {};}
bool netIsConnected(){return connected;}bool personalPauseActive(){return paused;}String personalPauseText(){return "In pausa fino al 01/01 01:00 CET";}
String uptimeText(){return "0 g 00:01:00";}const char* formatIPstr(){return "192.0.2.1";}
'''
tests=r'''
void reset(){actions.clear();replies.clear();lastPause=0;panels=requested=0;chats[0].waitingUntil=chats[1].waitingUntil=0;}
cJSON* message(int64_t user,int64_t chat,const char* type,const char* text,int age=0){
 cJSON* root=cJSON_CreateObject();cJSON* m=cJSON_AddObjectToObject(root,"message");cJSON* f=cJSON_AddObjectToObject(m,"from");cJSON_AddNumberToObject(f,"id",user);
 cJSON* c=cJSON_AddObjectToObject(m,"chat");cJSON_AddNumberToObject(c,"id",chat);cJSON_AddStringToObject(c,"type",type);
 cJSON_AddNumberToObject(m,"date",nowEpoch-age);cJSON_AddStringToObject(m,"text",text);return root;
}
void run(cJSON* update){TelegramApi api;handleUpdate(api,update);cJSON_Delete(update);}
int main(){setenv("TZ",TimeZonePolicy::ITALY,1);tzset();int n=0;
 for(int64_t id:PERSONAL_TELEGRAM_USERS){assert(BotPolicy::authorized(id,id,"private",PERSONAL_TELEGRAM_USERS,2));++n;}
 for(auto pair:std::vector<std::pair<int64_t,int64_t>>{{1,1},{10001,10002},{10002,10001},{10001,-100},{0,0}}){assert(!BotPolicy::authorized(pair.first,pair.second,"private",PERSONAL_TELEGRAM_USERS,2));++n;}
 assert(!BotPolicy::authorized(10001,10001,"group",PERSONAL_TELEGRAM_USERS,2));++n;
 int h,m;
 for(const char* s:{"00:00","01:00","23:59","09:07"}){assert(BotPolicy::parseTime(s,h,m));++n;}
 for(const char* s:{"24:00","23:60","1:00","01:0","01:00x","-1:00","99:00","01-00","01:aa",""," 01:00","01:00 "}){assert(!BotPolicy::parseTime(s,h,m));++n;}
 assert(BotPolicy::nextItalyTime("01:00",nowEpoch)==BotPolicy::epoch(2027,1,1));++n;
 assert(BotPolicy::nextItalyTime("20:00",nowEpoch)==BotPolicy::epoch(2027,1,1,19));++n;
 assert(BotPolicy::nextItalyTime("01:00",BotPolicy::epoch(2027,1,1))==BotPolicy::epoch(2027,1,2));++n;
 assert(BotPolicy::italyOffset(BotPolicy::epoch(2027,3,28,0,59))==3600);++n;
 assert(BotPolicy::italyOffset(BotPolicy::epoch(2027,3,28,1))==7200);++n;
 assert(BotPolicy::nextItalyTime("02:30",BotPolicy::epoch(2027,3,28,0))==0);++n;
 assert(BotPolicy::nextItalyTime("03:30",BotPolicy::epoch(2027,3,28,0))==BotPolicy::epoch(2027,3,28,1,30));++n;
 assert(BotPolicy::nextItalyTime("02:30",BotPolicy::epoch(2027,10,31,0))==BotPolicy::epoch(2027,10,31,0,30));++n;
 assert(BotPolicy::nextItalyTime("02:30",BotPolicy::epoch(2027,10,31,0,45))==BotPolicy::epoch(2027,10,31,1,30));++n;
 assert(BotPolicy::nextItalyTime("01:00",0)==0);++n;
 char when[48];BotPolicy::italyText(BotPolicy::epoch(2027,1,1),when,sizeof(when));assert(!strcmp(when,"01/01 01:00 CET"));++n;
 BotPolicy::italyText(BotPolicy::epoch(2027,7,1),when,sizeof(when));assert(!strcmp(when,"01/07 02:00 CEST"));++n;
 for(const char* cmd:{"/start","/menu","/stato","/status","/pausa","/riprendi","/errori","/domini","/richieste"}){
  reset();run(message(10001,10001,"private",cmd));assert(actions.size()==1);++n;
 }
 for(const char* cmd:{"/pausa","/riprendi","/errori","/fino 01:00"}){
  reset();run(message(777,777,"private",cmd));assert(actions.empty()&&replies.empty()&&!lastPause);++n;
  run(message(10001,10002,"private",cmd));assert(actions.empty()&&replies.empty()&&!lastPause);++n;
  run(message(10001,-100123,"group",cmd));assert(actions.empty()&&replies.empty()&&!lastPause);++n;
 }
 reset();run(message(10002,10002,"private","/stato"));assert(actions[0]=="1:status");++n;
 reset();run(message(10001,10001,"private","/pausa",301));assert(actions.empty());++n;
 reset();run(message(10001,10001,"private","/pausa",-61));assert(actions.empty());++n;
 reset();run(message(10001,10001,"private","/fino 01:00"));assert(lastPause==BotPolicy::epoch(2027,1,1)&&panels==1);++n;
 reset();run(message(10001,10001,"private","/fino"));assert(requested==1);run(message(10002,10002,"private","01:00"));assert(!lastPause);++n;
 run(message(10001,10001,"private","01:00"));assert(lastPause==BotPolicy::epoch(2027,1,1)&&!chats[0].waitingUntil);++n;
 reset();chats[0].waitingUntil=nowMillis+100;run(message(10001,10001,"private","bad"));assert(!lastPause&&chats[0].waitingUntil&&!replies.empty());++n;
 reset();chats[0].waitingUntil=nowMillis-1;run(message(10001,10001,"private","01:00"));assert(!lastPause);++n;
 reset();chats[0].waitingUntil=nowMillis+100;run(message(10001,10001,"private","/annulla"));assert(!chats[0].waitingUntil);++n;
 reset();std::string longText(81,'a');run(message(10001,10001,"private",longText.c_str()));assert(actions.empty()&&replies.empty());++n;
 for(int64_t sender:{10001LL,10002LL,999LL}) {
  reset();cJSON* root=message(sender,sender,"private","ignored");cJSON* msg=cJSON_DetachItemFromObject(root,"message");cJSON* cb=cJSON_AddObjectToObject(root,"callback_query");cJSON_AddItemToObject(cb,"message",msg);
  cJSON* from=cJSON_AddObjectToObject(cb,"from");cJSON_AddNumberToObject(from,"id",sender);cJSON_AddStringToObject(cb,"data","pause");cJSON_AddStringToObject(cb,"id","callback");run(root);
  assert(actions.size()==(sender==999?0:1));++n;
 }
 reset();run(cJSON_Parse("{\"edited_message\":{}}"));assert(actions.empty());++n;
 reset();run(cJSON_Parse("{\"callback_query\":{\"data\":\"pause\"}}"));assert(actions.empty());++n;
 assert(personalStatusText().v.find("Stato: ATTIVO")!=std::string::npos);++n;
 paused=true;assert(personalStatusText().v.find("In pausa fino al 01/01 01:00 CET")!=std::string::npos);paused=false;++n;
 connected=false;assert(personalStatusText().v.find("ERRORE CONNESSIONE WI-FI")!=std::string::npos);connected=true;++n;
 std::strcpy(startupFailure,"failed");assert(personalStatusText().v.find("ERRORE AVVIO: failed")!=std::string::npos);startupFailure[0]=0;++n;
 statusView.enabled=false;assert(personalStatusText().v.find("Filtro disattivato")!=std::string::npos);statusView.enabled=true;++n;
 statusView.updating=true;assert(personalStatusText().v.find("Aggiornamento liste")!=std::string::npos);statusView.updating=false;++n;
 statusView.ready=false;assert(personalStatusText().v.find("lista di blocco non disponibile")!=std::string::npos);statusView.ready=true;++n;
 assert(personalStatusText().v.find("Richieste dall'avvio: 10\nPassate: 7\nBloccate: 2")!=std::string::npos);++n;

 for(const char* cmd:{"/attiva","/disattiva"}){reset();run(message(10001,10001,"private",cmd));assert(actions.size()==1&&actions[0]==(std::string(cmd)=="/attiva"?"0:enable":"0:disable"));++n;}
 for(const char* cmd:{"/start","/menu"}){
  reset();chats[0].waitingUntil=millis()+300000;run(message(10001,10001,"private",cmd));assert(actions.size()==1&&actions[0]=="0:start"&&!chats[0].waitingUntil);++n;
 }
 cJSON* kb=mainKeyboard();assert(kb);auto* rows=cJSON_GetObjectItem(kb,"inline_keyboard");int buttons=0;
 for(int i=0;i<cJSON_GetArraySize(rows);++i){auto* row=cJSON_GetArrayItem(rows,i);for(int j=0;j<cJSON_GetArraySize(row);++j){const char* data=jsonText(cJSON_GetArrayItem(row,j),"callback_data");assert(strcmp(data,"status")&&strcmp(data,"stats"));++buttons;}}
 assert(buttons==6);cJSON_Delete(kb);++n;
 TelegramApi panelApi;reset();chats[0].panel=42;assert(showMainPanel(panelApi,0));assert(chats[0].panel==sentId&&lastSaved==sentId&&sentKeyboard);++n;
 assert(replies.back().find("Pannello principale")!=std::string::npos);++n;
 assert(replies.back().find("Altre/non valide: 1")!=std::string::npos);++n;
 assert(replies.back().find("Passate: 7")!=std::string::npos&&replies.back().find("Bloccate: 2")!=std::string::npos);++n;
 int64_t previous=chats[0].panel,saved=lastSaved;sendFail=true;assert(!showMainPanel(panelApi,0));assert(chats[0].panel==previous&&lastSaved==saved);sendFail=false;++n;
 printf("PASS: %d authorization, command-routing, time-zone and pause-input checks\n",n);
}
'''
status_code=actual[actual.index('String personalStatusText() {'):actual.index('void personalBotStart()')]
new_panel=actual[actual.index('bool showMainPanel('):actual.index('bool updatePanel(')]
keyboard=actual[actual.index('cJSON* mainKeyboard()'):actual.index('int64_t sendText(')]
code=prefix+helpers+handler+status_code+new_panel+keyboard+tests
path=build/'bot_host.cpp';path.write_text(code,encoding='utf-8');exe=build/'bot_host.exe'
subprocess.run([args.compiler,'-x','c++','-std=c++17','-O1','-I'+str(vendor.resolve()),'-I'+str(src.resolve()),str(path),str(vendor/'cJSON.c'),'-o',str(exe)],check=True)
result=subprocess.run([str(exe)],capture_output=True,text=True);print(result.stdout);print(result.stderr);assert result.returncode==0
(build/'bot_host_result.txt').write_text(result.stdout)
