#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <array>
#include <cstring>
namespace daycounter {
struct Day { std::int64_t number; bool milestone; std::string label() const { return "DAY " + std::to_string(number); } };
inline std::optional<Day> fromTime(std::optional<std::int64_t> ticks) {
    if (!ticks || *ticks < 0) return std::nullopt;
    auto d = *ticks / 24000; return Day{d, d % 10 == 0};
}
enum class Font : unsigned char { Original, Minecraft, Mario, Syntax, Sage, Condensed, Modern, Rounded, Military, Serif, Mono, Pixel };
inline constexpr std::array<std::string_view,12> fontIds={"original","minecraft","super_mario_256","syntax_ultra_black","sage","condensed","modern","rounded","military","serif","monospace","pixel"};
inline Font parseFont(std::string_view id){for(unsigned i=0;i<fontIds.size();++i)if(id==fontIds[i])return static_cast<Font>(i);return Font::Original;}
// Fixed-size UTF-8 identity: no heap allocation in frame/snapshot copies.
// GDI faces have at most LF_FACESIZE-1 UTF-16 code units.
struct Family {
    std::array<char,128> bytes{};
    static Family from(std::string_view s) noexcept {
        Family f; if(s.empty()||s.size()>=f.bytes.size()||s.find('\0')!=std::string_view::npos)return f;
        std::copy(s.begin(),s.end(),f.bytes.begin());return f;
    }
    std::string_view name()const noexcept {return std::string_view(bytes.data(),std::find(bytes.begin(),bytes.end(),'\0')-bytes.begin());}
    bool operator==(Family const&)const=default;
};
inline constexpr std::string_view systemPrefix="system:";
inline Family systemFamily(std::string_view id) noexcept {return id.starts_with(systemPrefix)?Family::from(id.substr(systemPrefix.size())):Family{};}
inline std::optional<std::uint32_t> parseColor(std::string_view s){
    if(s.size()!=7||s[0]!='#')return {};
    std::uint32_t out=0;for(char c:s.substr(1)){unsigned v;
        if(c>='0'&&c<='9')v=c-'0';else if(c>='a'&&c<='f')v=c-'a'+10;else if(c>='A'&&c<='F')v=c-'A'+10;else return {};
        out=(out<<4)|v;
    }return out;
}
struct Config { bool enabled=true, hideWhenHudHidden=false, showWhileSleeping=true; float scale=1.f, opacity=1.f, x=4.f, y=7.5f; int outlineThickness=6; float shadowOpacity=.5f;
    Font font=Font::Original; Family family{}; bool discoverFonts=true, refreshFonts=false; std::uint32_t baseColor=0xffffff, milestoneColor=0xff0000;
    bool milestonesEnabled=true, includeDayZero=true; int milestoneInterval=10;
    float shadowDistance=3.f, shadowDirection=90.f;
    bool ultraLightweight=false, rangeMode=false;
    bool operator==(Config const&) const = default;
};
struct DisplayDays {
    std::int64_t first, end;
    bool operator==(DisplayDays const&) const = default;
    std::string label() const {
        auto text = Day{first,false}.label();
        if (end != first) text += " - " + std::to_string(end);
        return text;
    }
};
inline DisplayDays displayDays(std::int64_t day, Config const& c) {
    auto interval = std::clamp(c.milestoneInterval,1,100);
    if (!c.rangeMode || day <= 0 || day % interval == 0) return {day,day};
    auto base = day - day % interval;
    return {base + 1, base + std::min<std::int64_t>(interval - 1, INT64_MAX - base)};
}
template<class Json>
bool normalizeRangeMode(Json& j) {
    if (j.contains("rangeMode") && j.at("rangeMode").is_boolean()) return false;
    j["rangeMode"] = false;
    return true;
}
inline bool isMilestone(std::int64_t d,Config const& c){return c.milestonesEnabled&&(d==0?c.includeDayZero:d%std::clamp(c.milestoneInterval,1,100)==0);}
inline std::uint32_t colorFor(std::int64_t d,Config const& c){return isMilestone(d,c)?c.milestoneColor:c.baseColor;}
struct Offset {int x=0,y=0;bool operator==(Offset const&)const=default;};
inline Offset shadowOffset(float distance,float direction,int density){
    distance=std::isfinite(distance)?std::clamp(distance,0.f,20.f):3.f;
    direction=std::isfinite(direction)?std::fmod(direction,360.f):90.f;
    double a=direction*3.14159265358979323846/180.;
    return {int(std::lround(std::cos(a)*distance*density)),int(std::lround(std::sin(a)*distance*density))};
}
inline float valid(float v,float lo,float hi,float fallback) {return std::isfinite(v)?std::clamp(v,lo,hi):fallback;}
inline Config validate(Config c){c.scale=valid(c.scale,.1f,2.f,1.f);c.opacity=valid(c.opacity,0.f,1.f,1.f);c.x=valid(c.x,0.f,100.f,4.f);c.y=valid(c.y,0.f,100.f,7.5f);c.outlineThickness=std::clamp(c.outlineThickness,1,12);c.shadowOpacity=valid(c.shadowOpacity,0.f,1.f,.5f);c.shadowDistance=valid(c.shadowDistance,0.f,20.f,3.f);c.shadowDirection=valid(c.shadowDirection,0.f,360.f,90.f);if(c.shadowDirection==360.f)c.shadowDirection=0.f;c.milestoneInterval=std::clamp(c.milestoneInterval,1,100);if(unsigned(c.font)>=fontIds.size())c.font=Font::Original;c.baseColor&=0xffffff;c.milestoneColor&=0xffffff;return c;}
inline float migrateScale(float oldScale){return valid(oldScale/.7f,.1f,2.f,1.f);}
inline constexpr int referenceDensity=2;
inline int densityFor(Config const& c){return c.ultraLightweight?1:referenceDensity;}
struct RasterStyle { int outlineThickness; float shadowOpacity; Font font; Offset offset; std::uint32_t color; int density; Family family{}; bool operator==(const RasterStyle&) const = default; };
inline RasterStyle rasterStyle(Config const& c,std::int64_t day=1){int density=densityFor(c);return {c.outlineThickness,c.shadowOpacity,c.font,c.shadowOpacity>0?shadowOffset(c.shadowDistance,c.shadowDirection,density):Offset{},colorFor(day,c),density,c.family};}
inline int rasterPadding(RasterStyle const& s){return std::max({5*s.density,std::abs(s.offset.x)+2,std::abs(s.offset.y)+2});}
struct FillKey {std::int64_t day; Font font; int density,pad; Family family{}; std::int64_t end=0; bool operator==(FillKey const&) const=default;};
inline FillKey fillKey(std::int64_t day,RasterStyle const& s){return {day,s.font,s.density,s.outlineThickness*s.density+rasterPadding(s),s.family};}
enum class Setting { Enabled, Scale, Opacity, Horizontal, Vertical, Outline, ShadowOpacity, RangeMode, Reset, Count };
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
    case Setting::RangeMode: c.rangeMode=!c.rangeMode;break;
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
