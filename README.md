# Minecraft Day Counter — v1.0.0 development prototype (SOURCE ONLY)

**Do not import this archive into LeviLauncher.** No native DLL has been compiled. This project contains a real portable C++ core and a draft native integration using the public v26.60.10 headers, not an installable or game-tested mod. The release version number is a target, not a claim of release readiness.

## What was implemented

- Stateless day conversion: floor(nonnegative absolute daylight ticks / 24000), including backward jumps; missing/negative time is rejected. No persistent day number, offsets, or session timer.
- Default white fill, pure red on all multiples of ten including zero, and black outlines.
- A native post-UI-render listener prototype, gated by the HUD screen name and gameplay/menu checks. It is not a HUD JSON replacement or behaviour/resource pack.
- Config file creation, bounded scale/opacity/position/outline, installed Windows font selection, shadow. No font file is bundled.
- A cached glyph raster prototype: rasterizes only on day changes; merges adjacent equal-coverage runs and draws using the native rectangle interface. This is a proof-of-concept renderer; an atlas/mesh implementation should replace it if profiling reveals excessive draw calls. It does not change other mods' UI.
- The native prototype intentionally hides for remote multiplayer clients until their absolute time semantics are verified. It does not yet guarantee accurate local-world initial synchronization either.

## Build blocker

The creation environment is Linux, has no xmake or Microsoft Windows SDK/MSVC libraries and cannot clone the required GitHub repositories. Only the independent core was compiled and tested (see TEST_RESULTS.txt). The exact public SDK declarations were inspected online, but the adapter was not built, linked, or loaded into Minecraft. Its storage access, symbol resolution, UI coordinates, rendering state, native hook safety and runtime assumptions require verification against the actual SDK/runtime. Do not use the prototype in an important world until verified.

## Windows build (for a developer, not required of the end user)

Use Visual Studio 2022 or newer with Desktop development with C++, Windows SDK and clang-cl, Git, xmake and network access. From the source directory:

```
xmake f -a x64 -m release -p windows --target_type=client -y
xmake -v -y
```

The official modpacker should create the binary and expand the manifest template; check the build logs and output (normally `bin/MinecraftDayCounter/`). Verify the output includes a real x64 DLL and correct manifest. The final distribution must be a separate ZIP containing that generated mod folder, not this source tree. No lip metadata or .mcmod is provided because no package/release artifact exists yet. Do not rename this archive to .mcpack.

## Config (prototype)

`config.json` is created under the loader's mod config directory. `default-config.json` is a sample. `scale: 0.7`, `opacity: 1.0`, horizontal offset `2.5`, vertical offset `5.0`. Changes require reloading/restarting the mod; there is no hot reload. The native prototype has a fixed bottom-left anchor and fixed red/white/black colors. Alternate anchors, HUD collision avoidance and the F1 override are not implemented. It uses the actual HUD screen, so the counter may be hidden with the vanilla HUD; this needs testing.

## Mandatory pre-release checks

1. Build against LeviLamina client 26.60.10 and Minecraft 1.26.60.05; inspect DLL imports and loader startup logs. Fix any compile/link/ABI failures.
2. Confirm the active HUD screen name and the IClientInstance gameplay gates. Check pause, inventory, chat, containers, death, transitions, loading and F1. Do not relax pause/menu hiding.
3. Compare Level::getTime() with /time query day on a fresh world and an existing world, in all dimensions. Prove initialization validity; hide when it is unknown. Check sleeping, frozen time, reconnect and world switch. Verify the same values while joining a friend and a dedicated server before enabling remote rendering.
4. In a disposable test world, run /gamerule dodaylightcycle false; then /time set 0, 24000, 48000, 24000, 216000, 240000, 264000, 240000, 2400000, 0. Query day after each and verify matching labels and red/white fill. Re-enable the gamerule after testing.
5. Compare text at 1920x1080 to the original screenshot, including outline thickness and approx. 350px width for DAY 10; calibrate font size if needed. Test resizing, GUI scales and ultrawide. Profile frame time and draw calls; replace rectangle renderer with a batched glyph atlas if needed.
6. Check OBS Game Capture, Java shaders, BetterF3, Lamium, TacZ, Camera Overhaul, and other requested mods; check no render-state corruption, overlap or crashes. Independent overlays may require manual positioning. Test enable/disable and repeated world transitions.
7. Implement and verify the remaining requested configuration/compatibility options before calling the build final. Package only after tests.

## References (exact version headers)

- https://github.com/LiteLDev/levilamina-mod-template
- https://levimc.org/faq/develop/levilamina/build/
- https://github.com/LiteLDev/LeviLamina/blob/v26.60.10/src-client/ll/api/event/render/UIRenderEvent.h
- https://github.com/LiteLDev/LeviLamina/blob/v26.60.10/src-client/ll/api/event/render/UIRenderEvent.cpp
- https://github.com/LiteLDev/LeviLamina/blob/v26.60.10/src-client/mc/client/renderer/screen/MinecraftUIRenderContext.h
- https://github.com/LiteLDev/LeviLamina/blob/v26.60.10/src-client/mc/client/game/IClientInstance.h
- https://github.com/LiteLDev/LeviLamina/blob/v26.60.10/src/mc/world/level/Level.h
- https://github.com/LiteLDev/LeviLamina/blob/v26.60.10/src/mc/world/actor/Actor.h

Core test command: `g++ -std=c++20 -Wall -Wextra -Werror -I src tests/test_core.cpp -o daycounter_test && ./daycounter_test`.
