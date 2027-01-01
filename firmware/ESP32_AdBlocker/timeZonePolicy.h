#pragma once
#include <ctime>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

// POSIX TZ is configured once by the firmware. These helpers never change the
// system clock or TZ while converting dates, so Telegram and the web use one zone.
namespace TimeZonePolicy {
constexpr const char* ITALY="CET-1CEST,M3.5.0,M10.5.0/3";
inline tm local(int64_t epoch){time_t t=(time_t)epoch;tm out{};
#ifdef _WIN32
  if(tm* p=std::localtime(&t))out=*p;
#else
  localtime_r(&t,&out);
#endif
  return out;
}
inline tm utc(int64_t epoch){time_t t=(time_t)epoch;tm out{};
#ifdef _WIN32
  if(tm* p=std::gmtime(&t))out=*p;
#else
  gmtime_r(&t,&out);
#endif
  return out;
}
inline bool parse(const char* s,int& h,int& m){
  if(!s||strlen(s)!=5||s[2]!=':'||s[0]<'0'||s[0]>'2'||s[1]<'0'||s[1]>'9'||s[3]<'0'||s[3]>'5'||s[4]<'0'||s[4]>'9')return false;
  h=(s[0]-'0')*10+s[1]-'0';m=(s[3]-'0')*10+s[4]-'0';return h<24;
}
inline void format(int64_t epoch,char* out,size_t cap){tm t=local(epoch);strftime(out,cap,"%d/%m %H:%M %Z",&t);}
inline int64_t nextTime(const char* text,int64_t now){
  int h,m;if(now<1600000000||!parse(text,h,m))return 0;tm today=local(now);
  for(int day=0;day<2;++day){
    tm date=today;date.tm_mday+=day;date.tm_hour=12;date.tm_min=0;date.tm_sec=0;date.tm_isdst=-1;
    time_t noon=mktime(&date);date=local(noon);int64_t best=0;
    for(int dst:{-1,0,1}){
      tm candidate=date;candidate.tm_hour=h;candidate.tm_min=m;candidate.tm_sec=0;candidate.tm_isdst=dst;
      time_t value=mktime(&candidate);tm round=local(value);
      if(value>now && round.tm_year==date.tm_year && round.tm_mon==date.tm_mon && round.tm_mday==date.tm_mday && round.tm_hour==h && round.tm_min==m && round.tm_sec==0 && (!best||value<best))best=value;
    }
    if(best)return best;
    if(day==0 && h*60+m>today.tm_hour*60+today.tm_min)return 0; // nonexistent spring time
  }
  return 0;
}
inline time_t nextDaily(unsigned hour,time_t now){
  tm date=local(now);date.tm_hour=hour;date.tm_min=0;date.tm_sec=0;date.tm_isdst=-1;
  time_t next=mktime(&date);if(next<=now){date=local(now);date.tm_mday++;date.tm_hour=hour;date.tm_min=0;date.tm_sec=0;date.tm_isdst=-1;next=mktime(&date);}return next;
}
inline time_t nextWeekly(unsigned weekday,unsigned hour,time_t now){
  tm date=local(now);date.tm_mday+=(weekday-date.tm_wday+7)%7;date.tm_hour=hour;date.tm_min=0;date.tm_sec=0;date.tm_isdst=-1;
  time_t next=mktime(&date);if(next<=now){date.tm_mday+=7;date.tm_hour=hour;date.tm_min=0;date.tm_sec=0;date.tm_isdst=-1;next=mktime(&date);}return next;
}
}
