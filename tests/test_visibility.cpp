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
 for(int enabled=0;enabled<2;++enabled)for(int opaque=0;opaque<2;++opaque)
 for(int world=0;world<2;++world)for(int menu=0;menu<2;++menu)
 for(int legacyHud=0;legacyHud<2;++legacyHud)for(int legacySleep=0;legacySleep<2;++legacySleep){
     Config v;v.enabled=enabled;v.opacity=opaque?1.f:0.f;
     v.hideWhenHudHidden=legacyHud;v.showWhileSleeping=legacySleep;
     assert(alwaysVisibleInWorld(v,world,menu)==bool(enabled&&opaque&&world&&!menu));
 }
 assert(overlaySurface("hud_screen","ui://./hbui/gameplay.html"));
 assert(overlaySurface("ui://./hbui/gameplay.html","ui://./hbui/gameplay.html"));
 assert(overlaySurface("death_screen","death_screen"));
 assert(sleepOverlaySurface("ui://./hbui/gameplay.html","ui://./hbui/gameplay.html",true,false));
 assert(sleepOverlaySurface("in_bed_screen","hud_screen",true,false));
 assert(!sleepOverlaySurface("ui://./hbui/gameplay.html","ui://./hbui/gameplay.html",false,false));
 assert(!sleepOverlaySurface("pause_screen","pause_screen",true,true));
 assert(allowOverlayDraw(true,true,true,true,false,false));
 assert(allowOverlayDraw(true,true,false,true,true,false));
 assert(!allowOverlayDraw(true,true,true,true,true,false));
 assert(!allowOverlayDraw(true,true,false,true,false,true));
 assert(!allowOverlayDraw(true,false,true,true,false,false));
 assert(allowOverlayDraw(true,false,true,false,false,false));

 assert(overlaySurface("inventory_screen","inventory_screen"));
 assert(!overlaySurface("hud_screen","pause_screen"));
 assert(!overlaySurface("ui://./hbui/gameplay.html","ui://./hbui/pause.html"));
 assert(!overlaySurface("hud_screen","game_menu_screen"));

 Config d=c;d.hideWhenHudHidden=true;d.showWhileSleeping=false;assert(c!=d&&rasterStyle(c)==rasterStyle(d));
 assert(screenEligible("hud_screen","hud_screen",false,false,true,false,false));
 assert(screenEligible("hud_screen","",false,false,false,true,false));
 assert(screenEligible("hud.hud_screen","hud.hud_screen",false,false,false,true,false));
 assert(screenEligible("hud_screen","in_game_play_screen",false,false,true,false,false));
 assert(screenEligible("hud_screen","in_game_play_screen",true,false,false,false,false));
 constexpr auto hbui="ui://./hbui/gameplay.html";
 assert(hudSurface(hbui)&&worldSurface(hbui));
 assert(screenEligible(hbui,hbui,true,false,false,false,false));
 assert(screenEligible(hbui,hbui,false,false,false,false,false));
 assert(screenEligible(hbui,hbui,false,false,true,false,false));
 assert(!screenEligible(hbui,"inventory_screen",false,false,true,false,false));
 assert(!confirmedBedScreen(hbui,hbui,true));
 assert(screenEligible("bed.sleep_screen","bed.sleep_screen",true,false,true,false,false));
 assert(!screenEligible("hud_screen","inventory_screen",false,false,true,false,false));
 assert(screenEligible("sleep_screen","sleep_screen",true,true,true,false,false));
 assert(screenEligible("hud_screen","sleep_screen",true,true,true,false,true));
 assert(!screenEligible("pause_screen","pause_screen",true,false,true,false,false));
 assert(!screenEligible("inventory_screen","inventory_screen",false,false,true,false,false));
 assert(screenEligible("hud_screen","sleep_screen",true,true,true,false,false));
 assert(screenEligible("sleep_screen","sleep_screen",true,false,true,false,false));
 assert(screenEligible("hud_screen","bed.in_bed_screen",true,false,true,false,false));
 assert(screenEligible("hud_screen","",false,false,true,false,false));
 assert(!screenEligible("inventory_screen","inventory_screen",true,false,true,false,false));
 assert(bedScreen("bed.in_bed_screen"));
 assert(confirmedBedScreen("bed.in_bed_screen","",true));
 assert(confirmedBedScreen("custom_bed_ui","custom_bed_ui",true));
 assert(!confirmedBedScreen("inventory_screen","inventory_screen",true));
 assert(!confirmedBedScreen("custom_bed_ui","custom_bed_ui",false));
 assert(screenEligible("bed.in_bed_screen","bed.in_bed_screen",true,true,true,false,true));
 assert(screenEligible("custom_bed_ui","custom_bed_ui",true,true,true,false,true,"custom_bed_ui"));
 assert(!legacyPresentationActive(0)&&legacyPresentationActive(1)&&!legacyPresentationActive(2));
 assert(!serialPresentationActive(1,0)&&serialPresentationActive(1,1)&&serialPresentationActive(1,2)&&serialPresentationActive(1,4294967295u)&&!serialPresentationActive(2,99));
 using K=PresentationKind;
 assert(presentationKind(true,1,true,true)==K::Serial);
 assert(presentationKind(true,2,true,true)==K::None);
 assert(presentationKind(true,1,false,true)==K::None);
 assert(presentationKind(false,0,false,true)==K::Legacy);
 assert(presentationKind(false,0,true,false)==K::Serial);
 assert(presentationKind(false,0,false,false)==K::None);
 assert(presentationValue(K::Serial,2)&&presentationValue(K::Serial,0xffffffffu));
 assert(!presentationValue(K::Serial,0)&&!presentationValue(K::Legacy,2)&&!presentationValue(K::None,1));
 FrameDrawGate gate;assert(!gate.claim());gate.begin();gate.cinematic=true;assert(gate.claim());assert(!gate.claim());gate.end();assert(!gate.cinematic);assert(!gate.claim());gate.begin();assert(gate.claim());gate.end();
 assert(fromTime(240000)->number==10&&fromTime(24000)->number==1&&fromTime(0)->number==0);
 std::cout<<"PASS: visibility truth table (256 cases), sleep and HUD scene selection, frame dedup, style independence and time reversal\n";
}
