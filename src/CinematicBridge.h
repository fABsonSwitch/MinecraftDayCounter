#pragma once
#include <Windows.h>
#include <chrono>
#include "Visibility.h"
namespace cs_bridge {
// Renderer-owned; accesses under Mod::renderMutex. Bounded module reference
// prevents stale function pointers even if the loader drops its own reference.
class Bridge {
    using Clock=std::chrono::steady_clock;
    using Query=std::uint32_t (*)() noexcept;
    HMODULE module=nullptr;
    Query query=nullptr;
    daycounter::PresentationKind kind=daycounter::PresentationKind::None;
    Clock::time_point next{};
    void release() noexcept {
        query=nullptr;kind=daycounter::PresentationKind::None;
        if(module){auto h=module;module=nullptr;FreeLibrary(h);}
    }
    void discover(Clock::time_point now) noexcept {
        release();
        next=now+std::chrono::seconds(2);
        if(!GetModuleHandleExW(0,L"CinematicSleep.dll",&module))return;
        auto abi=reinterpret_cast<Query>(GetProcAddress(module,"csCinematicPresentationAbi"));
        auto serial=reinterpret_cast<Query>(GetProcAddress(module,"csCinematicPresentationFrame"));
        auto legacy=reinterpret_cast<Query>(GetProcAddress(module,"csSleepPresentationFrameV1"));
        kind=daycounter::presentationKind(abi!=nullptr,abi?abi():0,serial!=nullptr,legacy!=nullptr);
        if(kind==daycounter::PresentationKind::Serial)query=serial;
        else if(kind==daycounter::PresentationKind::Legacy)query=legacy;
        else release();
    }
public:
    Bridge()=default;
    Bridge(Bridge const&)=delete;
    Bridge& operator=(Bridge const&)=delete;
    ~Bridge(){reset();}
    void reset() noexcept {release();next={};}
    bool activeFrame(Clock::time_point now) noexcept {
        if(now>=next)discover(now);
        return query&&daycounter::presentationValue(kind,query());
    }
};
}
