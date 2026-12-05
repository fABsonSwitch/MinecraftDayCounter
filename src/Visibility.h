#pragma once
#include "day_core.h"
#include <string_view>
namespace daycounter {
inline bool bedScreen(std::string_view name) noexcept {
    return name=="in_bed_screen"||name=="sleep_screen"||name=="bed_screen";
}
inline bool shouldShow(Config const& c,bool validWorld,bool blocked,bool localSleeping,bool hudHidden) noexcept {
    if(!c.enabled||!(c.opacity>0)||!validWorld||blocked)return false;
    if(localSleeping)return c.showWhileSleeping;
    return !hudHidden||!c.hideWhenHudHidden;
}
// A real GameRenderer frame, not a time interval or guessed UI tick.
struct FrameDrawGate {
    bool active=false, drawn=false;
    void begin() noexcept {active=true;drawn=false;}
    void end() noexcept {active=false;drawn=false;}
    bool available() const noexcept {return active&&!drawn;}
    bool claim() noexcept {if(!available())return false;drawn=true;return true;}
};
inline bool screenEligible(std::string_view view,std::string_view top,bool sleeping,bool inBed,bool hidden,bool gameplay,bool cinematic) noexcept {
    if(sleeping){
        if(view=="hud_screen")return cinematic||top=="hud_screen"||top.empty();
        return inBed&&bedScreen(view)&&bedScreen(top);
    }
    if(!gameplay&&!(hidden&&top=="hud_screen"))return false;
    if(view=="hud_screen")return true;
    return hidden&&gameplay&&!top.empty()&&view==top;
}
}
