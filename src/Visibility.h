#pragma once
#include "day_core.h"
#include <string_view>
namespace daycounter {
inline bool bedScreen(std::string_view name) noexcept {
    return name=="in_bed_screen"||name=="sleep_screen"||name=="bed_screen"||name=="bed.in_bed_screen"||name=="bed.sleep_screen";
}
// Runtime 26.60.5 reports this exact HBUI gameplay scene during local sleep.
inline constexpr bool hbuiGameplay(std::string_view s) noexcept {return s=="ui://./hbui/gameplay.html";}
inline constexpr bool hudSurface(std::string_view s) noexcept {return s=="hud_screen"||s=="hud.hud_screen"||hbuiGameplay(s);}
inline constexpr bool worldSurface(std::string_view s) noexcept {return hudSurface(s)||s=="in_game_play_screen"||s=="play_screen";}
// Consolidated always-visible policy: F1, local sleep and companion camera state
// cannot disable a label. The master enable and explicit opacity remain controls.
inline constexpr bool gameMenuScreen(std::string_view name) noexcept {
    return name=="pause_screen"||name=="pause.pause_screen"||name=="game_menu"||
        name=="game_menu_screen"||name=="main_menu"||name=="main_menu_screen"||
        name=="start_screen"||name=="title_screen"||name=="ui://./hbui/pause.html"||
        name=="ui://./hbui/mainmenu.html"||name=="ui://./hbui/start.html"||
        name=="ui://./hbui/title.html";
}
inline bool alwaysVisibleInWorld(Config const& c,bool validWorld,bool gameMenu) noexcept {
    return c.enabled&&c.opacity>0&&validWorld&&!gameMenu;
}
inline constexpr bool overlaySurface(std::string_view view,std::string_view top) noexcept {
    if(gameMenuScreen(view)||gameMenuScreen(top))return false;
    return worldSurface(view)||bedScreen(view)||(!view.empty()&&view==top);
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
    if(name.empty()||hudSurface(name))return false;
    for(auto bad:{"pause","inventory","chat","death","progress","loading","settings","container","crafting","marketplace","disconnect","form","start_screen","title_screen"})
        if(name.find(bad)!=std::string_view::npos)return false;
    return true;
}
inline bool confirmedBedScreen(std::string_view name,std::string_view current,bool inBed) noexcept {
    return inBed&&(bedScreen(name)||(name==current&&safeNativeBedName(name)));
}
// Local sleeping surfaces may cover an earlier successful HUD submission.
inline bool sleepOverlaySurface(std::string_view view,std::string_view current,bool sleeping,bool inBed) noexcept {
    return sleeping&&!gameMenuScreen(view)&&(bedScreen(view)||hbuiGameplay(view)||confirmedBedScreen(view,current,inBed));
}
inline bool allowOverlayDraw(bool scoped,bool sleepingLayer,bool legacyUI,bool primaryDrawn,
                            bool sleepUiDrawn,bool sleepNativeDrawn) noexcept {
    if(!scoped)return true;
    if(sleepingLayer)return !(legacyUI?sleepUiDrawn:sleepNativeDrawn);
    return !primaryDrawn;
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
        if(hudSurface(view))return cinematic||bedTop||worldSurface(top)||top.empty();
        return bedView&&(bedTop||worldSurface(top)||top.empty());
    }
    if(cinematic&&hudSurface(view))return gameplay||worldSurface(top)||top.empty();
    if(!gameplay&&!hbuiGameplay(top)&&!(hidden&&(worldSurface(top)||top.empty())))return false;
    if(hudSurface(view))return true;
    return hidden&&gameplay&&!top.empty()&&view==top&&!bedScreen(view)&&safeNativeBedName(view);
}
}
