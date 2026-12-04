#include "day_core.h"
#include "raster_core.h"
#include <random>
#include <cassert>
#include <iostream>
#include <limits>
int main(){using namespace daycounter;
    for(auto d:{0,1,2,1,9,10,11,10,20,100,0,101,110}){
        for(auto r:{0,1,23999}){auto v=fromTime(d*24000LL+r); assert(v && v->number==d && v->milestone==(d%10==0)); assert(v->label()=="DAY "+std::to_string(d));}
    }
    assert(!fromTime({}));assert(!fromTime(-1));
    auto l=place(1920,1080,350,90,{});assert(l && std::abs(l->x-76.8f)<.001f && l->y==909 && l->s==1);
    Config c;c.x=100;c.y=100;c.scale=99;c.opacity=-1;c=validate(c);assert(c.scale==2 && c.opacity==0);
    auto b=place(640,360,350,90,c);assert(b && b->x+350*b->s<=640.001f && b->y>=0);
    assert(!place(0,360,350,90,{}));
    c.scale=std::numeric_limits<float>::quiet_NaN(); assert(validate(c).scale==1.f);
    Config e; e=adjust(e,Setting::Scale,1); assert(std::abs(e.scale-1.05f)<.0001f);
    e=adjust(e,Setting::Opacity,-1); assert(std::abs(e.opacity-.95f)<.0001f);
    e=adjust(e,Setting::Horizontal,1); assert(e.x==4.5f);
    e=adjust(e,Setting::Vertical,-1); assert(e.y==7.f);
    e=adjust(e,Setting::Enabled,1); assert(!e.enabled);
    for(int i=0;i<100;++i){e=adjust(e,Setting::Opacity,-1);}assert(e.opacity==0);
    e=adjust(e,Setting::Reset,1); assert(e.enabled&&e.scale==1.f&&e.opacity==1.f&&e.x==4.f&&e.y==7.5f);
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
    assert(migrateScale(.7f)==1.f);
    assert(std::abs(migrateScale(.35f)-.5f)<.0001f);
    assert(migrateScale(1.4f)==2.f);
    Config scaled; scaled.scale=1.5f;
    auto normal=place(1920,1080,350,90,{});auto bigger=place(1920,1080,350,90,scaled);
    assert(normal&&bigger&&bigger->s==1.5f*normal->s);
    assert(rasterStyle(scaled)==rasterStyle(Config{}));
    scaled.x=20;scaled.y=10;scaled.opacity=.3f;assert(rasterStyle(scaled)==rasterStyle(Config{}));
    // Compare optimized circular dilation to a brute-force reference.
    std::mt19937 rng(17);
    for(int w:{1,3,13,47})for(int h:{1,4,21})for(int r:{0,1,3,12,24}){
        std::vector<std::uint8_t> mask(w*h);for(auto& v:mask)v=rng()%256;
        auto result=dilate(mask,w,h,r);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){int v=0;for(int dy=-r;dy<=r;++dy)for(int dx=-r;dx<=r;++dx){if(dx*dx+dy*dy<=r*r&&x+dx>=0&&x+dx<w&&y+dy>=0&&y+dy<h)v=std::max(v,int(mask[(y+dy)*w+x+dx]));}assert(result[y*w+x]==v);}
    }
    std::vector<std::uint8_t> mask(25,0);mask[7]=255;
    auto white=compose(mask,5,5,1,2,.5f,false),red=compose(mask,5,5,1,2,.5f,true),off=compose(mask,5,5,1,2,0.f,true);
    assert(white.rgba[28]==255&&white.rgba[29]==255&&white.rgba[30]==255&&white.rgba[31]==255);
    assert(red.rgba[28]==255&&red.rgba[29]==0&&red.rgba[30]==0&&red.rgba[31]==255);
    assert(red.rgba[4*6]==0&&red.rgba[4*6+3]==255);
    assert(red.rgba[4*22+3]==128&&off.rgba[4*22+3]==0);
    assert(red.rgba[3]==0);
    // Reused masks must produce bit-identical results when only shadow changes.
    Masks cached{5,5,mask,dilate(mask,5,5,1)};
    for(float opacity:{0.f,.25f,.5f,.75f,1.f})for(bool milestone:{false,true}){
        assert(composeMasks(cached,2,opacity,milestone).rgba==compose(mask,5,5,1,2,opacity,milestone).rgba);
    }
    // Check lookup-table composition against the original per-pixel formula.
    std::vector<std::uint8_t> mixed(23*17);for(auto& v:mixed)v=rng()%256;
    Masks mixedMasks{23,17,mixed,dilate(mixed,23,17,4)};
    for(float opacity:{0.f,.13f,.5f,.99f,1.f})for(bool milestone:{false,true}){
        auto actual=composeMasks(mixedMasks,3,opacity,milestone);
        for(int y=0;y<17;++y)for(int x=0;x<23;++x){
            int i=y*23+x,a=mixed[i];
            int shadow=y>=3?int(std::lround(mixedMasks.edge[(y-3)*23+x]*opacity)):0;
            int alpha=std::max({a,int(mixedMasks.edge[i]),shadow});
            int rgb=alpha?(a*255+alpha/2)/alpha:0;
            assert(actual.rgba[4*i]==rgb&&actual.rgba[4*i+1]==(milestone?0:rgb)&&actual.rgba[4*i+2]==(milestone?0:rgb)&&actual.rgba[4*i+3]==alpha);
        }
    }
    // Sparse images have completely empty padded rows. Check against the exact
    // circular dilation reference, including all-zero and radius-zero cases.
    for(int r:{0,1,6,12,24}){
        std::vector<std::uint8_t> sparse(43*35,0);sparse[17*43+21]=255;sparse[18*43+25]=128;
        auto result=dilate(sparse,43,35,r);
        for(int y=0;y<35;++y)for(int x=0;x<43;++x){
            int expected=0;
            if((x-21)*(x-21)+(y-17)*(y-17)<=r*r)expected=255;
            if((x-25)*(x-25)+(y-18)*(y-18)<=r*r)expected=std::max(expected,128);
            assert(result[y*43+x]==expected);
        }
    }
    assert(dilate(std::vector<std::uint8_t>(500,0),20,25,24)==std::vector<std::uint8_t>(500,0));
    std::cout << "PASS: day boundaries, forward/backward time, milestones, invalid time, labels, config clamping, placement, settings adjustment/reset, outline/shadow bounds, raster cache key, migration, proportional scaling, disk dilation, baked RGBA colours/shadow, reused masks, shadow lookup equivalence, sparse dilation\n";
}
