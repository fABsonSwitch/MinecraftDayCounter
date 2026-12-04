#include "day_core.h"
#include <cassert>
#include <iostream>
#include <limits>
int main(){using namespace daycounter;
    for(auto d:{0,1,2,1,9,10,11,10,20,100,0,101,110}){
        for(auto r:{0,1,23999}){auto v=fromTime(d*24000LL+r); assert(v && v->number==d && v->milestone==(d%10==0)); assert(v->label()=="DAY "+std::to_string(d));}
    }
    assert(!fromTime({}));assert(!fromTime(-1));
    auto l=place(1920,1080,350,90,{});assert(l && l->x==48 && l->y==936 && l->s==1);
    Config c;c.x=100;c.y=100;c.scale=99;c.opacity=-1;c=validate(c);assert(c.scale==2 && c.opacity==0);
    auto b=place(640,360,350,90,c);assert(b && b->x+350*b->s<=640.001f && b->y>=0);
    assert(!place(0,360,350,90,{}));
    c.scale=std::numeric_limits<float>::quiet_NaN(); assert(validate(c).scale==.7f);
    std::cout << "PASS: day boundaries, forward/backward time, milestones, invalid time, labels, config clamping, placement\n";
}
