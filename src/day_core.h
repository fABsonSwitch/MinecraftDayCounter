#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
namespace daycounter {
struct Day { std::int64_t number; bool milestone; std::string label() const { return "DAY " + std::to_string(number); } };
inline std::optional<Day> fromTime(std::optional<std::int64_t> ticks) {
    if (!ticks || *ticks < 0) return std::nullopt;
    auto d = *ticks / 24000; return Day{d, d % 10 == 0};
}
struct Config { bool enabled=true; float scale=1.f, opacity=1.f, x=4.f, y=7.5f; int outlineThickness=6; float shadowOpacity=.5f; };
inline float valid(float v,float lo,float hi,float fallback) {return std::isfinite(v)?std::clamp(v,lo,hi):fallback;}
inline Config validate(Config c){c.scale=valid(c.scale,.1f,2.f,1.f);c.opacity=valid(c.opacity,0.f,1.f,1.f);c.x=valid(c.x,0.f,100.f,4.f);c.y=valid(c.y,0.f,100.f,7.5f);c.outlineThickness=std::clamp(c.outlineThickness,1,12);c.shadowOpacity=valid(c.shadowOpacity,0.f,1.f,.5f);return c;}
inline float migrateScale(float oldScale){return valid(oldScale/.7f,.1f,2.f,1.f);}
struct RasterStyle { int outlineThickness; float shadowOpacity; bool operator==(const RasterStyle&) const = default; };
inline RasterStyle rasterStyle(Config c){return {c.outlineThickness,c.shadowOpacity};}
enum class Setting { Enabled, Scale, Opacity, Horizontal, Vertical, Outline, ShadowOpacity, Reset, Count };
inline Config adjust(Config c, Setting setting, int direction) {
    float d=direction<0?-1.f:1.f;
    switch(setting){
    case Setting::Enabled: c.enabled=!c.enabled;break;
    case Setting::Scale: c.scale+=d*.05f;break;
    case Setting::Opacity: c.opacity+=d*.05f;break;
    case Setting::Horizontal: c.x+=d*.5f;break;
    case Setting::Vertical: c.y+=d*.5f;break;
    case Setting::Outline: c.outlineThickness+=direction<0?-1:1;break;
    case Setting::ShadowOpacity: c.shadowOpacity+=d*.05f;break;
    case Setting::Reset: return {};
    case Setting::Count: break;
    }
    return validate(c);
}
struct Layout {float x,y,s;};
inline std::optional<Layout> place(float w,float h,float tw,float th,Config c) {
    if (!(w>0 && h>0 && tw>0 && th>0) || !std::isfinite(w+h+tw+th)) return {};
    c=validate(c); float s=std::min({h/1080.f*c.scale,w/tw,h/th});
    return Layout{std::clamp(w*c.x/100.f,0.f,std::max(0.f,w-tw*s)),std::clamp(h*(1-c.y/100.f)-th*s,0.f,std::max(0.f,h-th*s)),s};
}
}
