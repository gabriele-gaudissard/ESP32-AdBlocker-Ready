#pragma once
// Personal-only integration. No token is exposed through HTTP status or logs.
struct PersonalCounters { uint64_t total=0,allowed=0,blocked=0,other=0; };
struct PersonalFilterView { uint32_t domains=0; bool enabled=false,ready=false,updating=false; };
void personalInit();
void personalBotStart();
void personalStateChanged();
void personalTick();
void personalClearCrashGuard();
void personalRecordLog(uint8_t level,const char* line);
void personalWifiEvent(int event,int reason=0);
void personalDnsQuery();
void personalDnsAllowed();
void personalDnsBlocked();
void personalDnsOther();
PersonalCounters personalCounters();
bool personalPauseActive();
int64_t personalPauseDeadline(); // -1: indefinite, 0: running, >0: UTC expiry
bool personalPauseMinutes(unsigned minutes);
void personalPauseForever();
void personalResume();
String personalPauseText();
void personalSetEnabled(bool enabled);
void personalFilterView(PersonalFilterView& view);
void personalRecentDomains(char* out,size_t cap);
String personalStatusText();
String personalErrorsText();
bool personalWebControl(httpd_req_t* req,const char* command,const char* value);
