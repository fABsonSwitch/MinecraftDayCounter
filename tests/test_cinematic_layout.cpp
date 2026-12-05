#include "CinematicLayout.h"
#include <cassert>
#include <iostream>
int main(){
 using namespace daycounter;
 for(auto w:{320.f,640.f,1920.f,3440.f})for(auto h:{180.f,360.f,1080.f,1440.f})for(auto tw:{100.f,350.f,4000.f})for(auto font:fontIds){
  Config c;c.font=parseFont(font);auto normal=place(w,h,tw,90,c);assert(normal);auto before=*normal;auto dw=tw*normal->s,dh=90*normal->s;
  auto p=cinematicPlacement(*normal,w,h,dw,dh);assert(p.s==normal->s&&std::abs((p.x+dw/2)-w/2)<.001f&&p.y>=0&&p.y+dh<=h+.001f);
  auto after=place(w,h,tw,90,c);assert(after->x==before.x&&after->y==before.y&&after->s==before.s);
 }
 std::cout<<"PASS: cinematic layout, scale and unchanged original positions\n";
}
