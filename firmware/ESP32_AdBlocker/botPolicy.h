#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <initializer_list>

namespace BotPolicy {
inline bool authorized(int64_t sender,int64_t chat,const char* type,const int64_t* users,size_t n) {
  if (!type || strcmp(type,"private") || sender<=0 || sender!=chat) return false;
  for(size_t i=0;i<n;++i) if(sender==users[i]) return true;
  return false;
}
inline bool leap(int y){return y%4==0 && (y%100!=0 || y%400==0);}
inline int64_t epoch(int y,int m,int d,int h=0,int min=0) {
  static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
  int64_t total=0;
  for(int a=1970;a<y;++a) total+=leap(a)?366:365;
  for(int a=1;a<m;++a) total+=days[a-1]+(a==2 && leap(y));
  return ((total+d-1)*24+h)*3600+min*60;
}
inline tm utc(int64_t t){
  time_t value=(time_t)t;tm result{};
#ifdef _WIN32
  if(tm* v=std::gmtime(&value))result=*v; // single-threaded host tests
#else
  gmtime_r(&value,&result);
#endif
  return result;
}
inline int lastSunday(int year,int month) {
  int last=(month==3 || month==10)?31:30;
  return last-utc(epoch(year,month,last)).tm_wday;
}
inline int italyOffset(int64_t t) {
  int y=utc(t).tm_year+1900;
  return t>=epoch(y,3,lastSunday(y,3),1) && t<epoch(y,10,lastSunday(y,10),1)?7200:3600;
}
inline void italyText(int64_t t,char* out,size_t cap) {
  tm v=utc(t+italyOffset(t));
  snprintf(out,cap,"%02d/%02d %02d:%02d %s",v.tm_mday,v.tm_mon+1,v.tm_hour,v.tm_min,italyOffset(t)==7200?"CEST":"CET");
}
inline bool parseTime(const char* s,int& hour,int& minute) {
  if(!s || strlen(s)!=5 || s[2]!=':' || s[0]<'0'||s[0]>'2'||s[1]<'0'||s[1]>'9'||s[3]<'0'||s[3]>'5'||s[4]<'0'||s[4]>'9') return false;
  hour=(s[0]-'0')*10+s[1]-'0';minute=(s[3]-'0')*10+s[4]-'0';return hour<24;
}
// Select the next occurrence in Europe/Rome. Test both offsets to handle the
// repeated autumn hour; nonexistent spring times are not silently shifted.
inline int64_t nextItalyTime(const char* text,int64_t now) {
  int hour,minute;if(now<1600000000 || !parseTime(text,hour,minute))return 0;
  int64_t local=now+italyOffset(now);tm today=utc(local);
  for(int day=0;day<2;++day) {
    tm date=utc(epoch(today.tm_year+1900,today.tm_mon+1,today.tm_mday)+day*86400);
    int64_t nominal=epoch(date.tm_year+1900,date.tm_mon+1,date.tm_mday,hour,minute),best=0;
    for(int offset:{7200,3600}) {
      int64_t candidate=nominal-offset;
      if(candidate>now && italyOffset(candidate)==offset && (!best || candidate<best))best=candidate;
    }
    if(best)return best;
    if(nominal>local)return 0; // requested clock time does not exist today
  }
  return 0;
}
inline bool freshMessage(int64_t date,int64_t now){return date>0 && date<=now+60 && date>=now-300;}
}
