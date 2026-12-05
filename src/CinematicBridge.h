#pragma once
// Optional read-only bridge. No engine types or persisted settings cross the ABI.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <atomic>
#include <cstdint>
#include <mutex>
namespace cs_compat {
class Bridge {
 using Query=std::uint32_t(*)() noexcept;
 std::mutex mutex;
 std::atomic_bool attempted{false};
 HMODULE module{};
 Query query{};
 void resetLocked() noexcept {
  query=nullptr;if(module){FreeLibrary(module);module=nullptr;}
  attempted.store(false,std::memory_order_release);
 }
public:
 Bridge()=default;Bridge(Bridge const&)=delete;Bridge& operator=(Bridge const&)=delete;
 ~Bridge(){reset();}
 void reset() noexcept {
  if(!attempted.load(std::memory_order_acquire))return;
  std::lock_guard lock(mutex);resetLocked();
 }
 std::uint32_t frame(bool sleeping) noexcept {
  if(!sleeping){reset();return 0;}
  std::lock_guard lock(mutex);
  if(!attempted.load(std::memory_order_relaxed)){
   attempted.store(true,std::memory_order_release);
   // Acquire a module reference for the entire sleeping session, not every draw.
   if(GetModuleHandleExW(0,L"CinematicSleep.dll",&module)){
    auto abi=reinterpret_cast<Query>(GetProcAddress(module,"csCinematicPresentationAbi"));
    auto fn=reinterpret_cast<Query>(GetProcAddress(module,"csCinematicPresentationFrame"));
    if(abi&&fn&&abi()==1)query=fn;
    else {FreeLibrary(module);module=nullptr;}
   }
  }
  return query?query():0;
 }
};
}
