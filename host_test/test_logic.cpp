#include <cstdio>
#include <cmath>
#include "../common/include/light_gift_logic.h"
static int fails = 0;
static void check(const char* name, bool ok, double got) {
  printf("%-28s %s got=%.3f\n", name, ok ? "PASS" : "FAIL", got);
  if (!ok) fails++;
}
int main() {
  using namespace lg;
  check("map centre", std::fabs(mapDutyPercent(2550,2550)-32.5f)<0.01, mapDutyPercent(2550,2550));
  check("map brighter", mapDutyPercent(2390,2550)>44.0f, mapDutyPercent(2390,2550));
  check("map dimmer", mapDutyPercent(2710,2550)<21.0f, mapDutyPercent(2710,2550));
  check("map flame out", mapDutyPercent(4095,2550)==0.0f, mapDutyPercent(4095,2550));
  check("map dying", mapDutyPercent(3600,2550)<15.0f, mapDutyPercent(3600,2550));
  check("map cap", mapDutyPercent(1000,2550)<=50.0f, mapDutyPercent(1000,2550));
  float f=2550; for(int i=0;i<200;i++) f=lowpassStep(f,2400,0.005f,0.053f);
  check("lowpass settles", std::fabs(f-2400)<5, f);
  float f2=2550; for(int i=0;i<20;i++) f2=lowpassStep(f2,(i%2?2700:2400),0.005f,0.053f);
  check("lowpass smooths 100Hz", std::fabs(f2-2550)<40, f2);
  check("slew rise", std::fabs(slewLimit(0,50,60,0.1f)-6.0f)<0.01, slewLimit(0,50,60,0.1f));
  check("slew fall", std::fabs(slewLimit(50,0,120,0.1f)-38.0f)<0.01, slewLimit(50,0,120,0.1f));
  check("failsafe hold", failsafeDuty(30,1.5f)==30.0f, failsafeDuty(30,1.5f));
  check("failsafe mid", std::fabs(failsafeDuty(30,3.0f)-15.0f)<0.01, failsafeDuty(30,3.0f));
  check("failsafe out", failsafeDuty(30,5.0f)==0.0f, failsafeDuty(30,5.0f));
  check("age normal", std::fabs(secondsSince(3000,1000)-2.0f)<1e-4, secondsSince(3000,1000));
  check("age packet after now", secondsSince(1000,1001)==0.0f, secondsSince(1000,1001));
  check("age millis wrap", std::fabs(secondsSince(5u,0xFFFFFFFFu-994u)-1.0f)<1e-4, secondsSince(5u,0xFFFFFFFFu-994u));
  check("failsafe with late stamp", failsafeDuty(30,secondsSince(1000,1001))==30.0f, failsafeDuty(30,secondsSince(1000,1001)));
  double mn=100,mx=0; for(double t=0;t<30;t+=0.01){double d=syntheticDutyPercent((float)t); mn=d<mn?d:mn; mx=d>mx?d:mx;}
  check("synthetic range", mn>15 && mx<45, mx-mn);
  printf("synthetic min=%.1f max=%.1f packet=%zu bytes\n", mn, mx, sizeof(Packet));
  check("packet size", sizeof(Packet)==14, (double)sizeof(Packet));
  printf(fails? "RESULT: %d FAIL\n":"RESULT: ALL PASS\n", fails);
  return fails?1:0;
}
