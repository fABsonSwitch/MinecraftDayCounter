#pragma once
#include <Windows.h>
#include <cstdint>

// Synchronous, read-only ABI: no settings writes, leases, engine pointers or
// callbacks retained across modules. Only called for a confirmed sleeping player.
namespace cs_bridge {
inline bool activeFrame() noexcept {
    HMODULE mod=nullptr;
    if(!GetModuleHandleExW(0,L"CinematicSleep.dll",&mod))return false;
    using Query=std::uint32_t (*)() noexcept;
    auto query=reinterpret_cast<Query>(GetProcAddress(mod,"csSleepPresentationFrameV1"));
    if(!query)query=reinterpret_cast<Query>(GetProcAddress(mod,"csCinematicPresentationFrame"));
    bool const active=query&&query()==1;
    FreeLibrary(mod);
    return active;
}
}
