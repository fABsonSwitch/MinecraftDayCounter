#pragma once
#include <Windows.h>
#include "Visibility.h"
namespace cs_bridge {
// Hold a module reference across the calls only. No raw DLL pointer survives
// unload. Query at most once per scoped render frame, never during normal play.
inline bool activeFrame() noexcept {
    HMODULE mod=nullptr;
    if(!GetModuleHandleExW(0,L"CinematicSleep.dll",&mod))return false;
    struct ModuleGuard{HMODULE h;~ModuleGuard(){FreeLibrary(h);}} guard{mod};
    using Query=std::uint32_t (*)() noexcept;
    auto abi=reinterpret_cast<Query>(GetProcAddress(mod,"csCinematicPresentationAbi"));
    auto serial=reinterpret_cast<Query>(GetProcAddress(mod,"csCinematicPresentationFrame"));
    if(abi&&serial){
        auto version=abi();
        return version==1&&daycounter::serialPresentationActive(version,serial());
    }
    auto legacy=reinterpret_cast<Query>(GetProcAddress(mod,"csSleepPresentationFrameV1"));
    if(legacy)return daycounter::legacyPresentationActive(legacy());
    // Early Dev6 exported the serial function without an ABI query.
    return !abi&&serial&&serial()!=0;
}
}
