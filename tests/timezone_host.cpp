#include "timeZonePolicy.h"
#include "botPolicy.h"
#include <cassert>
#include <cstdlib>
#include <string>
#include <cstdio>
static int checks=0;
static void check(bool ok){assert(ok);++checks;}
static void zone(const char* tz){setenv("TZ",tz,1);tzset();}
static int64_t e(int y,int m,int d,int h=0,int min=0){return BotPolicy::epoch(y,m,d,h,min);}
int main(){
 zone(TimeZonePolicy::ITALY);char text[64];
 TimeZonePolicy::format(e(2027,1,1),text,sizeof(text));check(std::string(text)=="01/01 01:00 CET");
 TimeZonePolicy::format(e(2027,7,1),text,sizeof(text));check(std::string(text)=="01/07 02:00 CEST");
 check(TimeZonePolicy::nextTime("01:00",e(2026,12,31,22))==e(2027,1,1));
 check(TimeZonePolicy::nextTime("01:00",e(2027,1,1))==e(2027,1,2));
 check(TimeZonePolicy::nextTime("02:30",e(2027,3,28,0))==0);
 check(TimeZonePolicy::nextTime("03:30",e(2027,3,28,0))==e(2027,3,28,1,30));
 check(TimeZonePolicy::nextTime("02:30",e(2027,10,31,0))==e(2027,10,31,0,30));
 check(TimeZonePolicy::nextTime("02:30",e(2027,10,31,0,45))==e(2027,10,31,1,30));
 check(TimeZonePolicy::nextDaily(4,e(2027,3,27,12))==e(2027,3,28,2));
 check(TimeZonePolicy::nextDaily(4,e(2027,10,30,12))==e(2027,10,31,3));
 check(TimeZonePolicy::nextWeekly(2,2,e(2027,3,23,12))==e(2027,3,30));
 check(TimeZonePolicy::nextWeekly(2,2,e(2027,10,26,12))==e(2027,11,2,1));
 for(const char* value:{"24:00","12:60","1:00","01:00x","-1:00","xx:yy"})check(TimeZonePolicy::nextTime(value,e(2027,1,1))==0);
 zone("UTC0");check(TimeZonePolicy::nextTime("01:00",e(2027,1,1))==e(2027,1,1,1));
 zone("IST-5:30");TimeZonePolicy::format(e(2027,1,1),text,sizeof(text));check(std::string(text)=="01/01 05:30 IST");check(TimeZonePolicy::nextTime("06:00",e(2027,1,1))==e(2027,1,1,0,30));
 zone("NPT-5:45");check(TimeZonePolicy::nextTime("06:00",e(2027,1,1))==e(2027,1,1,0,15));
 zone("EST5EDT,M3.2.0,M11.1.0");check(TimeZonePolicy::nextTime("01:00",e(2027,1,1))==e(2027,1,1,6));check(TimeZonePolicy::nextTime("02:30",e(2027,3,14,5))==0);
 zone("AEST-10AEDT,M10.1.0,M4.1.0/3");TimeZonePolicy::format(e(2027,1,1),text,sizeof(text));check(std::string(text)=="01/01 11:00 AEDT");TimeZonePolicy::format(e(2027,7,1),text,sizeof(text));check(std::string(text)=="01/07 10:00 AEST");
 zone("GMT0BST,M3.5.0/1,M10.5.0");check(TimeZonePolicy::nextTime("02:00",e(2027,7,1))==e(2027,7,1,1));
 printf("PASS %d time-zone/DST/calendar checks\n",checks);
}
