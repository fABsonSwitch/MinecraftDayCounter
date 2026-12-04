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
    Config e; e=adjust(e,Setting::Scale,1); assert(std::abs(e.scale-.75f)<.0001f);
    e=adjust(e,Setting::Opacity,-1); assert(std::abs(e.opacity-.95f)<.0001f);
    e=adjust(e,Setting::Horizontal,1); assert(e.x==3.f);
    e=adjust(e,Setting::Vertical,-1); assert(e.y==4.5f);
    e=adjust(e,Setting::Enabled,1); assert(!e.enabled);
    for(int i=0;i<100;++i){e=adjust(e,Setting::Opacity,-1);}assert(e.opacity==0);
    e=adjust(e,Setting::Reset,1); assert(e.enabled&&e.scale==.7f&&e.opacity==1.f&&e.x==2.5f&&e.y==5.f);
    Config appearance;
    auto initial=rasterStyle(appearance);
    assert(initial.outlineThickness==6 && initial.shadowOpacity==.5f);
    appearance=adjust(appearance,Setting::Outline,1);assert(appearance.outlineThickness==7);
    assert(rasterStyle(appearance)!=initial);
    for(int i=0;i<30;++i)appearance=adjust(appearance,Setting::Outline,1);assert(appearance.outlineThickness==12);
    for(int i=0;i<30;++i)appearance=adjust(appearance,Setting::Outline,-1);assert(appearance.outlineThickness==1);
    appearance=adjust(appearance,Setting::ShadowOpacity,1);assert(std::abs(appearance.shadowOpacity-.55f)<.0001f);
    for(int i=0;i<30;++i)appearance=adjust(appearance,Setting::ShadowOpacity,-1);assert(appearance.shadowOpacity==0);
    for(int i=0;i<30;++i)appearance=adjust(appearance,Setting::ShadowOpacity,1);assert(appearance.shadowOpacity==1);
    appearance.shadowOpacity=std::numeric_limits<float>::quiet_NaN();appearance.outlineThickness=-1;appearance=validate(appearance);assert(appearance.shadowOpacity==.5f && appearance.outlineThickness==1);
    appearance=adjust(appearance,Setting::Reset,1);assert(rasterStyle(appearance)==initial);
    auto unchanged=rasterStyle(adjust(appearance,Setting::Scale,1));assert(unchanged==initial);
    assert(rasterStyle(adjust(appearance,Setting::ShadowOpacity,-1))!=initial);
    std::cout << "PASS: day boundaries, forward/backward time, milestones, invalid time, labels, config clamping, placement, settings adjustment/reset, outline/shadow bounds, raster cache key\n";
}
