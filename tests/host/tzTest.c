// SPDX-License-Identifier: MIT
// Scanner fork: the GPS clock's time zone and daylight saving (core/position/tz_na.c)
#include <stdio.h>
#include "position/tz_na.h"
static int fails;
#define T(lat,lon,date,hms,want,in) do{int16_t o; bool i=tz_offset_min((int32_t)((lat)*1e7),(int32_t)((lon)*1e7),date,hms,&o); if(o!=(want)||i!=(in)){printf("FAIL %s: %d (want %d) in %d\n",#lat","#lon" "#date" "#hms,o,want,i);fails++;}}while(0)
int main(void){
 T(39.74,-104.99,150126,120000,-420,1);   // Denver, winter: MST
 T(39.74,-104.99,150726,120000,-360,1);   // summer: MDT
 T(33.45,-112.07,150726,120000,-420,1);   // Phoenix: no DST
 T(38.83,-104.82,80326,85959,-420,1);     // 8 Mar 2026 08:59:59Z = 01:59:59 MST: not yet
 T(38.83,-104.82,80326,90000,-360,1);     // 09:00Z = 02:00 MST: DST
 T(38.83,-104.82,11126,75959,-360,1);     // 1 Nov 2026 07:59:59Z = 01:59:59 MDT: still DST
 T(38.83,-104.82,11126,80000,-420,1);     // 08:00Z = 02:00 MDT -> 01:00 MST: ended
 T(40.71,-74.00,150726,120000,-240,1);    // New York EDT
 T(34.05,-118.24,150126,120000,-480,1);   // Los Angeles PST
 T(21.31,-157.86,150726,120000,-600,1);   // Honolulu
 T(61.22,-149.90,150726,120000,-480,1);   // Anchorage AKDT
 T(47.56,-52.71,150126,120000,-210,1);    // St. John's NST (east edge? -52.7 inside)
 T(19.43,-99.13,150726,120000,-360,1);    // Mexico City: no DST
 T(43.61,-111.10,150726,120000,-360,1);   // Driggs ID MDT
 T(45.68,-111.04,150126,3000,-420,1);     // Bozeman 00:30Z winter -> previous day
 T(51.5,-0.12,150726,120000,0,0);         // London: outside the grid, longitude estimate
 T(36.2,-115.15,150726,120000,-420,1);    // Las Vegas PDT
 T(39.0,-105.5,150126,120000,-420,1);     // central Colorado
 T(42.0,-103.6,150726,120000,-360,1);    // near a time zone border MDT
 T(41.0,-102.0,150726,120000,-360,1);     // Nebraska panhandle (Mountain) - Sidney area
 T(41.0,-100.0,150726,120000,-300,1);     // central Nebraska (Central)
 uint8_t h,m; tz_local_hm(30000,-420,&h,&m); if(h!=20||m!=0){printf("FAIL local %u:%u\n",h,m);fails++;}
 printf("tz: %d failed\n",fails); return fails!=0; }
