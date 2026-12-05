#include "Visibility.h"
#include <cassert>
#include <iostream>
using namespace daycounter;
int main(){
 for(int e=0;e<2;++e)for(int o=0;o<2;++o)for(int w=0;w<2;++w)for(int b=0;b<2;++b)
 for(int s=0;s<2;++s)for(int h=0;h<2;++h)for(int x=0;x<2;++x)for(int y=0;y<2;++y){
    Config c;c.enabled=e;c.opacity=o?1.f:0.f;c.hideWhenHudHidden=x;c.showWhileSleeping=y;
    bool expected=e&&o&&w&&!b&&(s?bool(y):(!h||!x));
    assert(shouldShow(c,w,b,s,h)==expected);
 }
 Config c;assert(!c.hideWhenHudHidden&&c.showWhileSleeping);
 Config d=c;d.hideWhenHudHidden=true;d.showWhileSleeping=false;assert(c!=d&&rasterStyle(c)==rasterStyle(d));
 assert(screenEligible("hud_screen","hud_screen",false,false,true,false,false));
 assert(screenEligible("hud_screen","",false,false,false,true,false));
 assert(screenEligible("sleep_screen","sleep_screen",true,true,true,false,false));
 assert(screenEligible("hud_screen","sleep_screen",true,true,true,false,true));
 assert(!screenEligible("pause_screen","pause_screen",true,false,true,false,false));
 assert(!screenEligible("inventory_screen","inventory_screen",false,false,true,false,false));
 assert(!screenEligible("hud_screen","sleep_screen",true,true,true,false,false));
 FrameDrawGate gate;assert(!gate.claim());gate.begin();assert(gate.claim());assert(!gate.claim());gate.end();assert(!gate.claim());gate.begin();assert(gate.claim());gate.end();
 assert(fromTime(240000)->number==10&&fromTime(24000)->number==1&&fromTime(0)->number==0);
 std::cout<<"PASS: visibility truth table (256 cases), sleep and HUD scene selection, frame dedup, style independence and time reversal\n";
}
