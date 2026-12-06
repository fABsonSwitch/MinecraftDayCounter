#pragma once
#include "day_core.h"
#include <string_view>
namespace daycounter {
inline bool bedScreen(std::string_view name) noexcept {
    return name=="in_bed_screen"||name=="sleep_screen"||name=="bed_screen"||name=="bed.in_bed_screen";
}
inline bool shouldShow(Config const& c,bool validWorld,bool blocked,bool localSleeping,bool hudHidden) noexcept {
    if(!c.enabled||!(c.opacity>0)||!validWorld||blocked)return false;
    if(localSleeping)return c.showWhileSleeping;
    return !hudHidden||!c.hideWhenHudHidden;
}
// Dev6 V1 is a boolean. Dev7 ABI 1 returns a nonzero frame serial.
inline constexpr bool legacyPresentationActive(std::uint32_t value) noexcept {return value==1;}
inline constexpr bool serialPresentationActive(std::uint32_t abi,std::uint32_t serial) noexcept {return abi==1&&serial!=0;}
enum class PresentationKind { None, Serial, Legacy };
inline constexpr PresentationKind presentationKind(bool hasAbi,std::uint32_t version,bool hasSerial,bool hasLegacy) noexcept {
    if(hasAbi)return version==1&&hasSerial?PresentationKind::Serial:PresentationKind::None;
    if(hasLegacy)return PresentationKind::Legacy;
    return hasSerial?PresentationKind::Serial:PresentationKind::None;
}
inline constexpr bool presentationValue(PresentationKind kind,std::uint32_t value) noexcept {
    return kind==PresentationKind::Serial?value!=0:kind==PresentationKind::Legacy&&value==1;
}
inline bool safeNativeBedName(std::string_view name) noexcept {
    if(name.empty()||name=="hud_screen")return false;
    for(auto bad:{"pause","inventory","chat","death","progress","loading","settings","container","crafting","marketplace","disconnect","form","start_screen","title_screen"})
        if(name.find(bad)!=std::string_view::npos)return false;
    return true;
}
inline bool confirmedBedScreen(std::string_view name,std::string_view current,bool inBed) noexcept {
    return inBed&&(bedScreen(name)||(name==current&&safeNativeBedName(name)));
}
// A real GameRenderer frame, not a time interval or guessed UI tick.
struct FrameDrawGate {
    bool active=false, drawn=false;
    std::optional<bool> cinematic;
    void begin() noexcept {active=true;drawn=false;cinematic.reset();}
    void end() noexcept {active=false;drawn=false;cinematic.reset();}
    bool available() const noexcept {return active&&!drawn;}
    bool claim() noexcept {if(!available())return false;drawn=true;return true;}
};
inline bool screenEligible(std::string_view view,std::string_view top,bool sleeping,bool inBed,bool hidden,bool gameplay,bool cinematic,std::string_view current={}) noexcept {
    if(sleeping){
        // Native local sleep is already checked by the caller. A known bed
        // alias can precede or outlast isInBedScreen on different UI stacks.
        bool bedTop=bedScreen(top)||confirmedBedScreen(top,current,inBed);
        bool bedView=bedScreen(view)||confirmedBedScreen(view,current,inBed);
        if(view=="hud_screen")return cinematic||bedTop||top=="hud_screen"||top.empty();
        return bedView&&(bedTop||top=="hud_screen"||top.empty());
    }
    if(cinematic&&view=="hud_screen")return gameplay||top=="hud_screen"||top.empty();
    if(!gameplay&&!(hidden&&(top=="hud_screen"||top.empty())))return false;
    if(view=="hud_screen")return true;
    return hidden&&gameplay&&!top.empty()&&view==top&&!bedScreen(view)&&safeNativeBedName(view);
}
}
